---
title: document
description: "What the document of nidium does: fonts, the clipboard, what the window shows"
group: Window
---

# document

What the document of nidium does. With the DOM, these functions are on `document` next to the ones of the [`Document`](dom/document.md) of the web, but for `canvas`.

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

See also: [`Canvas.add()`](canvas.md#add)

### getCanvasById()

```ts
getCanvasById(id: string): Canvas | null
```

Finds a canvas by its `id`.

- `id`: Canvas identifier
- Returns: the canvas or null

### getCanvasByIdx()

```ts
getCanvasByIdx(idx: number): Canvas | null
```

The canvas that has a number.

- Returns: the canvas or null

See also: [`Canvas.idx`](canvas.md#idx)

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

### getPasteBuffer()

```ts
getPasteBuffer(): string | null
```

The text of the clipboard of the system.

- Returns: the text, or null when there is none

### getScreenData()

```ts
getScreenData(): ImageData | null
```

Reads the pixels of the whole window, in pixels of the display: twice its size in points on a Retina display. It's meant for tests.

- Returns: the pixels (RGBA), or null when the window can't be read

### loadFont()

```ts
loadFont(font: { file: string, name: string }): boolean
```

Loads a font file. You can then use it by its name, in `fontFamily`, a `TextStyle` or the `font-family` of CSS.

- `file`: Path of the font file
- `name`: The family name to give it, in any case
- Returns: false when the file can't be read or isn't a font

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

### parseNML()

```ts
parseNML(nml: string): { type: string, attributes: object, children: object[] }[]
```

The tree of a string of NML, as nidium reads the `<layout>` of an application (it's XML). Nothing is displayed.

- `nml`: The markup
- Returns: the elements, each with its children

### run()

```ts
run(location: string): void
```

Stops the application and starts the one of another NML file.

- `location`: The NML file

### setPasteBuffer()

```ts
setPasteBuffer(content: string): void
```

Puts a text in the clipboard of the system.

- `content`: PasteBuffer text

### showFPS()

```ts
showFPS(show: boolean): void
```

Displays the number of frames per second.

- `show`: Whether it's shown

```js
var canvas = new Canvas(200, 100);
var ctx = canvas.getContext("2d");
document.showFPS(true);
```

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

See also: [`Canvas.toDataURL()`](canvas.md#todataurl)
