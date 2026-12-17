---
title: Performance
---

# Performance

What is cheap and what is expensive in nidium, with the numbers measured on the code (arm64 macOS, Metal, 120 Hz
display, December 2026). The model behind them is in [How nidium is designed](architecture.md); each API page has its own
"cost" notes. Numbers are orders of magnitude for one machine: measure your own application the same way
(see [Measuring](#measuring)).

- [The rules](#the-rules)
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

1. **Do nothing when nothing changes.** An application at rest uses 0% of a core. Stop `requestAnimationFrame()`
   loops and timers when nothing animates; an animation driven from `paint()` stops by itself when its element is
   hidden.
2. **Animate from `requestAnimationFrame()`**, never with a short `setInterval()`. You get one frame per refresh
   at the right time; a timer can run several times per frame or between frames.
3. **Animate geometry and opacity, not structure.** In the DOM, setting `el.style.left/top/width/height/opacity`
   every frame on 1,000 elements costs 4 ms of JS per frame. Changing classes, adding or removing nodes, or
   properties such as `display` and `position` makes the style engine match rules again.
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

## Frames: what triggers them, what they cost

A frame runs only when JS ran, a message arrived, a window event came, or a `requestAnimationFrame()` callback
waits. It draws only when the composition changed, and with Metal it redraws only the damaged parts.

| Situation | Cost |
|---|---|
| Application at rest | 0% CPU (12–19% of a core before frames were made conditional) |
| A timer that changes nothing visible (30 Hz) | its JS and the layout; 30 frames run, none drawn |
| A 20×20 rectangle redrawn every frame, alone, 120 fps | 6.6% of a core |
| The same with 1,000 other (still) elements | 10.2% of a core (17.4% before partial redraw) |
| 2,000 canvases composed every frame at 120 fps | 58% of a core |

`NIDIUM_NO_FRAME_SKIP=1`, `NIDIUM_NO_PARTIAL_REDRAW=1` and `NIDIUM_CONTINUOUS_FRAMES=1` turn these optimizations off,
to compare.

## Canvases and drawing

| Situation | Cost |
|---|---|
| 1,000 translucent discs that move, before/after the "one shape needs no layer" optimization | 25 ms → under 8.3 ms per frame |
| The same discs opaque | about 3 ms per frame |
| A translucent recorded canvas that draws several things | about 20 µs per frame each (drawn in a layer) |
| A recorded canvas expensive to replay (paths, shadows), unchanged for 3 frames | cached in a texture, then free to compose |
| 2,000 canvases of 40 px, all repainted every frame: surfaces vs records | 40 ms (25 fps) vs 8.6 ms (120 fps) per frame |
| The same 2,000 canvases, still / moving: surfaces vs records | 59% / 49% and 58% / 55% of a core |
| Big paths without multisampling | drawn by the CPU, about 0.2 ms each |
| Looking up a font by name | once per name (it was 0.1 ms per `fontFamily` assignment) |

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
| 1,000 elements moved every frame with `el.style.left/top` | 4 ms of JS per frame (33 ms when each got a new computed style); 120 fps |
| 2,000 elements moved every frame | 77 fps |
| Creating 1,000 rows (DOM API, benchmark `tests/dom/apps/rows`) | 8.7 ms of script, 28 ms until the frame is shown (Chrome: 1.1 ms and 16 ms) |
| Creating 10,000 rows | 91 ms of script, 255 ms until the frame (Chrome: 10 ms and 78 ms) |
| One step of a window resize on a long text (421 paragraphs, 20,000 words) | 2 ms when the column keeps its width, 6 ms when lines are broken again (32 ms when every style was recomputed) |

What makes the style engine work:

- **Cheap**: changing the `style` attribute (or `el.style.x = ...`) with the same set of declarations and other
  values, for `left`, `top`, `right`, `bottom`, sizes, `opacity` and painted properties (colors, backgrounds). The
  style is derived from the previous one, its lengths go to Yoga one by one, the box is repainted only if what it
  paints changed.
- **More expensive**: a class or attribute change (rules are matched again for the element and what the selectors
  say may depend on it: siblings with `:first-child`/`+`/`~`, the subtree, everything with `:has()`), inherited
  properties (`color`, `font-*`: the subtree gets new styles and its text new paragraphs), `display`, `position`,
  borders, shorthands and `var()` in an animated `style`.
- **Resize**: styles are computed again only if a media query changes its result or a style uses `vw`/`vh`/`vmin`/
  `vmax`. Avoid viewport units on text-heavy pages that resize.
- Elements that match the same rules under the same parent context share one computed style object, and boxes with
  the same computed style share one layout template: uniform lists are cheap.
- `scroll` events fire at most once per frame.

Details in [Performance of the DOM](../dom/performance.md).

## Text

| Situation | Cost |
|---|---|
| Laying out a short paragraph | about 5.5 µs (macOS; it was 20 µs before the tokenizer was cached) |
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
| 1080p60 video, hardware decoding, GPU frames | 17% of a core, 428 MB (51% and 583 MB when frames were converted by the CPU) |
| 4K60 video | 20% of a core, 549 MB |
| 4K 10-bit video converted by the CPU to RGBA (before) | 170 ms per picture: unwatchable; now drawn as 16-bit textures |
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
- Thousands of timers are cheap (a binary heap: 10,000 timers went from 29% to 0.6% of a core).
- A message from an internal thread wakes the loop at once: no polling, no latency.
- Asynchronous file work runs on a pool of up to 8 threads; prefer the asynchronous `File` methods in the frontend
  so the frame never waits for the disk. `DB` (LevelDB) is synchronous: keep its values small.
- `Thread`: each one has its own JS context; arguments and results are copied (structured clone), a round trip
  costs about 1.5 ms. Give it big chunks of work, not many small calls.
- Timers have a minimum delay of about 8 ms (`setTimeout(fn, 0)` included): use `queueMicrotask()` or a promise to
  run something right after the current code.
- Writes made in a socket callback are corked into one packet (up to 64 kB); `res.end(body)` of the HTTP server is
  one write with a `Content-Length`.

See [Network](../system/network.md), [Files and storage](../system/files.md), [Globals and threads](../system/system.md).

## Memory

- The GC collects every 3 s when JS ran, by 2 ms slices: no long pauses. After 10 s without JS the heap is
  compacted.
- GPU memory (surfaces, images, video frames) is freed when the JS object is collected: drop references to what
  you don't use, and don't churn big objects per frame.
- Typical footprint: the kitchen demo (208 elements) is about 430 MB resident with Metal, the HUD demo (shaders,
  WebGL globe) about 920 MB. A large part of the base is the GPU driver and the font and ICU data.
- The executable is about 81 MB stripped (macOS, with WebGPU).

## Measuring

- `document.getFrameStats()`: `{frames, drawn, partial, pixels, backdrops, mismatches}`. Sample it twice and compare: how many
  frames ran, how many drew, how many pixels were drawn.
- Timestamps given to `requestAnimationFrame()` callbacks: the interval between frames (8.3 ms at 120 Hz). Count
  intervals over 1.5× the median to find missed refreshes, as `tests/bench/main.js` does.
- `performance.now()` around your own code for JS time.
- CPU of the process: `ps -o %cpu -p <pid>` or Activity Monitor; compare runs on the same machine only.
- `NIDIUM_VERIFY_REDRAW=1` if what is on screen looks stale after an optimization of your own (it checks nidium's
  partial redraw, not your code).
