---
title: GPUCanvasContext
description: "The WebGPU context of a canvas: what getContext(\"webgpu\") gives, for a Canvas or a <canvas>"
group: WebGL and WebGPU
products: [frontend]
---

# GPUCanvasContext

The WebGPU context of a canvas: what `getContext("webgpu")` gives, for a `Canvas` or a `<canvas>`.

Once it's configured with a device, `getCurrentTexture()` gives the texture the canvas shows at the next frame: what is drawn in it is displayed without a copy. A canvas nothing is drawn in keeps its last image, and costs nothing.

```js
var canvas = new Canvas(400, 300);
document.canvas.add(canvas);

var context = canvas.getContext("webgpu");

__nidium__.gpu.requestAdapter().then(function(adapter) {
    return adapter.requestDevice();
}).then(function(device) {
    context.configure({ device: device, format: __nidium__.gpu.getPreferredCanvasFormat() });

    // An orange canvas
    var encoder = device.createCommandEncoder();

    encoder.beginRenderPass({
        colorAttachments: [{
            view: context.getCurrentTexture().createView(),
            clearValue: [1, 0.5, 0, 1], loadOp: "clear", storeOp: "store"
        }]
    }).end();
    device.queue.submit([encoder.finish()]);
});
```

## Properties

### canvas

```ts
readonly canvas: Canvas
```

The canvas of the context.

See also: [`Canvas.getContext()`](canvas.md#getcontext)

## Methods

### configure()

```ts
configure(configuration: {
  /** The device that draws in the canvas */
  device: GPUDevice
  /** `"bgra8unorm"`, `"rgba8unorm"` or `"rgba16float"` */
  format: string
  /**
   * What its textures are used for, a sum of `GPUTextureUsage` (`RENDER_ATTACHMENT` by
   * default)
   */
  usage: number
  /** The other formats its textures can be viewed with (`"bgra8unorm-srgb"`...) */
  viewFormats: string[]
  /**
   * `"opaque"` (default: the alpha of what is drawn is ignored) or `"premultiplied"` (the
   * canvas is drawn over what is behind it)
   */
  alphaMode: string
  /** `"srgb"` or `"display-p3"`: kept, but colors are always sRGB */
  colorSpace: string
  /** `{ mode: "standard" }` or `{ mode: "extended" }`: kept, nothing more */
  toneMapping: object
}): void
```

Gives the canvas a device and the format of its textures. What was drawn before is dropped.

A `TypeError` is thrown for a format a canvas can't have.

- `configuration`: How the canvas is drawn

See also: [`unconfigure()`](#unconfigure), [`getCurrentTexture()`](#getcurrenttexture), [`GPU.getPreferredCanvasFormat()`](gpu.md#getpreferredcanvasformat)

### getConfiguration()

```ts
getConfiguration(): object
```

What `configure()` was given, with the defaults; null when the canvas isn't configured.

- Returns: the configuration

See also: [`configure()`](#configure)

### getCurrentTexture()

```ts
getCurrentTexture(): GPUTexture
```

The texture the canvas shows at the next frame: the same one until the window is drawn, then another one, whose content is cleared. Ask for it at each frame.

It has the size of the bitmap of the canvas, in pixels. An `InvalidStateError` is thrown when the canvas isn't configured.

See also: [`configure()`](#configure)

### unconfigure()

```ts
unconfigure(): void
```

Takes its device from the canvas, which shows nothing anymore.

See also: [`configure()`](#configure)
