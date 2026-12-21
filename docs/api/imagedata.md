---
title: ImageData
description: "The pixels of an image, made by createImageData() and getImageData()"
group: Canvas
---

# ImageData

The pixels of an image. `createImageData()` and `getImageData()` make one; `new ImageData()` throws.

## Properties

### data

```ts
readonly data: Uint8ClampedArray
```

The pixels, four bytes each (red, green, blue, alpha): a copy, which `putImageData()` draws back.

### height

```ts
readonly height: number
```

The height of the image (pixel).

### width

```ts
readonly width: number
```

The width of the image (pixel).
