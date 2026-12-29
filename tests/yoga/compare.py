#!/usr/bin/env python3
"""Random trees of flex containers laid out by Yoga and by Chrome : how many differ, and what they are.

usage: compare.py [--count 1500] [--seed 1] [--kind line|nested|ratio] [--auto-min] [--calc] [--show 3] name=path/of/yoga[,<errata>,<web flex basis>] [name=...]

Each path is a tree of Yoga (build/deps/yoga : patched, or a checkout), that is built the first time in
a directory of the system, with the flags of its configuration. With several, what the first one had right and
another doesn't is shown. --calc makes a calc() of each percentage (the same trees: to compare with the count without it). --auto-min leaves min-width and min-height to "auto", they are 0 otherwise.
"""
import argparse, glob, hashlib, html, json, os, random, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
CHROME = os.environ.get("CHROME", "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
WORK = os.path.join(tempfile.gettempdir(), "nidium-yoga")

args = argparse.ArgumentParser()
args.add_argument("--count", type=int, default=1500)
args.add_argument("--seed", type=int, default=1)
args.add_argument("--kind", choices=["line", "nested", "ratio"], default="line")
args.add_argument("--auto-min", action="store_true")
args.add_argument("--calc", action="store_true")
args.add_argument("--show", type=int, default=3)
args.add_argument("yogas", nargs="+")
args = args.parse_args()
rand = random.Random(args.seed)


def build(path):
    files = sorted(glob.glob(path + "/yoga/**/*.cpp", recursive=True)) + [HERE + "/layout.cpp"]
    headers = glob.glob(path + "/yoga/**/*.h", recursive=True)
    key = hashlib.sha256(b"".join(open(f, "rb").read() for f in files + sorted(headers))).hexdigest()[:16]
    out = os.path.join(WORK, key)
    if not os.path.exists(out):
        os.makedirs(WORK, exist_ok=True)
        with tempfile.TemporaryDirectory() as objects:
            jobs = [subprocess.Popen(["c++", "-std=c++20", "-O1", "-w", "-I" + path, "-c", f, "-o", f"{objects}/{i}.o"]) for i, f in enumerate(files)]
            if any(job.wait() for job in jobs):
                sys.exit("Yoga doesn't build : " + path)
            subprocess.run(["c++", "-o", out] + glob.glob(objects + "/*.o"), check=True)
    return out


def some(chance, values):
    return rand.choice(values) if rand.random() < chance else None


def item(row):
    """An item of a line : its factors, its basis, its limits"""
    main, low, high = ("width", "min-width", "max-width") if row else ("height", "min-height", "max-height")
    return {
        "flex-grow": some(.7, ["1", "2", "3", "0.3", "0.5"]), "flex-shrink": some(.8, ["1", "1", "2", "0", "0.4"]) or "1",
        "flex-basis": some(.6, ["0%", "0px", "40px", "120px", "25%", "auto"]), main: some(.4, ["30px", "80px", "150px", "40%"]),
        low: some(.4, ["20px", "90px", "140px", "30%"]), high: some(.3, ["50px", "100px", "160px", "35%"]),
        "margin": some(.2, ["3px", "8px"])}


def box(node, name, value):
    if value is not None:
        node[name] = value


def make():
    nodes = []

    def add(parent, props):
        nodes.append((parent, {k: v for k, v in props.items() if v is not None}))
        return len(nodes) - 1

    row = rand.random() < .5
    root = {"flex-direction": "row" if row else "column", "width": "300px", "height": "300px", "gap": some(.3, ["5px", "12px"]),
            "align-items": some(.3, ["center", "flex-start", "flex-end"]), "justify-content": some(.3, ["center", "space-between"])}

    if args.kind == "line":
        root["flex-wrap"] = some(.3, ["wrap"])
        top = add(-1, root)
        for _ in range(rand.randint(1, 5)):
            props = item(row)
            props["height" if row else "width"] = rand.choice(["20px", "30px", None])
            add(top, props)
        return nodes

    if args.kind == "ratio":
        top = add(-1, root)
        for _ in range(rand.randint(1, 3)):
            props = item(row)
            props["aspect-ratio"] = some(.7, ["1", "2", "0.5", "1.5"])
            props["height" if row else "width"] = some(.6, ["20px", "50%", "100%", "80px"])
            add(top, props)
        return nodes

    # What is in what it has : heights and widths that aren't known
    root["height"] = some(.5, ["300px"])
    top = add(-1, root)

    def fill(parent, row, depth):
        for _ in range(rand.randint(1, 3)):
            inside = rand.random() < .5
            props = item(row) | {"flex-direction": "row" if inside else "column", "gap": some(.2, ["4px"]), "padding": some(.2, ["5px"]),
                                 "align-items": some(.3, ["center", "flex-start"])}
            props["height" if row else "width"] = some(.25, ["40px", "50%", "100%"])
            index = add(parent, props)
            if depth < 2 and rand.random() < .7:
                fill(index, inside, depth + 1)
            else:
                add(index, {"width": f"{rand.randint(1, 9) * 10}px", "height": f"{rand.randint(1, 6) * 10}px", "flex-shrink": "0"})

    fill(top, row, 0)
    return nodes


trees = [make() for _ in range(args.count)]

for nodes in trees:
    for _, props in nodes:
        if not args.auto_min:
            props.setdefault("min-width", "0px")
            props.setdefault("min-height", "0px")

if args.calc:
    for nodes in trees:
        for _, props in nodes:
            for name, value in props.items():
                if value.endswith("%"):
                    props[name] = f"calc({value} + {rand.choice([-30, -10, 5, 20])}px)"

lines = "".join(f"{n} {parent} " + " ".join(f"{k}:{v.replace(' ', '_')}" for k, v in props.items()) + "\n"
                for n, nodes in enumerate(trees) for parent, props in nodes)


def markup(nodes, index=0):
    parent, props = nodes[index]
    inside = "".join(markup(nodes, i) for i in range(index + 1, len(nodes)) if nodes[i][0] == index)
    return f'<div style="{";".join(f"{k}:{v}" for k, v in props.items())}">{inside}</div>'


def chrome():
    page = """<!DOCTYPE html><style>div { display: flex; flex-direction: column; box-sizing: border-box; position: relative }
        section { position: absolute; left: 0; top: 0; width: 2000px } section > div { float: left }</style>
        %s<pre id="out"></pre><script>
        const lines = [];
        document.querySelectorAll("section").forEach((tree, n) => tree.querySelectorAll("div").forEach((node) => {
            const own = node.getBoundingClientRect(), up = node.parentNode.getBoundingClientRect();
            lines.push([n, own.left - up.left, own.top - up.top, own.width, own.height].map((v, i) => i ? v.toFixed(3) : v).join(" "));
        }));
        document.body.innerHTML = "";
        document.body.append(Object.assign(document.createElement("pre"), { textContent: lines.join("\\n") }));
        </script>""" % "".join(f"<section>{markup(nodes)}</section>" for nodes in trees)
    with tempfile.TemporaryDirectory() as own:
        open(own + "/page.html", "w").write(page)
        out = subprocess.run([CHROME, "--headless", "--disable-gpu", "--user-data-dir=" + own + "/profile", "--no-first-run",
                              "--virtual-time-budget=20000", "--dump-dom", "file://" + own + "/page.html"],
                             capture_output=True, text=True, timeout=120).stdout
    return re.search(r"<pre>(.*?)</pre>", out, re.S).group(1)


def read(text):
    rects = [[] for _ in trees]
    for line in text.split("\n"):
        if line:
            n, *values = line.split()
            rects[int(n)].append([float(v) for v in values])
    return rects


right = read(chrome())


def differs(own, n):
    return [i for i, (x, y) in enumerate(zip(own[n], right[n])) if any(not abs(a - b) < .1 for a, b in zip(x, y))]


def show(own, numbers):
    for n in sorted(numbers, key=lambda n: len(trees[n]))[:args.show]:
        print("  " + markup(trees[n]))
        for i in differs(own, n):
            print(f"    {i}: {own[n][i]}, Chrome {right[n][i]}")


first = None

for one in args.yogas:
    name, _, path = one.partition("=")
    path, *options = path.split(",")
    options = options or ["0", "0"]
    own = read(subprocess.run([build(os.path.abspath(path)), *options], input=lines, capture_output=True, text=True, check=True).stdout)
    wrong = {n for n in range(len(trees)) if differs(own, n)}
    print(f"{name}: {len(wrong)} of {len(trees)} differ from Chrome")
    if first is None:
        first = wrong
        show(own, wrong if len(args.yogas) == 1 else [])
    else:
        print(f"  {len(first - wrong)} that were wrong with the first one are right, {len(wrong - first)} that were right are wrong")
        show(own, wrong - first)
