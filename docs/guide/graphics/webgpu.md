---
title: WebGPU
---

# WebGPU

This page explains how to use WebGPU in nidium. The API follows the W3C specification and is implemented by Dawn
(Chrome's WebGPU) on Metal, or Direct3D 12 on Windows; shaders are written in WGSL. Browser documentation about WebGPU applies, so only what is
specific to nidium is covered here.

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

WebGPU is available on macOS, iOS and Windows, where it's built by default (`NIDIUM_WEBGPU`), but not on Linux.

| | |
|---|---|
| `__nidium__.gpu` | the `GPU` object, in any application; `undefined` in a build without WebGPU |
| `navigator.gpu` | the same object (every application has `navigator`) |
| `GPUDevice`, `GPUBufferUsage`, `GPUTextureUsage`, `GPUValidationError`... | the classes and constants of the specification are globals |

Only the main context supports it: a `Thread` has neither `__nidium__` nor the GPU classes.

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

There is one adapter, the GPU of the Mac or the phone (`adapter.info.vendor` is `"apple"` on Apple silicon). A device only
supports the features you request, plus `core-features-and-limits`. On a Mac with Apple silicon the adapter offers:

`atomic-vec2u-min-max`, `bgra8unorm-storage`, `clip-distances`, `core-features-and-limits`,
`depth-clip-control`, `depth32float-stencil8`, `dual-source-blending`, `float32-blendable`,
`float32-filterable`, `indirect-first-instance`, `primitive-index`, `rg11b10ufloat-renderable`, `shader-f16`,
`subgroup-size-control`, `subgroups`, `texture-component-swizzle`, `texture-compression-astc`,
`texture-compression-astc-sliced-3d`, `texture-compression-bc`, `texture-compression-bc-sliced-3d`,
`texture-compression-etc2`, `texture-compression-unaligned`, `texture-formats-tier1`, `texture-formats-tier2`,
`timestamp-query`.

Read `adapter.features` and `adapter.limits` rather than assuming this list (`maxTextureDimension2D` is 16384).

## Drawing in a canvas

`canvas.getContext("webgpu")` returns a `GPUCanvasContext`, on a native `Canvas` (see [Canvas and 2D](canvas.md)) or
on a `<canvas>` in a standard application. A canvas has one context for its whole life.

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

- `getCurrentTexture()` returns the same texture until the next frame shows it, then a new one. Call it at
  every frame and never keep the result: the texture is destroyed once its frame has been shown.
- `getCurrentTexture()` before `configure()` throws an `InvalidStateError`.
- Calling `configure()` again, or `unconfigure()`, drops the current texture and the content of the canvas.
- `getConfiguration()` returns the current configuration (`device`, `format`, `usage`, `viewFormats`, `colorSpace`,
  `toneMapping`, `alphaMode`).
- `context.canvas` is the canvas (the element, on a `<canvas>`).
- A canvas shows nothing until it's configured and drawn in.

## Canvas formats, alpha and size

- `format`: `bgra8unorm` (returned by `getPreferredCanvasFormat()`), `rgba8unorm` or `rgba16float`. Anything
  else throws a `TypeError`.
- `usage` defaults to `GPUTextureUsage.RENDER_ATTACHMENT`.
- `alphaMode`: `"opaque"` (the default: the alpha written in the texture is ignored and the canvas is opaque) or
  `"premultiplied"` (the canvas is composed over the content behind it; write premultiplied colors).
- `colorSpace` (`"srgb"`, `"display-p3"`) and `toneMapping` (`{ mode: "standard" | "extended" }`) are accepted
  and returned by `getConfiguration()`, and otherwise ignored: colors are shown as sRGB, nothing is drawn
  brighter than the display's white.

Size of the texture:

- **A native `Canvas`**: its layout size multiplied by the pixel ratio of the display. A `new Canvas(50, 50)`
  gets a 100x100 texture on a Retina display. The size comes from the layout, computed during the frame after
  the `requestAnimationFrame()` callbacks. When the canvas is resized, its previous content stays visible,
  stretched, until you draw in a texture of the new size.
  `canvas.getContext("webgpu", { surfaceSize: { width: w, height: h } })` sets a fixed size in pixels instead.
- **A DOM `<canvas>`**: its `width` and `height` attributes, applied at once (stretched to the CSS box). With the
  `autosize` attribute it follows the box, in display pixels.

## Pictures as textures

`device.queue.copyExternalImageToTexture(source, destination, size)` accepts these values as `source.source`:

- a native `Image` once loaded, or a loaded `<img>`
- a canvas with a 2D or a WebGL context (`Canvas`, `<canvas>`), as it is at the time of the call. The pixels of a
  native `Canvas` are display pixels (a `new Canvas(8, 8)` is 16x16 at a ratio of 2)
- a `<video>`: its current frame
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

- The destination needs the `COPY_DST` and `RENDER_ATTACHMENT` usages, as the specification requires.
- `origin` and `flipY` on the source, `premultipliedAlpha` on the destination work as specified. The texture is
  not premultiplied unless you ask for it, whatever the source (a canvas is premultiplied internally, and gets
  converted).
- A source without an image (an image not loaded, a canvas without a context) throws an `InvalidStateError`. A
  copy that goes outside the source throws an `OperationError`. A canvas with a `webgpu` context as source throws a
  `TypeError` (not supported). The `colorSpace` of the destination is ignored.
- The CPU reads the pixels and writes them in a temporary texture, then the GPU converts and copies them. That's fine
  for a texture loaded once, but costly for a big canvas or a video copied at every frame.

## Errors and labels

- Arguments of the wrong type throw a `TypeError` that names the member:
  `GPUDevice.createBuffer: GPUBufferDescriptor.size is required`.
- Errors WebGPU detects (validation, out of memory, internal errors) don't throw. They go to the innermost error
  scope (`device.pushErrorScope("validation")`, `await device.popErrorScope()`), otherwise to the
  `uncapturederror` event of the device (`addEventListener` or `device.onuncapturederror`), and are then written
  to the console as `WebGPU: <message>` unless a listener calls `event.preventDefault()`.
- Dawn's messages name the object by its `label`: set labels on everything you create.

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
`getCompilationInfo()`) are resolved by nidium's event loop. While at least one of them is pending, a
timer polls Dawn every millisecond; when none is pending, there is no timer at all. Reactions run right after
the poll that resolved them. `device.lost` and uncaptured errors don't keep the timer running: Dawn's
callbacks for them start one round of polling when they happen.

