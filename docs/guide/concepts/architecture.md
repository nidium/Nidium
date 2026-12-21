---
title: How nidium is designed
---

# How nidium is designed

This page describes nidium as an application sees it: the processes, the event loop, what a frame does, how canvases
reach the screen, the threads behind the APIs and the garbage collector. Read it before you write anything that
animates, plays media or does heavy work. Each section ends with what it means for your code. The numbers are in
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
Blink. Its parts:

| Part | Library | What it does for you |
|---|---|---|
| JavaScript | V8 15.9 (the engine of Chrome) | modern JS: ES modules, async/await, classes with private fields, `Intl`, typed arrays, `WeakRef`... |
| 2D drawing | Skia m159 (the 2D library of Chrome) on Metal (macOS, iOS) or OpenGL 3.2 (Linux) | the 2D context, text, images, composition of the window |
| Layout | Yoga 3 (flexbox) | the position and size of every canvas |
| Text | Skia paragraphs, HarfBuzz 13 | shaping, bidi, line breaking, font fallback |
| WebGL | ANGLE (OpenGL ES on Metal) | WebGL 1 and 2, with the validation of WebGL |
| WebGPU | Dawn (macOS, iOS) | the WebGPU API |
| Window, input | SDL3 | the window, mouse, keyboard, text input methods |
| Audio, video | FFmpeg 9, cubeb | decoding (VideoToolbox on macOS), an audio graph, output |
| Network | libapenetwork (nidium's), OpenSSL 4, c-ares (Linux) | the event loop, timers, TCP, TLS, DNS |

An application is an `.nml` file: an XML file that lists its scripts and its styles and describes its first layout.
nidium (`nidium.app` on macOS, `nidium` on Linux) opens its window and runs it. See
[Your first application](../getting-started/first-application.md).

It is built in one of two ways:

- **The standard DOM**, what an NML file gets by default. `document` is a DOM with HTML elements, CSS
  stylesheets, events and text fields: enough to run React 19 and Vue 3. Its nodes are JavaScript; they are styled by Stylo, the
  style engine of Firefox, and laid out and painted by the native [display tree](../graphics/display.md). This is the way to build new applications. See [The standard DOM](../dom/overview.md).
- **Native canvases** (`<application dom="none">`: no DOM, `document.canvas` fills the window). You build the tree
  of `Canvas` objects yourself, place them with flexbox properties and draw them with the 2D context, WebGL or
  WebGPU. This is what the DOM is made of; use it directly for a game, a visualization or a custom renderer. See
  [Canvas and 2D](../graphics/canvas.md).

Both can be mixed: a DOM `<canvas>` gives the same contexts as a native canvas.



## One thread, one loop

Your JavaScript runs on one thread, driven by one event loop (libapenetwork). Timers, socket data, HTTP
responses, file reads, decoded media events, input events and frames are all callbacks of this loop. The only
other JavaScript threads are the ones you ask for: a `Thread` ([Globals and threads](../system/system.md)), and the
audio thread, which runs the code of custom audio nodes.

The loop sleeps when there is nothing to do: an application at rest runs no JavaScript and draws no frame (what
is left, asking the system for its events, is under 1% of a core). It wakes up for a timer, a socket, a message posted by an internal thread (decoded audio,
a finished file read, a task of the thread pool) or a refresh of the display.

After each callback that ran JS from native code, the engine reports the exceptions nobody caught and runs the
jobs of the promises. So `await` and `.then()` behave as in a browser: microtasks run before the next callback.

**What it means for you**: never block the loop. A synchronous loop of 50 ms is a frame of 50 ms. Long work goes
to a `Thread`, to the asynchronous APIs (files, sockets, decoding all happen off the main thread), or is split
across turns of the loop.

## What a frame does

On macOS the display paces the frames: at each refresh of the screen (60 or 120 Hz) a display link wakes the loop,
which handles the events of the system and then runs a frame **only if something may have changed**: some JS ran,
a message arrived, an event of the window came, or a `requestAnimationFrame()` callback is waiting. Without a
display link (Linux, or a sleeping display) a timer ticks every 8 ms instead.

A frame that runs does, in order:

1. the `requestAnimationFrame()` callbacks (in the order they were registered; they get the time the frame will
   be displayed at, on the clock of `performance.now()`),
2. what changed in the DOM is applied (styles computed again, canvases created or updated, once per frame),
3. the layout (Yoga) of every canvas whose layout changed, then the text placement, then the layout again if text
   moved something (up to 4 times),
4. the `paint` events of the canvases that asked for one (`requestPaint()` in the DOM),
5. the composition: the list of what each canvas shows, where, with which clip and opacity, is compared with the
   one of the last frame drawn. **If nothing visible changed, nothing is drawn and the window isn't presented.**
6. otherwise the parts of the window that changed are drawn (Metal) or the whole window (OpenGL), and presented.

`document.getFrameStats()` counts the frames run and the frames drawn (useful in tests).

**What it means for you**:

- An idle application costs nothing. Keep it so: stop your `requestAnimationFrame()` loops and timers when nothing
  animates. A loop that runs but changes nothing costs its JS and the layout at each refresh, not a draw.
- Change what is displayed from `requestAnimationFrame()` callbacks or event handlers, never with a short
  `setInterval()`: you get one frame per refresh, at the right time.
- Read geometry (`getDimensions()`, `clientHeight`, `scrollHeight`) knowing that it is the one of the last layout:
  nothing forces a layout in the middle of your script.

## Canvases, surfaces and records

Everything on screen is a canvas: a node of the tree of the window, with a flexbox layout, mouse events and
optionally a context (2D, WebGL or WebGPU). The DOM gives one canvas to each element that has a box.

A 2D canvas is drawn in one of two ways:

- **With a surface** (the default for a native `Canvas` and for a DOM `<canvas>`): a GPU
  texture the size of the canvas in device pixels. Drawing is done once in it; composing it costs a textured quad.
  It costs memory (4 bytes per pixel) and a render pass when it's redrawn.
- **Recorded** (`getContext("2d", { record: true })`, and every element of the DOM): what you draw is recorded as
  a list of commands (an `SkPicture`) and played on the window at each frame where it's needed. Repainting costs
  no render pass and no memory for pixels. A record that is expensive to replay (paths, shadows) and didn't
  change for 3 frames is cached in a texture automatically, given back when the canvas isn't displayed anymore.

A recorded canvas gets a surface for good when it needs real pixels: reading or writing pixels
(`getImageData()`, `putImageData()`), `clearRect()` on part of it, a blend mode other than source-over, a shader,
being used as an image (`drawImage(canvas)`, a pattern, a texture), or 5 frames drawn over each other without
`clear()`. That's why a canvas that is repainted should be cleared first.

Surfaces are recycled: the surface of a destroyed canvas goes to the next canvas of the same size, or is released
after 1 to 2 seconds.

A canvas without a context has no surface and draws nothing: it costs only its layout. Use such canvases as
containers.

**What it means for you**: thousands of elements are fine when most of them are recorded and unchanged. Give a
surface (a `<canvas>`) only to what draws pixel by pixel or draws a lot every frame.

## Composition and partial redraw

The window is composed by Skia: each run of 2D canvases is drawn as one batch of images. Canvases that have their
own GPU program (WebGL, WebGPU, a 2D canvas with a shader, a video) are drawn without being copied: their texture
(an IOSurface on macOS) is composed directly.

With Metal (the default on macOS) a frame only redraws the parts of the window that changed: the difference
between two compositions gives the damaged rectangles, and only the canvases that touch them are drawn.

Opacity is cheap when a canvas draws one shape (a rectangle, a rounded rectangle, a circle): it's applied to the
paint. A translucent canvas that draws several things is drawn in a layer first (about 20 µs each per frame).

**What it means for you**: animating `left`, `top`, `opacity` or the size of a few boxes redraws only what they
cover. A full-window animation (a WebGL scene) redraws the window each frame, which is expected. Translucent
complex elements cost more than opaque ones.

## Threads you don't see

The main thread runs JS, layout and composition. Other work runs elsewhere and comes back as events:

| Work | Where it runs |
|---|---|
| Decoding an audio file or stream | one decode thread per audio source |
| The audio graph | the audio queue thread, one block (1024 frames by default) per round; custom audio nodes run their JS there |
| Audio output | the thread of the device (cubeb) |
| Decoding a video | one decode thread per video, hardware decoding with VideoToolbox on macOS |
| Asynchronous file reads and writes, other native tasks | a pool of up to 8 worker threads, created when needed (`DB` is synchronous) |
| Your own JS in parallel | `Thread` objects: each has its own JS context, the function is compiled again from its source (no closure), arguments and results are copied |
| The GPU | Metal command queues; WebGL through ANGLE has its own queue |

Media never waits for the main thread: a slow frame of JS doesn't make the sound stutter (the audio graph runs on
its own thread), and video pictures are displayed on the clock of the sound.

