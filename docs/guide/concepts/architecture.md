---
title: How nidium is designed
---

# How nidium is designed

This page describes nidium as an application sees it: the processes, the event loop, what a frame does, how
canvases reach the screen, the threads behind the APIs and the garbage collector. Read it before you write anything
that animates, plays media or does heavy work. Most sections end with advice for your code. The numbers are in
[Performance](performance.md).

- [The engine](#the-engine)
- [One thread, one loop](#one-thread-one-loop)
- [What a frame does](#what-a-frame-does)
- [Canvases, surfaces and records](#canvases-surfaces-and-records)
- [Composition and partial redraw](#composition-and-partial-redraw)
- [Threads you don't see](#threads-you-dont-see)
- [Memory and the garbage collector](#memory-and-the-garbage-collector)
- [Platforms and backends](#platforms-and-backends)

## The engine

nidium is a C++ runtime that runs JavaScript applications without a browser. Nothing in it comes from WebKit or
Blink. It's made of these parts:

| Part | Library | What it does for you |
|---|---|---|
| JavaScript | V8 15.9 (Chrome's engine) | modern JS: ES modules, async/await, classes with private fields, `Intl`, typed arrays, `WeakRef`... |
| 2D drawing | Skia m159 (Chrome's 2D library) on Metal (macOS, iOS, with Graphite, its new renderer), Direct3D 11 (Windows, with Graphite too) or OpenGL 3.2 (Linux) | the 2D context, text, images, composition of the window |
| Layout | Yoga 3 (flexbox) | the position and size of every canvas |
| Text | Skia paragraphs, HarfBuzz 13 | shaping, bidi, line breaking, font fallback |
| WebGL | ANGLE (OpenGL ES on Metal or Direct3D 11) | WebGL 1 and 2, with WebGL's validation |
| WebGPU | Dawn (macOS, iOS, Windows) | the WebGPU API |
| Window, input | SDL3 | the window, mouse, keyboard, text input methods |
| Audio, video | FFmpeg 9, cubeb | decoding (VideoToolbox on macOS, Direct3D 11 on Windows), an audio graph, output |
| Network | libapenetwork (nidium's), OpenSSL 4, c-ares (Linux) | the event loop, timers, TCP, TLS, DNS |

An application is an `.nml` file: an XML file that lists its scripts and its styles and describes its first layout.
nidium (`nidium.app` on macOS, `nidium.exe` on Windows, `nidium` on Linux) opens its window and runs it. See
[Your first application](../getting-started/first-application.md).

It is built in one of two ways:

- **The standard DOM**, which an NML file gets by default. `document` is a DOM with HTML elements, CSS stylesheets,
  events and text fields: enough to run React 19, Vue 3 and similar frameworks. Its nodes are JavaScript; they are styled by Stylo,
  Firefox's style engine, and laid out and painted by the native [display tree](../graphics/display.md). This is
  the way to build new applications. See [The standard DOM](../dom/overview.md).
- **Native canvases** (`<application dom="none">`: no DOM, `document.canvas` fills the window). You build the tree
  of `Canvas` objects yourself, place them with flexbox properties and draw them with the 2D context, WebGL or
  WebGPU. The DOM itself is made of these canvases; use them directly for a game, a visualization or a custom
  renderer. See [Canvas and 2D](../graphics/canvas.md).

You can mix both: a DOM `<canvas>` provides the same contexts as a native canvas.



## One thread, one loop

Your JavaScript runs on one thread, driven by one event loop (libapenetwork). Timers, socket data, HTTP responses,
file reads, decoded media events, input events and frames are all callbacks of this loop. JavaScript only runs on
other threads when you ask for it: in a `Thread` ([Globals and threads](../system/system.md)), or on the audio
thread, which runs the code of custom audio nodes.

The loop sleeps when there is nothing to do. An idle application runs no JavaScript and draws no frame: it takes
about 0.1% of a core. The loop wakes up for a timer, a socket, an event of the system, a message posted by an internal
thread (decoded audio, a finished file read, a task of the thread pool), and at each refresh of the display while
something is being drawn.

After each callback that ran JS from native code, the engine reports uncaught exceptions and runs promise jobs. So
`await` and `.then()` behave as in a browser: microtasks run before the next callback.

**What it means for you**: never block the loop. A synchronous loop of 50 ms is a frame of 50 ms. Long work goes
to a `Thread`, to the asynchronous APIs (files, sockets, decoding all happen off the main thread), or is split
across turns of the loop.

## What a frame does

On macOS and Windows the display paces the frames: at each refresh of the screen (60, 120 Hz or more) it wakes the loop,
which handles the system events and then runs a frame **only if something may have changed**: some JS ran, a
message arrived, a window event came, or a `requestAnimationFrame()` callback is waiting. Without that
(Linux, or a sleeping display) a timer ticks every 8 ms instead.

When a frame runs, it goes through these steps, in order:

1. the events of the mouse, the wheel and touch, each for the element under it. What you change in a listener is
   in the picture of this frame, so there is no need to wait for a `requestAnimationFrame()` to follow the mouse,
2. the `requestAnimationFrame()` callbacks (in the order they were registered; they receive the time at which the
   frame will be displayed, on the `performance.now()` clock),
3. the DOM changes are applied (styles computed again, canvases created or updated, once per frame),
4. the layout (Yoga) of every canvas whose layout changed, then the text placement, then the layout again if text
   moved something (up to 4 times),
5. the `paint` events of the canvases that asked for one (`requestPaint()` in the DOM),
6. the composition: nidium lists the content of each canvas with its position, clip and opacity, and compares this
   list with that of the last frame drawn. **If nothing visible changed, nothing is drawn and the window isn't
   presented.** When nothing at all changed since the last frame (no style, no layout, no scroll, nothing drawn in a
   canvas), nidium knows it before this step and skips it, whatever the size of the document,
7. otherwise the parts of the window that changed are drawn (Metal, Direct3D) or the whole window (OpenGL), and presented.

`document.getFrameStats()` returns the number of frames run and drawn (useful in tests).

**What it means for you**:

- An idle application costs nothing. Keep it so: stop your `requestAnimationFrame()` loops and timers when nothing
  animates. A loop that runs but changes nothing costs its JS and the layout at each refresh, not a draw.
- Update the display from `requestAnimationFrame()` callbacks or event handlers, never with a short
  `setInterval()`: you get one frame per refresh, at the right time.
- When you read the geometry of a canvas (`getDimensions()`, `clientHeight`), you get the values of the last layout. The
  elements of the DOM (`clientHeight`, `offsetWidth`, `scrollTop`...) lay out what your script just changed first.

## Canvases, surfaces and records

Everything on screen is a canvas: a node in the window's tree, with a flexbox layout, mouse events and optionally a
context (2D, WebGL or WebGPU). In the DOM, each element that has a box gets one canvas.

A 2D canvas is drawn in one of two ways:

- **With a surface** (the default for a native `Canvas` and for a DOM `<canvas>`): a GPU texture the size of the
  canvas in device pixels. You draw into it once; composing it costs a textured quad. It costs memory (4 bytes per
  pixel) and a render pass when it's redrawn.
- **Recorded** (`getContext("2d", { record: true })`, and every DOM element): your drawing is recorded as a list of
  commands (an `SkPicture`) and replayed on the window at each frame where it's needed. Repainting costs no render
  pass and no memory for pixels. A record that is expensive to replay (paths, shadows) and didn't change for 3
  frames is automatically cached in a texture, which is released when the canvas isn't displayed anymore.

A recorded canvas switches to a surface permanently when it needs real pixels: reading or writing pixels
(`getImageData()`, `putImageData()`), `clearRect()` on part of it, a blend mode other than source-over, a shader,
being used as an image (`drawImage(canvas)`, a pattern, a texture), or 5 frames drawn over each other without
`clear()`. That's why a canvas that is repainted should be cleared first.

Surfaces are recycled: the surface of a destroyed canvas goes to the next canvas of the same size, or is released
after 1 to 2 seconds.

A canvas without a context has no surface and draws nothing: it only costs its layout. Use such canvases as
containers.

**What it means for you**: thousands of elements are fine when most of them are recorded and unchanged. Use a
surface (a `<canvas>`) only for content that draws pixel by pixel or draws a lot every frame.

## Composition and partial redraw

The window is composed by Skia: each run of 2D canvases is drawn as one batch of images. Canvases that have their
own GPU program (WebGL, WebGPU, a 2D canvas with a shader, a video) are drawn without being copied: their texture
(an IOSurface on macOS, a shared Direct3D texture on Windows) is composed directly.

With Metal (the default on macOS) and on Windows a frame only redraws the parts of the window that changed: the difference
between two compositions gives the damaged rectangles, and only the canvases that touch them are drawn.

Opacity is cheap when a canvas draws one shape (a rectangle, a rounded rectangle, a circle): it's applied to the
paint. A translucent canvas that draws several things is drawn in a layer first (about 15 µs each per frame).

**What it means for you**: animating the position, the transform, the opacity or the size of a few boxes redraws only the
area they cover. A full-window animation (a WebGL scene) redraws the window each frame, which is expected. Translucent
complex elements cost more than opaque ones.

## Threads you don't see

The main thread runs JS, layout and composition. Other work runs elsewhere and comes back as events:

| Work | Where it runs |
|---|---|
| Decoding an audio file or stream | one decode thread per audio source |
| The audio graph | the audio queue thread, one block (1024 frames by default) per round; custom audio nodes run their JS there |
| Audio output | the device's thread (cubeb) |
| Decoding a video | one decode thread per video, hardware decoding with VideoToolbox on macOS and Direct3D 11 on Windows |
| Asynchronous file reads and writes, other native tasks | a pool of up to 8 worker threads, created when needed (`DB` is synchronous) |
| Your own JS in parallel | `Thread` objects: each has its own JS context, the function is compiled again from its source (no closure), arguments and results are copied |
| The GPU | Metal command queues, where WebGL through ANGLE has its own. On Windows, a Direct3D 11 device that WebGL shares, and a Direct3D 12 one for WebGPU |

Media never waits for the main thread: a slow frame of JS doesn't make the sound stutter (the audio graph runs on
its own thread), and video frames follow the clock of the sound.

**What it means for you**: use the asynchronous APIs. The decoding, the network and the disk are already parallel;
your JS shouldn't redo that work.

## Memory and the garbage collector

V8's GC is generational, incremental and concurrent, and compacts the heap. nidium helps it with the memory V8
doesn't manage:

- V8 knows how much memory the pixels of canvases and decoded images take. When they add up, it collects the ones
  nothing refers to, like any other object.
- It doesn't know about WebGL and WebGPU buffers and textures, or connections. To release those, nidium asks for a
  collection every 10 seconds if JavaScript ran, and once more after 10 seconds without any.
- Native objects (surfaces, images, decoded video frames) are freed when their JS object is collected.

Objects that wait for something keep themselves alive: a video or audio element that is playing, a connected
socket, an HTTP request in flight. You don't need to keep a reference to them.

Event listeners are traced from their target: a canvas nobody references is collected with its listeners. A canvas
keeps its children alive, but the window's root doesn't: keep a reference to the canvases you add with
`document.addToRootCanvas()`.

**What it means for you**: drop references to canvases, images and videos you don't need; their GPU memory goes
with them. Don't create and drop big objects every frame (an `ImageData`, a new `Paragraph`): reuse them.

## Platforms and backends

| | macOS (arm64) | Windows 11 (x64) | Linux (arm64, x86_64) |
|---|---|---|---|
| Window drawing | Skia on Metal, partial redraw | Skia on Direct3D 11, partial redraw | Skia on OpenGL 3.2 core, whole window each frame |
| WebGL | WebGL 1 and 2 through ANGLE on Metal | WebGL 1 and 2 through ANGLE on Direct3D 11 | WebGL 1 and 2 through ANGLE on the system's OpenGL ES |
| WebGPU | Dawn on Metal | Dawn on Direct3D 12, without `shader-f16` and `subgroups` | not available |
| Video decoding | VideoToolbox (hardware), frames stay on the GPU | Direct3D 11 (hardware), frames stay on the GPU | FFmpeg on the CPU (several threads) |
| Window system | Cocoa | Win32 | X11 first, then Wayland (`SDL_VIDEODRIVER=wayland`) |
| Pixel ratio | the display's (2 on a Retina display) | the display's scale (1, 1.25, 1.5...) | 1 |
| Images | decoded by CoreGraphics | as on Linux | libpng, libjpeg-turbo, libwebp, in the executable (no GIF) |
| Fonts | CoreText ("Helvetica Neue" by default, `system-ui` is San Francisco) | DirectWrite (Segoe UI by default, and for `system-ui`) | fontconfig + FreeType |

On iOS, the window, WebGL and WebGPU use Metal as on macOS, and videos are decoded by VideoToolbox. JavaScript runs
without JIT, and there is no WebAssembly or `ctypes`: see [An application for iOS](../getting-started/ios.md).

Check for the features your application needs: `canvas.getContext("webgl2")` returns `null` where WebGL 2 is
missing, `__nidium__.gpu` is undefined without WebGPU.
