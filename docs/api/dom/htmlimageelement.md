---
title: HTMLImageElement
description: "An <img> element, which displays an image."
---

# HTMLImageElement

An `<img>` element, which displays an image. Its box has the size of the image, unless CSS or its attributes set another size. `object-fit` and `object-position` control how the image is placed in the box.

```js
const photo = new Image();
photo.src = "photos/beach.jpg";
photo.addEventListener("load", () => gallery.append(photo));
```

## Constructor

### new Image()

```ts
new Image(width?: number, height?: number)
```

The same as `document.createElement("img")`, with an optional size.

## Picture

### src

```ts
src: string
```

The URL of the image: a file of the application, `http:`, `https:` or `data:`. Each URL is loaded once, and shared by everything that shows it.

### decode()

```ts
decode(): Promise<void>
```

Returns a promise resolved once the image is loaded, and rejected if it can't be loaded.

### complete

```ts
readonly complete: boolean
```

True if nothing is being loaded.

### naturalWidth

```ts
readonly naturalWidth: number
readonly naturalHeight: number
```

The size of the image, 0 until it's loaded.

### width

```ts
width: number
height: number
```

The values of the attributes, or the size of the image without them. This isn't the size of the box.

### currentSrc

```ts
readonly currentSrc: string
```

The URL of the displayed image.

### alt

```ts
alt: string
```

The description of the image. It isn't shown when the image is missing.

## Attributes without effect

### srcset

```ts
srcset: string
sizes: string
loading: string
decoding: string
crossOrigin: string | null
name: string
useMap: string
isMap: boolean
```

Kept as attributes: only `src` is read, and it's loaded at once.

## Events

### load

```ts
addEventListener("load" | "error", (event: Event) => void)
```

Fired when the image is loaded, or can't be loaded (`error`).
