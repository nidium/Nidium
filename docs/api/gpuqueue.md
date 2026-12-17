---
title: GPUQueue
description: "The queue of a device (device.queue), with the methods of the specification: submit(), writeBuffer(), writeTexture(), onSubmittedWorkDone()"
group: WebGL and WebGPU
products: [frontend]
---

# GPUQueue

The queue of a device (`device.queue`), with the methods of the specification: `submit()`, `writeBuffer()`, `writeTexture()`, `onSubmittedWorkDone()`... Only what is particular to nidium is described here.

## Methods

### copyExternalImageToTexture()

```ts
copyExternalImageToTexture(source: {
  /** An image, a canvas or an `ImageData` */
  source: Image | Canvas | ImageData
  /**
   * Where the copy starts in the picture: `[x, y]` or `{ x, y }` (its top left corner by
   * default)
   */
  origin: number[]
  /** The last row of the picture is the first of what is copied */
  flipY: boolean
}, destination: {
  /** The texture */
  texture: GPUTexture
  /** The level of the texture (0 by default) */
  mipLevel: number
  /** Where the copy goes in the texture: `[x, y, z]` or `{ x, y, z }` */
  origin: number[]
  /** The colors written are multiplied by their alpha (false by default) */
  premultipliedAlpha: boolean
}, copySize: number[]): void
```

Copies a picture in a texture, which needs the `COPY_DST` and `RENDER_ATTACHMENT` usages. The colors are converted to the format of the texture.

The picture is an `Image`, a canvas with a 2D or a WebGL context (as it is now), or pixels as an `ImageData` has them: an object with `data` (RGBA bytes, not premultiplied), `width` and `height`. In a standard application it can be an `<img>`, a `<canvas>` or a `<video>`.

An `InvalidStateError` is thrown for a source that has no picture (an image that isn't loaded, a canvas without context), and an `OperationError` when the copy isn't inside the source. A canvas with a `webgpu` context isn't a source.

- `source`: The picture
- `destination`: Where it goes
- `copySize`: The size of what is copied: `[width, height]` or `{ width, height }`

```js
var img = new Image();

img.onload = function() {
    var texture = device.createTexture({
        size: [img.width, img.height],
        format: "rgba8unorm",
        usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT
    });

    device.queue.copyExternalImageToTexture({ source: img, flipY: true }, { texture: texture },
                                            [img.width, img.height]);
};
img.src = "picture.png";
```

See also: [`GPU`](gpu.md), [`Image`](image.md)
