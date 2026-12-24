#!/usr/bin/env python3
# bench.py <sm|v8> <load|nav|busy|busymix|all> [runs] [VAR=value...]
#
# Onde (the onde-vue demo, as Vite built it) on one of the two builds of nidium, window hidden and not heard,
# from a state that starts from nothing (--probe --fresh). One JSON line per run is added to
# out/<engine>-<scenario>.jsonl: what the application said, the processor time and the peak memory of the
# process. report.py then prints the two builds side by side.
#
#   load      from the start of the process to the first script, Vue mounted, a frame drawn, the records on screen
#   nav       each page from the records and back (nav.js)
#   busy      12 seconds of a track playing, on the records (busy.js)
#   busymix   the same on the page of the turntable (three.js on WebGPU)
#   all       load 8 times, nav twice, busy and busymix once: what the comparison of notes/bindings.md was made of
#
# VAR=value are variables for nidium (NIDIUM_NO_JIT=1, NIDIUM_V8_FLAGS=...); their runs go to
# out/<engine>-<scenario>-<VAR...>.jsonl.
#
# What it needs, none of it in this repository:
#   NIDIUM_V8   the V8 build (default: bin/ of this checkout)
#   NIDIUM_SM   the SpiderMonkey build to compare with (default: bin/ of ../Nidium, a checkout of master)
#   ONDE        the demo (default: ~/dev/nidium-demo/demos/onde-vue), built (npm run build: dist/), with its native
#               library (native/target/release) and a login of Spotify in its cache (native/.cache: the
#               application was signed in once by hand). Never print nor copy that cache.
#   ONDE_BENCH_DIR  where the copy that is run and the results go (default: build/onde-compare)
#
# The application that is run is a copy of dist/index.nml with two scripts added (the times of the start),
# beside links to what the demo reads relatively to it. Nothing is written in the demo.
#
# A run talks to Spotify: nav asks its Web API some 15 requests (a small daily quota: don't loop on it), busy
# plays a track of the account (not heard), load asks nothing once the library was fetched. Nothing writes to
# the account. Run nothing else that takes the processor meanwhile, a build least of all.
# The first run after a while fetches the library again and starts later (the records come after a second,
# where they come after a third): make one run before the ones that count, and remove its line.
import json, os, re, subprocess, sys, time

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../.."))
SCRIPTS = os.path.dirname(os.path.abspath(__file__))
MAC = sys.platform == "darwin"
BINARY = "bin/nidium.app/Contents/MacOS/nidium" if MAC else "bin/nidium"
BUILDS = {
    "sm": os.environ.get("NIDIUM_SM", os.path.join(ROOT, "..", "Nidium", BINARY)),
    "v8": os.environ.get("NIDIUM_V8", os.path.join(ROOT, BINARY)),
}
ONDE = os.environ.get("ONDE", os.path.expanduser("~/dev/nidium-demo/demos/onde-vue"))
WORK = os.environ.get("ONDE_BENCH_DIR", ROOT + "/build/onde-compare")
ANSI = re.compile(r"\x1b\[[0-9;]*[a-zA-Z]")

# A classic script, before the module of the application: no CDATA and no "<" in it
FIRST = """<script>
            globalThis.__bench = { origin: performance.timeOrigin, script: performance.now(), wall: Date.now() };
            document.addEventListener("DOMContentLoaded", function () { __bench.dcl = performance.now(); });
            window.addEventListener("load", function () { __bench.load = performance.now(); });
        </script>"""
# A module, after the one of the application: it runs once Vue is mounted
LAST = """<script type="module"><![CDATA[
            __bench.mounted = performance.now();
            __bench.elements = document.querySelectorAll("*").length;
            requestAnimationFrame(() => {
                __bench.raf1 = performance.now();
                requestAnimationFrame(() => {
                    __bench.raf2 = performance.now();
                    __bench.drawn = document.getFrameStats().drawn;
                    const look = () => {
                        const count = document.querySelector(".count");
                        if (count && /^[1-9]\\d* \\/ [1-9]/.test(count.textContent.trim())) {
                            __bench.library = performance.now();
                        } else {
                            requestAnimationFrame(look);
                        }
                    };
                    look();
                });
            });
        ]]></script>"""

LOAD = """
const s = document.getFrameStats();
console.log("BENCH " + JSON.stringify({ ...__bench, end: performance.now(), frames: s.frames, drawnAll: s.drawn,
    records: library.records.length, tapes: library.tapes.length }));
"""


def link(target, name):
    if os.path.islink(name):
        os.remove(name)
    os.symlink(target, name)


def prepare():
    """The copy of the application that is run: WORK/app/dist/index.nml, and what it reads beside it"""
    if not os.path.exists(ONDE + "/dist/index.nml"):
        sys.exit(f"{ONDE}/dist/index.nml isn't there: build the demo (npm run build), or set ONDE")
    os.makedirs(WORK + "/app/dist", exist_ok=True)
    os.makedirs(WORK + "/out", exist_ok=True)
    link(ONDE + "/dist/assets", WORK + "/app/dist/assets")
    for name in ("native", "themes", "presets"):
        link(f"{ONDE}/{name}", f"{WORK}/app/{name}")
    link(os.path.dirname(ONDE.rstrip("/")) + "/milkdrop", WORK + "/milkdrop")
    nml = open(ONDE + "/dist/index.nml").read()
    assert "<assets>" in nml and "</assets>" in nml
    nml = nml.replace("<assets>", "<assets>\n        " + FIRST, 1).replace("</assets>", "    " + LAST + "\n    </assets>", 1)
    open(WORK + "/app/dist/index.nml", "w").write(nml)


