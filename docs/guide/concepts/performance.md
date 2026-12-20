---
title: Performance
---

# Performance

What is cheap and what is expensive in nidium, with the numbers measured on the code (arm64 macOS, Metal, 120 Hz
display, December 2026). The model behind them is in [How nidium is designed](architecture.md); each API page has its own
"cost" notes. Numbers are orders of magnitude for one machine: measure your own application the same way
(see [Measuring](#measuring)).

- [The rules](#the-rules)
- [Compared with a browser](#compared-with-a-browser)
- [Frames: what triggers them, what they cost](#frames-what-triggers-them-what-they-cost)
- [Canvases and drawing](#canvases-and-drawing)
- [The DOM](#the-dom)
- [Text](#text)
- [Media](#media)
- [GPU APIs](#gpu-apis)
- [Network, files, threads](#network-files-threads)
- [Memory](#memory)
- [Measuring](#measuring)

## The rules

1. **Do nothing when nothing changes.** An application at rest runs no JavaScript and draws nothing: what is left
   is asking the system for its events, under 1% of a core. Stop `requestAnimationFrame()` loops and timers when
   nothing animates; an animation driven from `paint()` stops by itself when its element is hidden.
2. **Animate from `requestAnimationFrame()`**, never with a short `setInterval()`. You get one frame per refresh
   at the right time; a timer can run several times per frame or between frames.
3. **Change values, not structure.** In the DOM, setting `el.style.left` and `top` every frame on 1,000 elements
   costs 1.4 ms of JavaScript per frame, and nothing is matched against the rules again. Adding or removing
   nodes, or a class an ancestor selector reads, styles whole parts of the document again.
4. **Prefer opaque, simple elements in number.** A translucent element that draws one shape is as cheap as an
   opaque one; a translucent element that draws several things costs a layer (20 µs per element per frame).
5. **Give a surface only to what needs pixels.** Recorded canvases (every DOM element) cost no memory for pixels
   and no render pass. A `<canvas>` or a native `Canvas` with a surface costs 4 bytes per device pixel.
6. **Clear before you repaint** a recorded canvas: 5 frames drawn over each other without `clear()` give it a
   surface for good. `getImageData()`, `putImageData()`, a partial `clearRect()`, a non-default blend mode, a
   shader or using the canvas as an image do too.
7. **Never block the loop.** Decoding, network and disk are already off the main thread; long JS goes to a
   `Thread`.
8. **Reuse expensive objects**: paragraphs, gradients, `ImageData`, typed arrays, WebGL buffers. Don't create them
   per frame.
9. **Read geometry after the layout**, in the next frame or in a `resize` event: nothing forces a layout in the
   middle of a script, so reading right after a change gives the old value (or NaN before the first layout).

## Compared with a browser

Measured on the same Apple Silicon Mac, in December 2026. What a phone or a small board has less of is what is
counted here: memory, processes, and the processor time that becomes heat and battery.

A small application (a few elements, a counter), in nidium and in Electron 45, which is Chrome with an application
in it:

| | nidium | Electron |
|---|---|---|
| From the launch to the first frame | 0.21 s | 0.26 s |
| Memory | 45 MB | 80 MB |
| Processes | 1 | 4 |
| Size, without the application | 100 MB | 250 MB |

A page of 1,000 elements, the same file in nidium and in Chrome 159, each in its window on the 120 Hz display. The
numbers are the processor time of every process of each, as a part of one core, over 10 seconds, and how many
frames a second each draws (the display shows 120).

| | nidium | Chrome |
|---|---|---|
| Nothing changes | about 1% | 0.5% |
| One element moves at each frame | 16 to 19%, 120 frames a second | 44 to 46%, 120 frames a second |
| The 1,000 elements move at each frame | 58 to 64%, 120 frames a second | 57 to 60%, 120 frames a second |
| 5,000 elements move at each frame | 100%, 58 frames a second | 117%, 120 frames a second |

What an application does most of the time is the second line: something changes somewhere. nidium then styles one
element, lays out, and draws the part of the window that changed, in the process that ran the script. A browser
goes through its whole pipeline, between several processes, for any change.

When everything changes at each frame, a browser is ahead: its DOM is native code, the one of nidium is JavaScript
over native nodes, each element that changes is told twice, and the whole frame is made on one thread, where Chrome
spreads it over several processes. 1,000 elements cost the same in both; 5,000 take nidium about 17 ms a frame,
half the refresh of the display. That's where you leave the DOM. The same 1,000 elements as
nodes of a [display tree](../graphics/display.md) take 0.8 ms of script per frame, and 5,000 take 1.6 ms. Drawn
by one canvas they are one element, and cost what you draw.

**Where JavaScript can't be compiled.** iOS doesn't let an application generate machine code: an engine it
embeds interprets (V8 without JIT: its interpreter, Ignition). `NIDIUM_V8_FLAGS=--jitless` runs nidium that way on
a desktop, to know what an application costs there. What is
native costs the same: the styles (Stylo, the engine of Firefox), the layout, the text, the painting, the
composition, the selectors (`querySelectorAll()` of a display node finds 20 elements among 200 in 0.9 µs either
way; the one of the DOM, which is JavaScript, costs more). What is JavaScript costs two to ten times more than
with the JIT, depending on the kind of work: code that makes many objects and calls many small functions loses the
most. An interface that has to stay fluid there is made with the display tree and
canvases, and keeps the DOM for what rarely changes.

## Frames: what triggers them, what they cost

A frame runs only when JS ran, a message arrived, a window event came, or a `requestAnimationFrame()` callback
waits. It draws only when the composition changed, and with Metal it redraws only the damaged parts.

| Situation | Cost |
|---|---|
| Application at rest | under 1% of a core: no frame, no JavaScript |
| A timer that changes nothing visible (30 Hz) | its JS and the layout; 30 frames run, none drawn |
| A 20×20 rectangle redrawn every frame, alone, 120 fps | 6.6% of a core |
| The same with 1,000 other (still) elements | 10.2% of a core: only the part that changed is drawn |
| 2,000 canvases composed every frame at 120 fps | 58% of a core |

`NIDIUM_NO_FRAME_SKIP=1` draws every frame that runs, `NIDIUM_NO_PARTIAL_REDRAW=1` draws the whole window each
time and `NIDIUM_CONTINUOUS_FRAMES=1` runs a frame at every refresh: to see what each of these saves your
application.

## Canvases and drawing

| Situation | Cost |
|---|---|
| 1,000 translucent discs that move (one shape each: no layer) | under 8.3 ms per frame |
| The same discs opaque | about 3 ms per frame |
| A translucent recorded canvas that draws several things | about 20 µs per frame each (drawn in a layer) |
| A recorded canvas expensive to replay (paths, shadows), unchanged for 3 frames | cached in a texture, then free to compose |
| 2,000 canvases of 40 px, all repainted every frame: surfaces vs records | 40 ms (25 fps) vs 8.6 ms (120 fps) per frame |
| The same 2,000 canvases, still / moving: surfaces vs records | 59% / 49% and 58% / 55% of a core |
| Big paths without multisampling | drawn by the CPU, about 0.2 ms each |
| Looking up a font by name | once per name: setting `fontFamily` to a name already used costs nothing |

- A canvas without a context has no surface and costs only its layout: use plain canvases as containers.
- Composing many 2D canvases is batched by Skia: thousands are fine.
- A canvas with a shader, a WebGL canvas, a WebGPU canvas or a video is composed directly from its GPU texture:
  no copy.
- Surfaces are pooled by size and released 1–2 s after their canvas is destroyed.

Benchmark: `tests/bench` (N canvases, modes `static`, `move`, `paint`, `idle`):

```sh
tests/bench/run.sh --n=1000 --mode=move
tests/bench/run.sh --n=1000 --mode=paint --surface=0   # recorded canvases
```

## The DOM

| Situation | Cost |
|---|---|
| 1,000 elements moved every frame with `el.style.left/top` | 0.4 ms of script, a frame of 4 to 5 ms: 120 fps, 58 to 64% of a core in all |
| 5,000 elements moved every frame | 1.5 ms of script; a frame takes about 17 ms: 58 fps |
| The class of 5,000 elements changed every frame (another background) | 1.5 ms of script; 62 fps |
| Creating 1,000 rows (DOM API, benchmark `tests/dom/apps/rows`) | 3.5 ms of script, 18.5 ms until the frame is shown (Chrome: 1.2 ms and 17 ms) |
| Creating 10,000 rows | 27 ms of script, 126 ms until the frame (Chrome: 11 ms and 96 ms) |
| One step of a window resize on a long text (421 paragraphs, 20,000 words) | 2 ms when the column keeps its width, 6 ms when lines are broken again |

Styles are computed by Stylo, the style engine of Firefox, in native code, and nidium makes the boxes from what
it computed. What a change costs is what it makes Stylo look at again:

- **Cheap**: `el.style.x = ...`, whatever the property (the rules aren't matched again, the cascade of that
  element is); a class or an attribute that selectors read on the element itself. Then only what changed is
  read: an element that moves gets its new place, and isn't painted again.
- **More expensive**: a class that selectors read on an ancestor (`.dark .row`: the subtree), inherited
  properties (`color`, `font-*`: the subtree gets new styles and its text new paragraphs), a node added
  elsewhere than at the end of a parent whose children are matched by `+`, `~` or `:nth-child()` (the siblings
  after it).
- **A stylesheet** that is added, removed or changed only styles again what its rules can be about: the others
  stay as they are.
- **Resize**: styles are computed again only if a media query changes its result or a style uses `vw`/`vh`/`vmin`/
  `vmax`. Avoid viewport units on text-heavy pages that resize.
- Elements with the same computed values share one style, and what nidium makes of it (the layout of its box,
  what it paints, its text style): uniform lists are cheap.
- `scroll` events fire at most once per frame.

Details, and what each kind of change costs, in [Performance of the DOM](../dom/performance.md).

## Text

| Situation | Cost |
|---|---|
| Laying out a short paragraph | about 5.5 µs (macOS) |
| A paragraph whose content and styles didn't change | not rebuilt: the DOM compares what it's made of first |
| Changing a font property on a parent | every paragraph below is built and shaped again |

- `layout(width)` does nothing if the width didn't change: call it freely before reading geometry.
- For a canvas whose height depends on its text, `canvas.setMeasure(paragraph)` lets Yoga measure it during the
  layout, without a second pass.
- `fillText()` is cheaper but has one font and no shaping: fine for labels in a game or a chart.

See [Text](../graphics/text.md).

## Media

| Situation | Cost |
|---|---|
| 1080p60 video, hardware decoding, GPU frames | 17% of a core, 428 MB |
| 4K60 video | 20% of a core, 549 MB |
| 4K HEVC 10-bit video (HDR), 24 pictures per second | 7% of a core, none dropped: drawn as 16-bit textures |
| Audio output latency (block of 1024 frames + device) | about 0.11 s with the speakers of a display |

- Video frames never leave the GPU on macOS (VideoToolbox → IOSurface → Metal texture), HDR is tone-mapped on the
  GPU. On Linux they are decoded by the CPU on several threads and uploaded.
- The audio graph runs on its own thread; a slow JS frame doesn't glitch the sound. A custom audio node runs its JS
  on the audio thread: keep it short, it has one block period to finish.
- `AudioContext.underruns` and `video.getVideoPlaybackQuality()` (DOM) / `Video.droppedFrames` (native) tell you
  whether playback keeps up.
- `Audio.getContext(bufferSize, ...)`: a smaller block lowers the latency and costs more wake-ups.
- Audio nodes are never collected: build the graph once, `close()` the sources you're done with (each open source
  has a decode thread).

See [Audio](../media/audio.md), [Video](../media/video.md).

## GPU APIs

- A WebGL or WebGPU canvas that drew nothing since the last frame costs no frame and no copy. With a preserved
  WebGL buffer (the default of a native `Canvas`) *any* call on the context counts, even `getError()`: don't touch
  an idle context every frame.
- WebGL calls go through ANGLE's validation (as in a browser). Batch your draws; avoid `getError()`,
  `getParameter()` and `readPixels()` in the frame loop (they synchronize).
- `texImage2D()` from an image, a canvas or a video reads the picture with the CPU and uploads it: fine for loading,
  expensive every frame for big pictures. The same goes for `copyExternalImageToTexture()` in WebGPU.
- `preserveDrawingBuffer: false` (the default of a DOM `<canvas>`) is two buffers: twice the memory, no clear cost
  for you.
- WebGPU promises are settled by a 1 ms timer that only runs while one is pending.

See [WebGL](../graphics/webgl.md), [WebGPU](../graphics/webgpu.md).

## Network, files, threads

- Sockets have `TCP_NODELAY`.
- Thousands of timers are cheap (a binary heap: 10,000 timers cost 0.6% of a core).
- A message from an internal thread wakes the loop at once: no polling, no latency.
- Asynchronous file work runs on a pool of up to 8 threads; prefer the asynchronous `File` methods, so that
  the frame never waits for the disk. `DB` (LevelDB) is synchronous: keep its values small.
- `Thread`: each one has its own JS context; arguments and results are copied (structured clone), a round trip
  costs about 1.5 ms. Give it big chunks of work, not many small calls.
- Timers have no minimum delay, but timers set by timers wait at least 4 ms from the fifth level, as in
  browsers: use `queueMicrotask()` or a promise to run something right after the current code.
- Writes made in a socket callback are corked into one packet (up to 64 kB); `res.end(body)` of the HTTP server is
  one write with a `Content-Length`.

See [Network](../system/network.md), [Files and storage](../system/files.md), [Globals and threads](../system/system.md).

## Memory

- The GC is incremental and concurrent: it marks in small steps while the script runs, and on its own threads, so
  there are no long pauses. It knows what the pixels of canvases and images weigh; for the rest it runs every 10 s
  when JS ran. After 10 s without JS the heap is compacted.
- GPU memory (surfaces, images, video frames) is freed when the JS object is collected: drop references to what
  you don't use, and don't churn big objects per frame.
- What nidium keeps to draw faster has a budget, `window.cacheBudget`: the textures of the pictures, of the
  text and of what was drawn once to be shown many times, and the pictures it decoded. 256 MB by default, 96 MB
  on a phone. Over it, what was used the longest ago is dropped, and made again if it's shown again. A picture
  is decoded when it's first drawn, not when it's loaded: a long page of pictures only has textures for the ones
  it showed lately. `window.cacheUsage` tells what is kept.
- A small application takes 45 MB (what Activity Monitor calls its memory), in one process, in a window of 800x600
  points. What adds to it is mostly pixels, 4 bytes each: the window itself (its images are its size in pixels of
  the display: 1440x900 points on a Retina display take about 30 MB more), each surface (a `<canvas>`, a
  picture, a video frame), and a surface that became multisampled ([Canvas and 2D](../graphics/canvas.md)) 40
  bytes per pixel.
- The executable is 67 MB stripped (macOS, with WebGL, WebGPU and the style engine).

## Measuring

- `document.getFrameStats()`: `{frames, drawn, partial, pixels, backdrops, mismatches}`. Sample it twice and compare: how many
  frames ran, how many drew, how many pixels were drawn.
- Timestamps given to `requestAnimationFrame()` callbacks: the interval between frames (8.3 ms at 120 Hz). Count
  intervals over 1.5× the median to find missed refreshes, as `tests/bench/main.js` does.
- `performance.now()` around your own code for JS time.
- CPU of the process: `ps -o %cpu -p <pid>` or Activity Monitor; compare runs on the same machine only.
- `NIDIUM_VERIFY_REDRAW=1` if what is on screen looks stale after an optimization of your own (it checks nidium's
  partial redraw, not your code).
