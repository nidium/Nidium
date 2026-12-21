---
title: Canvas
description: "What an application shows is a tree of canvases"
group: Canvas
---

# Canvas

What an application shows is a tree of canvases. A canvas is laid out by flexbox, gets mouse events, and shows what its context draws.

An application with the DOM uses `<canvas>` elements. One without it (`<application dom="none">`) has `document.canvas`, which fills the window: the canvases added to it are displayed.

```js
// Create a new 200x100 canvas (logical pixels)
var canvas = new Canvas(200, 100);

// Add it to the root hierarchy
document.canvas.add(canvas);

// Get its 2D context
var ctx= canvas.getContext("2d");

// Draw something into it
ctx.fillStyle = "blue";
ctx.fillRect(0, 0, 100, 100);
```

## Constructor

### new Canvas()

```ts
new Canvas(width?: number, height?: number)
new Canvas(options: CanvasOptions)

interface CanvasOptions {
  width?: number
  height?: number
  layout?: CanvasLayout | Canvas
}
```

Makes a canvas. It's displayed once it's in the tree of the window: see `add()`.

- `width`, `height`: In points. The layout gives the ones that are left out
- `options`: The same `width` and `height`, and `layout`: what `setLayout()` takes, given to the canvas as it's made. A layout is a whole style: it replaces `width` and `height`, so with a `layout` the size goes in it

```js
const canvas = new Canvas(200, 100);
const same = new Canvas({ width: 200, height: 100 });
const row = new Canvas({ layout: { flexDirection: "row", height: 52, paddingLeft: 16 } });

document.canvas.add(canvas);
```

## Properties

### alignContent

```ts
alignContent: "auto" | "flex-start" | "center" | "flex-end" | "stretch" | "baseline" | "space-between" | "space-around" | "space-evenly"
```

How the lines are aligned when there are several.

### alignItems

```ts
alignItems: "auto" | "flex-start" | "center" | "flex-end" | "stretch" | "baseline" | "space-between" | "space-around" | "space-evenly"
```

How the children are aligned across their line.

### alignSelf

```ts
alignSelf: "auto" | "flex-start" | "center" | "flex-end" | "stretch" | "baseline" | "space-between" | "space-around" | "space-evenly"
```

How the canvas is aligned in its parent, in place of the `alignItems` of the parent.

### allowNegativeScroll

```ts
allowNegativeScroll: boolean
```

Whether the canvas can be scrolled before its start.

### aspectRatio

```ts
aspectRatio: number | null
```

The width for a height of 1, at least 0.1. `null` unsets it.

### backgroundEffect

```ts
backgroundEffect: BackgroundEffect | null
```

What is drawn behind the canvas, whatever it draws itself (nothing included), or null.

See also: [`BackgroundEffect`](backgroundeffect.md)

### bottom

```ts
bottom: number | `${number}%` | undefined
```

The bottom of the canvas in its parent (see `position`).

### clientHeight

```ts
readonly clientHeight: number
```

The height of the canvas with its `coating`, on both sides.

```js
var canvas = new Canvas(100, 100); // create a 100x100 canvas
canvas.coating = 30; // add a coating (padding) of 30 outside the canvas
console.log(canvas.height) // ---> 100
console.log(canvas.clientHeight) // ---> 160 (30 coating top + 100 height + 30 coating bottom = 160)
```

### clientLeft

```ts
readonly clientLeft: number
```

The left of the canvas, with its `coating`.

### clientTop

```ts
readonly clientTop: number
```

The top of the canvas, with its `coating`.

### clientWidth

```ts
readonly clientWidth: number
```

The width of the canvas with its `coating`, on both sides.

```js
var canvas = new Canvas(100, 100); // create a 100x100 canvas
canvas.coating = 30; // add a coating (padding) of 30 outside the canvas
console.log(canvas.width) // ---> 100
console.log(canvas.clientWidth) // ---> 160 (30 coating left + 100 width + 30 coating right = 160)
```

### coating

```ts
coating: number
```

Room around the canvas where its context can draw, at negative coordinates too: a shadow that goes out of the canvas. Its size doesn't change.

```js
var canvas = new Canvas(100, 100);
canvas.coating = 100;
canvas.left = 300;
canvas.top = 300;

var ctx = canvas.getContext("2d");
ctx.fillStyle = "red";
ctx.fillRect(0, 0, canvas.width, canvas.height);

ctx.strokeStyle = "blue";
ctx.strokeRect(-100, -100, canvas.width+200, canvas.height+200);

document.canvas.add(canvas);
```

### columnGap

```ts
columnGap: number | `${number}%` | undefined
```

The room between the columns. See `Canvas.gap`.

### ctx

```ts
readonly ctx: CanvasRenderingContext2D | WebGLRenderingContext | WebGL2RenderingContext | GPUCanvasContext | null
```

The context `getContext()` made, or null.

### cursor

```ts
cursor: "default" | "text" | "pointer" | "grab" | "grabbing" | "crosshair" | "col-resize" | "row-resize" | "ew-resize" | "ns-resize" | "w-resize" | "e-resize" | "n-resize" | "s-resize" | "none"
```

The cursor shown when the mouse is over the canvas. A canvas without cursor has the one of its parent.

```js
canvas.cursor = "pointer";
```

### display

```ts
display: "flex" | "none"
```

`"none"` takes the canvas out of the layout, anything else puts it back.

### flexBasis