def cpu_seconds(pid):
    """The processor time ps gives: [[hours:]minutes:]seconds"""
    out = subprocess.run(["ps", "-o", "time=", "-p", str(pid)], capture_output=True, text=True).stdout.strip()
    if not out:
        return None
    total = 0.0
    for part in out.replace("-", ":").split(":"):
        total = total * 60 + float(part)
    return total


def bench(engine, scenario, runs, extra):
    if scenario == "load":
        options, code, limit = ["--wait=1500"], LOAD, 90
    elif scenario == "nav":
        options, code, limit = ["--route=/", "--wait=3000"], LOAD + open(SCRIPTS + "/nav.js").read(), 400
    elif scenario in ("busy", "busymix"):
        route = 'globalThis.BUSY_ROUTE = "/mix";\n' if scenario == "busymix" else ""
        options, code, limit = ["--route=/", "--play", "--wait=6000"], LOAD + route + open(SCRIPTS + "/busy.js").read(), 200
    else:
        sys.exit("unknown scenario")

    name = "-".join([engine, scenario] + [re.sub(r"\W+", "", key) for key in extra])
    results = open(f"{WORK}/out/{name}.jsonl", "a")

    for run in range(runs):
        env = dict(os.environ, NIDIUM_HIDDEN_WINDOW="1", NIDIUM_MUTE="1", **extra)
        args = [BUILDS[engine], WORK + "/app/dist/index.nml"]
        if MAC:
            # Without it AppKit can ask, in an alert nobody sees, whether to restore the windows of a run that was killed
            args += ["-ApplePersistenceIgnoreState", "YES"]
        args += ["--probe", "--fresh", *options, "--eval=" + code, "--quit"]
        log = open(f"{WORK}/out/{name}-{run}.log", "w")
        started = time.time()
        child = subprocess.Popen(args, env=env, stdout=log, stderr=subprocess.STDOUT, cwd=WORK + "/app/dist")
        samples = []

        while True:
            pid, status, usage = os.wait4(child.pid, os.WNOHANG)
            if pid:
                break
            if time.time() - started > limit:
                child.kill()
                _, status, usage = os.wait4(child.pid, 0)
                break
            # The processor time of the process, sampled: what a part of the run cost is read from it after
            used = cpu_seconds(child.pid)
            if used is not None:
                samples.append((time.time() * 1000, used))
            time.sleep(0.2)

        ended = time.time()
        text = ANSI.sub("", open(log.name, errors="replace").read())
        # ru_maxrss is bytes on macOS, kilobytes on Linux
        result = {"engine": engine, "scenario": scenario, "run": run, "env": extra, "wall": round(ended - started, 2),
                  "cpu": round(usage.ru_utime + usage.ru_stime, 2), "user": round(usage.ru_utime, 2),
                  "peak_mb": round(usage.ru_maxrss / (1048576 if MAC else 1024), 1), "exit": status}
        for line in text.split("\n"):
            at = line.find("BENCH ")
            if at >= 0:
                data = json.loads(line[at + 6:])
                # From the launch to the first script of the application, by the clock of the system
                data["launch_to_script"] = round(data["wall"] - started * 1000)
                result["app"] = data
        result["probe"] = [line[line.find("PROBE"):] for line in text.split("\n") if "PROBE" in line]
        marks = re.search(r"MARKS (\d+) (\d+) (.*)", text)
        if marks and samples:
            def cpu_at(when):
                before = [s for s in samples if s[0] <= when]
                after = [s for s in samples if s[0] > when]
                if not before or not after:
                    return (before or after)[-1 if before else 0][1]
                (t0, c0), (t1, c1) = before[-1], after[0]
                return c0 + (c1 - c0) * (when - t0) / (t1 - t0)
            start, end = int(marks.group(1)), int(marks.group(2))
            result["busy_seconds"] = round((end - start) / 1000, 2)
            result["busy_cpu"] = round(cpu_at(end) - cpu_at(start), 2)
            result["busy_state"] = marks.group(3)
        line = json.dumps(result)
        results.write(line + "\n")
        results.flush()
        print(line, flush=True)


if len(sys.argv) < 3 or sys.argv[1] not in BUILDS:
    sys.exit(__doc__ or "bench.py <sm|v8> <load|nav|busy|busymix|all> [runs] [VAR=value...]")
engine, scenario = sys.argv[1], sys.argv[2]
rest = sys.argv[3:]
runs = int(rest.pop(0)) if rest and rest[0].isdigit() else None
extra = dict(arg.split("=", 1) for arg in rest)
if not os.path.exists(BUILDS[engine]):
    sys.exit(f"{BUILDS[engine]} isn't there: set NIDIUM_{engine.upper()}")
prepare()
if scenario == "all":
    for each, count in (("load", 8), ("nav", 2), ("busy", 1), ("busymix", 1)):
        bench(engine, each, count, extra)
else:
    bench(engine, scenario, runs or 1, extra)
