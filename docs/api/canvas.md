---
title: Canvas
description: "What an application shows is a tree of canvases"
group: Canvas
products: [frontend]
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
```

Constructs a canvas instance.

The new canvas is orphaned and doesn't belong to the view hierarchy until added as a child to the root hierarchy.
A canvas will not be displayed until it is a descendent of the root canvas (`document.canvas`).

```js
// Create a new 200x100 canvas (logical pixels)
var myCanvas = new Canvas(200, 100);
// At this stage, myCanvas is an orphaned canvas.
// Now we add myCanvas to the root canvas (with the add() method)
document.canvas.add(myCanvas);
// At this stage, myCanvas is "rooted" and document.canvas becomes its parent.
```

## Properties

### alignContent

```ts
alignContent: "auto" | "flex-start" | "center" | "flex-end" | "stretch" | "baseline" | "space-between" | "space-around" | "space-evenly"
```

How the lines are aligned when there are several: `"flex-start"`, `"center"`, `"flex-end"`, `"stretch"`, `"baseline"`, `"space-between"`, `"space-around"`, `"space-evenly"` or `"auto"`.

See also: [`position`](#position), [`flexDirection`](#flexdirection), [`justifyContent`](#justifycontent), [`alignItems`](#alignitems), [`flexGrow`](#flexgrow)

### alignItems

```ts
alignItems: "auto" | "flex-start" | "center" | "flex-end" | "stretch" | "baseline" | "space-between" | "space-around" | "space-evenly"
```

How the children are aligned across their line: `"flex-start"`, `"center"`, `"flex-end"`, `"stretch"`, `"baseline"`, `"space-between"`, `"space-around"`, `"space-evenly"` or `"auto"`.

See also: [`position`](#position), [`flexDirection`](#flexdirection), [`justifyContent`](#justifycontent), [`flexGrow`](#flexgrow), [`gap`](#gap)

### alignSelf

```ts
alignSelf: "auto" | "flex-start" | "center" | "flex-end" | "stretch" | "baseline" | "space-between" | "space-around" | "space-evenly"
```

How the canvas is aligned in its parent, in place of the `alignItems` of the parent: `"flex-start"`, `"center"`, `"flex-end"`, `"stretch"`, `"baseline"`, `"space-between"`, `"space-around"`, `"space-evenly"` or `"auto"`.

See also: [`position`](#position), [`flexDirection`](#flexdirection), [`justifyContent`](#justifycontent), [`alignItems`](#alignitems), [`flexGrow`](#flexgrow)

### allowNegativeScroll

```ts
allowNegativeScroll: boolean
```

Whether the canvas can be scrolled before its start.

See also: [`scrollTop`](#scrolltop), [`scrollLeft`](#scrollleft)

### aspectRatio

```ts
aspectRatio: number | null
```

The width for a height of 1, at least 0.1. `null` unsets it.

See also: [`position`](#position), [`flexDirection`](#flexdirection), [`justifyContent`](#justifycontent), [`alignItems`](#alignitems), [`flexGrow`](#flexgrow)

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

See also: [`top`](#top), [`marginTop`](#margintop), [`marginBottom`](#marginbottom)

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

See also: [`clientWidth`](#clientwidth), [`clientTop`](#clienttop), [`clientLeft`](#clientleft)

### clientLeft

```ts
readonly clientLeft: number
```

The left of the canvas, with its `coating`.

See also: [`clientHeight`](#clientheight), [`clientWidth`](#clientwidth), [`clientTop`](#clienttop)

### clientTop

```ts
readonly clientTop: number
```

The top of the canvas, with its `coating`.

See also: [`clientHeight`](#clientheight), [`clientWidth`](#clientwidth), [`clientLeft`](#clientleft)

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

See also: [`clientHeight`](#clientheight), [`clientTop`](#clienttop), [`clientLeft`](#clientleft)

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

See also: [`visible`](#visible), [`opacity`](#opacity), [`overflow`](#overflow)

### columnGap

```ts
columnGap: number | `${number}%` | undefined
```

The room between the columns. See `Canvas.gap`.

See also: [`position`](#position), [`flexDirection`](#flexdirection), [`justifyContent`](#justifycontent), [`alignItems`](#alignitems), [`flexGrow`](#flexgrow)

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

This may be any of `"default"`, `"text"`, `"pointer"`, `"grab"`, `"grabbing"`, `"crosshair"`, `"col-resize"`, `"row-resize"`, `"ew-resize"`, `"ns-resize"`, `"w-resize"`, `"e-resize"`, `"n-resize"`, `"s-resize"`, `"none"`.

```js
canvas.cursor = "pointer";
```

### display

```ts
display: "flex" | "none"
```

`"none"` takes the canvas out of the layout, anything else puts it back.

See also: [`position`](#position), [`flexDirection`](#flexdirection), [`justifyContent`](#justifycontent), [`alignItems`](#alignitems), [`flexGrow`](#flexgrow)

### flexBasis

```ts
flexBasis: number | "auto"
```

The size of the canvas along its line before it grows or shrinks, or `"auto"`.

See also: [`position`](#position), [`flexDirection`](#flexdirection), [`justifyContent`](#justifycontent), [`alignItems`](#alignitems), [`flexGrow`](#flexgrow)

### flexDirection

```ts
flexDirection: "row" | "column" | "row-reverse" | "column-reverse"
```

The direction the children are laid out in: `"row"`, `"column"`, `"row-reverse"` or `"column-reverse"`.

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

See also: [`position`](#position), [`justifyContent`](#justifycontent), [`alignItems`](#alignitems), [`flexGrow`](#flexgrow), [`gap`](#gap)

### flexGrow

```ts
flexGrow: number
```

The share of the free room of its line the canvas takes.

See also: [`position`](#position), [`flexDirection`](#flexdirection), [`justifyContent`](#justifycontent), [`alignItems`](#alignitems), [`gap`](#gap)

### flexShrink

```ts
flexShrink: number
```

The share of what is missing in its line the canvas gives up.

See also: [`position`](#position), [`flexDirection`](#flexdirection), [`justifyContent`](#justifycontent), [`alignItems`](#alignitems), [`flexGrow`](#flexgrow)

### flexWrap

```ts
flexWrap: "nowrap" | "wrap" | "wrap-reverse"
```

Whether the children go on several lines: `"nowrap"`, `"wrap"` or `"wrap-reverse"`.

See also: [`position`](#position), [`flexDirection`](#flexdirection), [`justifyContent`](#justifycontent), [`alignItems`](#alignitems), [`flexGrow`](#flexgrow)

### gap

```ts
gap: number | `${number}%` | undefined
```

The room between the children, in points or as a percentage (`"10%"`). `undefined` unsets it.

See also: [`position`](#position), [`flexDirection`](#flexdirection), [`justifyContent`](#justifycontent), [`alignItems`](#alignitems), [`flexGrow`](#flexgrow)

### height

```ts
height: number | `${number}%` | undefined
```

The height of the canvas, in points or as a percentage of its parent. `undefined` leaves it to the layout.

```js
var canvas = new Canvas(100, 100);
canvas.height = 150;
```

See also: [`minHeight`](#minheight), [`maxHeight`](#maxheight)

### id

```ts
id: string
```

A name, for `document.getCanvasById()`.

### idx

```ts
readonly idx: number
```

A number no other canvas has.

See also: [`id`](#id), [`document.getCanvasByIdx()`](document.md#getcanvasbyidx)

### innerHeight

```ts
readonly innerHeight: number
```

The height of what the canvas contains: what can be scrolled.

See also: [`innerWidth`](#innerwidth)

### innerWidth

```ts
readonly innerWidth: number
```

The width of what the canvas contains: what can be scrolled.

See also: [`innerHeight`](#innerheight)

### justifyContent

```ts
justifyContent: "flex-start" | "center" | "flex-end" | "space-between" | "space-around" | "space-evenly"
```

How the children share the room of their line: `"flex-start"`, `"center"`, `"flex-end"`, `"space-between"`, `"space-around"` or `"space-evenly"`.

See also: [`position`](#position), [`flexDirection`](#flexdirection), [`alignItems`](#alignitems), [`flexGrow`](#flexgrow), [`gap`](#gap)

### layoutHeight

```ts
readonly layoutHeight: number
```

The height the last layout gave to the canvas, as `getDimensions()` says, without making an object.

See also: [`getDimensions()`](#getdimensions)

### layoutLeft

```ts
readonly layoutLeft: number
```

The left in the parent the last layout gave to the canvas, as `getDimensions()` says, without making an object.

See also: [`getDimensions()`](#getdimensions)

### layoutTop

```ts
readonly layoutTop: number
```

The top in the parent the last layout gave to the canvas, as `getDimensions()` says, without making an object.

See also: [`getDimensions()`](#getdimensions)

### layoutWidth

```ts
readonly layoutWidth: number
```

The width the last layout gave to the canvas, as `getDimensions()` says, without making an object.

See also: [`getDimensions()`](#getdimensions)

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

See also: [`position`](#position), [`right`](#right), [`marginLeft`](#marginleft), [`marginRight`](#marginright)

### marginBottom

```ts
marginBottom: number | `${number}%` | undefined
```

Room under the canvas.

See also: [`top`](#top), [`bottom`](#bottom), [`marginTop`](#margintop)

### marginLeft

```ts
marginLeft: number | `${number}%` | undefined
```

Room on the left of the canvas.

See also: [`left`](#left), [`right`](#right), [`marginRight`](#marginright)

### marginRight

```ts
marginRight: number | `${number}%` | undefined
```

Room on the right of the canvas.

See also: [`left`](#left), [`right`](#right), [`marginLeft`](#marginleft)

### marginTop

```ts
marginTop: number | `${number}%` | undefined
```

Room above the canvas.

See also: [`top`](#top), [`bottom`](#bottom), [`marginBottom`](#marginbottom)

### maxHeight

```ts
maxHeight: number | `${number}%` | undefined
```

The biggest height the layout can give.

See also: [`minHeight`](#minheight), [`height`](#height)

### maxWidth

```ts
maxWidth: number | `${number}%` | undefined
```

The biggest width the layout can give.

See also: [`minWidth`](#minwidth), [`width`](#width)

### minHeight

```ts
minHeight: number | `${number}%` | undefined
```

The smallest height the layout can give.

See also: [`height`](#height), [`maxHeight`](#maxheight)

### minWidth

```ts
minWidth: number | `${number}%` | undefined
```

The smallest width the layout can give.

See also: [`width`](#width), [`maxWidth`](#maxwidth)

### opacity

```ts
opacity: number
```

From 0 to 1, multiplied by the one of the parents. At 0 the canvas and its children aren't drawn and get no events.

See also: [`visible`](#visible), [`overflow`](#overflow), [`coating`](#coating)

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

See also: [`visible`](#visible), [`opacity`](#opacity), [`coating`](#coating)

### ownSurface

```ts
ownSurface: boolean
```

Whether the 2D context of the canvas has a surface of its own.

A canvas keeps what is drawn on it in a surface, a texture in the memory of the GPU: it can be drawn bit by bit, read, and it's displayed at each frame without being drawn again.

Set to `false` before the context is created, the canvas has no surface: what is drawn is recorded, and drawn on the window at each frame. It uses no texture and drawing on it is cheap, which suits a canvas that is cleared and drawn again as a whole when it changes (the boxes of the standard DOM do that). A record that is expensive to draw (paths, shadows) and doesn't change is kept as an image until it does.

Such a canvas gets a surface, for good, when it needs its pixels: `getImageData()`, `putImageData()`, `clearRect()` of a part of it, a `globalCompositeOperation` other than `source-over`, a shader, or when it's drawn frame after frame without being cleared. Reading the property tells if the canvas has one.

```js
var canvas = new Canvas(200, 100);
canvas.ownSurface = false;
document.canvas.add(canvas);