- An application that awaits nothing costs nothing when idle.
- An application that always has one of these promises pending (a `mapAsync()` issued again as soon as the
  last one resolved, for instance) wakes the loop 1000 times per second. Await GPU results when you need them,
  not in a permanent loop.

## Memory

- The garbage collector doesn't see the memory of buffers and textures: a buffer or texture dropped without
  `destroy()` lives until the next collection, which nidium starts every 10 seconds when JS ran. Call `destroy()`
  on objects you replace, especially large textures.
- `getMappedRange()` returns an `ArrayBuffer` over the memory of the buffer; `unmap()` detaches it.
- The texture of a canvas belongs to the canvas: don't destroy it.

## three.js

three.js (r187, from npm) draws with its WebGPU renderer, in a `<canvas>` in a standard application. This is
tested (`tests/dom/apps/three-scene`: planes, lights, a data texture, a `CanvasTexture`, a `TextureLoader`
texture, an animation loop, a resize). Shadows, instances and a 2D canvas as texture work too.

```javascript
import * as THREE from "three/webgpu";      // from the node_modules of the application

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

Install it with npm: see [npm packages](../system/modules.md#npm-packages).

- `WebGPURenderer` silently falls back to its WebGL 2 backend when WebGPU isn't available. If you rely on WebGPU,
  check `renderer.backend.isWebGPUBackend` after `init()`.
- A classic script can load it with `await import("three/webgpu")` inside an `async` function.
- `renderer.backend.device` is the `GPUDevice`: add an `uncapturederror` listener to it to see the errors three.js
  causes.
- `setAnimationLoop()` runs at every refresh: set it to `null` when nothing moves.

## Performance

- A configured canvas shows its texture without any copy (the texture is an IOSurface on macOS, and a
  texture that Direct3D 11 and 12 share on Windows). A frame where you didn't draw in the canvas costs nothing: the window isn't drawn again for it.
- On macOS, showing a frame waits until Metal has scheduled the commands submitted for the canvas (500 ms at most); it
  doesn't wait for the GPU to finish them. On Windows, only the GPU waits.
- In OpenGL builds on macOS (not the default), `bgra8unorm` canvases are still shown without a copy, but
  `rgba8unorm` and `rgba16float` canvases are read by the CPU each time the window is drawn: use `bgra8unorm`
  (the preferred format) unless you need the others.
- `copyExternalImageToTexture()` reads its source with the CPU: load textures once. For data you generate,
  `queue.writeTexture()` and `queue.writeBuffer()` skip the read-back.
- A pending promise keeps a 1 ms timer running. When nothing is pending, there is no timer.
- Call `destroy()` on objects you replace: the collector doesn't see GPU memory.
- `requestAnimationFrame()` (and three.js's `setAnimationLoop()`) run your JS and the layout at every refresh,
  even when nothing changes on screen: stop them when idle.

## Limits

- macOS, iOS and Windows only, main context only. On Windows, `shader-f16` and `subgroups` aren't available.
- `device.importExternalTexture()` throws (`TypeError: ... it is not supported`), and so does a bind group layout
  entry with `externalTexture`: copy the current frame of a `<video>` with `copyExternalImageToTexture()` instead.
- A canvas with a `webgpu` context can't be a source of `copyExternalImageToTexture()`, `drawImage()` or
  `texImage2D()`, and its `toDataURL()` returns `"data:,"`.
- `colorSpace`, `toneMapping` and the `colorSpace` of `copyExternalImageToTexture()` are ignored: sRGB only.
- The compatibility mode (`featureLevel: "compatibility"`) isn't supported; `compilationHints` and `xrCompatible`
  are ignored.
- A device lost because of the system (GPU removed, driver failure) was never tested: `device.lost` should
  resolve, and its canvases keep showing their last frame.
- Don't keep the texture returned by `getCurrentTexture()` across frames: it's destroyed once shown.
- Code that falls back to WebGL when WebGPU is missing (three.js) gets WebGL 2 on macOS and Windows, not on Linux; see
  [WebGL](webgl.md).
