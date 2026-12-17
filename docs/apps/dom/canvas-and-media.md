# Canvas, video and audio

`<canvas>`, `<video>` and `<audio>` in a standard application: what HTML gives, mapped on the native canvases,
contexts and player of nidium. A `<canvas>` gives the 2D, WebGL (1 and 2) and WebGPU contexts of nidium; a
`<video>` plays with the decoder of nidium (hardware decoding on macOS) and is drawn as an image; an `<audio>` is a
source of the audio graph. The contexts themselves are documented in [native/canvas.md](../native/canvas.md),
[native/webgl.md](../native/webgl.md) and [native/webgpu.md](../native/webgpu.md); the player in
[native/video.md](../native/video.md) and [native/audio.md](../native/audio.md).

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

- `getContext(type, attributes)`: `"2d"`, `"webgl"` (or `"experimental-webgl"`), `"webgl2"`, `"webgpu"`. Another
  type returns null, and so does asking for a second, different type on the same canvas. The first call makes
  a canvas of nidium that the element owns: it's drawn whether the element is displayed or not, inside the
  paddings and borders of its box.
- **`width` and `height` are the pixels of the bitmap**, 300x150 by default, and the size of the box when CSS
  gives none (one CSS size alone keeps the proportions). The bitmap is stretched to the box. A unit of the
  context is a pixel of the bitmap: for a sharp drawing on a Retina display make the bitmap
  `devicePixelRatio` times the size of the box and scale, as on the web.
- Setting `width` or `height` gives a new, empty bitmap (even with the same value). The state of a 2D context is
  kept, except its transform. A WebGL context only gets a new buffer when the size really changes, and its
  viewport isn't touched (call `gl.viewport()` yourself).
- **`autosize`** (an attribute of nidium; `canvas.autoSize`), read when the first context is made: the bitmap
  is the box instead, in pixels of the display, a unit is a point, and it follows the box. The element gets a
  `resize` event when the box changes size; what was drawn has to be drawn again then.

- **`canvas.backgroundEffect`** (an addition of nidium): what is drawn behind it, in its box or around it: the page
  blurred, a shader ([../native/canvas.md](../native/canvas.md#background-effects-blur-filters-shaders)). It shows once
  the element has a context. Any element can have `backdrop-filter` ([css.md](css.md)).

```js
const chart = document.createElement("canvas");
chart.setAttribute("autosize", "");
chart.style.cssText = "display: block; width: 100%; height: 230px";
container.appendChild(chart);
const ctx = chart.getContext("2d");                    // units are points
chart.addEventListener("resize", draw);                // redraw at the new size
```

- `toDataURL()` gives the bitmap as a PNG `data:` URL whatever type is asked (2D and WebGL; a WebGL canvas
  gives its drawing buffer, empty after a frame unless `preserveDrawingBuffer`; a WebGPU canvas gives
  `"data:,"`). An `<img>` loads such a URL.
- Mouse events on the bitmap are events of the element, with `offsetX`/`offsetY` from the inside of its borders
  (in points of the box, not pixels of the bitmap).
- Not done: `toBlob()`, JPEG from `toDataURL()`, `transferControlToOffscreen()`, `captureStream()`, `object-fit`
  on a canvas.

## The 2D context

It's the 2D context of nidium (Skia), with `ctx.canvas` giving the element. What the 2D context of HTML has and
the one of nidium doesn't is added:

- `font`: a CSS font (`"bold 14px system-ui"`): its size, its first family, bold and italic. The CSS generic
  names are mapped to macOS fonts (`system-ui` and `sans-serif` are Helvetica Neue, `monospace` Menlo).
- `resetTransform()`, `ellipse()`.
- `drawImage()` and `createPattern()` take an `<img>`, a `<canvas>` or a `<video>`.
- `setShader(fragmentShader)`: a fragment shader of nidium over what the context drew (see
  [native/canvas.md](../native/canvas.md)).

Not there: `getTransform()`, `Path2D`, `isPointInStroke()`, `createConicGradient()`, `filter`, `measureText()`
metrics other than `width`, a font list (only the first family). For rich text on a canvas, use the native
`Paragraph` and `ctx.drawParagraph()` ([native/text.md](../native/text.md)).

## WebGL

`getContext("webgl")` gives WebGL 1, `getContext("webgl2")` WebGL 2 (on macOS, through ANGLE on Metal; on Linux
only WebGL 1, and `"webgl2"` is null). The context attributes are the ones of the web (`alpha`, `depth`,
`stencil`, `antialias`, `premultipliedAlpha`, `preserveDrawingBuffer`).

- **`preserveDrawingBuffer` is false by default** for a `<canvas>` (the default of the web): the drawing buffer
  is cleared after each frame that showed it. Draw everything in each `requestAnimationFrame()` callback, or
  ask for `{ preserveDrawingBuffer: true }`.
- `drawingBufferWidth`/`drawingBufferHeight` are the pixels of the bitmap (smaller when the GPU can't have
  that size), and the default viewport covers them. With `autosize` they are the box in points, which is what
  `gl.viewport()` takes then.
- `texImage2D()`/`texSubImage2D()` (and the WebGL 2 forms) take an `<img>`, a `<canvas>` or a `<video>`.
- `webglcontextlost` and `webglcontextrestored` (`WebGLContextEvent`) fire on the element.

## WebGPU

When nidium is built with WebGPU (macOS), `navigator.gpu` is the `GPU` object and `getContext("webgpu")` gives a
`GPUCanvasContext`: `configure({ device, format, alphaMode })` with `navigator.gpu.getPreferredCanvasFormat()`
(`"bgra8unorm"`), then `getCurrentTexture()` each frame. Its texture has the size of the bitmap.
`device.queue.copyExternalImageToTexture()` takes an `<img>`, a `<canvas>` or a `<video>` as `source` (an
`InvalidStateError` if it has no picture yet).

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
- a `<canvas>` with a context (a WebGL one gives its drawing buffer: nothing after a frame unless preserved; a
  canvas without context is a transparent picture for a texture);
- a `<video>`: the picture it shows.

## video and audio

```xml
<video id="clip" src="media/clip.mp4" poster="media/poster.jpg" style="width: 480px; border-radius: 8px"/>
```

```js
const video = document.getElementById("clip");
video.addEventListener("loadedmetadata", () => console.log(video.duration, video.videoWidth, video.videoHeight));
video.addEventListener("timeupdate", () => progress.style.width = `${100 * video.currentTime / video.duration}%`);
playButton.onclick = () => (video.paused ? video.play() : video.pause());

const ding = new Audio("sounds/ding.ogg");
ding.volume = 0.5;
ding.play();
```

- `<video>` is displayed like an `<img>`: its size is the video's (its poster's before, 300x150 without),
  `object-fit` (`contain` by default) and `object-position` place it, round corners clip it. The poster shows
  until it's played or sought. Frames are decoded and drawn on the GPU (VideoToolbox on macOS, including HDR
  videos tone mapped for the display).