var ctx = canvas.getContext("2d");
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

See also: [`getContext()`](#getcontext), [`clear()`](#clear), [`opacity`](#opacity)

### paddingBottom

```ts
paddingBottom: number | `${number}%` | undefined
```

Room between the bottom of the canvas and its children, in points or as a percentage (`"10%"`).

See also: [`paddingLeft`](#paddingleft), [`paddingRight`](#paddingright), [`paddingTop`](#paddingtop), [`marginBottom`](#marginbottom)

### paddingLeft

```ts
paddingLeft: number | `${number}%` | undefined
```

Room between the left of the canvas and its children, in points or as a percentage (`"10%"`).

See also: [`paddingRight`](#paddingright), [`paddingTop`](#paddingtop), [`paddingBottom`](#paddingbottom), [`marginLeft`](#marginleft)

### paddingRight

```ts
paddingRight: number | `${number}%` | undefined
```

Room between the right of the canvas and its children, in points or as a percentage (`"10%"`).

See also: [`paddingLeft`](#paddingleft), [`paddingTop`](#paddingtop), [`paddingBottom`](#paddingbottom), [`marginRight`](#marginright)

### paddingTop

```ts
paddingTop: number | `${number}%` | undefined
```

Room between the top of the canvas and its children, in points or as a percentage (`"10%"`).

See also: [`paddingLeft`](#paddingleft), [`paddingRight`](#paddingright), [`paddingBottom`](#paddingbottom), [`marginTop`](#margintop)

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

See also: [`left`](#left), [`top`](#top), [`flexDirection`](#flexdirection), [`setLayout()`](#setlayout)

### right

```ts
right: number | `${number}%` | undefined
```

The right of the canvas in its parent (see `position`).

See also: [`left`](#left), [`marginLeft`](#marginleft), [`marginRight`](#marginright)

### rowGap

```ts
rowGap: number | `${number}%` | undefined
```

The room between the lines. See `Canvas.gap`.

See also: [`position`](#position), [`flexDirection`](#flexdirection), [`justifyContent`](#justifycontent), [`alignItems`](#alignitems), [`flexGrow`](#flexgrow)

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

See also: [`scrollableX`](#scrollablex), [`scrollableY`](#scrollabley)

### scrollableX

```ts
scrollableX: boolean
```

The same as `scrollable`, sideways only.

See also: [`scrollable`](#scrollable), [`scrollableY`](#scrollabley)

### scrollableY

```ts
scrollableY: boolean
```

The same as `scrollable`, up and down only.

See also: [`scrollable`](#scrollable), [`scrollableX`](#scrollablex)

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
document.canvas.offsetLeft = 10;
```

See also: [`scrollTop`](#scrolltop), [`allowNegativeScroll`](#allownegativescroll)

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
document.canvas.offsetTop = 10;
```

See also: [`scrollLeft`](#scrollleft), [`allowNegativeScroll`](#allownegativescroll)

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

See also: [`bottom`](#bottom), [`marginTop`](#margintop), [`marginBottom`](#marginbottom)

### visible

```ts
visible: boolean
```

Whether the canvas is displayed, as `show()` and `hide()` say. It keeps its place in the layout.

See also: [`opacity`](#opacity), [`overflow`](#overflow), [`coating`](#coating)

### width

```ts
width: number | `${number}%` | undefined
```

The width of the canvas, in points or as a percentage of its parent. `undefined` leaves it to the layout.

```js
var canvas = new Canvas(100, 100);
canvas.width = 150;
```

See also: [`minWidth`](#minwidth), [`maxWidth`](#maxwidth)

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

If a canvas is already attached to a parent, it will change it's parent.

- `child`: Canvas instance to add to this instance.

```js
var canvas = new Canvas(200, 100);
document.canvas.add(canvas);

var canvas2 = new Canvas(10, 10);
canvas.add(canvas2);
```

See also: [`insertBefore()`](#insertbefore), [`insertAfter()`](#insertafter), [`removeFromParent()`](#removefromparent), [`getParent()`](#getparent), [`getFirstChild()`](#getfirstchild)

### addSubCanvas()

```ts
addSubCanvas(canvas: Canvas): void
```

The same as `Canvas.add()`.

- `canvas`: The canvas to add

See also: [`add()`](#add)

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

See also: [`sendToBack()`](#sendtoback), [`getChildren()`](#getchildren), [`add()`](#add), [`getFirstChild()`](#getfirstchild), [`getLastChild()`](#getlastchild)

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

See also: [`getContext()`](#getcontext), [`setContext()`](#setcontext)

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

See also: [`add()`](#add), [`getParent()`](#getparent), [`getFirstChild()`](#getfirstchild), [`getLastChild()`](#getlastchild), [`getNextSibling()`](#getnextsibling)

### getContext()

```ts
getContext(type: "2d"): CanvasRenderingContext2D | null
getContext(type: "webgl", attributes?: WebGLContextAttributes): WebGLRenderingContext | null
getContext(type: "webgl2", attributes?: WebGLContextAttributes): WebGL2RenderingContext | null
getContext(type: "webgpu"): GPUCanvasContext | null
```

The context to draw with. It's made the first time, and is the same one after: a canvas has one context, and gives `null` for another type.

- `mode`: Context mode: `2d`, `webgl`, `webgl2` or `webgpu`
- `attributes`: For WebGL: `alpha`, `depth`, `stencil`, `antialias`, `premultipliedAlpha`
- Returns: the context or null

```js
var canvas = new Canvas(200, 100);
    var context = canvas.getContext("2d");
context.fillStyle = "red";
context.fillRect(0, 0, 200, 100);
```

See also: [`setContext()`](#setcontext), [`clear()`](#clear)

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

See also: [`layoutWidth`](#layoutwidth), [`layoutHeight`](#layoutheight), [`layoutLeft`](#layoutleft), [`layoutTop`](#layouttop), [`getVisibleRect()`](#getvisiblerect)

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

See also: [`add()`](#add), [`getParent()`](#getparent), [`getLastChild()`](#getlastchild), [`getNextSibling()`](#getnextsibling), [`getPrevSibling()`](#getprevsibling)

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

See also: [`add()`](#add), [`getParent()`](#getparent), [`getFirstChild()`](#getfirstchild), [`getNextSibling()`](#getnextsibling), [`getPrevSibling()`](#getprevsibling)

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

See also: [`add()`](#add), [`getParent()`](#getparent), [`getFirstChild()`](#getfirstchild), [`getLastChild()`](#getlastchild), [`getPrevSibling()`](#getprevsibling)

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

See also: [`add()`](#add), [`getFirstChild()`](#getfirstchild), [`getLastChild()`](#getlastchild), [`getNextSibling()`](#getnextsibling), [`getPrevSibling()`](#getprevsibling)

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

See also: [`add()`](#add), [`getParent()`](#getparent), [`getFirstChild()`](#getfirstchild), [`getLastChild()`](#getlastchild), [`getNextSibling()`](#getnextsibling)

### getVisibleRect()

```ts
getVisibleRect(): {
  /** left size */
  left: number
  /** top size */
  top: number
  /** width size */
  width: number
  /** height size */
  height: number
}
```

The part of the canvas that isn't clipped by its parents, in the window.

### hide()

```ts
hide(): void
```

Hides a canvas and all it's children.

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

See also: [`show()`](#show)

### insertAfter()

```ts
insertAfter(insert: Canvas, reference: Canvas): void
```

Insert a canvas after another canvas.

- `insert`: Canvas instance to insert
- `reference`: Canvas instance reference

See also: [`add()`](#add), [`insertBefore()`](#insertbefore), [`removeFromParent()`](#removefromparent), [`getParent()`](#getparent), [`getFirstChild()`](#getfirstchild)

### insertBefore()

```ts
insertBefore(insert: Canvas, reference: Canvas): void
```

Insert a canvas before another canvas.

- `insert`: Canvas instance to insert
- `reference`: Canvas instance reference

See also: [`add()`](#add), [`insertAfter()`](#insertafter), [`removeFromParent()`](#removefromparent), [`getParent()`](#getparent), [`getFirstChild()`](#getfirstchild)

### removeFromParent()

```ts
removeFromParent(): void
```

Takes the canvas, with its children, out of its parent.

```js
var canvas = new Canvas(200, 100);
canvas.removeFromParent();
```

See also: [`add()`](#add), [`insertBefore()`](#insertbefore), [`insertAfter()`](#insertafter), [`getParent()`](#getparent), [`getFirstChild()`](#getfirstchild)

### requestPaint()

```ts
requestPaint(): void
```

Asks for a `paint` event before the canvas is next drawn.

A canvas that isn't displayed gets it once it is: an animation that asks for its next step from its `paint` listener stops by itself when the canvas is hidden.

```js
var canvas = new Canvas(100, 100);
canvas.ownSurface = false;

var ctx = canvas.getContext("2d"), color = "red";
canvas.addEventListener("paint", function() {
    canvas.clear();
    ctx.fillStyle = color;
    ctx.fillRect(0, 0, 100, 100);
});
document.canvas.add(canvas);

color = "blue";
canvas.requestPaint();
```

See also: [`paint`](#paint), [`ownSurface`](#ownsurface), [`clear()`](#clear)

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

See also: [`bringToFront()`](#bringtofront), [`getChildren()`](#getchildren), [`add()`](#add), [`getFirstChild()`](#getfirstchild), [`getLastChild()`](#getlastchild)

### setBox()

```ts
setBox(style: BoxStyle, paragraph?: Paragraph): void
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

See also: [`BoxStyle`](boxstyle.md), [`Paragraph`](paragraph.md), [`setMeasure()`](#setmeasure)

### setContext()

```ts
setContext(obj: CanvasRenderingContext2D): void
```

Sets the canvas context.

- `obj`: Context object

See also: [`getContext()`](#getcontext), [`clear()`](#clear)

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

See also: [`position`](#position), [`setSize()`](#setsize), [`setZoom()`](#setzoom), [`setScale()`](#setscale), [`left`](#left)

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

See also: [`setLayoutLength()`](#setlayoutlength), [`setLayoutPosition()`](#setlayoutposition), [`setBox()`](#setbox)

### setLayoutLength()

```ts
setLayoutLength(which: number, value: number | `${number}%` | "auto" | null): void
```

Changes one length of a layout given by `setLayout()`, which costs much less than giving it again: for animations.

- `which`: 0 `top`, 1 `right`, 2 `bottom`, 3 `left`, 4 `width`, 5 `height`, 6 `minWidth`, 7 `minHeight`, 8 `maxWidth`, 9 `maxHeight`
- `value`: As in `setLayout()`

See also: [`setLayout()`](#setlayout), [`setLayoutPosition()`](#setlayoutposition)

### setLayoutPosition()

```ts
setLayoutPosition(left: number, top: number): void
```

Changes `left` and `top` of a layout given by `setLayout()`: for animations.

See also: [`setLayout()`](#setlayout), [`setLayoutLength()`](#setlayoutlength)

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

See also: [`setCoordinates()`](#setcoordinates), [`setSize()`](#setsize), [`setZoom()`](#setzoom)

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

See also: [`setCoordinates()`](#setcoordinates), [`setZoom()`](#setzoom), [`setScale()`](#setscale)

### setSurfaceSize()

```ts
setSurfaceSize(width: number, height: number): boolean
```

Gives the surface of the canvas a size of its own, in pixels.

The layout doesn't change the surface anymore: it's stretched to the size the canvas has when it's displayed, as the bitmap of a `<canvas>` of HTML.
A unit of the contexts of the canvas is then a pixel of the surface, whatever the display is (not a point, which is two pixels on a display with a ratio of 2).

It has to be called before the first `Canvas.getContext` (it can then be called again, with another size).

- `width`: Width in pixels
- `height`: Height in pixels
- Returns: false for a canvas that got a context before (nothing changes)

```js
var canvas = new Canvas(200, 100);
canvas.setSurfaceSize(20, 10);
var ctx = canvas.getContext("2d");
// The left half of the canvas : 100x100 points on screen
ctx.fillRect(0, 0, 10, 10);
```

See also: [`setCoordinates()`](#setcoordinates), [`setSize()`](#setsize), [`setZoom()`](#setzoom), [`setScale()`](#setscale)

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

See also: [`setCoordinates()`](#setcoordinates), [`setSize()`](#setsize), [`setScale()`](#setscale)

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

See also: [`hide()`](#hide)

### toDataURL()

```ts
toDataURL(): string
```

What the canvas has, as a PNG in a `data:` URL.

A canvas with a 2D context gives its surface, one with a WebGL context its drawing buffer (which is empty after a frame when `preserveDrawingBuffer` is false). The picture has the pixels of the surface: twice the size of the canvas on a display with a ratio of 2, unless `Canvas.setSurfaceSize` gave it its own.
A canvas without context, or with a WebGPU one, has nothing to read: the result is `"data:,"`.

```js
var canvas = new Canvas(200, 100);
var ctx = canvas.getContext("2d");
ctx.fillStyle = "red";
ctx.fillRect(0, 0, 100, 100);
var url = canvas.toDataURL();
console.log(url.slice(0, 22)); // data:image/png;base64,
```

See also: [`getContext()`](#getcontext), [`setSurfaceSize()`](#setsurfacesize), [`Image.src`](image.md#src)

## Events

### change

```ts
addEventListener("change", (obj: {
  /** Name of the property being changed */
  property: string
  /** Value of the property being changed */
  value: string | number | boolean
}) => void)
```

Callback for change events.

Change event are fired when the size of the canvas is updated.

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
  /** `Canvas` where the event is taking place */
  target: Canvas
  /** ID of the button pressed */
  which: number
}) => void)
```

Event fired when the mouse is clicked twice over the canvas.

### drag

```ts
addEventListener("drag", () => void)
```

Event fired on the canvas the button was pressed on, while the mouse moves with the button held.

See also: [`dragstart`](#dragstart), [`dragend`](#dragend)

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
  /** Horizontal cursor position relative to the canvas */
  layerX: number
  /** Vertical cursor position relative to the canvas */
  layerY: number
  /** Source canvas for this event */
  source: Canvas
  /** Target canvas for this event */
  target: Canvas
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
  /** Source canvas for this event */
  source: Canvas
  /** Target canvas for this event */
  target: Canvas
}) => void)
```

Event fired when a canvas has been dragged over a target canvas.
 This event is fired on the targeted canvas.

### load

```ts
addEventListener("load", () => void)
```

Event fired the first time the canvas is displayed.

### mount

```ts
addEventListener("mount", () => void)
```

Event fired when `add()` puts the canvas in a parent.

See also: [`add()`](#add)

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
  /** `Canvas` where the event is taking place */
  target: Canvas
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
  /** `Canvas` where the event is taking place */
  target: Canvas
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
  /** `Canvas` where the event is taking place */
  target: Canvas
}) => void)
```

Event fired when the mouse wheel is activated onto a canvas.

### paint

```ts
addEventListener("paint", () => void)
```

Event fired during a frame, before the canvas is drawn, when it has to be painted: the first time it's displayed, after its size changed and after `requestPaint()`.

See also: [`requestPaint()`](#requestpaint)

### resize

```ts
addEventListener("resize", () => void)
```

Event fired when the layout gave another size to the canvas.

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

Event fired before a canvas that is scrollable is scrolled by the wheel or the trackpad. `preventDefault()` cancels the scroll.

See also: [`scrollable`](#scrollable), [`mousewheel`](#mousewheel)

## Internal

### \_\_fixed

```ts
readonly __fixed: boolean
```

Findout if there is a fixed ancestor.

See also: [`__outofbound`](#__outofbound)

### \_\_left

```ts
readonly __left: number
```

Get the calculated value for the left property of the canvas.

See also: [`__top`](#__top)

### \_\_outofbound

```ts
readonly __outofbound: boolean
```

Findout if the canvas is out of bound.

See also: [`__fixed`](#__fixed), [`__visible`](#__visible)

### \_\_top

```ts
readonly __top: number
```

Get the calculated value for the top property of the canvas.

See also: [`__left`](#__left)

### \_\_visible

```ts
readonly __visible: boolean
```

Findout if the canvas will be displayed.

See also: [`__fixed`](#__fixed), [`__outofbound`](#__outofbound)
