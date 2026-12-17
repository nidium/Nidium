---
title: Image
description: "Loads a picture, to draw it on a canvas or make a texture of it"
group: Window
products: [frontend]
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

Image loader.

## Properties

### height

```ts
readonly height: number
```

Height of the image in pixels.

See also: [`src`](#src), [`width`](#width)

### src

```ts
src: string
```

Path to the image file, or its bytes.

An `ArrayBuffer` with the bytes of an image file (PNG, JPEG...) is decoded as the file would be: `load` or `error` comes later, as for a path.

See also: [`width`](#width)

### width

```ts
readonly width: number
```

Width of the image in pixels.

See also: [`src`](#src)

## Events

### error

```ts
addEventListener("error", (event: {
  /** Description of the error */
  error: string
}) => void)
```

Event triggered when an error happen during the loading of the image.

```js
var img = new Image();
img.addEventListener("error", function() {
    console.log("Image loaded ! ");
});
img.src = "http://www.example.com/file_that_does_not_exist.png";
```

### load

```ts
addEventListener("load", () => void)
```

Event triggered when the image is loaded.

```js
var img = new Image();
img.addEventListener("load", function() {
    console.log("Image loaded ! ");
});
img.src = "http://www.example.com/image.png";
```