```ts
flexBasis: number | "auto"
```

The size of the canvas along its line before it grows or shrinks, or `"auto"`.

### flexDirection

```ts
flexDirection: "row" | "column" | "row-reverse" | "column-reverse"
```

The direction the children are laid out in.

```js
var bar = new Canvas(400, 40);
bar.flexDirection = "row";
bar.gap = 8;
bar.alignItems = "center";

var button = new Canvas(80, 24), field = new Canvas(undefined, 24);
field.flexGrow = 1; // takes what the button leaves
bar.add(field);
bar.add(button);
document.canvas.add(bar);
```

### flexGrow

```ts
flexGrow: number
```

The share of the free room of its line the canvas takes.

### flexShrink

```ts
flexShrink: number
```

The share of what is missing in its line the canvas gives up.

### flexWrap

```ts
flexWrap: "nowrap" | "wrap" | "wrap-reverse"
```

Whether the children go on several lines.

### gap

```ts
gap: number | `${number}%` | undefined
```

The room between the children, in points or as a percentage (`"10%"`). `undefined` unsets it.

### height

```ts
height: number | `${number}%` | undefined
```

The height of the canvas, in points or as a percentage of its parent. `undefined` leaves it to the layout.

```js
var canvas = new Canvas(100, 100);
canvas.height = 150;
```

### id

```ts
id: string | null
```

A name, for `document.getCanvasById()`.

### idx

```ts
readonly idx: number
```

A number no other canvas has.