- `<audio>` is never displayed. `new Audio(url)` makes one.
- The sound of every element goes to the output of nidium through a gain of its own (`volume`, `muted`).

API: `src`, `currentSrc`, `load()`, `play()` (a promise), `pause()`, `currentTime` (setting it seeks),
`duration`, `paused`, `ended`, `seeking`, `readyState`, `networkState`, `error` (`MediaError`: `code`,
`message`), `volume`, `muted`, `defaultMuted`, `loop`, `autoplay`, `buffered`, `seekable`, `played`
(`TimeRanges`), `canPlayType()` (`"maybe"` for MP4, WebM, Ogg, QuickTime, Matroska, MP3, AAC, WAV, FLAC...), and
for `<video>` `videoWidth`, `videoHeight`, `poster`, `getVideoPlaybackQuality()` (`totalVideoFrames`,
`droppedVideoFrames`: how a test can tell a video plays smoothly).

Events, in the order of HTML: `loadstart`, `durationchange`, `resize`, `loadedmetadata`, `loadeddata`,
`canplay`, `canplaythrough`, `play`, `playing`, `waiting`, `pause`, `timeupdate` (every 250 ms while playing),
`seeking`, `seeked`, `ended`, `volumechange`, `error`, `abort`, `emptied`.

- Seeks are done one at a time: setting `currentTime` while one is in progress replaces the one that waits.
  While paused, `currentTime` is where it was paused or sent.
- An element that plays is kept alive even if no script refers to it; one removed from its document is paused.
- Files are local, under the directory of the application.

Not done: `controls` (no built-in bar: make one with elements, as `~/dev/nidium-demo/dom-showcase/media.js`
does), `playbackRate` (setting another speed throws), `<source>` and `<track>` children, `preload` (everything is
opened at once), `progress` and the network events, a `<video>` of a file without a video stream (fails),
`srcObject`, Media Source Extensions.

The audio graph of nidium (`Audio.getContext()`: nodes, effects, custom processing on the audio thread) is
still available next to the elements; see [native/audio.md](../native/audio.md).

## Pitfalls

- `canvas.width = 300` on a Retina display gives a blurry canvas: make the bitmap twice the box and
  `ctx.scale(2, 2)`, or use `autosize`.
- Setting `width` or `height` clears a 2D canvas, even to the same value.
- A WebGL `<canvas>` doesn't preserve its buffer by default: what is drawn outside a frame callback, or read
  after a frame, is gone.
- `toDataURL("image/jpeg")` gives a PNG.
- No `controls` on media: build the bar yourself.
- `playbackRate` throws for anything but 1.
- Without `NIDIUM_MUTE=1`, media play on the speakers: set it for tests.
