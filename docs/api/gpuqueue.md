---
title: GPUQueue
description: "The queue of a device (device.queue), with its standard methods: submit(), writeBuffer(), writeTexture(), onSubmittedWorkDone()"
group: WebGL and WebGPU
---

# GPUQueue

The queue of a device (`device.queue`), with its standard methods: `submit()`, `writeBuffer()`, `writeTexture()`, `onSubmittedWorkDone()`... This page only describes the parts specific to nidium.

## Methods

### copyExternalImageToTexture()

```ts
copyExternalImageToTexture(source: {
  /** An image, a canvas or an `ImageData` */
  source: Image | Canvas | ImageData
  /**
   * Where the copy starts in the image: `[x, y]` or `{ x, y }` (its top left corner by
   * default)
   */
  origin?: number[]
  /** The last row of the image is copied first */
  flipY?: boolean
}, destination: {
  /** The texture */
  texture: GPUTexture
  /** The level of the texture (0 by default) */
  mipLevel?: number
  /** Where the copy goes in the texture: `[x, y, z]` or `{ x, y, z }` */
  origin?: number[]
  /** The colors written are multiplied by their alpha (false by default) */
  premultipliedAlpha?: boolean
}, copySize: number[]): void
```

Copies an image to a texture, which needs the `COPY_DST` and `RENDER_ATTACHMENT` usages. The colors are converted to the format of the texture.

The source is an `Image`, a canvas with a 2D or a WebGL context (with its current content), or pixels in the format of an `ImageData`: an object with `data` (RGBA bytes, not premultiplied), `width` and `height`. In a standard application, it can be an `<img>`, a `<canvas>` or a `<video>`.

An `InvalidStateError` is thrown if the source has no image (an image that isn't loaded, a canvas without a context), and an `OperationError` if the copied area isn't inside the source. A canvas with a `webgpu` context can't be a source.

- `source`: The image to copy
- `destination`: The texture to copy it to
- `copySize`: The size of the copied area: `[width, height]` or `{ width, height }`

```js
var img = new Image();

img.addEventListener("load", function() {
    var texture = device.createTexture({
        size: [img.width, img.height],
        format: "rgba8unorm",
        usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT
    });

    device.queue.copyExternalImageToTexture({ source: img, flipY: true }, { texture: texture },
                                            [img.width, img.height]);
});
img.src = "picture.png";
```

See also: [`GPU`](gpu.md), [`Image`](image.md)