See also: [`document.getCanvasByIdx()`](document.md#getcanvasbyidx)

### innerHeight

```ts
readonly innerHeight: number
```

The height of what the canvas contains: what can be scrolled.

### innerWidth

```ts
readonly innerWidth: number
```

The width of what the canvas contains: what can be scrolled.

### justifyContent

```ts
justifyContent: "flex-start" | "center" | "flex-end" | "space-between" | "space-around" | "space-evenly"
```

How the children share the room of their line.

### layoutHeight

```ts
readonly layoutHeight: number
```

The height the last layout gave to the canvas, in points. It isn't rounded, while `getDimensions()` is.

### layoutLeft

```ts
readonly layoutLeft: number
```

The left in the parent the last layout gave to the canvas, in points. It isn't rounded, while `getDimensions()` is.

### layoutTop

```ts
readonly layoutTop: number
```

The top in the parent the last layout gave to the canvas, in points. It isn't rounded, while `getDimensions()` is.

### layoutWidth

```ts
readonly layoutWidth: number
```

The width the last layout gave to the canvas, in points. It isn't rounded, while `getDimensions()` is.

### left

```ts
left: number | `${number}%` | undefined
```

The left of the canvas: in the flow of its parent it's an offset, out of it, where the canvas is (see `position`).

```js
var canvas = new Canvas(200, 400);
var ctx = canvas.getContext("2d");
document.canvas.add(canvas);
ctx.fillStyle = "red";
ctx.fillRect(0, 0, 100, 100);
canvas.left = 100;
```

### marginBottom

```ts
marginBottom: number | `${number}%` | undefined
```

Room under the canvas.

### marginLeft

```ts
marginLeft: number | `${number}%` | undefined
```

Room on the left of the canvas.

### marginRight

```ts
marginRight: number | `${number}%` | undefined
```

Room on the right of the canvas.

### marginTop

```ts
marginTop: number | `${number}%` | undefined
```

Room above the canvas.

### maxHeight

```ts
maxHeight: number | `${number}%` | undefined
```

The biggest height the layout can give.

### maxWidth

```ts
maxWidth: number | `${number}%` | undefined
```

The biggest width the layout can give.

### minHeight

```ts
minHeight: number | `${number}%` | undefined
```

The smallest height the layout can give.

### minWidth

```ts
minWidth: number | `${number}%` | undefined
```

The smallest width the layout can give.

### opacity

```ts
opacity: number
```

From 0 to 1, multiplied by the one of the parents. At 0 the canvas and its children aren't drawn and get no events.

### overflow

```ts
overflow: boolean
```

`false` clips the children to the canvas.

```js
var canvas = new Canvas(100, 100);
document.canvas.add(canvas);
var canvas2 = new Canvas(50, 50);
canvas.add(canvas2);
canvas2.left = 50;
canvas2.top = -10;
canvas.overflow = false;
```

### ownSurface

```ts
ownSurface: boolean
```

Whether the 2D context of the canvas has a surface of its own.

A canvas keeps what is drawn on it in a surface, a texture in the memory of the GPU: it can be drawn bit by bit, read, and it's displayed at each frame without being drawn again.

A context made with `record: true` (see `getContext()`) has no surface: what is drawn is recorded, and drawn on the window at each frame. It uses no texture and drawing on it is cheap, which suits a canvas that is cleared and drawn again as a whole when it changes (the boxes of the standard DOM do that). A record that is expensive to draw (paths, shadows) and doesn't change is kept as an image until it does, or until the canvas isn't displayed anymore; it's drawn again from the record, without a `paint` event, when the canvas shows again.

Such a canvas gets a surface, for good, when it needs its pixels: `getImageData()`, `putImageData()`, `clearRect()` of a part of it, a `globalCompositeOperation` other than `source-over`, a shader, or when it's drawn frame after frame without being cleared. Reading the property tells if the canvas has one.

The property can be set too, which is the older way to ask for a context that records: `false` before the context is made is what `record: true` says (the option, when it's given, is the one that counts). Set to `true` on a context that records, it gives it a surface; a surface is never taken back.

```js
var canvas = new Canvas(200, 100);
document.canvas.add(canvas);

var ctx = canvas.getContext("2d", { record: true });
function draw(color) {
    canvas.clear();
    ctx.fillStyle = color;
    ctx.fillRect(0, 0, 200, 100);
}
draw("red");
console.log(canvas.ownSurface); // false
ctx.getImageData(0, 0, 1, 1);
console.log(canvas.ownSurface); // true
```

### paddingBottom

```ts
paddingBottom: number | `${number}%` | undefined
```

Room between the bottom of the canvas and its children, in points or as a percentage (`"10%"`).

### paddingLeft

```ts
paddingLeft: number | `${number}%` | undefined
```

Room between the left of the canvas and its children, in points or as a percentage (`"10%"`).

### paddingRight

```ts
paddingRight: number | `${number}%` | undefined
```

Room between the right of the canvas and its children, in points or as a percentage (`"10%"`).

### paddingTop

```ts
paddingTop: number | `${number}%` | undefined
```

Room between the top of the canvas and its children, in points or as a percentage (`"10%"`).

### position

```ts
position: "default" | "relative" | "absolute" | "fixed"
```

Where the canvas is placed. This may be any of:

* `"relative"` Out of the flow: placed by `left` and `top` in its parent.
* `"absolute"` Out of the flow: placed by `left` and `top` in the window, whatever its parent is, and not clipped by its parents.
* `"fixed"` In the flow of its parent, but not moved when the parent scrolls.
* anything else: in the flow of its parent, as the flexbox properties say. It then reads `"default"`.

```js
var canvas = new Canvas(200, 400);
document.canvas.add(canvas);

canvas.position = "relative";
canvas.left = 100; // 100 points from the left of its parent
canvas.top = 50;

canvas.position = "absolute"; // the same, from the left of the window
```

### right

```ts
right: number | `${number}%` | undefined
```

The right of the canvas in its parent (see `position`).

### rowGap

```ts
rowGap: number | `${number}%` | undefined
```

The room between the lines. See `Canvas.gap`.

### scrollable

```ts
scrollable: boolean
```

Whether the wheel and the trackpad scroll what the canvas contains. Set `overflow` to `false` too.

```js
var c = new Canvas(200, 400);
c.overflow = false;
c.scrollableY = true;

var c2 = new Canvas(200, 1000);
c2.scrollable = false;

var ctx = c2.getContext("2d");
var grd = ctx.createLinearGradient(0,0,0,1000);
grd.addColorStop(0,"blue");
grd.addColorStop(1,"red");

ctx.fillStyle = grd;
ctx.fillRect(0, 0, 200, 1000);

c.add(c2);
document.canvas.add(c);
```

### scrollableX

```ts
scrollableX: boolean
```

The same as `scrollable`, sideways only.

### scrollableY

```ts
scrollableY: boolean
```

The same as `scrollable`, up and down only.

### scrollLeft

```ts
scrollLeft: number
```

How far the canvas is scrolled sideways, in points.

```js
var canvas = new Canvas(200, 400);
var ctx = canvas.getContext("2d");
document.canvas.add(canvas)
ctx.fillStyle = "red";
ctx.fillRect(0, 0, 100, 100);
canvas.left = 100;
document.canvas.scrollLeft = 10;
```

### scrollTop

```ts
scrollTop: number
```

How far the canvas is scrolled down, in points.

```js
var canvas = new Canvas(200, 400);
var ctx = canvas.getContext("2d");
document.canvas.add(canvas)
ctx.fillStyle = "red";
ctx.fillRect(0, 0, 100, 100);
canvas.top = 100;
document.canvas.scrollTop = 10;
```

### top

```ts
top: number | `${number}%` | undefined
```

The top of the canvas: in the flow of its parent it's an offset, out of it, where the canvas is (see `position`).

```js
var canvas = new Canvas(200, 400);
var ctx = canvas.getContext("2d");
document.canvas.add(canvas);
ctx.fillStyle = "red";
ctx.fillRect(0, 0, 100, 100);
canvas.top = 100;
```

### visible

```ts
visible: boolean
```

Whether the canvas is displayed, as `show()` and `hide()` say. It keeps its place in the layout.

### width

```ts
width: number | `${number}%` | undefined
```

The width of the canvas, in points or as a percentage of its parent. `undefined` leaves it to the layout.

```js
var canvas = new Canvas(100, 100);
canvas.width = 150;
```

### windowDrag

```ts
windowDrag: boolean | null
```

Whether a press of the mouse on the canvas moves the window, for a window without title bar. `null`: what its parent says.

See also: [`window.dragsWindowAt()`](window.md#dragswindowat)

## Methods

### add()

```ts
add(child: Canvas): void
```

Add a canvas onto another canvas.

If a canvas is already attached to a parent, it moves to the new one.

- `child`: Canvas instance to add to this instance.

```js
var canvas = new Canvas(200, 100);
document.canvas.add(canvas);

var canvas2 = new Canvas(10, 10);
canvas.add(canvas2);
```

### addSubCanvas()

```ts
addSubCanvas(canvas: Canvas): void
```

The same as `Canvas.add()`.

- `canvas`: The canvas to add

### bringToFront()

```ts
bringToFront(): boolean
```

Puts the canvas over the other children of its parent.

- Returns: false when the canvas already was in front of the others: nothing changed. A canvas that is moved has no geometry until the next layout

```js
var canvas = new Canvas(200, 100);
document.canvas.add(canvas);
var canvas2 = new Canvas(10, 10);
document.canvas.add(canvas2);
canvas.bringToFront();
```

### clear()

```ts
clear(): void
```

Clears a Canvas by making it transparent.

```js
var canvas = new Canvas(200, 400);
var ctx = canvas.getContext("2d");
ctx.fillStyle = "red";
ctx.fillRect(10, 10, 100,100);
canvas.clear();
```

### getChildren()

```ts
getChildren(): Canvas[]
```

Find all the children of a canvas object.

Returns an array of children, from the lowest z-index to the highest z-index.
If the canvas does not have any children, it returns an empty array.

```js
var canvas1 = new Canvas(200, 400);
var canvas2 = new Canvas(200, 400);
var canvas3 = new Canvas(200, 400);
document.canvas.add(canvas1);
document.canvas.add(canvas2);
document.canvas.add(canvas3);
var list = document.canvas.getChildren(); // returns [canvas1, canvas2, canvas3]
canvas2.bringToFront(); // brings canvas2 to the front of the display list.
var list = document.canvas.getChildren(); // returns [canvas1, canvas3, canvas2]
```

### getContext()

```ts
getContext(type: "2d", options?: Canvas2DOptions): CanvasRenderingContext2D | null
getContext(type: "webgl", attributes?: WebGLContextAttributes & SurfaceOptions): WebGLRenderingContext | null
getContext(type: "webgl2", attributes?: WebGLContextAttributes & SurfaceOptions): WebGL2RenderingContext | null
getContext(type: "webgpu", options?: SurfaceOptions): GPUCanvasContext | null

interface SurfaceOptions {
  surfaceSize?: { width: number, height: number }
}

interface Canvas2DOptions extends SurfaceOptions {
  record?: boolean
}
```

The context to draw with. It's made the first time, and is the same one after: a canvas has one context, and gives `null` for another type.

The options say how the context is made, so they are read the first time only: a canvas that has its context gives it back, whatever the options are.

- `type`: `2d`, `webgl`, `webgl2` or `webgpu`
- `record`: `true` for a 2D context that records what is drawn instead of drawing it in a surface: no texture, for a canvas that is drawn again as a whole when it changes (see `ownSurface`). `false` by default
- `surfaceSize`: The surface of the canvas has this many pixels, whatever its layout is, and is stretched to the size the canvas has when it's displayed, as the bitmap of a `<canvas>` of HTML. A unit of the context is then a pixel of the surface, whatever the display is (not a point, which is two pixels on a display with a ratio of 2). `setSurfaceSize()` gives it another size later. Such a canvas doesn't record. Throws when it isn't a `width` and a `height`
- `attributes`: For WebGL: `alpha`, `depth`, `stencil`, `antialias`, `premultipliedAlpha`, `preserveDrawingBuffer`
- Returns: the context or null

```js
var canvas = new Canvas(200, 100);
var context = canvas.getContext("2d");
context.fillStyle = "red";
context.fillRect(0, 0, 200, 100);

// Painted as a whole when it changes : a record, no texture
var label = new Canvas(120, 24);
var recorded = label.getContext("2d", { record: true });

// 20x10 pixels, stretched to the 200x100 points of the canvas
var bitmap = new Canvas(200, 100);
var pixels = bitmap.getContext("2d", { surfaceSize: { width: 20, height: 10 } });
pixels.fillRect(0, 0, 10, 10); // the left half
```

### getDimensions()

```ts
getDimensions(): {
  /** Width */
  width: number
  /** Height */
  height: number
  /** Left in the parent */
  left: number
  /** Top in the parent */
  top: number
  /** Left in the window */
  aleft: number
  /** Top in the window */
  atop: number
}
```

The size and the place the last layout gave to the canvas.

The layout is made once per frame: the values are `NaN` before the first one, and the ones of the last frame after a change.

### getFirstChild()

```ts
getFirstChild(): Canvas | null
```

Find the first child of a canvas object.

The first child is the direct child with the lowest z-index.

```js
var canvas = new Canvas(200, 100);
var child = canvas.getFirstChild();
```

### getLastChild()

```ts
getLastChild(): Canvas | null
```

Find the last child of a canvas object.
The last child is the direct child with the highest z-index.

```js
var canvas = new Canvas(200, 100);
var child = canvas.getLastChild();
```

### getNextSibling()

```ts
getNextSibling(): Canvas | null
```

Find the next sibling of a canvas object.

```js
var canvas1 = new Canvas(200, 100);
var canvas2 = new Canvas(200, 100);
var canvas3 = new Canvas(200, 100);
document.canvas.add(canvas1);
document.canvas.add(canvas2);
document.canvas.add(canvas3);
var next = canvas2.getNextSibling(); // returns canvas3
var nothing = canvas3.getNextSibling(); // returns null
```

### getParent()

```ts
getParent(): Canvas | null
```

Find the parent of a canvas object.

If the canvas has no parent, null is returned.

```js
var canvas = new Canvas(200, 100);
var parent = canvas.getParent();
```

### getPrevSibling()

```ts
getPrevSibling(): Canvas | null
```

Find the previous sibling of a canvas object.

```js
var canvas1 = new Canvas(200, 100);
var canvas2 = new Canvas(200, 100);
var canvas3 = new Canvas(200, 100);
document.canvas.add(canvas1);
document.canvas.add(canvas2);
document.canvas.add(canvas3);
var prev = canvas2.getPrevSibling(); // returns canvas1
var nothing = canvas1.getPrevSibling(); // returns null
```

### getVisibleRect()

```ts
getVisibleRect(): {
  /** Left */
  left: number
  /** Top */
  top: number
  /** Width */
  width: number
  /** Height */
  height: number
}
```

The part of the canvas that isn't clipped by its parents, in the window, as the last layout placed it. Its size is 0 when nothing of it is visible.

### hide()

```ts
hide(): void
```

Hides a canvas and all its children.

```js
var canvas = new Canvas(200, 100);
document.canvas.add(canvas);
var ctx = canvas.getContext("2d");
ctx.fillStyle = "blue";
ctx.fillRect(0, 0, 100, 100);
let showIt = true;
setInterval(function(canv) {
    if (showIt) {
        canv.show();
    } else {
        canv.hide();
    }
    showIt = ! showIt;
}, 250, canvas);
```

### insertAfter()

```ts
insertAfter(insert: Canvas, reference: Canvas): void
```

Insert a canvas after another canvas.

- `insert`: Canvas instance to insert
- `reference`: Canvas instance reference

### insertBefore()

```ts
insertBefore(insert: Canvas, reference: Canvas): void
```

Insert a canvas before another canvas.

- `insert`: Canvas instance to insert
- `reference`: Canvas instance reference

### removeFromParent()

```ts
removeFromParent(): void
```

Takes the canvas, with its children, out of its parent.

```js
var canvas = new Canvas(200, 100);
canvas.removeFromParent();
```

### requestPaint()

```ts
requestPaint(): void
```

Asks for a `paint` event before the canvas is next drawn.

A canvas that isn't displayed gets it once it is: an animation that asks for its next step from its `paint` listener stops by itself when the canvas is hidden.

```js
var canvas = new Canvas(100, 100);
var ctx = canvas.getContext("2d", { record: true }), color = "red";

canvas.addEventListener("paint", function() {
    canvas.clear();
    ctx.fillStyle = color;
    ctx.fillRect(0, 0, 100, 100);
});
document.canvas.add(canvas);

color = "blue";
canvas.requestPaint();
```

### sendToBack()

```ts
sendToBack(): boolean
```

Puts the canvas under the other children of its parent.

- Returns: false when the canvas already was behind the others: nothing changed

```js
var canvas = new Canvas(200, 100);
document.canvas.add(canvas);

var canvas2 = new Canvas(10, 10);
document.canvas.add(canvas2);

canvas2.sendToBack();
```

### setBox()

```ts
setBox(style: BoxStyle | null, paragraph?: Paragraph): void
```

The canvas is a box of CSS: it paints a style, and a text inside its paddings and its borders (the ones of its layout), each time it has to. It has no 2D context and no `paint` event.

The `coating` of the canvas becomes what the shadows and the outline of the style need. Call `requestPaint()` when the content of the paragraph changed (and `setMeasure()` if the canvas is sized by it). A canvas that has a context, or a surface with its own size, can't be a box: an error is thrown.

- `style`: The style, or null for a text alone. With neither, the canvas isn't a box anymore

```js
var label = new Paragraph();
var button = new Canvas();

label.begin(new TextStyle({size: 14, color: "#ffffff"}));
label.text("Save");

button.setLayout({alignSelf: "flex-start", paddingLeft: 12, paddingRight: 12, paddingTop: 6, paddingBottom: 6});
button.setMeasure(label);
button.setBox(new BoxStyle({background: "#0a66e4", radius: 6}), label);
document.canvas.add(button);
```

See also: [`BoxStyle`](boxstyle.md), [`Paragraph`](paragraph.md)

### setContext()

```ts
setContext(obj: CanvasRenderingContext2D): void
```

Sets the canvas context.

- `obj`: Context object

### setCoordinates()

```ts
setCoordinates(left: number, top: number): void
```

Sets a canvas object at a certain position.

The behavior depends on the `Canvas.position` type.

```js
var canvas = new Canvas(200, 400);
canvas.position = 'absolute';
canvas.setCoordinates(30, 50);
//alternative way
canvas.left = 30;
canvas.top = 50;
```

### setLayout()

```ts
setLayout(style: CanvasLayout | Canvas): void

interface CanvasLayout {
  position?: "static" | "relative" | "sticky" | "absolute" | "fixed"
  display?: "flex" | "none" | "contents"
  boxSizing?: "border-box" | "content-box"
  overflow?: "visible" | "hidden" | "scroll"
  flexDirection?: "row" | "column" | "row-reverse" | "column-reverse"
  flexWrap?: "nowrap" | "wrap" | "wrap-reverse"
  justifyContent?: string
  alignItems?: string
  alignSelf?: string
  alignContent?: string
  flexGrow?: number
  flexShrink?: number
  aspectRatio?: number
  /** `flexBasis`, the sizes, `rowGap`, `columnGap`, `top`... `margin*`, `padding*`, `border*Width` */
  [length: string]: number | string | null | undefined
}
```

Gives the canvas a whole layout, with the names and the meanings of CSS.

Every property is set: one that isn't given goes back to its initial value. Don't mix it with the layout properties of the canvas (`Canvas.flexDirection`...).

- `style`: `position`, `display`, `boxSizing`, `overflow`, the properties of flexbox, the sizes, `top`, `right`, `bottom`, `left`, `margin*`, `padding*` and `border*Width`. Or another canvas, whose layout is copied

```js
canvas.setLayout({ flexDirection: "row", width: "100%", paddingLeft: 12, marginTop: "auto" });
other.setLayout(canvas); // the same one
```

### setLayoutLength()

```ts
setLayoutLength(which: number, value: number | `${number}%` | "auto" | null): void
```

Changes one length of a layout given by `setLayout()`, which costs much less than giving it again: for animations.

- `which`: 0 `top`, 1 `right`, 2 `bottom`, 3 `left`, 4 `width`, 5 `height`, 6 `minWidth`, 7 `minHeight`, 8 `maxWidth`, 9 `maxHeight`
- `value`: As in `setLayout()`

### setLayoutPosition()

```ts
setLayoutPosition(left: number, top: number): void
```

Changes `left` and `top` of a layout given by `setLayout()`: for animations.

### setMeasure()

```ts
setMeasure(paragraph: Paragraph): void
```

The size of the canvas comes from a paragraph: the layout gives it the width it would give any canvas, and asks the paragraph for the height of its lines at that width. A canvas that isn't stretched is as wide as the text.

The canvas can't have children. Call it again when the content of the paragraph changes, and draw the paragraph in the `paint` event of the canvas.

- `paragraph`: The paragraph, or null for a canvas that has its own size again

```js
var p = new Paragraph();
var canvas = new Canvas();

p.begin(new TextStyle({size: 16}), {});
p.text("A text that is as high as the lines it needs");
canvas.setMeasure(p);
canvas.addEventListener("paint", function() {
    var ctx = canvas.getContext("2d");

    canvas.clear();
    p.layout(canvas.getDimensions().width);
    ctx.drawParagraph(p, 0, 0);
});
document.canvas.add(canvas);
```

See also: [`Paragraph`](paragraph.md), [`CanvasRenderingContext2D.drawParagraph()`](canvasrenderingcontext2d.md#drawparagraph)

### setScale()

```ts
setScale(x_pos: number, y_pos: number): void
```

Scales a canvas.

> A leftover that isn't applied everywhere: draw with a transform instead.

### setSize()

```ts
setSize(width: number, height: number): void
```

Sets the width and the height.

```js
var canvas = new Canvas(200, 400);
var ctx = canvas.getContext("2d");
canvas.setSize(300, 300);
```

### setSurfaceSize()

```ts
setSurfaceSize(width: number, height: number): boolean
```

Gives the surface of the canvas another size of its own, in pixels.

A surface has its own size when its context was made with one (the `surfaceSize` of `getContext()`): the layout doesn't change it, it's stretched to the size the canvas has when it's displayed, and a unit of the context is a pixel of it. This changes that size: what a 2D context drew is kept, in pixels, and a WebGL context gets another drawing buffer, empty.

Called before the first `getContext()`, it does what `surfaceSize` does: the older way, which the option replaces when it's given.

- `width`: Width in pixels
- `height`: Height in pixels
- Returns: false for a canvas whose context was made without a surface size (nothing changes)

```js
var canvas = new Canvas(200, 100);
var ctx = canvas.getContext("2d", { surfaceSize: { width: 20, height: 10 } });
// The left half of the canvas : 100x100 points on screen
ctx.fillRect(0, 0, 10, 10);

// Twice the pixels, in the same place
canvas.setSurfaceSize(40, 20);
```

### setZoom()

```ts
setZoom(factor: number): void
```

Zooms a canvas by a magnifying factor.

The content of the canvas is not redrawn (unlike a `Canvas.setScale`).

> A leftover that isn't applied everywhere: draw with a transform instead.

- `factor`: Zoom factor

```js
var canvas = new Canvas(200, 400);
canvas.setZoom(2);
```

### show()

```ts
show(): void
```

Show a previously hidden canvas.

```js
var canvas = new Canvas(200, 100);
document.canvas.add(canvas);
var ctx = canvas.getContext("2d");
ctx.fillStyle = "blue";
ctx.fillRect(0, 0, 100, 100);
let showIt = true;
setInterval(function(canv) {
    if (showIt) {
        canv.show();
    } else {
        canv.hide();
    }
    showIt = ! showIt;
}, 250, canvas);
```

### toDataURL()

```ts
toDataURL(): string
```

What the canvas has, as a PNG in a `data:` URL.

A canvas with a 2D context gives its surface, one with a WebGL context its drawing buffer (which is empty after a frame when `preserveDrawingBuffer` is false). The picture has the pixels of the surface: twice the size of the canvas on a display with a ratio of 2, unless the canvas has a surface size of its own (the `surfaceSize` of `getContext()`).
A canvas without context, or with a WebGPU one, has nothing to read: the result is `"data:,"`.

```js
var canvas = new Canvas(200, 100);
var ctx = canvas.getContext("2d");
ctx.fillStyle = "red";
ctx.fillRect(0, 0, 100, 100);
var url = canvas.toDataURL();
console.log(url.slice(0, 22)); // data:image/png;base64,
```

See also: [`Image.src`](image.md#src)

## Events

### change

```ts
addEventListener("change", (obj: {
  /** Name of the property being changed */
  property: "contentWidth" | "contentHeight"
  /** Its new value, in points */
  value: number
}) => void)
```

Event fired when the size of what the canvas contains changes: `innerWidth` (`"contentWidth"`) or `innerHeight` (`"contentHeight"`). For the size of the canvas itself, see `resize`.

### contextlost

```ts
addEventListener("contextlost", () => void)
```

Event fired when the 2D context of the canvas lost its surface: a canvas with a surface that wasn't displayed for a few frames (scrolled out, hidden) gives it to the next canvas of the same size that needs one, when it's painted by a `paint` listener (a canvas drawn outside one keeps its surface, and never gets this event). Its context is gone: `getContext()` makes a new one, and the canvas gets `load` and `paint` again when it's displayed. A context that records (`getContext("2d", { record: true })`) never loses anything.

```js
const row = new Canvas({ layout: { height: 40 } });
let ctx = null;

row.addEventListener("paint", () => {
    ctx = ctx || row.getContext("2d");
    ctx.fillStyle = "#eee";
    ctx.fillRect(0, 0, row.layoutWidth, 40);
});
// Its surface went to another row : a new context at the next paint
row.addEventListener("contextlost", () => { ctx = null; });
```

### dblclick

```ts
addEventListener("dblclick", (event: {
  /** Horizontal cursor position */
  x: number
  /** Vertical cursor position */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** Horizontal cursor position relative to the canvas */
  layerX: number
  /** Vertical cursor position relative to the canvas */
  layerY: number
  /** Shift is held */
  shiftKey: boolean
  /** Control is held */
  ctrlKey: boolean
  /** Alt (Option) is held */
  altKey: boolean
  /** Meta (Command, Windows) is held */
  metaKey: boolean
  /** `Canvas` where the event is taking place */
  target: Canvas
  /** ID of the button pressed */
  which: number
}) => void)
```

Event fired when the mouse is clicked twice over the canvas.

### drag

```ts
addEventListener("drag", (event: {
  /** Horizontal cursor position */
  x: number
  /** Vertical cursor position */
  y: number
  /** How far the mouse moved horizontally */
  xrel: number
  /** How far the mouse moved vertically */
  yrel: number
  /** The canvas under the mouse */
  target: Canvas
  /** The canvas that is dragged */
  source: Canvas
}) => void)
```

Event fired on the canvas the button was pressed on, while the mouse moves with the button held. It also has the other fields of `mousemove` (`layerX`, `shiftKey`...).

### dragend

```ts
addEventListener("dragend", (event: {
  /** Horizontal cursor position */
  x: number
  /** Vertical cursor position */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** Horizontal cursor position relative to the canvas */
  layerX: number
  /** Vertical cursor position relative to the canvas */
  layerY: number
  /** Shift is held */
  shiftKey: boolean
  /** Control is held */
  ctrlKey: boolean
  /** Alt (Option) is held */
  altKey: boolean
  /** Meta (Command, Windows) is held */
  metaKey: boolean
  /** `Canvas` where the event is taking place */
  target: Canvas
  /** Source canvas for this event */
  source: Canvas
}) => void)
```

Event fired when the user has finished dragging a canvas.

### dragover

```ts
addEventListener("dragover", (event: {
  /** Horizontal cursor position */
  x: number
  /** Vertical cursor position */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** Horizontal cursor position relative to the canvas that is dragged (`source`) */
  layerX: number
  /** Vertical cursor position relative to the canvas that is dragged (`source`) */
  layerY: number
  /** Shift is held */
  shiftKey: boolean
  /** Control is held */
  ctrlKey: boolean
  /** Alt (Option) is held */
  altKey: boolean
  /** Meta (Command, Windows) is held */
  metaKey: boolean
  /** Source canvas for this event */
  source: Canvas
  /** Target canvas for this event */
  target: Canvas
  /** How far the mouse moved horizontally */
  xrel: number
  /** How far the mouse moved vertically */
  yrel: number
}) => void)
```

Event fired when a canvas is being dragged over a target canvas.
 This event is fired on the targeted canvas.

### dragstart

```ts
addEventListener("dragstart", (event: {
  /** Horizontal cursor position */
  x: number
  /** Vertical cursor position */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** Horizontal cursor position relative to the canvas */
  layerX: number
  /** Vertical cursor position relative to the canvas */
  layerY: number
  /** Shift is held */
  shiftKey: boolean
  /** Control is held */
  ctrlKey: boolean
  /** Alt (Option) is held */
  altKey: boolean
  /** Meta (Command, Windows) is held */
  metaKey: boolean
  /** `Canvas` where the event is taking place */
  target: Canvas
  /** Source canvas for this event */
  source: Canvas
}) => void)
```

Event fired when the user starts to drag a canvas.

### drop

```ts
addEventListener("drop", (event: {
  /** Horizontal cursor position */
  x: number
  /** Vertical cursor position */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** Horizontal cursor position relative to the canvas */
  layerX: number
  /** Vertical cursor position relative to the canvas */
  layerY: number
  /** Shift is held */
  shiftKey: boolean
  /** Control is held */
  ctrlKey: boolean
  /** Alt (Option) is held */
  altKey: boolean
  /** Meta (Command, Windows) is held */
  metaKey: boolean
  /** Source canvas for this event */
  source: Canvas
  /** Target canvas for this event */
  target: Canvas
}) => void)
```

Event fired on a canvas when another one is dropped on it.

### load

```ts
addEventListener("load", () => void)
```

Event fired the first time the canvas is displayed.

### mount

```ts
addEventListener("mount", () => void)
```

Event fired when the canvas is put at the end of a parent (`add()`, `addToRootCanvas()`...), or moved by `bringToFront()` or `sendToBack()`. Inserting it between two siblings doesn't fire it.

### mousedown

```ts
addEventListener("mousedown", (event: {
  /** Horizontal cursor position */
  x: number
  /** Vertical cursor position */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** Horizontal cursor position relative to the canvas */
  layerX: number
  /** Vertical cursor position relative to the canvas */
  layerY: number
  /** Shift is held */
  shiftKey: boolean
  /** Control is held */
  ctrlKey: boolean
  /** Alt (Option) is held */
  altKey: boolean
  /** Meta (Command, Windows) is held */
  metaKey: boolean
  /** `Canvas` where the event is taking place */
  target: Canvas
  /** The button: 1 left, 2 middle, 3 right */
  which: number
  /** True when a finger made it, not the mouse */
  touch?: boolean
  /** True when the system took the press back */
  cancelled?: boolean
}) => void)
```

Event fired when a button of the mouse is pressed over the canvas.

### mousemove

```ts
addEventListener("mousemove", (event: {
  /** Horizontal cursor position */
  x: number
  /** Vertical cursor position */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** Horizontal cursor position relative to the canvas */
  layerX: number
  /** Vertical cursor position relative to the canvas */
  layerY: number
  /** Shift is held */
  shiftKey: boolean
  /** Control is held */
  ctrlKey: boolean
  /** Alt (Option) is held */
  altKey: boolean
  /** Meta (Command, Windows) is held */
  metaKey: boolean
  /** `Canvas` where the event is taking place */
  target: Canvas
  /** Relative value of `x` compared to the previous event */
  xrel: number
  /** Relative value of `y` compared to the previous event */
  yrel: number
}) => void)
```

Event fired when the mouse moves over the canvas.

### mouseup

```ts
addEventListener("mouseup", (event: {
  /** Horizontal cursor position */
  x: number
  /** Vertical cursor position */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** Horizontal cursor position relative to the canvas */
  layerX: number
  /** Vertical cursor position relative to the canvas */
  layerY: number
  /** Shift is held */
  shiftKey: boolean
  /** Control is held */
  ctrlKey: boolean
  /** Alt (Option) is held */
  altKey: boolean
  /** Meta (Command, Windows) is held */
  metaKey: boolean
  /** `Canvas` where the event is taking place */
  target: Canvas
  /** The button: 1 left, 2 middle, 3 right */
  which: number
  /** True when a finger made it, not the mouse */
  touch?: boolean
  /** True when the system took the press back */
  cancelled?: boolean
}) => void)
```

Event fired when a button of the mouse is released over the canvas.

### mousewheel

```ts
addEventListener("mousewheel", (event: {
  /** Horizontal cursor position */
  x: number
  /** Vertical cursor position */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** Horizontal cursor position relative to the canvas */
  layerX: number
  /** Vertical cursor position relative to the canvas */
  layerY: number
  /** Shift is held */
  shiftKey: boolean
  /** Control is held */
  ctrlKey: boolean
  /** Alt (Option) is held */
  altKey: boolean
  /** Meta (Command, Windows) is held */
  metaKey: boolean
  /** `Canvas` where the event is taking place */
  target: Canvas
  /** How far to scroll horizontally, in points: it may have decimals */
  xrel: number
  /** How far to scroll vertically, in points: it may have decimals */
  yrel: number
}) => void)
```

Event fired when the mouse wheel is activated onto a canvas.

### paint

```ts
addEventListener("paint", () => void)
```

Event fired during a frame, before the canvas is drawn, when it has to be painted: the first time it's displayed, after its size changed, after `requestPaint()`, and when it's displayed again after `contextlost`.

### resize

```ts
addEventListener("resize", () => void)
```

Event fired when the layout gave another size to the canvas.

### webglcontextlost

```ts
addEventListener("webglcontextlost" | "webglcontextrestored", (event: any) => void)
```

The WebGL context of the canvas was lost, or is back. Call `preventDefault()` on the first one, or it can't come back. See [Lost contexts](../guide/graphics/webgl.md#lost-contexts).

### scroll

```ts
addEventListener("scroll", (event: {
  /** Horizontal position of the mouse */
  x: number
  /** Vertical position of the mouse */
  y: number
  /** Horizontal distance */
  relX: number
  /** Vertical distance */
  relY: number
  /** Horizontal speed */
  velocityX: number
  /** Vertical speed */
  velocityY: number
  /** 0 the gesture starts, 1 it moves, 2 it ends */
  state: number
}) => void)
```

Event fired before a canvas that is scrollable is scrolled by the wheel or the trackpad. `preventDefault()` cancels the scroll. `velocityX` and `velocityY` are always 0 for a wheel or a trackpad.

## Internal

### \_\_fixed

```ts
readonly __fixed: boolean
```

Whether there is a fixed ancestor.

### \_\_left

```ts
readonly __left: number
```

Get the calculated value for the left property of the canvas.

### \_\_outofbound

```ts
readonly __outofbound: boolean
```

Whether the canvas is out of bounds.

### \_\_top

```ts
readonly __top: number
```

Get the calculated value for the top property of the canvas.

### \_\_visible

```ts
readonly __visible: boolean
```

Whether the canvas will be displayed.
