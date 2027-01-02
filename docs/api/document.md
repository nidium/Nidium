---
title: document
description: "Fonts, the clipboard and what the window shows"
group: Window
---

# document

Fonts, the clipboard and what the window shows. In an application with the DOM, `document` is also a standard [`Document`](dom/document.md), and has everything here except `canvas`.

## Properties

### canvas

```ts
readonly canvas: Canvas
```

The root canvas. It fills the window and follows its size: add your own canvases to it. Only in an application without the DOM (`<application dom="none">`).

It has no size of its own, so `width` and `height` are `undefined`: they are the size that was set on a canvas, as `width: auto` is in CSS, and this one takes the size of the window from its four edges. Read the size it was given from the window, or from `clientWidth` and `clientHeight` once a frame has run.

```js
document.canvas.add(new Canvas(200, 100));

console.log(document.canvas.width); // ---> undefined, it has no size of its own
console.log(window.innerWidth); // ---> the width it fills
```

See also: [`Canvas`](canvas.md), [`Canvas.add()`](canvas.md#add)

## Methods

### addToRootCanvas()

```ts
addToRootCanvas(canvas: Canvas): void
```

Adds a canvas to the window.

Keep a reference to it: a canvas in the window that nothing refers to is collected, and disappears.

See also: [`Canvas.add()`](canvas.md#add)

### getCanvasById()

```ts
getCanvasById(id: string): Canvas | null
```

Finds a canvas by its `id`.

- `id`: The `id` of the canvas
- Returns: the canvas or null

### getCanvasByIdx()

```ts
getCanvasByIdx(idx: number): Canvas | null
```

Finds a canvas by its `idx`.

- Returns: the canvas or null

See also: [`Canvas.idx`](canvas.md#idx)

### getFrameStats()

```ts
getFrameStats(): {
  /** The frames that were run */
  frames: number
  /** The frames that went through the canvases: something may have changed, or had to be finished */
  walked: number
  /** The frames that drew the window */
  drawn: number
  /** The frames that only drew a part of the window */
  partial: number
  /** The pixels drawn by all the frames */
  pixels: number
  /** How many times the content behind a canvas was filtered for its `BackgroundEffect` */
  backdrops: number
  /** How many times something that moves was drawn in a texture, with everything in it */
  moving: number
  /** How many textures were made for the elements with `will-change: transform` */
  kept: number
  /** With `NIDIUM_VERIFY_REDRAW=1`: the frames whose result differed from a full redraw */
  mismatches: number
}
```

Returns the frame counts since the application started.

A frame runs when something may have changed (some JavaScript ran, an event arrived, a `requestAnimationFrame()` callback is waiting), but the window is only drawn if its content changed. `drawn` stays the same as long as the JavaScript that runs changes nothing visible.

On macOS and Windows, a frame only draws the parts of the window that changed. `partial` counts these frames, and `pixels` is the total drawn by all the frames, in device pixels.

### getPasteBuffer()

```ts
getPasteBuffer(): string | null
```

Returns the text in the system clipboard.

- Returns: the text, or null if there is none

### getScreenData()

```ts
getScreenData(): ImageData | null
```

Reads the pixels of the whole window, in display pixels: twice its size in points on a Retina display. Meant for tests.

- Returns: the pixels (RGBA), or null if the window can't be read

### loadFont()

```ts
loadFont(font: { file: string, name: string }): boolean
```

Loads a font file. You can then use it by its name, in `fontFamily`, a `TextStyle` or the CSS `font-family` property.

- `file`: Path of the font file
- `name`: The family name to register it under, in any case
- Returns: false if the file can't be read or isn't a font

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

Parses an NML string into a tree, the way nidium reads the `<layout>` of an application (it's XML). Nothing is displayed.

- `nml`: The markup
- Returns: the elements, each with its children

### reload()

```ts
reload(): void
```

Loads the application again, as Cmd+R (Ctrl+R on Windows and Linux) does. In a document of the DOM, `location.reload()` does the same.

### run()

```ts
run(location: string): void
```

Stops the application and starts another one from its NML file.

- `location`: The NML file

### setPasteBuffer()

```ts
setPasteBuffer(content: string): void
```

Puts text in the system clipboard.

- `content`: The text

### showFPS()

```ts
showFPS(show: boolean): void
```

Displays the number of frames per second.

- `show`: True to display it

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

Returns the content of the window as a PNG.

See also: [`Canvas.toDataURL()`](canvas.md#todataurl)
