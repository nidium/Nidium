---
title: Canvas
description: "An application is displayed as a tree of canvases"
group: Canvas
---

# Canvas

An application is displayed as a tree of canvases. A canvas is laid out by flexbox, gets mouse events, and shows what its context draws.

An application with the DOM uses `<canvas>` elements. An application without it (`<application dom="none">`) has `document.canvas`, which fills the window: the canvases you add to it are displayed.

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

Creates a canvas. It's displayed once it's in the tree of the window: see `add()`.

- `width`, `height`: In points. If you leave one out, the layout sets it
- `options`: The same `width` and `height`, and `layout`, which takes the same value as `setLayout()` and applies it when the canvas is created. A layout is a complete style: it replaces `width` and `height`, so if you pass a `layout`, put the size in it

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

Alignment of the lines when there are several.

### alignItems

```ts
alignItems: "auto" | "flex-start" | "center" | "flex-end" | "stretch" | "baseline" | "space-between" | "space-around" | "space-evenly"
```

Alignment of the children across their line.

### alignSelf

```ts
alignSelf: "auto" | "flex-start" | "center" | "flex-end" | "stretch" | "baseline" | "space-between" | "space-around" | "space-evenly"
```

Alignment of the canvas in its parent. It overrides the `alignItems` of the parent.

### allowNegativeScroll

```ts
allowNegativeScroll: boolean
```

True if the canvas can be scrolled before its start.

### aspectRatio

```ts
aspectRatio: number | null
```

The width divided by the height, at least 0.1. `null` unsets it.

### backgroundEffect

```ts
backgroundEffect: BackgroundEffect | null
```

An effect drawn behind the canvas, or null. It shows even if the canvas draws nothing.

See also: [`BackgroundEffect`](backgroundeffect.md)

### bottom

```ts
bottom: number | `${number}%` | undefined
```

The bottom position of the canvas in its parent (see `position`).

### clientHeight

```ts
readonly clientHeight: number
```

The height of the canvas, plus its `coating` on both sides.

```js
var canvas = new Canvas(100, 100); // create a 100x100 canvas
canvas.coating = 30; // add a coating (padding) of 30 outside the canvas
console.log(canvas.height) // ---> 100
console.log(canvas.clientHeight) // ---> 160 (30 coating top + 100 height + 30 coating bottom = 160)
```

A canvas with a size of its own has this right away, as above. One that takes its size from the layout instead -- no `height` of its own, a percentage, or its edges, as `document.canvas` does -- reports `0` until the first layout has run; `layoutHeight` has what the last layout gave.

### clientLeft

```ts
readonly clientLeft: number
```

The left position of the canvas, including its `coating`.

### clientTop

```ts
readonly clientTop: number
```

The top position of the canvas, including its `coating`.

### clientWidth

```ts
readonly clientWidth: number
```

The width of the canvas, plus its `coating` on both sides.

```js
var canvas = new Canvas(100, 100); // create a 100x100 canvas
canvas.coating = 30; // add a coating (padding) of 30 outside the canvas
console.log(canvas.width) // ---> 100
console.log(canvas.clientWidth) // ---> 160 (30 coating left + 100 width + 30 coating right = 160)
```

A canvas with a size of its own has this right away, as above. One that takes its size from the layout instead -- no `width` of its own, a percentage, or its edges, as `document.canvas` does -- reports `0` until the first layout has run; `layoutWidth` has what the last layout gave.

### coating

```ts
coating: number
```

Extra room around the canvas that its context can draw in, for a shadow for example. The size of the canvas doesn't change. The room on the left and at the top has negative coordinates.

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

The room between columns. See `Canvas.gap`.

### ctx

```ts
readonly ctx: CanvasRenderingContext2D | WebGLRenderingContext | WebGL2RenderingContext | GPUCanvasContext | null
```

The context created by `getContext()`, or null.

### cursor

```ts
cursor: "default" | "text" | "pointer" | "grab" | "grabbing" | "crosshair" | "col-resize" | "row-resize" | "ew-resize" | "ns-resize" | "w-resize" | "e-resize" | "n-resize" | "s-resize" | "none"
```

The cursor shown when the mouse is over the canvas. A canvas without a cursor uses its parent's.

```js
canvas.cursor = "pointer";
```

### display

```ts
display: "flex" | "none"
```

`"none"` takes the canvas out of the layout. Any other value puts it back.

### flexBasis

```ts
flexBasis: number | "auto"
```

The size of the canvas along its line before it grows or shrinks, or `"auto"`.

### flexDirection

```ts
flexDirection: "row" | "column" | "row-reverse" | "column-reverse"
```

