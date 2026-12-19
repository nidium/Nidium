#!/usr/bin/env python3
# report.py [VAR] : what the runs of bench.py say (out/*.jsonl of its directory), the two builds side by side.
# With the name of a variable the runs were given (NIDIUM_NO_JIT), the runs made with it.
import json, os, re, statistics, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../.."))
HERE = os.environ.get("ONDE_BENCH_DIR", ROOT + "/build/onde-compare")

SUFFIX = "-" + sys.argv[1] if len(sys.argv) > 1 else ""


def rows(engine, scenario):
    path = f"{HERE}/out/{engine}-{scenario}{SUFFIX}.jsonl"
    return [json.loads(line) for line in open(path)] if os.path.exists(path) else []


def med(values):
    values = [v for v in values if v is not None]
    return statistics.median(values) if values else float("nan")


def spread(values):
    values = sorted(v for v in values if v is not None)
    return f"{values[0]:.0f}-{values[-1]:.0f}" if values else ""


print("== load (median of the runs, ms; range)")
load = {e: rows(e, "load") for e in ("sm", "v8")}
for e in load:
    print(e, "runs", len(load[e]), "exits", [r["exit"] for r in load[e]])
keys = [("launch_to_script", "launch -> first script of the application (system clock)"),
        ("script", "process start -> first script (performance.now)"),
        ("mounted", "... -> the application module ran, Vue mounted"),
        ("raf1", "... -> first frame callback"),
        ("raf2", "... -> second frame callback (a frame was drawn)"),
        ("library", "... -> the records are on screen"),
        ]
for key, label in keys:
    line = f"{label:62}"
    for e in ("sm", "v8"):
        values = [r["app"].get(key) for r in load[e] if "app" in r]
        line += f"  {e} {med(values):7.0f} ({spread(values)})"
    print(line)
line = f"{'module + mount (mounted - script)':62}"
for e in ("sm", "v8"):
    values = [r["app"]["mounted"] - r["app"]["script"] for r in load[e] if "app" in r]
    line += f"  {e} {med(values):7.0f} ({spread(values)})"
print(line)
for key, label in (("cpu", "processor seconds of the whole run"), ("peak_mb", "peak memory, MB"), ("wall", "seconds of the whole run")):
    line = f"{label:62}"
    for e in ("sm", "v8"):
        values = [r[key] for r in load[e]]
        line += f"  {e} {med(values):7.2f} ({min(values):.2f}-{max(values):.2f})"
    print(line)

print()
print("== pages (ms, 'shown': from router.push() to the end of the frame that shows the page)")
NAV = re.compile(r"PROBE (to .*?|back to the records)\s+vue\s+(\d+)\s+script\s+(\d+)\s+frame\s+(\d+)\s+shown\s+(\d+)\s+settled\s+(\d+)")
nav = {}
for e in ("sm", "v8"):
    for r in rows(e, "nav"):
        seen = {}
        for line in r["probe"]:
            m = NAV.search(line)
            if m:
                name = m.group(1)
                # "back to the records" comes once per page : keep them apart
                if name == "back to the records":
                    name = f"back from {last}"
                else:
                    last = name.replace("to ", "").replace(", first time", "").replace(", after", "")
                seen[name] = tuple(int(x) for x in m.groups()[1:])
        nav.setdefault(e, []).append(seen)
    for r in rows(e, "nav"):
        print(e, "nav run", r["run"], "exit", r["exit"], "cpu", r["cpu"], "peak", r["peak_mb"], "wall", r["wall"])
names = list(nav.get("sm", [{}])[0].keys()) or list(nav.get("v8", [{}])[0].keys())
print(f"{'':40} {'vue':>15} {'script':>15} {'shown':>15} {'settled':>15}   (sm / v8, median of the runs)")
for name in names:
    line = f"{name:40}"
    for column in (0, 1, 3, 4):
        cells = []
        for e in ("sm", "v8"):
            values = [run[name][column] for run in nav.get(e, []) if name in run]
            cells.append(f"{med(values):.0f}" if values else "-")
        line += f" {' / '.join(cells):>15}"
    print(line)

print()
print("== while a track plays (12 seconds)")
for scenario in ("busy", "busymix"):
    for e in ("sm", "v8"):
        for r in rows(e, scenario):
            print(f"{scenario:8} {e}  cpu {r.get('busy_cpu')} s in {r.get('busy_seconds')} s ({r.get('busy_state')}), peak {r['peak_mb']} MB;",
                  " | ".join(line for line in r["probe"] if "busy" in line))
