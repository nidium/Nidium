---
title: HTMLImageElement
description: "A picture: <img>."
---

# HTMLImageElement

A picture: `<img>`. Its box has the size of the picture, unless CSS or its attributes say another one. `object-fit` and `object-position` say how the picture is placed in it.

```js
const photo = new Image();
photo.src = "photos/beach.jpg";
photo.onload = () => gallery.append(photo);
```

## Constructor

### new Image()

```ts
new Image(width?: number, height?: number)
```

The same as `document.createElement("img")`, with its size.

## Picture

### src

```ts
src: string
```

Its URL: a file of the application, `http:`, `https:` or `data:`. Each URL is loaded once, and shared by what shows it.

### decode()

```ts
decode(): Promise<void>
```

Resolved once the picture is loaded, rejected when it can't be.

### complete

```ts
readonly complete: boolean
```

True when nothing is being loaded.

### naturalWidth

```ts
readonly naturalWidth: number
readonly naturalHeight: number
```

The size of the picture, 0 until it's loaded.

### width

```ts
width: number
height: number
```

Its attributes, or the size of the picture without them. Not the size of its box.

### currentSrc

```ts
readonly currentSrc: string
```

The URL that is displayed.

### alt

```ts
alt: string
```

Its description. Not shown when the picture is missing.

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

The picture is loaded, or can't be (`error`).
