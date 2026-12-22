---
title: GPUCanvasContext
description: "The WebGPU context of a canvas, returned by getContext(\"webgpu\") on a Canvas or a <canvas>"
group: WebGL and WebGPU
---

# GPUCanvasContext

The WebGPU context of a canvas, returned by `getContext("webgpu")` on a `Canvas` or a `<canvas>`.

Once you configure it with a device, `getCurrentTexture()` returns the texture the canvas shows at the next frame. Anything you draw in it is displayed without a copy. If you draw nothing, the canvas keeps its last image, and costs nothing.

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

The canvas this context belongs to.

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
   * The usage of its textures, a sum of `GPUTextureUsage` (`RENDER_ATTACHMENT` by
   * default)
   */
  usage?: number
  /** The other formats its textures can be viewed with (`"bgra8unorm-srgb"`...) */
  viewFormats?: string[]
  /**
   * `"opaque"` (default: the alpha of what is drawn is ignored) or `"premultiplied"` (the
   * canvas is drawn over what is behind it)
   */
  alphaMode?: string
  /** `"srgb"` or `"display-p3"`: kept, but colors are always sRGB */
  colorSpace?: string
  /** `{ mode: "standard" }` or `{ mode: "extended" }`: kept, nothing more */
  toneMapping?: object
}): void
```

Sets the device of the canvas and the format of its textures. The previous content is dropped.

A `TypeError` is thrown if a canvas doesn't support the format.

- `configuration`: The settings of the canvas

See also: [`GPU.getPreferredCanvasFormat()`](gpu.md#getpreferredcanvasformat)

### getConfiguration()

```ts
getConfiguration(): object | null
```

Returns the configuration passed to `configure()`, with the defaults.

- Returns: the configuration, or null if the canvas isn't configured

### getCurrentTexture()

```ts
getCurrentTexture(): GPUTexture
```

Returns the texture the canvas shows at the next frame. It's the same texture until the window is drawn, then another one with cleared content. Call it at each frame.

The texture has the size of the canvas bitmap, in pixels. An `InvalidStateError` is thrown if the canvas isn't configured.

### unconfigure()

```ts
unconfigure(): void
```

Removes the device from the canvas, which then shows nothing.