The direction in which the children are laid out.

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

How much of the free room in its line the canvas takes, relative to its siblings.

### flexShrink

```ts
flexShrink: number
```

How much the canvas shrinks, relative to its siblings, when its line is too long.

### flexWrap

```ts
flexWrap: "nowrap" | "wrap" | "wrap-reverse"
```

Controls if the children wrap onto several lines.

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

A name to find the canvas with `document.getCanvasById()`.

### idx

```ts
readonly idx: number
```

A number unique to this canvas.

See also: [`document.getCanvasByIdx()`](document.md#getcanvasbyidx)

### innerHeight

```ts
readonly innerHeight: number
```

The height of the canvas content, which is the height that can be scrolled.

### innerWidth

```ts
readonly innerWidth: number
```

The width of the canvas content, which is the width that can be scrolled.

### justifyContent

```ts
justifyContent: "flex-start" | "center" | "flex-end" | "space-between" | "space-around" | "space-evenly"
```

Distribution of the children along their line.

### layoutHeight

```ts
readonly layoutHeight: number
```

The height computed by the last layout, in points. It isn't rounded, while `getDimensions()` is.

### layoutLeft

```ts
readonly layoutLeft: number
```

The left position in the parent computed by the last layout, in points. It isn't rounded, while `getDimensions()` is.

### layoutTop

```ts
readonly layoutTop: number
```

The top position in the parent computed by the last layout, in points. It isn't rounded, while `getDimensions()` is.

### layoutWidth

```ts
readonly layoutWidth: number
```

The width computed by the last layout, in points. It isn't rounded, while `getDimensions()` is.

### left

```ts
left: number | `${number}%` | undefined
```

The left position of the canvas. In the flow of its parent, it's an offset. Out of the flow, it's where the canvas is placed (see `position`).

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

The maximum height the layout can set.

### maxWidth

```ts
maxWidth: number | `${number}%` | undefined
```

The maximum width the layout can set.

### minHeight

```ts
minHeight: number | `${number}%` | undefined
```

The minimum height the layout can set.

### minWidth

```ts
minWidth: number | `${number}%` | undefined
```

The minimum width the layout can set.

### opacity

```ts
opacity: number
```

From 0 to 1. It applies to the canvas and its children as one picture, so the canvas isn't seen through its children. At 0, the canvas and its children aren't drawn and get no events.

### originX

```ts
originX: number
```

The point that stays in place when the canvas is scaled or turned, as a part of its width: `0` is the left, `1` the right, `0.5` the middle (the default).

### originY

```ts
originY: number
```

The same for the height: `0` is the top, `1` the bottom, `0.5` the middle (the default).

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

### overscrollBehavior

```ts
overscrollBehavior: "auto" | "contain" | "none"
```

What a scrollable canvas does when a gesture reaches the end of its content. With `"auto"`, the default, the canvas around it scrolls, or it bounces when none can. With `"contain"` it bounces, and the canvas around it never scrolls. With `"none"` it does neither. A canvas with `allowNegativeScroll` doesn't bounce.

```js
var list = new Canvas(200, 300);
list.scrollableY = true;
list.overflow = false;
list.overscrollBehavior = "contain";
document.canvas.add(list);
```

### ownSurface

```ts
ownSurface: boolean
```

True if the 2D context of the canvas has its own surface.

A canvas keeps its drawing in a surface, a texture in GPU memory. You can draw on it bit by bit and read it, and it's displayed at each frame without being drawn again.

A context created with `record: true` (see `getContext()`) has no surface: the drawing is recorded, and drawn on the window at each frame. It uses no texture and drawing on it is cheap, which suits a canvas that is cleared and fully redrawn when it changes (the boxes of the standard DOM work this way). A record that is expensive to draw (paths, shadows) is kept as an image until it changes, or until the canvas is no longer displayed. When the canvas is displayed again, it's drawn from the record, without a `paint` event.

Such a canvas gets a permanent surface when it needs its pixels: `getImageData()`, `putImageData()`, `clearRect()` on a part of it, a `globalCompositeOperation` other than `source-over`, a shader, or drawing frame after frame without clearing. Read the property to check if the canvas has one.

You can also set the property, which is the older way to ask for a context that records. Setting it to `false` before the context is created is the same as `record: true` (if you pass the option, the option wins). Setting it to `true` on a context that records gives it a surface. A surface is never taken back.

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

### pointerEvents

```ts
pointerEvents: "auto" | "none" | null
```

`"none"` lets the mouse, the wheel and the fingers through the canvas, to what is under it. `null`, the default, uses the value of the parent: a child of a canvas that is `"none"` has to say `"auto"` to get them. Reading it gives the value that applies, `"auto"` or `"none"`.

```js
// A score drawn over the game, which still gets the clicks
score.pointerEvents = "none";
```

### position

```ts
position: "default" | "relative" | "absolute" | "fixed"
```

How the canvas is placed. This can be any of:

* `"relative"` Out of the flow: placed by `left` and `top` in its parent.
* `"absolute"` Out of the flow: placed by `left` and `top` in the window, whatever its parent is, and not clipped by its parents.
* `"fixed"` In the flow of its parent, but not moved when the parent scrolls.
* anything else: in the flow of its parent, placed by the flexbox properties. It then reads `"default"`.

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

The right position of the canvas in its parent (see `position`).

### rotation

```ts
rotation: number
```

Turns the canvas and its children, in degrees, clockwise. 0 by default.

```js
canvas.rotation = 45;
```

### rowGap

```ts
rowGap: number | `${number}%` | undefined
```

The room between lines. See `Canvas.gap`.

### scale

```ts
scale: number
```

Sets `scaleX` and `scaleY` together. Returns `scaleX`.

### scaleX

```ts
scaleX: number
```

Scales the canvas and its children horizontally, when they are displayed: the layout keeps its size. 1 by default. A negative value flips the canvas. At 0, the canvas and its children aren't drawn and get no events.

### scaleY

```ts
scaleY: number
```

The same, vertically.

### scrollable

```ts
scrollable: boolean
```

True if the wheel and the trackpad scroll the content of the canvas. Set `overflow` to `false` too.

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

The same as `scrollable`, for horizontal scrolling only.

### scrollableY

```ts
scrollableY: boolean
```

The same as `scrollable`, for vertical scrolling only.

### scrollLeft

```ts
scrollLeft: number
```

The horizontal scroll position, in points.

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

The vertical scroll position, in points.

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

The top position of the canvas. In the flow of its parent, it's an offset. Out of the flow, it's where the canvas is placed (see `position`).

```js
var canvas = new Canvas(200, 400);
var ctx = canvas.getContext("2d");
document.canvas.add(canvas);
ctx.fillStyle = "red";
ctx.fillRect(0, 0, 100, 100);
canvas.top = 100;
```

### translateX

```ts
translateX: number
```

Moves the canvas and its children to the right, in points, when they are displayed: the layout keeps their place. 0 by default.

### translateY

```ts
translateY: number
```

The same, to the bottom.

### visible

```ts
visible: boolean
```

True if the canvas is displayed. `show()` and `hide()` change it. A hidden canvas keeps its place in the layout.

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

True if pressing the mouse on the canvas moves the window, for a window without a title bar. `null` uses the value of the parent.

See also: [`window.dragsWindowAt()`](window.md#dragswindowat)

## Methods

### add()

```ts
add(child: Canvas): void
```

Adds a canvas to this one.

If the canvas already has a parent, it moves to the new one.

- `child`: The canvas to add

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

Puts the canvas in front of the other children of its parent.

- Returns: false if the canvas was already in front of the others: nothing changed. A canvas that is moved has no geometry until the next layout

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

Clears the canvas, which becomes transparent.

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

Returns the children of the canvas, from the lowest z-index to the highest. The array is empty if there are none.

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

Returns the context to draw with. The first call creates it, the next ones return the same one. A canvas has a single context: asking for another type returns `null`.

The options are only read when the context is created. Later calls ignore them.

- `type`: `2d`, `webgl`, `webgl2` or `webgpu`
- `record`: `true` for a 2D context that records the drawing instead of keeping it in a surface. It uses no texture, and suits a canvas that is fully redrawn when it changes (see `ownSurface`). `false` by default
- `surfaceSize`: The size of the surface in pixels, whatever the layout is. The surface is stretched to the size of the canvas when it's displayed, like the bitmap of an HTML `<canvas>`. A unit of the context is then a pixel of the surface on any display, while a point is two pixels on a display with a ratio of 2. Use `setSurfaceSize()` to change the size later. Such a canvas doesn't record. Throws if it isn't an object with a `width` and a `height`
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

Returns the size and position computed by the last layout.

The layout runs once per frame. The values are `NaN` before the first one, and they don't reflect a change until the next one.

### getFirstChild()

```ts
getFirstChild(): Canvas | null
```

Returns the first child of the canvas: the direct child with the lowest z-index.

```js
var canvas = new Canvas(200, 100);
var child = canvas.getFirstChild();
```

### getLastChild()

```ts
getLastChild(): Canvas | null
```

Returns the last child of the canvas: the direct child with the highest z-index.

```js
var canvas = new Canvas(200, 100);
var child = canvas.getLastChild();
```

### getNextSibling()

```ts
getNextSibling(): Canvas | null
```

Returns the next sibling of the canvas.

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

Returns the parent of the canvas, or null if it has none.

```js
var canvas = new Canvas(200, 100);
var parent = canvas.getParent();
```

### getPrevSibling()

```ts
getPrevSibling(): Canvas | null
```

Returns the previous sibling of the canvas.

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

Returns the part of the canvas that isn't clipped by its parents, in window coordinates, as of the last layout. Its size is 0 when no part of it is visible.

### hide()

```ts
hide(): void
```

Hides the canvas and all its children.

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

Inserts a canvas after another one.

- `insert`: The canvas to insert
- `reference`: The canvas to insert it after

### insertBefore()

```ts
insertBefore(insert: Canvas, reference: Canvas): void
```

Inserts a canvas before another one.

- `insert`: The canvas to insert
- `reference`: The canvas to insert it before

### removeFromParent()

```ts
removeFromParent(): void
```

Removes the canvas, with its children, from its parent.

```js
var canvas = new Canvas(200, 100);
canvas.removeFromParent();
```

### requestPaint()

```ts
requestPaint(): void
```

Requests a `paint` event before the canvas is next drawn.

A canvas that isn't displayed gets the event once it is. An animation that requests its next step from its `paint` listener stops by itself when the canvas is hidden.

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

Puts the canvas behind the other children of its parent.

- Returns: false if the canvas was already behind the others: nothing changed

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

Turns the canvas into a CSS box. It paints the style, and the text inside its borders and padding, by itself whenever needed. It has no 2D context and no `paint` event.

The `coating` of the canvas is set to the room that the shadows and the outline of the style need. Call `requestPaint()` when the content of the paragraph changes (and `setMeasure()` if the paragraph sets the size of the canvas). A canvas that has a context, or a surface with its own size, can't be a box: an error is thrown.

- `style`: The style, or null to display only the text. Without a style or a paragraph, the canvas stops being a box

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

Sets the context of the canvas.

- `obj`: Context object

### setCoordinates()

```ts
setCoordinates(left: number, top: number): void
```

Moves the canvas to a position.

The result depends on `Canvas.position`.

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

Sets the whole layout of the canvas, with the property names and meanings of CSS.

Every property is set: the ones you leave out go back to their initial value. Don't mix it with the layout properties of the canvas (`Canvas.flexDirection`...).

- `style`: `position`, `display`, `boxSizing`, `overflow`, the flexbox properties, the sizes, `top`, `right`, `bottom`, `left`, `margin*`, `padding*` and `border*Width`. You can also pass another canvas to copy its layout

```js
canvas.setLayout({ flexDirection: "row", width: "100%", paddingLeft: 12, marginTop: "auto" });
other.setLayout(canvas); // the same one
```

### setLayoutLength()

```ts
setLayoutLength(which: number, value: number | `${number}%` | "auto" | null): void
```

Changes one length of a layout set with `setLayout()`. It costs much less than setting the whole layout again. Meant for animations.

- `which`: 0 `top`, 1 `right`, 2 `bottom`, 3 `left`, 4 `width`, 5 `height`, 6 `minWidth`, 7 `minHeight`, 8 `maxWidth`, 9 `maxHeight`
- `value`: The same values as in `setLayout()`

### setLayoutPosition()

```ts
setLayoutPosition(left: number, top: number): void
```

Changes `left` and `top` in a layout set with `setLayout()`. Meant for animations.

### setMeasure()

```ts
setMeasure(paragraph: Paragraph): void
```

Sizes the canvas from a paragraph. The layout sets the width as it does for any canvas, then asks the paragraph for the height of its lines at that width. A canvas that isn't stretched is as wide as the text.

The canvas can't have children. Call it again when the content of the paragraph changes, and draw the paragraph in the `paint` event of the canvas.

- `paragraph`: The paragraph, or null to give the canvas its own size again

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

Scales the canvas.

> This is a leftover that isn't applied everywhere: draw with a transform instead.

### setSize()

```ts
setSize(width: number, height: number): void
```

Sets the width and the height of the canvas.

```js
var canvas = new Canvas(200, 400);
var ctx = canvas.getContext("2d");
canvas.setSize(300, 300);
```

### setSurfaceSize()

```ts
setSurfaceSize(width: number, height: number): boolean
```

Changes the size of a surface that has its own size, in pixels.

A surface has its own size when its context was created with the `surfaceSize` option of `getContext()`. The layout doesn't change that size: the surface is stretched to the size of the canvas when it's displayed, and a unit of the context is a pixel of the surface. After the call, a 2D context keeps its drawing, in pixels, and a WebGL context gets a new, empty drawing buffer.

Calling it before the first `getContext()` does the same as `surfaceSize`. This is the older way: if you pass the option, the option wins.

- `width`: Width in pixels
- `height`: Height in pixels
- Returns: false if the context of the canvas was created without a surface size (nothing changes)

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

Zooms the canvas by a factor.

The content of the canvas isn't redrawn (unlike with `Canvas.setScale`).

> This is a leftover that isn't applied everywhere: draw with a transform instead.

- `factor`: Zoom factor

```js
var canvas = new Canvas(200, 400);
canvas.setZoom(2);
```

### show()

```ts
show(): void
```

Shows a hidden canvas.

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

Returns the content of the canvas as a PNG, in a `data:` URL.

With a 2D context, that's the content of the surface. With a WebGL context, it's the drawing buffer (which is empty after a frame when `preserveDrawingBuffer` is false). The image has the pixels of the surface: twice the size of the canvas on a display with a ratio of 2, unless the canvas has its own surface size (the `surfaceSize` of `getContext()`).

A canvas without a context, or with a WebGPU context, can't be read: the result is `"data:,"`.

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

Fired when the size of the canvas content changes: `innerWidth` (`"contentWidth"`) or `innerHeight` (`"contentHeight"`). For the size of the canvas itself, see `resize`.

### contextlost

```ts
addEventListener("contextlost", () => void)
```

Fired when the canvas loses its 2D context. Surfaces are recycled: when a canvas painted by a `paint` listener hasn't been displayed for a few frames, its surface can go to another canvas of the same size. Call `getContext()` again to get a new context: the canvas gets `load` and `paint` when it's displayed again.

A canvas drawn outside a `paint` listener keeps its surface, and never gets this event. A context that records (`getContext("2d", { record: true })`) never loses anything.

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

### contextrestored

```ts
addEventListener("contextrestored", () => void)
```

Fired when the GPU was lost and the 2D context has a new surface (on Windows, when the driver of the GPU is updated or restarted). What was drawn is lost: draw it again. The context is the same one, and keeps its state (transform, clip, styles). A canvas painted by a `paint` listener gets `contextlost` instead, and paints again. A context that records loses nothing.

```js
canvas.addEventListener("contextrestored", () => drawEverything());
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

Fired when the canvas is double-clicked.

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

Fired while the mouse moves with the button held, on the canvas where the button was pressed. The event also has the other fields of `mousemove` (`layerX`, `shiftKey`...).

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

Fired when the user finishes dragging a canvas.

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

Fired on the target canvas while another canvas is dragged over it.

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

Fired when the user starts to drag a canvas.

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

Fired on a canvas when another canvas is dropped on it.

### load

```ts
addEventListener("load", () => void)
```

Fired the first time the canvas is displayed.

### mount

```ts
addEventListener("mount", () => void)
```

Fired when the canvas is added at the end of a parent (`add()`, `addToRootCanvas()`...), or moved by `bringToFront()` or `sendToBack()`. Inserting it between two siblings doesn't fire it.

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

Fired when a mouse button is pressed over the canvas.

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

Fired when the mouse moves over the canvas.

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

Fired when a mouse button is released over the canvas.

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

Fired when the mouse wheel is used over the canvas.

### paint

```ts
addEventListener("paint", () => void)
```

Fired during a frame, before the canvas is drawn, when it has to be painted: the first time it's displayed, after its size changed, after `requestPaint()`, and when it's displayed again after `contextlost`.

### resize

```ts
addEventListener("resize", () => void)
```

Fired when the layout changes the size of the canvas.

### webglcontextlost

```ts
addEventListener("webglcontextlost" | "webglcontextrestored", (event: any) => void)
```

Fired when the WebGL context of the canvas is lost or restored. Call `preventDefault()` on the first event, or the context can't be restored. See [Lost contexts](../guide/graphics/webgl.md#lost-contexts).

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

Fired before the wheel or the trackpad scrolls a scrollable canvas. `preventDefault()` cancels the scroll. `velocityX` and `velocityY` are always 0 for a wheel or a trackpad.

## Internal

### \_\_fixed

```ts
readonly __fixed: boolean
```

True if the canvas has a fixed ancestor.

### \_\_left

```ts
readonly __left: number
```

The computed value of the left property of the canvas.

### \_\_outofbound

```ts
readonly __outofbound: boolean
```

True if the canvas is out of bounds.

### \_\_top

```ts
readonly __top: number
```

The computed value of the top property of the canvas.

### \_\_visible

```ts
readonly __visible: boolean
```

True if the canvas will be displayed.
