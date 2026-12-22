---
title: ImageData
description: "The pixels of an image, created by createImageData() and getImageData()"
group: Canvas
---

# ImageData

The pixels of an image. Use `createImageData()` or `getImageData()` to create one: `new ImageData()` throws.

## Properties

### data

```ts
readonly data: Uint8ClampedArray
```

The pixels, four bytes each (red, green, blue, alpha). It's a copy: use `putImageData()` to draw it back.

### height

```ts
readonly height: number
```

The height of the image, in pixels.

### width

```ts
readonly width: number
```

The width of the image, in pixels.