**What it means for you**: use the asynchronous APIs. The decoding, the network and the disk are already parallel;
your JS shouldn't redo that work.

## Memory and the garbage collector

The GC of V8 is generational, incremental and concurrent, and compacts the heap. nidium tells it what it can't know:

- The pixels of canvases and decoded images are counted by the engine: it collects the ones nothing refers to when
  they weigh, as it collects anything.
- What it doesn't count (the buffers and textures of WebGL and WebGPU, connections) is released by a collection
  nidium asks for every 10 seconds when some JS ran, and once more after 10 seconds without any JS.
- Native objects (surfaces, images, decoded video frames) are freed when their JS object is collected.

Objects that wait for something keep themselves alive: a video or audio element that plays, a socket that is
connected, an HTTP request in flight. You don't need to keep a reference to them.

Event listeners are traced from their target: a canvas nobody references is collected with its listeners. A canvas
keeps its children alive, but the root of the window doesn't: keep a reference to the canvases you add with
`document.addToRootCanvas()`.

**What it means for you**: drop references to canvases, images and videos you don't need; their GPU memory goes
with them. Don't create and drop big objects every frame (an `ImageData`, a new `Paragraph`): reuse them.

## Platforms and backends

| | macOS (arm64) | Linux (arm64, x86_64) |
|---|---|---|
| Window drawing | Skia on Metal, partial redraw | Skia on OpenGL 3.2 core, whole window each frame |
| WebGL | WebGL 1 and 2 through ANGLE on Metal | WebGL 1 only (the older binding) |
| WebGPU | Dawn on Metal | not available |
| Video decoding | VideoToolbox (hardware), frames stay on the GPU | FFmpeg on the CPU (several threads) |
| Window system | Cocoa | X11 first, then Wayland (`SDL_VIDEODRIVER=wayland`) |
| Pixel ratio | the display's (2 on a Retina display) | 1 |
| Images | decoded by CoreGraphics | libpng, libjpeg-turbo, libwebp, in the executable (no GIF) |
| Fonts | CoreText ("Helvetica Neue" by default, `system-ui` is San Francisco) | fontconfig + FreeType |

On iOS, the window, WebGL and WebGPU use Metal as on macOS, and videos are decoded by VideoToolbox. JavaScript runs
without JIT, and there is no WebAssembly nor `ctypes`: see [An application for iOS](../getting-started/ios.md).

Write applications that check what they need: `canvas.getContext("webgl2")` returns `null` where WebGL 2 is
missing, `__nidium__.gpu` is undefined without WebGPU.
