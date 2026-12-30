# Benchmark application

`index.nml` creates N small canvases and measures the time between two frames.

    tests/bench/run.sh --n=1000 --mode=static

| mode | what runs at each frame |
|---|---|
| `static` | nothing changes, but a `requestAnimationFrame()` loop keeps the frames coming: the cost of composing N canvases |
| `move` | the `left` of every canvas changes: layout and composition |
| `paint` | every canvas is drawn again |
| `idle` | no script runs at all: what an application at rest costs (nothing should be drawn) |

`--n` is the number of canvases (default 200) and `--size` their size in pixels (default 40). `--surface=0` creates
canvases without surface (`getContext("2d", { record: true })`): what they draw is recorded and drawn on the window
at each frame.

The application prints a `BENCH` line every second, from the timestamps given to the `requestAnimationFrame()`
callbacks: the average and maximum time between two frames, its standard deviation (`sd`), the number of frames
that came more than 1.5 times the median interval after the previous one (`late`: a refresh of the display was
missed) and the time spent in the script. `run.sh` adds the CPU used by the process. Compare the same mode before and
after a change, on the same machine: the numbers mean nothing alone.

`weight/` is another application: what a canvas weighs, in time and in memory, with or without a context
(its `main.js` says how it's run).

`move/` is a page of the DOM whose elements move at each frame, the same files in nidium (`index.nml`) and in a
browser (`index.html`, served over HTTP): what "Compared with a browser" in `docs/guide/concepts/performance.md`
measures (`move.js` says how). Compare at the refresh rate of the display, each with its window shown: Chrome
headless draws 60 frames a second whatever the display.

`list/` is a long list that scrolls (rows of 400x40, 20 in sight), its rows painted in a context that records or
on a surface (its `main.js` says how it's run): what is painted again when rows come back, what a frame costs
(`NIDIUM_NATIVE_PROFILE=5`) and what memory the process keeps (`footprint -p <pid>` while it runs).

`draw/` is a canvas painted again at each frame with N things of a kind (text, shapes, gradients, shadows, paths,
pictures, clips...), `animate/` a page of the DOM that moves without a script (transitions, and a large panel). Their
`.js` says the options.

`many/` is one small thing that changes at each frame among 20,000 to 50,000 elements that don't (boxes, cards, `<canvas>`...): what a
frame costs should follow what changed, not what the page has. Its `main.js` says the pages and the cases.

`webgl/` draws a few scenes with WebGL 1 (many objects, many triangles, a heavy shader, uploads, uniforms, many canvases) and gives the
median time of a frame, until the GPU is done, for each: to compare two builds (its `main.js` says what is measured).

`dom/run.py` counts what some things a script does with the DOM cost (rectangles read after a change, the mouse, a list that gets
rows, animations...: the cases of its `main.js`), in time and in instructions of the whole process, with one build or several.
A build reads `src/Embed` next to its directory: to keep one to compare with, copy `bin/nidium.app` and `src/Embed` in a
directory of their own (`<any>/bin/nidium.app` and `<any>/src/Embed`).

    tests/bench/dom/run.py before=/tmp/before/bin/nidium.app after=bin/nidium.app

`probe/run.py` compares builds on any application, demos included (macOS, Metal): frames, late ones, processor and GPU
time per frame, memory, textures made, measured from inside the process by a library it loads (`probe/probe.m`). Each
build runs in turn, hidden and muted, with nothing else running:

    tests/bench/probe/run.py a=bin/nidium.app b=bin-other/nidium.app -- "paths|tests/bench/draw/index.nml|--mode=paths"

`NIDIUM_NO_PARTIAL_REDRAW=1` draws the whole window at each frame instead of the parts that changed (macOS),
`NIDIUM_CONTINUOUS_FRAMES=1` draws every frame even when nothing changed, `NIDIUM_NO_DISPLAY_LINK=1` paces the frames
with a timer and a blocking swap instead of the display link (macOS).
