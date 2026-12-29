---
title: Performance
---

# Performance

This page explains what is cheap and what is expensive in nidium, with measured numbers (arm64 macOS, Metal, 120 Hz
display, December 2026). [How nidium is designed](architecture.md) describes the model behind them, and each API
page has its own "cost" notes. Numbers are orders of magnitude for one machine: measure your own application the
same way (see [Measuring](#measuring)).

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

1. **Do nothing when nothing changes.** An idle application runs no JavaScript and draws nothing, and the
   display doesn't wake it up: it takes about 0.1% of a core. Stop `requestAnimationFrame()` loops and timers when nothing
   animates; an animation driven from `paint()` stops by itself when its element is hidden.
2. **Let nidium animate.** With [`Animate()`](../graphics/animation.md) on a canvas, or a [CSS
   transition](../dom/css.md#transitions), no JavaScript runs at each frame. For anything else, use
   `requestAnimationFrame()`, never a short `setInterval()`: you get one frame per refresh at the right time, while a
   timer can run several times per frame or between frames.
3. **Change values, not structure.** In the DOM, setting `el.style.left` and `top` every frame on 1,000 elements
   costs 0.3 ms of JavaScript per frame, and no rule is matched again. Adding or removing nodes, or changing a
   class that an ancestor selector reads, restyles whole parts of the document.
4. **When there are many elements, keep them opaque and simple.** A translucent element that draws one shape is as
   cheap as an opaque one; a translucent element that draws several things costs a layer (15 µs per element per
   frame).
5. **Use a surface only when you need pixels.** Recorded canvases (every DOM element) cost no memory for pixels and
   no render pass. A `<canvas>` or a native `Canvas` with a surface costs 4 bytes per device pixel.
6. **Clear before you repaint** a recorded canvas: 5 frames drawn over each other without `clear()` switch it to a
   surface permanently. `getImageData()`, `putImageData()`, a partial `clearRect()`, a non-default blend mode, a
   shader or using the canvas as an image does the same.
7. **Never block the loop.** Decoding, network and disk are already off the main thread; long JS goes to a
   `Thread`.
8. **Reuse expensive objects**: paragraphs, gradients, `ImageData`, typed arrays, WebGL buffers. Don't create them
   per frame.
9. **Read geometry after the layout**, in the next frame or in a `resize` event: nothing forces a layout in the
   middle of a script, so reading right after a change returns the old value (or NaN before the first layout).

## Compared with a browser

Measured on the same Apple Silicon Mac, in December 2026. The tables compare what is scarce on a phone or a small
board: memory, processes, and processor time, which costs heat and battery.

A small application (a few elements, a counter), in nidium and in Electron 45, which packages an application with
Chrome:

| | nidium | Electron |
|---|---|---|
| From the launch to the first frame | 0.20 s | 0.26 s |
| Memory | 60 MB | 80 MB |
| Processes | 1 | 4 |
| Size, without the application | 67 MB | 250 MB |

A page of 1,000 elements, the same file in nidium and in Chrome 159, each in its window on the 120 Hz display. The
numbers are the processor time of all the processes of each one, as a percentage of one core, over 10 seconds, and
the number of frames drawn per second (the display shows 120).

| | nidium | Chrome |
|---|---|---|
| Nothing changes | 1% | 1% |
| One element moves at each frame | 14%, 120 frames a second | 38%, 120 frames a second |
| The 1,000 elements move at each frame | 56%, 120 frames a second | 52%, 120 frames a second |
| 5,000 elements move at each frame | 101%, 55 frames a second | 116%, 120 frames a second |

Most of the time an application is in the second case: one thing changes. nidium then styles one element, lays out,
and draws the part of the window that changed, in the process that ran the script. A browser goes through its whole
pipeline, between several processes, for any change.

When a script changes everything at each frame, a browser is faster. Its DOM is native code, while nidium's is
JavaScript on top of native nodes, so each change is recorded twice. nidium also builds the whole frame on one thread, where
Chrome spreads the work over several processes. 1,000 elements cost about the same in both; 5,000 take nidium about 18 ms
a frame, half the refresh rate of the display. At that point, leave the DOM. The same 1,000 elements as nodes of a
[display tree](../graphics/display.md) take 0.5 ms of script per frame, and 5,000 take 1.3 ms (a frame of 14 ms).
If a single canvas draws them all, they count as one element, and you only pay for the drawing.

With CSS transitions, no script runs at each frame. This is the processor time of a frame, for elements that all have
a transition at the same time, at 120 frames a second unless the table says otherwise:

| | nidium | Chrome |
|---|---|---|
| 1,000 elements, `transform: translateX()` | 3.2 ms | 4.6 ms |
| 1,000 elements, `opacity` | 3.3 ms | 3.7 ms |
| 1,000 elements, `left` | 4.8 ms | 6.2 ms |
| 5,000 elements, `opacity` | 5.6 ms | 15 ms, 63 frames a second |
| 5,000 elements, `left` | 19 ms, 50 frames a second | 19 ms, 77 frames a second |

nidium moves or fades an element without computing its style again. `left` needs the style and the layout of each
element at each frame.

### Moving a large panel

When an element or a canvas moves with a transform, or fades with its opacity, nidium draws it once in a texture with
all it has, then only moves or fades the texture. This is how a page slides in, or a dialog appears. A slide needs 16
canvases or more, a fade 2. The processor time of a frame,
for one panel with 1,000 elements in it, at 120 frames a second:

| | nidium | Chrome |
|---|---|---|
| `translate` | 0.9 ms | 1.6 ms |
| `scale` | 1.0 ms | 0.9 ms |
| `rotate` | 1.1 ms | 2.1 ms |
| `opacity` | 0.9 ms | 1.9 ms |

You have nothing to turn on, and the texture is freed when the panel stops. These cases are drawn without a texture:

- something in the panel changes at each frame, for example an icon that keeps turning. An icon with a transform that
  doesn't change is fine;
- an element in the panel has a background effect;
- the panel is larger than twice the window;
- the panel moves with `left` or `top` rather than with a transform.

### A board that pans and zooms

A design tool, a map of notes or a graph shows hundreds of pages on a board that has a transform. The board is too large
for one texture, so tell nidium which elements to keep, with `will-change: transform` on each page:

```css
.board { transform-origin: 0 0; }
.page { position: absolute; overflow: hidden; background: #fff; will-change: transform; }
```

```js
board.style.transform = `translate(${x}px, ${y}px) scale(${zoom})`;
```

nidium draws each page in a texture, a few at each frame, the ones in the window first. While the board moves, a frame only
draws these textures:

- **When the board stops**, the pages are drawn as usual: text and images are as sharp as without the property.
- **During a zoom**, the textures are stretched. The pages are sharp again about 100 ms after the scale stops changing.
- **The sides of a page are always on whole pixels** of the display, moving or not, so nothing shows between a page and what
  covers it. A side moves by half a pixel at most, and `getBoundingClientRect()` gives the place you asked for.
- **When a page changes**, only its own texture is made again. A page that changes at each frame, for example because it has
  an animation, is drawn as usual, and the others keep their textures.
- **The memory is limited**: the textures take 64 to 256 MB, depending on the size of the window. Beyond that, the pages out of
  the window only keep a small texture, or none.

Put the property on the pages, not on the board, nor on each small element: an element with fewer than 8 canvases in it is
drawn as usual. These are drawn as usual too:

- a page with a `backdrop-filter`. When the filter is on an element inside, the page is kept if it has an opaque background
  and `overflow: hidden`: the filter then only reads the page;
- with OpenGL, a page with a WebGL canvas.

A page that takes more than twice the area of the window on the display, because the board is zoomed in, is also drawn as
usual. As with a transform, what is `position: absolute` in the element is placed from it.

`document.getFrameStats().kept` counts the textures made: it shouldn't grow while the board only moves.

**Where JavaScript can't be compiled.** iOS doesn't let an application generate machine code, so V8 runs there
without its JIT, with its interpreter (Ignition). `NIDIUM_V8_FLAGS=--jitless` runs nidium that way on a desktop, so
that you can measure the cost of your application. Native code costs the same with or without the JIT: styles
(Stylo, Firefox's engine), the layout, the text, the painting, the composition, the selectors (`querySelectorAll()`
on a display node finds 20 elements among 200 in 0.9 µs either way; the DOM's version, which is JavaScript, costs
more). JavaScript code costs two to ten times more than with the JIT, depending on the kind of work: code that
makes many objects and calls many small functions loses the most. If an interface has to stay fluid there, build it
with the display tree and canvases, and keep the DOM for the parts that rarely change.

## Frames: what triggers them, what they cost

A frame runs only when JS ran, a message arrived, a window event came, or a `requestAnimationFrame()` callback
waits. It only draws when the composition changed, and on macOS and Windows it redraws only the damaged parts.

| Situation | Cost |
|---|---|
| Idle application | about 0.1% of a core: no frame, no JavaScript |
| A timer that changes nothing visible (30 Hz) | its JS and the layout; 30 frames run, none drawn |
| A 20×20 rectangle redrawn every frame, alone, 120 fps | 5.4% of a core |
| The same with 1,000 other (still) elements | 8.5% of a core: only the part that changed is drawn |
| 2,000 canvases that move at every frame, 120 fps | 56% of a core |

Three environment variables turn these optimizations off, so that you can see how much each one saves in your
application: `NIDIUM_NO_FRAME_SKIP=1` draws every frame that runs, `NIDIUM_NO_PARTIAL_REDRAW=1` draws the whole
window each time and `NIDIUM_CONTINUOUS_FRAMES=1` runs a frame at every refresh.

## Canvases and drawing

| Situation | Cost |
|---|---|
| 1,000 discs that move, opaque or translucent (one shape each: no layer) | 3.5 ms per frame |
| A translucent recorded canvas that draws several things | about 15 µs per frame each (drawn in a layer) |
| A recorded canvas expensive to replay (paths, shadows), unchanged for 3 frames | cached in a texture, then free to compose |
| 2,000 canvases of 40 px, all repainted every frame: surfaces vs records | 38 ms (26 fps) vs 4.7 ms (120 fps) per frame |
| The same 2,000 canvases, moving: surfaces vs records | 59% vs 56% of a core |
| A curve as large as the window, that changes at every frame | about 0.03 ms (drawn by the GPU with Metal, by the CPU with OpenGL: about 0.2 ms) |
| Looking up a font by name | once per name: setting `fontFamily` to a name already used costs nothing |

- A canvas without a context has no surface and only costs its layout: use plain canvases as containers.
- Skia batches the composition of 2D canvases: thousands are fine.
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
| 1,000 elements moved every frame with `el.style.left/top` | 0.3 ms of script, a frame of 4 to 5 ms: 120 fps, 56% of a core in all |
| 5,000 elements moved every frame | 1.3 ms of script; a frame takes about 18 ms: 55 fps |
| The class of 5,000 elements changed every frame (another background) | 1 ms of script; 52 fps |
| Creating 1,000 rows (DOM API, benchmark `tests/dom/apps/rows`) | 3.5 ms of script, 12 ms until the frame is shown (Chrome: 1.1 ms and 18 ms) |
| Creating 10,000 rows | 27 ms of script, 56 ms until the frame (Chrome: 11 ms and 95 ms) |
| One step of a window resize on a long text (421 paragraphs, 20,000 words) | 2 ms when the column keeps its width, 6 ms when lines are broken again |

Styles are computed by Stylo, Firefox's style engine, in native code, and nidium makes the boxes from the result.
The cost of a change depends on how much Stylo has to look at again:

- **Cheap**: `el.style.x = ...`, whatever the property (only that element's cascade is computed again, the rules
  aren't matched again); a class or an attribute that selectors read on the element itself. nidium then only reads
  the values that changed: an element that moves gets its new position, and isn't painted again.
- **More expensive**: a class that selectors read on an ancestor (`.dark .row`: the subtree), inherited
  properties (`color`, `font-*`: the subtree gets new styles and its text new paragraphs), a node added
  elsewhere than at the end of a parent whose children are matched by `+`, `~` or `:nth-child()` (the siblings
  after it).
- **A stylesheet** that is added, removed or changed only restyles the elements its rules can apply to: the others
  stay as they are.
- **Resize**: styles are computed again only if a media query changes its result or a style uses `vw`/`vh`/`vmin`/
  `vmax`. Avoid viewport units on text-heavy pages that resize.
- Elements with the same computed values share one style, and everything nidium derives from it (the box's layout
  and painting, the text style): uniform lists are cheap.
- `scroll` events fire at most once per frame.

[Performance of the DOM](../dom/performance.md) has the details, and the cost of each kind of change.

## Text

| Situation | Cost |
|---|---|
| Laying out a short paragraph | about 5.5 µs (macOS) |
| A paragraph whose content and styles didn't change | not rebuilt: the DOM compares its content and styles first |
| Changing a font property on a parent | every paragraph below is built and shaped again |

- `layout(width)` does nothing if the width didn't change, so you can call it freely before reading geometry.
- For a canvas whose height depends on its text, `canvas.setMeasure(paragraph)` lets Yoga measure it during the
  layout, without a second pass.
- `fillText()` is cheaper but has one font and no shaping: fine for labels in a game or a chart.

See [Text](../graphics/text.md).

## Media

| Situation | Cost |
|---|---|
| 1080p60 video, hardware decoding, GPU frames | 10% of a core, 415 MB |
| 4K60 video | 12% of a core, 632 MB |
| 4K HEVC 10-bit video (HDR), 24 frames per second | 7% of a core, none dropped: drawn as 16-bit textures |
| Audio output latency (block of 1024 frames + device) | about 0.11 s with the speakers of a display |

- Video frames never leave the GPU on macOS (VideoToolbox → IOSurface → Metal texture), HDR is tone-mapped on the
  GPU. They stay on the GPU on Windows too (Direct3D 11). On Linux they are decoded by the CPU on several threads and uploaded.
- The audio graph runs on its own thread; a slow JS frame doesn't glitch the sound. A custom audio node runs its JS
  on the audio thread: keep it short, it has one block period to finish.
- `AudioContext.underruns` and `video.getVideoPlaybackQuality()` (DOM) / `Video.droppedFrames` (native) show
  whether playback keeps up.
- `Audio.getContext(bufferSize, ...)`: a smaller block lowers the latency and costs more wake-ups.
- Audio nodes are never collected: build the graph once, `close()` the sources you don't need anymore (each open
  source has a decode thread).

See [Audio](../media/audio.md), [Video](../media/video.md).

## GPU APIs

- A WebGL or WebGPU canvas that drew nothing since the last frame costs no frame and no copy. With a preserved
  WebGL buffer (the default of a native `Canvas`) *any* call on the context counts, even `getError()`: don't touch
  an idle context every frame.
- WebGL calls go through ANGLE's validation (as in a browser). Batch your draws; avoid `getError()`,
  `getParameter()` and `readPixels()` in the frame loop (they synchronize).
- `texImage2D()` from an image, a canvas or a video reads the image with the CPU and uploads it: fine for loading,
  expensive every frame for big images. The same goes for `copyExternalImageToTexture()` in WebGPU.
- `preserveDrawingBuffer: false` (the default of a DOM `<canvas>`) uses two buffers: it takes twice the memory, but
  you don't pay for clearing.
- WebGPU promises are settled by a 1 ms timer that only runs while one is pending.

See [WebGL](../graphics/webgl.md), [WebGPU](../graphics/webgpu.md).

## Network, files, threads

- Sockets have `TCP_NODELAY`.
- Thousands of timers are cheap (a binary heap: 10,000 timers cost 0.6% of a core).
- A message from an internal thread wakes the loop at once: no polling, no latency.
- Asynchronous file work runs on a pool of up to 8 threads; prefer the asynchronous `File` methods, so that
  the frame never waits for the disk. `DB` (LevelDB) is synchronous: keep its values small.
- `Thread`: each one has its own JS context; arguments and results are copied (structured clone), a round trip
  costs about 1.5 ms. Send it big chunks of work rather than many small calls.
- Timers have no minimum delay, but timers set by timers wait at least 4 ms from the fifth level, as in
  browsers: use `queueMicrotask()` or a promise to run something right after the current code.
- Writes made in a socket callback are corked into one packet (up to 64 kB); on the HTTP server, `res.end(body)` is
  one write with a `Content-Length`.

See [Network](../system/network.md), [Files and storage](../system/files.md), [Globals and threads](../system/system.md).

## Memory

- The GC is incremental and concurrent: it marks in small steps while the script runs, and on its own threads, so
  there are no long pauses. It knows how much memory the pixels of canvases and images take. For the rest, it runs
  every 10 s if JS ran. After 10 s without JS the heap is compacted.
- GPU memory (surfaces, images, video frames) is freed when the JS object is collected: drop references to objects
  you don't use, and don't create and drop big ones every frame.
- nidium keeps some data to draw faster: textures (for images, for text, and for content drawn once and shown many
  times) and decoded images. `window.cacheBudget` limits their size: 256 MB by default, 96 MB on a phone. Over this
  budget, nidium drops the least recently used entries, and makes them again if they are shown again. A long page
  of images only has textures for the images it showed recently. `window.cacheUsage` returns the current usage.
- A small application takes 60 MB (the memory shown by Activity Monitor), in one process, in a window of 800x600
  points. The rest is mostly pixels, at 4 bytes each. The window itself counts: at 1440x900 points on a Retina
  display, it takes about 30 MB more. So does each surface (a `<canvas>`, an image, a video frame). With OpenGL,
  a surface that became multisampled ([Canvas and 2D](../graphics/canvas.md)) takes 40 bytes per pixel.
- On macOS, the graphics driver keeps memory of its own while an application draws at each frame: about 180 MB on an M5
  Max, for any application that uses Metal. Activity Monitor counts it, and it's freed a few seconds after the last
  frame. Measure the memory of an application when nothing moves.
- The executable is 67 MB stripped (macOS, with WebGL, WebGPU and the style engine).

## Measuring

- `document.getFrameStats()`: `{frames, drawn, partial, pixels, backdrops, moving, kept, mismatches}`. Sample it twice and
  compare the number of frames run, frames drawn and pixels drawn.
- Timestamps passed to `requestAnimationFrame()` callbacks: the interval between frames (8.3 ms at 120 Hz). Count
  intervals over 1.5× the median to find missed refreshes, as `tests/bench/main.js` does.
- `performance.now()` around your own code for JS time.
- CPU of the process: `ps -o %cpu -p <pid>` or Activity Monitor; compare runs on the same machine only.
- `NIDIUM_VERIFY_REDRAW=1` if the screen looks stale after one of your optimizations (it checks nidium's partial
  redraw, not your code).
