---
title: Image
description: "Loads a picture, to draw it on a canvas or make a texture of it"
group: Window
---

# Image

Loads a picture, to draw it on a canvas or make a texture of it. In an application with the DOM, `Image` makes an `<img>` instead.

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

Height of the image in pixels.

### src

```ts
src: string | ArrayBuffer | File
```

Path to the image file, or its bytes.

An `ArrayBuffer` with the bytes of an image file (PNG, JPEG...) is decoded as the file would be: `load` or `error` comes later, as for a path.

A file of SVG is an image too. Its `width` and `height` are the ones the document gives (its `width` and `height` attributes, the size of its `viewBox` without them, 300 by 150 without anything), and `drawImage()` draws it again at the size asked: it stays sharp at any size.

### width

```ts
readonly width: number
```

Width of the image in pixels.

## Events

### error

```ts
addEventListener("error", (event: {
  /** Description of the error */
  error: string
}) => void)
```

Event fired when the image can't be loaded.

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

Event triggered when the image is loaded. The picture was decoded by another thread before it: drawing it the first time doesn't decode it (unless many pictures loaded since weren't drawn either: what waits decoded counts in [`window.cacheBudget`](window.md#cachebudget)).

```js
var img = new Image();
img.addEventListener("load", function() {
    console.log("Image loaded ! ");
});
img.src = "http://www.example.com/image.png";
```
