# WebGPU

Nidium has the WebGPU API of the web (https://www.w3.org/TR/webgpu/), drawing with Dawn, the implementation of
Chrome. Shaders are written in WGSL. What a browser documents about WebGPU applies: this page is about what is
specific to nidium.

It's a part of the frontend on macOS (Metal), when nidium is built with `NIDIUM_WEBGPU` (the default there).

## Where it is

| | |
|---|---|
| `navigator.gpu` | in a standard application (the default for an NML file), as on the web |
| `__nidium__.gpu` | the same object, in any application. `undefined` when nidium was built without WebGPU |
| `GPUDevice`, `GPUBufferUsage`, `GPUValidationError`... | the classes and the constants of the specification are globals |

Only the main context has it, not the threads (`Thread`).

## Drawing in a canvas

A canvas gets a `GPUCanvasContext` from `getContext("webgpu")`: a `Canvas` of nidium, or a `<canvas>` of a
standard application.

```javascript
const gpu = __nidium__.gpu;
const adapter = await gpu.requestAdapter();
const device = await adapter.requestDevice();

const canvas = new Canvas(400, 300);
document.canvas.add(canvas);            // <application dom="none">: a canvas that fills the window

const context = canvas.getContext("webgpu");
const format = gpu.getPreferredCanvasFormat();

context.configure({ device, format });

const module = device.createShaderModule({ code: `
    @vertex fn vertex(@builtin(vertex_index) i : u32) -> @builtin(position) vec4f {
        const corners = array(vec2f(0, 0.8), vec2f(-0.8, -0.8), vec2f(0.8, -0.8));
        return vec4f(corners[i], 0, 1);
    }

    @fragment fn fragment() -> @location(0) vec4f {
        return vec4f(1, 0.5, 0, 1);
    }
` });
const pipeline = device.createRenderPipeline({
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
    requestAnimationFrame(frame);
}

requestAnimationFrame(frame);
```

- `getCurrentTexture()` gives the same texture until the window is drawn, then another one: ask for it at each
  frame, as on the web. What was drawn in it is what the canvas shows, without a copy. A frame that draws nothing
  costs nothing: the canvas keeps showing its last image.
- Formats of a canvas: `bgra8unorm` (what `getPreferredCanvasFormat()` gives), `rgba8unorm` and `rgba16float`.
  Another one is a `TypeError`.
- `alphaMode` is `"opaque"` (the default: the alpha of what is drawn is ignored) or `"premultiplied"` (the canvas
  is drawn over what is behind it).
- `colorSpace` and `toneMapping` are accepted and given back by `getConfiguration()`, but nothing is done with
  them: colors are sRGB.
- The texture has the size of the bitmap of the canvas, in pixels: the size of a `Canvas` multiplied by
  `window.devicePixelRatio`, and the `width` and `height` of a `<canvas>`. When the size changes the canvas
  keeps showing what it had, stretched, until something is drawn in its new texture.

## Pictures as textures

`device.queue.copyExternalImageToTexture()` takes as its source:

- an `Image`, or an `<img>` that is loaded
- a canvas with a 2D or a WebGL context (`Canvas`, `<canvas>`), as it is when the function is called
- a `<video>`: the picture it shows
- an `ImageData`, or any object with `data` (RGBA bytes, not premultiplied), `width` and `height`

As the specification says, the texture needs the `COPY_DST` and `RENDER_ATTACHMENT` usages. A source that has no
picture yet (an image that isn't loaded, a canvas without context) throws an `InvalidStateError`, and a copy that
goes out of the source an `OperationError`. A canvas with a `webgpu` context isn't a source yet.

The pixels go through the memory of the application: fine for a texture loaded once, costly for a big canvas
copied at each frame.

## Errors

- What isn't of the right type throws a `TypeError` that names the member: `GPUDevice.createBuffer:
  GPUBufferDescriptor.size is required`.
- What WebGPU refuses (validation) doesn't throw: it goes to the error scopes (`pushErrorScope()`,
  `popErrorScope()`), then to the `uncapturederror` event of the device, and is written on the console
  (`WebGPU: ...`) when nobody handled it. The `label` of the objects is in these messages: set them.

## three.js

three.js (r187) draws with its WebGPU renderer in a standard application, from its npm package:

```javascript
import * as THREE from "three/webgpu";

const renderer = new THREE.WebGPURenderer({ canvas: document.getElementById("view"), antialias: true });

await renderer.init();
renderer.setAnimationLoop(() => renderer.render(scene, camera));
```

Its renderer uses WebGL 2 when WebGPU is missing, which nidium doesn't have: check
`renderer.backend.isWebGPUBackend` when something isn't drawn.

## What isn't there

- `importExternalTexture()` (a video as a texture without a copy): throws. Copy the picture of a `<video>` with
  `copyExternalImageToTexture()`.
- The compatibility mode (`featureLevel: "compatibility"`), `compilationHints`.
- Linux: WebGPU is only built on macOS.
