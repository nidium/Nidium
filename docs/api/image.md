---
title: Image
description: "Loads an image, to draw it on a canvas or use it as a texture"
group: Window
---

# Image

Loads an image, to draw it on a canvas or use it as a texture. In an application with the DOM, `Image` creates an `<img>` instead.

```js
var img = new Image();
var c = new Canvas(200, 200);
var ctx = c.getContext("2d");

document.canvas.add(c);

img.addEventListener("load", function() {
    ctx.drawImage(img, 0, 0);
});

img.addEventListener("error", function(ev) {
    console.log(ev.error);
});

img.src = "http://www.example.com/image.png";
```

## Constructor

### new Image()

```ts
new Image()
```

## Properties

### height

```ts
readonly height: number
```

The height of the image, in pixels.

### src

```ts
src: string | ArrayBuffer | File
```

The path of the image file, or its bytes.

An `ArrayBuffer` with the bytes of an image file (PNG, JPEG...) is decoded like the file: `load` or `error` fires later, as with a path.

SVG files are supported too. Their `width` and `height` come from the document: its `width` and `height` attributes, the size of its `viewBox` without them, or 300 by 150 without either. `drawImage()` draws the image again at the size you ask for, so it stays sharp at any size.

### width

```ts
readonly width: number
```

The width of the image, in pixels.

## Events

### error

```ts
addEventListener("error", (event: {
  /** Description of the error */
  error: string
}) => void)
```

Fired when the image can't be loaded.

```js
var img = new Image();
img.addEventListener("error", function(event) {
    console.log("Can't load the image:", event.error);
});
img.src = "http://www.example.com/file_that_does_not_exist.png";
```

### load

```ts
addEventListener("load", () => void)
```

Fired when the image is loaded. Another thread has already decoded it, so drawing it for the first time doesn't decode it. The exception is when many images loaded since haven't been drawn either: decoded images waiting to be drawn count in [`window.cacheBudget`](window.md#cachebudget).

```js
var img = new Image();
img.addEventListener("load", function() {
    console.log("Image loaded ! ");
});
img.src = "http://www.example.com/image.png";
```
