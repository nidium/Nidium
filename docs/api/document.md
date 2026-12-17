---
title: document
description: "Document class"
group: Window
products: [frontend]
---

# document

Document class.

It is not possible to create an instance of this class. `global.document` is already available.

## Properties

### canvas

```ts
readonly canvas: Canvas
```

The root canvas: a canvas that fills the window and follows its size, to add others to. Only in an application without the DOM (`<application dom="none">`).

```js
document.canvas.add(new Canvas(200, 100));
```

See also: [`Canvas`](canvas.md), [`Canvas.add()`](canvas.md#add)

## Methods

### addToRootCanvas()

```ts
addToRootCanvas(canvas: Canvas): void
```

Adds a canvas to the window.

Keep a reference to it: a canvas of the window that nothing refers to is collected, and disappears.

See also: [`Canvas.add()`](canvas.md#add), [`canvas`](#canvas)

### getCanvasById()

```ts
getCanvasById(id: string): Canvas | null
```

Select an canvas element for further manipulation.

- `id`: Canvas identifier
- Returns: the selected element or null

See also: [`getScreenData()`](#getscreendata)

### getCanvasByIdx()

```ts
getCanvasByIdx(idx: number): Canvas | null
```

The canvas that has a number.

- Returns: the canvas or null

See also: [`Canvas.idx`](canvas.md#idx), [`getCanvasById()`](#getcanvasbyid)

### getFrameStats()

```ts
getFrameStats(): {
  /** The frames that were run */
  frames: number
  /** The ones of them that drew the window */
  drawn: number
  /** The ones of them that only drew a part of the window */
  partial: number
  /** The pixels drawn by all the frames */
  pixels: number
  /** How many times what is behind a canvas was filtered for its `BackgroundEffect` */
  backdrops: number
  /** With `NIDIUM_VERIFY_REDRAW=1`: the frames whose window wasn't the one a full redraw gives */
  mismatches: number
}
```

Counts the frames since the application started.

A frame is run when something may have changed (some JavaScript ran, an event arrived, a `requestAnimationFrame()` callback waits), but the window is only drawn if what it displays changed: `drawn` doesn't change while the JavaScript that runs changes nothing that is visible.

A frame that is drawn only draws the parts of the window that changed, when the platform can do it (macOS): `partial` counts these frames and `pixels` what all the frames drew, in device pixels.

See also: [`getScreenData()`](#getscreendata), [`showFPS()`](#showfps)

### getPasteBuffer()

```ts
getPasteBuffer(): string | null
```

The text of the clipboard of the system.

- Returns: the text, or null when there is none

See also: [`setPasteBuffer()`](#setpastebuffer)

### getScreenData()

```ts
getScreenData(element: Canvas): {
  /** The width */
  width: number
  /** The height */
  height: number
  /** The content */
  data: ArrayBuffer
}
```

Provides information about an canvas object.

- `element`: Canvas instance

See also: [`getCanvasById()`](#getcanvasbyid)

### loadFont()

```ts
loadFont(font: { file: string, name: string }): boolean
```

Load a certain font.

- `name`: Fontname or font filename

```js
document.loadFont({
    file: "private://assets/fonts/onesize.ttf",
    name: "OneSize"
});
```

```js
document.loadFont({
    file : "private://modules/fontawesome/fontawesome.ttf",
    name : "fontAwesome"
});
```

See also: [`parseNML()`](#parsenml)

### parseNML()

```ts
parseNML(nml: string): { type: string, attributes: object, children: object[] }[]
```

The tree of a string of NML, as nidium reads the `<layout>` of an application (it's XML). Nothing is displayed.

- `nml`: The markup
- Returns: the elements, each with its children

See also: [`run()`](#run)

### run()

```ts
run(location: string): void
```

Stops the application and starts the one of another NML file.

- `location`: The NML file

See also: [`showFPS()`](#showfps)

### setPasteBuffer()

```ts
setPasteBuffer(content: string): void
```

Puts a text in the clipboard of the system.

- `content`: PasteBuffer text

See also: [`getPasteBuffer()`](#getpastebuffer)

### showFPS()

```ts
showFPS(show?: boolean): void
```

Display the number of frames per second.

- `show`: Show it or hide it. Default: `false`

```js
var canvas = new Canvas(200, 100);
var ctx = canvas.getContext("2d");
document.showFPS(true);
```

See also: [`run()`](#run)

### toDataArray()

```ts
toDataArray(): {
  /** Width in pixels */
  width: number
  /** Height in pixels */
  height: number
  /** The bytes of the PNG */
  data: Uint8ClampedArray
}
```

What the window shows, as a PNG.

See also: [`getScreenData()`](#getscreendata), [`Canvas.toDataURL()`](canvas.md#todataurl)
