---
title: Canvas, video and audio
---

# Canvas, video and audio

This page covers `<canvas>`, `<video>` and `<audio>` in a standard application. They follow the HTML API, on top of
nidium's native canvases, contexts and player. A `<canvas>` provides nidium's 2D, WebGL (1 and 2) and WebGPU contexts.
A `<video>` plays with nidium's decoder (hardware decoding on macOS and Windows) and is drawn as an image. An `<audio>` is a
source of the audio graph. The contexts themselves are documented in [Canvas and 2D](../graphics/canvas.md),
[WebGL](../graphics/webgl.md) and [WebGPU](../graphics/webgpu.md), and the player in [Video](../media/video.md) and
[Audio](../media/audio.md).

- [canvas](#canvas)
- [The 2D context](#the-2d-context)
- [WebGL](#webgl)
- [WebGPU](#webgpu)
- [Pictures between elements](#pictures-between-elements)
- [video and audio](#video-and-audio)
- [Pitfalls](#pitfalls)

## canvas

```js
const canvas = document.createElement("canvas");
canvas.width = 600;                 // pixels of the bitmap
canvas.height = 300;
canvas.style.width = "300px";       // size of the box: the bitmap is stretched to it
canvas.style.height = "150px";
document.body.appendChild(canvas);

const ctx = canvas.getContext("2d");
ctx.scale(2, 2);                    // draw in points on a display with a ratio of 2
ctx.fillStyle = "#0a7aff";
ctx.fillRect(10, 10, 100, 50);
```

- `getContext(type, attributes)` accepts `"2d"`, `"webgl"` (or `"experimental-webgl"`), `"webgl2"` and `"webgpu"`. Any
  other type returns null, and so does asking for a second, different type on the same canvas. The first call creates
  a native canvas owned by the element. You can draw on it whether or not the element is displayed, and it appears
  inside the element's padding and borders.
- **`width` and `height` are the pixels of the bitmap**, 300x150 by default, and the size of the box when CSS doesn't
  set one (one CSS size alone keeps the proportions, unless flexbox sets the other: a canvas with
  `width: 100%; flex: 1` in a column fills it, and one without a size is stretched). The bitmap is stretched to the box. A unit of the context is a pixel
  of the bitmap. For a sharp drawing on a Retina display, make the bitmap `devicePixelRatio` times the size of the box
  and scale, as on the web.
- Setting `width` or `height` creates a new, empty bitmap (even with the same value). The state of a 2D context is
  kept, except its transform. A WebGL context only gets a new buffer when the size really changes, and its viewport
  isn't touched (call `gl.viewport()` yourself).
- **`autosize`** is a nidium attribute (`<canvas autosize=""/>` in markup, which is XML, or `canvas.autoSize`), read
  when the first context is created. The bitmap then has the size of the box in display pixels and follows it, and a
  unit is a point. The element gets a `resize` event when the box changes size, and you have to draw again at that
  point. If you redraw the whole canvas each time, its 2D context can record instead of using a texture:
  `getContext("2d", { record: true })` ([Canvas and
  2D](../graphics/canvas.md#surfaces-and-records-what-a-canvas-costs)). A bitmap of `width` by `height` pixels always
  has a surface.

- **`canvas.backgroundEffect`** (a nidium addition) sets an effect drawn behind the canvas, in its box or around it,
  such as the blurred page or a shader ([Canvas and
  2D](../graphics/canvas.md#background-effects-blur-filters-shaders)). It shows once the element has a context. Any
  element can have `backdrop-filter`, which also takes the [built-in effects](../graphics/effects.md).

```js
const chart = document.createElement("canvas");
chart.setAttribute("autosize", "");
chart.style.cssText = "display: block; width: 100%; height: 230px";
container.appendChild(chart);
const ctx = chart.getContext("2d");                    // units are points
chart.addEventListener("resize", draw);                // redraw at the new size
```

- `toDataURL()` returns the bitmap as a PNG `data:` URL, whatever type you ask for (2D and WebGL). A WebGL canvas
  returns its drawing buffer, which is empty after a frame unless you set `preserveDrawingBuffer`. A WebGPU canvas
  returns `"data:,"`. An `<img>` can load such a URL.
- Mouse events on the bitmap fire on the element, with `offsetX`/`offsetY` measured from inside its borders (in points
  of the box, not pixels of the bitmap).
- Not supported: `toBlob()`, JPEG from `toDataURL()`, `transferControlToOffscreen()`, `captureStream()`, `object-fit`
  on a canvas.

## The 2D context

It's nidium's 2D context (Skia), and `ctx.canvas` returns the element. Its features (paths, `setLineDash()`,
`textAlign`, `textBaseline`, gradients, shadows...) are listed in [Canvas and 2D](../graphics/canvas.md). In a
standard application it also gets:

- `font`: a CSS font (`"bold 14px system-ui"`). Its size, first family, bold and italic are used. The CSS generic
  names are mapped to macOS fonts (`system-ui` and `sans-serif` are Helvetica Neue, `monospace` Menlo). On
  Windows, `system-ui` and `sans-serif` are Segoe UI, `serif` Times New Roman and `monospace` Consolas. On Linux,
  fontconfig picks an installed font for them.
- `resetTransform()`, `ellipse()`.
- `drawImage()` and `createPattern()` take an `<img>`, a `<canvas>` or a `<video>`.
- `setShader(fragmentShader)`: applies a nidium fragment shader over the drawing of the context (see [Canvas and
  2D](../graphics/canvas.md)).

Not supported: `getTransform()`, `Path2D`, `isPointInStroke()`, `createConicGradient()`, `filter`, `measureText()`
metrics other than `width`, a font list (only the first family). For rich text on a canvas, use the native `Paragraph`
and `ctx.drawParagraph()` ([Text](../graphics/text.md)).

## WebGL

`getContext("webgl")` returns a WebGL 1 context, and `getContext("webgl2")` a WebGL 2 context (through ANGLE; on
Linux `"webgl2"` returns null when the driver doesn't have OpenGL ES 3). The context attributes are the standard ones
(`alpha`, `depth`, `stencil`, `antialias`, `premultipliedAlpha`, `preserveDrawingBuffer`).

- **`preserveDrawingBuffer` is false by default** for a `<canvas>` (the web default): the drawing buffer is cleared
  after each frame that showed it. Draw everything in each `requestAnimationFrame()` callback, or ask for
  `{ preserveDrawingBuffer: true }`.
- `drawingBufferWidth`/`drawingBufferHeight` are the size of the bitmap in pixels (smaller when the GPU doesn't
  support that size), and the default viewport covers it. With `autosize` they are the size of the box in points, and
  `gl.viewport()` takes points too.
- `texImage2D()`/`texSubImage2D()` (and the WebGL 2 forms) take an `<img>`, a `<canvas>` or a `<video>`.
- `webglcontextlost` and `webglcontextrestored` (`WebGLContextEvent`) fire on the element. On Windows a context is lost
  when the driver of the GPU is updated or restarted: call `preventDefault()` on the first event and make your objects
  again on the second one, as in a browser.

## WebGPU

When nidium is built with WebGPU (macOS, iOS, Windows), `navigator.gpu` is the `GPU` object and `getContext("webgpu")` returns
a `GPUCanvasContext`. Call `configure({ device, format, alphaMode })` with `navigator.gpu.getPreferredCanvasFormat()`
(`"bgra8unorm"`), then `getCurrentTexture()` each frame. The texture has the size of the bitmap.
`device.queue.copyExternalImageToTexture()` takes an `<img>`, a `<canvas>` or a `<video>` as `source` (it throws an
`InvalidStateError` if the source has no image or frame yet).

three.js works with its WebGPU renderer, from npm, unmodified (`tests/dom/apps/three-scene`):

```js
const THREE = await import("three/webgpu");
const renderer = new THREE.WebGPURenderer({ canvas: document.getElementById("view"), antialias: true });
await renderer.init();                      // renderer.backend.isWebGPUBackend is true
renderer.setSize(240, 160, false);
renderer.setAnimationLoop(() => renderer.render(scene, camera));
```

## Pictures between elements

`drawImage()`, `createPattern()`, `texImage2D()`, `texSubImage2D()` and `copyExternalImageToTexture()` accept:

- an `<img>` once loaded (before that, nothing is drawn and `createPattern()` returns null);
- a `<canvas>` with a context (a WebGL canvas provides its drawing buffer, which is empty after a frame unless
  preserved; a canvas without a context is a transparent image for a texture);
- a `<video>`, for the frame it currently shows.

## video and audio

```xml
<video id="clip" src="media/clip.mp4" poster="media/poster.jpg" style="width: 480px; border-radius: 8px"/>
```

```js
const video = document.getElementById("clip");
video.addEventListener("loadedmetadata", () => console.log(video.duration, video.videoWidth, video.videoHeight));
video.addEventListener("timeupdate", () => progress.style.width = `${100 * video.currentTime / video.duration}%`);
playButton.addEventListener("click", () => (video.paused ? video.play() : video.pause()));

const ding = new Audio("sounds/ding.ogg");
ding.volume = 0.5;
ding.play();
```

- `<video>` is displayed like an `<img>`. It has the size of the video (before that, the size of its poster, or
  300x150 without one), `object-fit` (`contain` by default) and `object-position` place it, and round corners clip it.
  The poster shows until the video is played or sought. Frames are decoded and drawn on the GPU (VideoToolbox on
  macOS, Direct3D 11 on Windows), including HDR videos, tone mapped for the display.
- `<audio>` is never displayed. `new Audio(url)` creates one.
- The sound of every element goes to nidium's output through its own gain (`volume`, `muted`).

The properties, functions and events are the standard HTML ones: see
[`HTMLMediaElement`](../../api/dom/htmlmediaelement.md).

- Seeks are done one at a time: setting `currentTime` while a seek is in progress replaces the seek that is waiting.
  While paused, `currentTime` is the position where you paused it or moved it to.
- An element that is playing is kept alive even if no script refers to it. An element removed from its document is
  paused.
- A `<video>` only plays local files, under the directory of the application. An `<audio>` also plays `http://` and
  `https://` URLs.

Not supported: `controls` (there is no built-in bar, so make one with elements), `playbackRate` (setting another speed
throws), `<source>` and `<track>` children, `preload` (everything is opened at once), `progress` and the network
events, a `<video>` for a file without a video stream (it fails), `srcObject`, and Media Source Extensions.

nidium's audio graph (`Audio.getContext()`: nodes, effects, custom processing on the audio thread) is still available
next to the elements. See [Audio](../media/audio.md).

## Pitfalls

- `canvas.width = 300` looks blurry on a Retina display: make the bitmap twice the box and `ctx.scale(2, 2)`, or use
  `autosize`.
- Setting `width` or `height` clears a 2D canvas, even to the same value.
- A WebGL `<canvas>` doesn't preserve its buffer by default. Anything you draw outside a frame callback, or read after
  a frame, is lost.
- `toDataURL("image/jpeg")` returns a PNG.
- Media elements have no `controls`: build the bar yourself.
- `playbackRate` throws for anything but 1.
- Media elements play on the speakers unless `NIDIUM_MUTE=1` is set. Set it for tests.
