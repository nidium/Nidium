# WebGPU

How to use WebGPU in a nidium application: where the API is, drawing in a canvas with a `webgpu` context,
formats and alpha modes, pictures as textures, errors, how promises are resolved, three.js with its WebGPU
renderer, and what costs what. The API is the one of the W3C specification, implemented by Dawn (the WebGPU of
Chrome) on Metal; shaders are WGSL. What a browser documents about WebGPU applies; this page is about what is
specific to nidium.

- [Where it is](#where-it-is)
- [Adapter, device and features](#adapter-device-and-features)
- [Drawing in a canvas](#drawing-in-a-canvas)
- [Canvas formats, alpha and size](#canvas-formats-alpha-and-size)
- [Pictures as textures](#pictures-as-textures)
- [Errors and labels](#errors-and-labels)
- [Promises and the event loop](#promises-and-the-event-loop)
- [Memory](#memory)
- [three.js](#threejs)
- [Performance](#performance)
- [Limits](#limits)

## Where it is

WebGPU is in the frontend on macOS only (nidium built with `NIDIUM_WEBGPU`, the default there). Linux has no
WebGPU, and `nidium-server` has none either.

| | |
|---|---|
| `__nidium__.gpu` | the `GPU` object, in any frontend application; `undefined` in a build without WebGPU |
| `navigator.gpu` | the same object (every frontend application has `navigator`) |
| `GPUDevice`, `GPUBufferUsage`, `GPUTextureUsage`, `GPUValidationError`... | the classes and constants of the specification are globals |

Only the main context has it: a `Thread` has neither `__nidium__` nor the GPU classes.

```javascript
if (navigator.gpu === undefined) {
    // No WebGPU: Linux, or a build without it
}
```

## Adapter, device and features

```javascript
const adapter = await navigator.gpu.requestAdapter();
const device = await adapter.requestDevice({ label: "main", requiredFeatures: ["float32-filterable"] });
```

There is one adapter, the GPU of the Mac (`adapter.info.vendor` is `"apple"` on Apple silicon). A device only
has the features it asked for, plus `core-features-and-limits`. On a Mac with Apple silicon the adapter offers:

`atomic-vec2u-min-max`, `bgra8unorm-storage`, `clip-distances`, `core-features-and-limits`,
`depth-clip-control`, `depth32float-stencil8`, `dual-source-blending`, `float32-blendable`,
`float32-filterable`, `indirect-first-instance`, `primitive-index`, `rg11b10ufloat-renderable`, `shader-f16`,
`subgroup-size-control`, `subgroups`, `texture-component-swizzle`, `texture-compression-astc`,
`texture-compression-astc-sliced-3d`, `texture-compression-bc`, `texture-compression-bc-sliced-3d`,
`texture-compression-etc2`, `texture-compression-unaligned`, `texture-formats-tier1`, `texture-formats-tier2`,
`timestamp-query`.

Read `adapter.features` and `adapter.limits` rather than assuming this list (`maxTextureDimension2D` is 16384).

## Drawing in a canvas

`canvas.getContext("webgpu")` gives a `GPUCanvasContext` on a `Canvas` of nidium (see [canvas.md](canvas.md)) or
on a `<canvas>` of a standard application. A canvas has one context for its whole life.

```javascript
const gpu = navigator.gpu;
const adapter = await gpu.requestAdapter();
const device = await adapter.requestDevice();

const canvas = new Canvas(400, 300);
document.addToRootCanvas(canvas);   // keep a reference: the root doesn't keep its children alive

const context = canvas.getContext("webgpu");
const format = gpu.getPreferredCanvasFormat();      // "bgra8unorm"

context.configure({ device, format });

const module = device.createShaderModule({ label: "triangle", code: `
    @vertex fn vertex(@builtin(vertex_index) i : u32) -> @builtin(position) vec4f {
        const corners = array(vec2f(0, 0.8), vec2f(-0.8, -0.8), vec2f(0.8, -0.8));
        return vec4f(corners[i], 0, 1);
    }

    @fragment fn fragment() -> @location(0) vec4f {
        return vec4f(1, 0.5, 0, 1);
    }
` });
const pipeline = device.createRenderPipeline({
    label: "triangle",
    layout: "auto",
    vertex: { module },
    fragment: { module, targets: [{ format }] }
});

function frame() {
    const encoder = device.createCommandEncoder();
    const pass = encoder.beginRenderPass({
        colorAttachments: [{
            view: context.getCurrentTexture().createView(),
            clearValue: [0, 0, 0.2, 1], loadOp: "clear", storeOp: "store"
        }]
    });

    pass.setPipeline(pipeline);
    pass.draw(3);
    pass.end();
    device.queue.submit([encoder.finish()]);

    requestAnimationFrame(frame);       // only while something moves
}

requestAnimationFrame(frame);
```

The top-level `await` needs a module (`<script type="module">` in `<assets>`) or an `async` function.

- `getCurrentTexture()` returns the same texture until the next frame shows it, then a new one: ask for it at
  every frame, never keep it. The texture of a frame that was shown is destroyed.
- `getCurrentTexture()` before `configure()` throws an `InvalidStateError`.
- Calling `configure()` again, or `unconfigure()`, drops the current texture and what the canvas showed.
- `getConfiguration()` returns what was configured (`device`, `format`, `usage`, `viewFormats`, `colorSpace`,
  `toneMapping`, `alphaMode`).
- `context.canvas` is the canvas (the element, on a `<canvas>`).
- A canvas that is configured but never drawn in shows nothing; an unconfigured one too.

## Canvas formats, alpha and size

- `format`: `bgra8unorm` (what `getPreferredCanvasFormat()` gives), `rgba8unorm` or `rgba16float`. Anything
  else throws a `TypeError`.
- `usage` defaults to `GPUTextureUsage.RENDER_ATTACHMENT`.
- `alphaMode`: `"opaque"` (the default: the alpha written in the texture is ignored and the canvas is opaque) or
  `"premultiplied"` (the canvas is composed over what is behind it; write premultiplied colors).
- `colorSpace` (`"srgb"`, `"display-p3"`) and `toneMapping` (`{ mode: "standard" | "extended" }`) are accepted
  and returned by `getConfiguration()`, and otherwise ignored: colors are shown as sRGB, nothing is drawn
  brighter than the display's white.

Size of the texture:

- **A `Canvas` of nidium**: its layout size multiplied by the pixel ratio of the display. A `new Canvas(50, 50)`
  gets a 100x100 texture on a Retina display. The size comes from the layout, computed during the frame after
  the `requestAnimationFrame()` callbacks: when the canvas is resized, what was drawn before keeps being shown,
  stretched, until something is drawn in a texture of the new size. `canvas.setSurfaceSize(w, h)` before
  `getContext()` fixes the size in pixels instead.
- **A DOM `<canvas>`**: its `width` and `height` attributes, at once (stretched to the CSS box). With the
  `autosize` attribute it follows the box, in pixels of the display.

## Pictures as textures

`device.queue.copyExternalImageToTexture(source, destination, size)` takes as `source.source`:

- an `Image` of nidium once loaded, or a loaded `<img>`
- a canvas with a 2D or a WebGL context (`Canvas`, `<canvas>`), as it is at the time of the call. A `Canvas`
  of nidium has the pixels of the display (a `new Canvas(8, 8)` is 16x16 at a ratio of 2)
- a `<video>`: the picture it shows
- an `ImageData`, or any object with `data` (RGBA bytes, not premultiplied), `width` and `height`

```javascript
const texture = device.createTexture({
    size: [img.width, img.height],
    format: "rgba8unorm",
    usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT
});

device.queue.copyExternalImageToTexture({ source: img, flipY: false },
                                        { texture, premultipliedAlpha: false },
                                        [img.width, img.height]);
```

- The destination needs the `COPY_DST` and `RENDER_ATTACHMENT` usages, as the specification says.
- `origin` and `flipY` on the source, `premultipliedAlpha` on the destination work as specified. The texture is
  not premultiplied unless asked, whatever the source (a canvas is premultiplied internally, it's converted).
- A source without a picture (an image not loaded, a canvas without context) throws an `InvalidStateError`; a
  copy that goes out of the source an `OperationError`; a canvas with a `webgpu` context as source a `TypeError`
  (not supported). The `colorSpace` of the destination is ignored.
- The pixels are read by the CPU, written in a temporary texture, then converted and copied by the GPU. Fine
  for a texture loaded once; costly for a big canvas or a video copied at every frame.

## Errors and labels

- Arguments of the wrong type throw a `TypeError` that names the member:
  `GPUDevice.createBuffer: GPUBufferDescriptor.size is required`.
- What WebGPU refuses (validation, out of memory, internal errors) doesn't throw. It goes to the innermost error
  scope (`device.pushErrorScope("validation")`, `await device.popErrorScope()`), otherwise to the
  `uncapturederror` event of the device (`addEventListener` or `device.onuncapturederror`), and is then written
  on the console as `WebGPU: <message>` unless a listener calls `event.preventDefault()`.
- The messages of Dawn name the object by its `label`: set labels on everything you create.

```javascript
device.addEventListener("uncapturederror", (event) => {
    event.preventDefault();                          // no console line
    report(event.error.message);                     // a GPUValidationError, GPUOutOfMemoryError...
});
```

A message looks like:

```
Buffer usages (BufferUsage::(MapRead|MapWrite)) is invalid. If a buffer usage contains BufferUsage::MapRead the only other allowed usage is BufferUsage::CopyDst.
 - While calling [Device].CreateBuffer([BufferDescriptor ""my-buffer""]).
```

## Promises and the event loop

The methods that return a promise (`requestAdapter()`, `requestDevice()`, `mapAsync()`, `popErrorScope()`,
`onSubmittedWorkDone()`, `createRenderPipelineAsync()`, `createComputePipelineAsync()`,
`getCompilationInfo()`) are resolved by the event loop of nidium: while at least one of them is pending, a
timer polls Dawn every millisecond; when none is pending, there is no timer at all. Reactions run right after
the poll that resolved them. `device.lost` and uncaptured errors don't keep the timer running: Dawn's
callbacks for them start one round of polling when they happen.

- An application that awaits nothing costs nothing when idle.
- An application that always has one of these promises pending (a `mapAsync()` issued again as soon as the
  last one resolved, for instance) wakes the loop 1000 times per second. Await GPU results when you need them,
  not in a permanent loop.

## Memory

- The memory of buffers and textures isn't known to the garbage collector: a buffer or texture dropped without
  `destroy()` lives until the next collection, which nidium starts every 3 seconds when JS ran. Call `destroy()`
  on what you replace, especially large textures.
- `getMappedRange()` returns an `ArrayBuffer` over the memory of the buffer; `unmap()` detaches it.
- The texture of a canvas belongs to the canvas: don't destroy it.

## three.js

three.js (r187, from npm) draws with its WebGPU renderer, in a `<canvas>` of a standard application. This is
tested (`tests/dom/apps/three-scene`: planes, lights, a data texture, a `CanvasTexture`, a `TextureLoader`
texture, an animation loop, a resize) and shown in `~/dev/nidium-demo/dom-showcase` (`three.js` page: shadows,
instances, a 2D canvas as texture).

```javascript
import * as THREE from "three/webgpu";      // node_modules of the application, see ../getting-started.md

const canvas = document.getElementById("view");
const renderer = new THREE.WebGPURenderer({ canvas, antialias: true });

await renderer.init();

if (renderer.backend.isWebGPUBackend !== true) {
    throw new Error("three.js didn't get WebGPU");
}

renderer.setPixelRatio(window.devicePixelRatio);
renderer.setSize(758, 440, false);          // false: leave the CSS size alone
renderer.setAnimationLoop(() => renderer.render(scene, camera));
```

- `WebGPURenderer` silently falls back to its WebGL 2 backend when something of WebGPU is missing, and that
  backend doesn't work in nidium (it needs `ImageBitmap`): always check `renderer.backend.isWebGPUBackend`
  after `init()`.
- A classic script can load it with `await import("three/webgpu")` inside an `async` function.
- `renderer.backend.device` is the `GPUDevice`: add an `uncapturederror` listener to it to see what three.js
  does wrong.
- `setAnimationLoop()` runs at every refresh: set it to `null` when nothing moves.

## Performance

- A configured canvas shows its texture without any copy (the texture is an IOSurface composed by Skia on
  Metal). A frame where the canvas wasn't drawn in costs nothing: the window isn't drawn again for it.
- Showing a frame waits until Metal has scheduled the commands submitted for the canvas (500 ms at most); it
  doesn't wait for the GPU to finish them.
- In the OpenGL builds of macOS (not the default), `bgra8unorm` canvases are still shown without a copy, but
  `rgba8unorm` and `rgba16float` canvases are read by the CPU each time the window is drawn: use `bgra8unorm`
  (the preferred format) unless you need the others.
- `copyExternalImageToTexture()` reads its source with the CPU: load textures once. For data you generate,
  `queue.writeTexture()` and `queue.writeBuffer()` skip the read-back.
- A pending promise keeps a 1 ms timer running; nothing pending, no timer.
- `destroy()` what you replace: the collector doesn't see GPU memory.
- `requestAnimationFrame()` (and three.js's `setAnimationLoop()`) run your JS and the layout at every refresh,
  even when nothing changes on screen: stop them when idle.

## Limits

- macOS only, frontend only, main context only.
- `device.importExternalTexture()` throws (`TypeError: ... it is not supported`), and so does a bind group layout
  entry with `externalTexture`: copy the picture of a `<video>` with `copyExternalImageToTexture()` instead.
- A canvas with a `webgpu` context can't be a source of `copyExternalImageToTexture()`, `drawImage()` or
  `texImage2D()`, and its `toDataURL()` gives `"data:,"`.
- `colorSpace`, `toneMapping` and the `colorSpace` of `copyExternalImageToTexture()` are ignored: sRGB only.
- The compatibility mode (`featureLevel: "compatibility"`) isn't there; `compilationHints` and `xrCompatible`
  are ignored.
- A device lost because of the system (GPU removed, driver failure) was never tried: `device.lost` should
  resolve, and its canvases keep showing their last image.
- Don't keep the texture returned by `getCurrentTexture()` across frames: it's destroyed once shown.
- Code that falls back to WebGL when WebGPU is missing (three.js) gets WebGL 2 on macOS, not on Linux; see
  [webgl.md](webgl.md).
