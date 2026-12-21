---
title: Canvas and 2D
---

# Canvas and 2D

Everything nidium shows in its window is a tree of `Canvas` objects. A canvas is a rectangle that Yoga
lays out (flexbox), that gets mouse events, and that shows what its context draws: a 2D context
(Skia), WebGL ([WebGL](webgl.md)) or WebGPU ([WebGPU](webgpu.md)). This page covers the native
`Canvas` class, its layout, its events, the 2D context, shaders on a canvas, and what each of these costs.
A standard application (what an NML file is by default) uses `<canvas>` elements, which own a native
canvas and give it the same contexts: see [The standard DOM](../dom/overview.md). An application that only
draws native canvases asks for no DOM with `<application dom="none">`: `document` is then the native one,
and `document.canvas` a canvas that fills the window and follows its size, to add canvases to.

- [The tree of canvases](#the-tree-of-canvases)
- [Layout](#layout)
- [Showing, hiding, order, opacity](#showing-hiding-order-opacity)
- [Events](#events)
- [Scrolling](#scrolling)
- [Surfaces and records: what a canvas costs](#surfaces-and-records-what-a-canvas-costs)
- [Boxes: `setBox()`](#boxes-setbox)
- [Background effects: blur, filters, shaders](#background-effects-blur-filters-shaders)
- [The 2D context](#the-2d-context)
- [Shaders on a canvas](#shaders-on-a-canvas)
- [Reading pixels and exporting](#reading-pixels-and-exporting)
- [Performance rules](#performance-rules)
- [Pitfalls](#pitfalls)

## The tree of canvases

```js
const box = new Canvas(200, 100);      // width and height in points, both optional
box.position = "absolute";             // placed relative to the window
box.left = 20;
box.top = 20;
document.addToRootCanvas(box);         // into the window

const ctx = box.getContext("2d");
ctx.fillStyle = "#3366ff";
ctx.fillRect(0, 0, 200, 100);
```

`new Canvas(width, height)`: sizes in points (logical pixels). Leave one out (or pass `undefined`) and
the layout gives it. A new canvas has no context and no surface until `getContext()` is called.

`new Canvas(options)` takes the same in an object, and a layout: `new Canvas({ width: 200, height: 100 })`,
or `new Canvas({ layout: { flexGrow: 1, flexDirection: "row" } })`, where `layout` is what
[`setLayout()`](#setlayoutstyle-the-style-with-the-names-of-css) takes.

The window has a root canvas, which has no JS object: `document.addToRootCanvas(canvas)` adds a canvas
to it. With `dom="none"`, `document.canvas` is already there (the whole window): add your canvases to it
(`document.canvas.add(box)`). In a standard application the DOM already put its own viewport canvas there:
use a `<canvas>` element there rather than native canvases next to the DOM.

| Method | What it does |
|---|---|
| `parent.add(child)` | Appends `child` as the last child (alias `addSubCanvas`). A canvas that has a parent is moved. Fires `mount` on `child`. Throws if `child` is `parent`. |
| `parent.insertBefore(child, ref)` / `insertAfter(child, ref)` | Inserts at that place, in drawing order and in layout order. `ref` null: appends. `mount` only fires when the canvas ends up last. |
| `canvas.removeFromParent()` | Takes it (and its children) out of the tree. |
| `getParent()`, `getFirstChild()`, `getLastChild()`, `getNextSibling()`, `getPrevSibling()` | Navigation, `null` when there is none. |
| `getChildren()` | An array of the children, in order. |
| `bringToFront()` / `sendToBack()` | Moves the canvas to the end / start of its parent's children. |
| `canvas.id = "name"`, `document.getCanvasById("name")` | Find a canvas by a name. `canvas.idx` is a unique number, `document.getCanvasByIdx(n)` finds it. |
| `canvas.ctx` | The context, or `null`. |

Children are drawn after (over) their parent, and a later sibling over an earlier one. There is no
`z-index`: change the order with `insertBefore()`, `bringToFront()`, `sendToBack()`.

A canvas keeps its children alive (the GC traces them through it), and the context of a canvas lives as
long as the canvas. The root canvas doesn't: **a canvas added with `addToRootCanvas()` that no variable
refers to is collected at the next collection and disappears**. Keep a reference to the top canvases you add
(`document.canvas` is a property of the document: what is added to it is kept).

## Layout

Every canvas is a Yoga node. A parent lays its children out as a flexbox container (Yoga's defaults:
`flexDirection: "column"`, `alignItems: "stretch"`). There are two ways to give the style; don't mix them
on one canvas.

### Layout properties

Set them on the canvas. Lengths are numbers (points) or strings with a percentage (`"50%"`); `undefined`
or `null` unsets.

| Properties | Values |
|---|---|
| `width`, `height`, `minWidth`, `minHeight`, `maxWidth`, `maxHeight` | number or `"N%"`. Read back as a number, `"50.00%"`, or `undefined`. |
| `left`, `top`, `right`, `bottom` | number or `"N%"`. In the flow they are offsets; out of it they place the canvas. |
| `marginLeft`/`Right`/`Top`/`Bottom`, `paddingLeft`/`Right`/`Top`/`Bottom` | number or `"N%"` |
| `position` | `"relative"`: out of the flow, placed by `left`/`top` in its parent. `"absolute"`: out of the flow, placed relative to the window (its parent's position isn't added) and not clipped by its parents. `"fixed"`: in the flow, but not moved when its parent scrolls. Anything else: in the flow. Reads `"default"` for the last one. |
| `display` | `"none"` takes the canvas out of the layout; anything else puts it back. Reads `"flex"` or `"none"`. |
| `flexDirection` | `"row"`, `"column"`, `"row-reverse"`, `"column-reverse"` |
| `flexWrap` | `"nowrap"`, `"wrap"`, `"wrap-reverse"` |
| `justifyContent` | `"flex-start"`, `"center"`, `"flex-end"`, `"space-between"`, `"space-around"`, `"space-evenly"` |
| `alignItems`, `alignSelf`, `alignContent` | `"flex-start"`, `"center"`, `"flex-end"`, `"stretch"`, `"baseline"`, `"space-between"`, `"space-around"`, `"space-evenly"`, `"auto"` |
| `flexGrow`, `flexShrink` | number (negative values become 0) |
| `flexBasis` | number or `"auto"` |
| `aspectRatio` | number (at least 0.1), `null` unsets |
| `gap`, `rowGap`, `columnGap` | number or `"N%"` of the container; `undefined` unsets |
| `overflow` | `true` (default): children are drawn outside the canvas. `false`: they are clipped to it. |
| `coating` | Room in points around the canvas where its context can draw (a shadow that goes out of the box). The context is translated by it. |

`setSize(width, height)` sets both sizes at once.

Two differences with CSS: a child out of the flow
(`"relative"` or `"absolute"`) without `left` (or `top`) starts at the edge of its parent, not after its
padding; percentages of such a child are relative to the padding box of its parent.

### `setLayout(style)`: the style with the names of CSS

`canvas.setLayout(style)` gives Yoga a whole style with the names and meanings of CSS (what the DOM uses
for its boxes). Every property is set: one missing from `style` goes back to its initial value. The
canvas then uses the standard behaviour of Yoga, without the two differences above.

Read properties: `position` (`"static"`, `"relative"`, `"sticky"` are in the flow; `"absolute"` is placed
in its parent, as in CSS; `"fixed"` is absolute and not scrolled), `display` (`"none"`, `"contents"`, else
flex), `boxSizing` (`"border-box"` by default, or `"content-box"`), `overflow` (`"hidden"` and
`"scroll"` clip), `flexDirection` (column by default), `flexWrap`, `justifyContent`, `alignItems`,
`alignSelf`, `alignContent`, `flexGrow`, `flexShrink`, `flexBasis`, `aspectRatio`, `width`, `height`,
`minWidth`, `minHeight`, `maxWidth`, `maxHeight`, `rowGap`, `columnGap` (no `gap`), `top`, `right`,
`bottom`, `left`, `margin*` (`"auto"` allowed), `padding*`, `border*Width` (`borderTopWidth`...). Lengths:
a number, `"N%"`, `"auto"`, or nothing.

```js
card.setLayout({ flexDirection: "row", width: "100%", paddingLeft: 12, paddingRight: 12,
                 borderBottomWidth: 1, marginTop: "auto" });
other.setLayout(card);   // copies the style of another canvas
```

A canvas can be made with its layout: `new Canvas({ layout: style })` is `new Canvas()` then
`setLayout(style)`, and `new Canvas({ layout: card })` copies the style of `card`. The size is then in the
layout (`layout: { width: 200, height: 100 }`), not in the `width` and `height` of the options, which the
layout replaces as it replaces everything else.

```js
const row = new Canvas({ layout: { flexDirection: "row", alignItems: "center", columnGap: 10 } });
```

`setLayout()` reads some forty properties. To animate one length, use the setters that change only it:

- `canvas.setLayoutLength(which, value)`: `which` is 0 `top`, 1 `right`, 2 `bottom`, 3 `left`,
  4 `width`, 5 `height`, 6 `minWidth`, 7 `minHeight`, 8 `maxWidth`, 9 `maxHeight`; `value` as in
  `setLayout()`.
- `canvas.setLayoutPosition(left, top)`: both at once.

### Reading the result

The layout is computed once per frame, after the `requestAnimationFrame()` callbacks. What you read is
the result of the last frame:

| Read | Gives |
|---|---|
| `getDimensions()` | `{width, height, left, top, aleft, atop}`: size, position in the parent (`left`, `top`), position in the window (`aleft`, `atop`). All `NaN` before the first layout. |
| `layoutWidth`, `layoutHeight`, `layoutLeft`, `layoutTop` | The same without allocating an object (`NaN` before the first layout). |
| `clientWidth`, `clientHeight` | Size plus twice the `coating`. |
| `innerWidth`, `innerHeight` | Size of what the canvas contains (its children), what it can scroll. |
| `getVisibleRect()` | `{left, top, width, height}`: the part of the canvas not clipped by its parents, in the window. |

`canvas.setMeasure(paragraph)` sizes a leaf canvas from a text: see [Text](text.md), and
[`setBox()`](#boxes-setbox) to paint it without drawing code.

## Showing, hiding, order, opacity

- `hide()` / `show()`, or `visible = false/true`: a hidden canvas (and its children) isn't drawn and gets
  no events, but keeps its place in the layout. `display = "none"` removes it from the layout.
- `opacity` (0 to 1): multiplied by the opacity of the parents. Each canvas is drawn with its product: it
  isn't a group opacity, overlapping translucent children show through each other. At 0 the canvas and its
  children aren't drawn and get no events.
- `clear()`: clears what the context drew (transparent).
- `requestPaint()`: the `paint` event comes again before the canvas is next drawn.

## Events

Canvases are event targets: `addEventListener(name, fn)` (alias `on`), `removeEventListener(name, fn)`
(without `fn`: all the listeners of that name), `fireEvent(name, object)` (alias `emit`), and an
`on<name>` property. An event object has `stopPropagation()` and `preventDefault()`.

| Event | When | Fields |
|---|---|---|
| `paint` | During a frame, before the canvas is drawn, when it needs painting: the first time it's displayed, after its size changed, after `requestPaint()`, when it shows again after `contextlost`. Never while hidden or clipped out. | |
| `contextlost` | Its surface was given to another canvas (see [Long lists](#long-lists)): `getContext()` makes a new context, and `load` and `paint` come again when it shows. Only for a canvas painted by a `paint` listener. | |
| `resize` | During a frame, when the layout gave it another size (the 2D context was resized, its content kept). | |
| `load` | The first time the canvas is in a visible place of a frame. | |
| `mount` | When it's put at the end of a parent (`add()`, `addToRootCanvas()`...) or moved by `bringToFront()` or `sendToBack()` (synchronous). Inserting it between two siblings doesn't fire it. There is no `unmount`. | |
| `change` | What the canvas contains changed size. | `property` (`"contentWidth"`, `"contentHeight"`), `value` |
| `mousedown`, `mouseup`, `dblclick` | Button pressed, released, second click. | `x`, `y`, `clientX`, `clientY`, `layerX`, `layerY`, `target`, `which` (1 left, 2 middle, 3 right), `shiftKey`, `ctrlKey`, `altKey`, `metaKey`. `mousedown` and `mouseup` can also have `touch` (a finger made it) and `cancelled` (the system took it back) |
| `mousemove` | The mouse moved over it. | the same plus `xrel`, `yrel`, without `which` |
| `dragstart`, `drag`, `dragend` | On the canvas the left button was pressed on, when the mouse moves with the button down (from the first move, no threshold), and at the release. | the same as `mousemove` (`xrel` and `yrel` for `drag` only), `source` (the canvas itself), `target` (the canvas under the mouse) |
| `dragover` | On the canvas under the mouse while another one is dragged. | `source` (the dragged canvas), `target` (this one), `xrel`, `yrel` |
| `drop` | On the canvas under the mouse when the drag ends. | `source` (the dragged canvas), `target` |
| `scroll` | See [Scrolling](#scrolling). | |

How mouse events are delivered:

- They are dispatched once per frame, after the frame, with the positions of that frame.
- The target is the topmost canvas whose rectangle contains the point (clipped by the parents that have
  `overflow = false`), whether it has a context or not: a transparent canvas over others takes their
  events. Hidden canvases and canvases with opacity 0 get none.
- The event then goes up through the parents. `target`, `layerX` and `layerY` (relative to the target)
  are the same for all of them. `stopPropagation()` stops it.
- There is no `click`, `mouseover`, `mouseout` nor `mouseenter`: use `mouseup` on the canvas that got the
  `mousedown`, and compare `e.target` in a `mousemove` listener on a parent. The window tells when the
  mouse leaves it: `window._onmouseleave` ([Window and input](window.md)).
- While the left button is held, the moves of the mouse that are out of the window, and its release there,
  go to the canvas that was pressed, then up through its parents: `x` and `y` are then out of the window.
- Clicks can't be simulated from outside the process. Tests call `canvas.fireEvent("mousedown", {...})`.

The cursor shown is the `cursor` of the canvas under the mouse, or of its closest parent that has one:
`"default"`, `"text"`, `"pointer"`, `"grab"`, `"grabbing"`, `"crosshair"`, `"col-resize"` (`"ew-resize"`),
`"row-resize"` (`"ns-resize"`), `"w-resize"`, `"e-resize"`, `"n-resize"`, `"s-resize"`, `"none"`. An
unknown name leaves the cursor as it was.

In a window without title bar, set `canvas.windowDrag = true` on the canvases the user can move the window with: see
[Your first application](../getting-started/first-application.md#a-window-without-title-bar).

## Scrolling

`scrollableY = true` (and/or `scrollableX`, or `scrollable` for both) makes the wheel and the trackpad
scroll the children of the canvas. Set `overflow = false` too, or what is scrolled out stays visible.

On macOS a scroll is what AppKit says it is: the distance in points of each event (the acceleration of the
system is in it, and so is the momentum: the system keeps sending events once the fingers left the
trackpad), read as it is. So:

- What is scrolled is the closest scrollable canvas, from the one under the mouse up, **that can move that
  way**: one that is at its end lets the one around it scroll.
- A gesture of the trackpad (or of a Magic Mouse) scrolls the canvas it started on until it ends, its momentum
  included, wherever the mouse goes meanwhile. A notch of a wheel is an event of its own.
- One axis at a time: the one the event moves the most.
- Positions aren't whole numbers: `scrollTop` is kept on a pixel of the display (half a point with a ratio of
  2), and what a slow scroll leaves is added to the next one.
- There is no bounce at the ends yet.

On Linux the distance is the notches SDL counts, 64 points each, without gestures nor momentum.

- `scrollTop`, `scrollLeft`: read and set. The wheel stops at the size of the content (`innerHeight`,
  `innerWidth`) unless `allowNegativeScroll = true`. A value set by a script can go past the end of the
  content. A negative one becomes 0, unless `allowNegativeScroll` is true.
- Children with `position = "fixed"` don't move.
- The `scroll` event goes to the canvas that is about to scroll, and doesn't bubble: `x`, `y` (the mouse), `relX`, `relY` (the amount), `velocityX`, `velocityY`, `state`
  (0 start, 1 move, 2 end). `preventDefault()` cancels the scroll.
- Every canvas under the mouse, from the first one up, also gets a `mousewheel` event (`xrel`, `yrel`: points,
  positive away from the user and to the left; `x`, `y`), whether something scrolls or not: what a zoom or a
  list of its own uses. Cancelling it doesn't stop the scroll.
- `window.scrollWheel(x, y, dx, dy, state, flags)` does what the system does, for tests: a scroll of
  (`dx`, `dy`) points with the mouse at (`x`, `y`); `state` 0 starts a gesture, 1 moves (the default), 2 ends;
  `flags` 1 for a gesture, 3 for its momentum, 0 (the default) for a notch of a wheel.

## Surfaces and records: what a canvas costs

A 2D context either draws into a **surface** (a GPU texture of the size of the canvas, in pixels of the
display) or **records** what is drawn and replays the record onto the window at each frame drawn.

| | Surface (the default) | Record (`getContext("2d", { record: true })`) |
|---|---|---|
| Memory | width × height × ratio² × 4 bytes | none for the pixels |
| Drawing on it | a render pass of its own | free until the frame |
| Each frame drawn | its texture is composed (cheap) | the record is replayed (cheap for a few shapes) |
| Repainting every frame | expensive | cheap |

Ask for a context that records, `canvas.getContext("2d", { record: true })`, for canvases that are
painted as a whole in their `paint` listener (UI pieces, labels, shapes). The option is read when the
context is made, by the first `getContext()` of the canvas. Measured with 2,000 canvases of 40 px at 120 Hz:
static, 59 % of a core with surfaces / 49 % with records; all repainted at each frame, 40 ms per frame
(25 fps) with surfaces / 8.6 ms (120 fps) with records. A canvas that is drawn bit by bit over time (a
paint program, a plot that accumulates) should keep its surface.

A recording context gets a surface for good (`canvas.ownSurface` then reads `true`, and it's never taken
back) when something needs pixels:

- `getImageData()`, `putImageData()`, `toDataURL()`, or the canvas used as a source (`drawImage(canvas)`,
  a WebGL texture);
- `clearRect()` of a part of the canvas, or `clear()` inside a clip (clearing the whole canvas only
  forgets the record);
- a `globalCompositeOperation` other than `"source-over"`;
- a shader or moved vertices;
- 5 frames drawn over each other without clearing in between.

Other costs to know:

- **Records that are expensive to replay are cached.** A record that didn't change for 3 frames is
  drawn once into a texture if it has a path that isn't a rectangle or an oval, a shadow, an SVG image, or 8 simple
  shapes or more. The texture is kept until the canvas is drawn again or isn't displayed for 3 frames. When it shows again, the
  texture is drawn again from the record, without a `paint` event.
- **What is kept has a budget.** These textures, the ones of the pictures and of the text are what
  `window.cacheBudget` limits (256 MB by default, 96 MB on a phone): over it, what was used the longest ago is
  dropped. The surfaces of the canvases aren't in it: a canvas keeps its own.
- **Translucent records.** A recorded canvas with `opacity < 1` that draws one shape (a rect, a rounded
  rect, a path) is replayed with the opacity in its paints. One that draws several shapes, or a
  paragraph, needs a layer (about 20 µs per canvas per frame) while it changes; after 3 frames without a change it's
  kept in a texture. 1,000 translucent discs that move,
  one shape each, take less than 8.3 ms per frame.
- **Big paths.** A path is drawn by the CPU (about 0.2 ms each for a big one) unless the surface is
  multisampled. A surface that draws 10 paths of more than 256×256 pixels in one frame becomes
  multisampled (8 samples, about 40 bytes per pixel) for good.
- **Surfaces are reused.** The surface of a destroyed canvas is given to the next canvas of the same size,
  or released after 1 to 2 s. So is the surface of a canvas that wasn't displayed for 3 frames, when another
  canvas of the same size needs one and the canvas is painted by a `paint` listener: it gets `contextlost`,
  then `paint` when it shows again. A canvas that was drawn outside a `paint` listener keeps its surface,
  and what it shows.
- **A canvas without context costs nothing to draw**: it's laid out and gets events, but isn't composed.
  Only call `getContext()` on canvases that draw something.

### Long lists

In a list that scrolls, rows come into sight and leave all the time. Paint each row in its `paint` listener
and make its context there, so a row that is never displayed has none:

- **With records** (`getContext("2d", { record: true })`), a row is painted once. When it comes back, its
  record is drawn again by nidium, without JS. A row that is expensive to draw is kept in a texture while it's
  displayed, and the texture is given back when it leaves.
- **With surfaces**, the rows that left give theirs to the rows that come: each row that comes is painted
  again, and has to make a new context after `contextlost`. Rows that are drawn once, without a `paint`
  listener, keep their surface: one texture per row, for as long as the row exists.

Rows that are out of sight cost almost nothing per frame, whatever they contain: a frame doesn't go through
the canvases of a row when all the row draws is out of what its list shows.

Measured with `tests/bench/list` (rows of 400 × 40 with a shadow, a gradient, paths and two lines of text,
20 in sight, scrolled at 120 Hz on an Apple M5 Max): 300 rows scrolled up and down take 0.42 ms per frame with
records and no JS once every row was painted, 0.51 ms with surfaces and 60 paints a second. Both keep the
memory of the rows in sight, plus about 18 KB per row painted for the records.

What the frame does with all this (frames only when something changed, frames that draw nothing new are
skipped, partial redraw on macOS) is in [How nidium is designed](../concepts/architecture.md) and
[Performance](../concepts/performance.md). In short, a canvas that didn't change costs its share of the
layout, and nothing on the GPU, as long as nothing over or under it changed.

## Boxes: `setBox()`

A canvas that is a box of an interface (a background, round corners, borders, shadows, an outline, a text)
needs no drawing code and no context:

```js
const card = new BoxStyle({
    background: "#ffffff", radius: 8,                 // or "50%" (of the smallest side)
    borderWidth: 1, borderColor: "#dddddd",           // or [top, right, bottom, left]
    shadows: [{ x: 0, y: 2, blur: 8, spread: 0, color: "rgba(0, 0, 0, 0.2)", inset: false }],
    outline: { width: 2, offset: 1, color: "#0a66e4" },
    effect: null                                      // a BackgroundEffect behind it, see below
});
const label = new Paragraph();

label.begin(new TextStyle({ size: 14, color: "#222222" }));
label.text("A label");

canvas.setLayout({ paddingLeft: 12, paddingRight: 12, paddingTop: 8, paddingBottom: 8 });
canvas.setMeasure(label);          // the size is the one of the text, with the paddings
canvas.setBox(card, label);        // what it paints
```

- `canvas.setBox(style, paragraph)`: either can be `null`; with both (`setBox(null)`) the canvas isn't a
  box anymore. The text is inside the paddings and the border widths **of the layout**: give
  `setLayout()` the `border*Width` of the style if the text must stay inside its borders.
- A `BoxStyle` can't be changed. Make one per look and share it; to change a box, give it another one.
- A box is painted again when its size changes, when `setBox()` is called and after `requestPaint()`. Its
  `Paragraph` is read then: after changing it, call `setMeasure()` again (if it sizes the canvas) and
  `requestPaint()`; also `requestPaint()` after a `setLayout()` that moves the text without changing the
  size of the canvas (other paddings).
- `coating` is set by `setBox()`: what the shadows and the outline need.
- A box has no `paint` event, `ctx` and `getContext()` are `null`, `clear()` does nothing. `setBox()` throws
  on a canvas that already has a context, or a surface size of its own.
- It's much lighter than a canvas with a 2D context that records, whose listener runs JS each time.
  It's composed as a record is (above). The DOM paints its boxes with it.

## Background effects: blur, filters, shaders

What is **behind** a canvas, in its rectangle, can be something else than what is under it in the window: the same
thing blurred or with other colors, or what a shader gives. It's drawn when the canvas is composed, before what the
canvas draws, which needs nothing for it: a canvas without context can have one.

```js
const glass = new Canvas(300, 160);

glass.backgroundEffect = new BackgroundEffect({ blur: 20, radius: 16 });        // points
glass.backgroundEffect = new BackgroundEffect({ filter: "blur(20px) saturate(140%)", radius: "50%" });
glass.setBox(new BoxStyle({ background: "rgba(20, 20, 30, 0.4)", radius: 16,
                            effect: new BackgroundEffect({ blur: 20 }) }));     // in the corners of the box
glass.backgroundEffect = null;
```

| Option | |
|---|---|
| `blur` | In points: the standard deviation of the blur, as `blur()` in CSS. |
| `filter` | The functions of CSS: `blur()`, `brightness()`, `contrast()`, `saturate()`, `grayscale()`, `sepia()`, `hue-rotate()`, `invert()`, `opacity()` (no `drop-shadow()` nor `url()`). The blur comes first wherever it's written. |
| `radius` | Of the four corners: points, or `"N%"` of the smallest side. Without it, the one of the box. |
| `spread` | How far around the canvas the effect is drawn too, in points. The canvas gets no mouse events there. |
| `shader`, `uniforms` | See below. |

An effect can be shared by many canvases. Two on the same canvas: the one of `backgroundEffect` is drawn, not the one
of its box. The opacity of the canvas is the one of its effect too; an effect isn't clipped by the round corners of a
parent, only by its rectangle (`overflow = false`).

### Shaders

`shader` is a program in [SkSL](https://skia.org/docs/user/sksl/), the language of Skia, close to GLSL. (It isn't the
one of [`ctx.setShader()`](#shaders-on-a-canvas), which is about what the canvas drew.) `main()` is given a point,
from the top left corner of the canvas, and gives its color, **premultiplied** by its alpha. nidium declares:

- `uniform float2 resolution`: the size of the canvas, in points;
- `uniform shader backdrop`: what is under the canvas, after `blur` and `filter`. `backdrop.eval(point)` gives its
  color. Out of the canvas, it's mirrored.

```js
// Nothing is read: a rectangle drawn by the GPU, as cheap as a gradient
const sky = new BackgroundEffect({
    shader: `uniform float time; uniform half4 tint;
             half4 main(float2 at) {
                 float wave = sin(at.x / 40 + time) * sin(at.y / 30 - time);
                 return half4(tint.rgb + half3(0.2 * wave), 1);
             }`,
    uniforms: { time: 0, tint: "#204080" }
});

// What is under, blurred around the middle and fading into the window
const halo = new BackgroundEffect({
    blur: 12, spread: 80,
    shader: `half4 main(float2 at) {
                 float far = length(at - resolution / 2) / (resolution.x / 2 + 80);
                 return backdrop.eval(at) * half(1 - smoothstep(0.5, 1, far));
             }`
});

requestAnimationFrame(function draw(time) {
    sky.setUniform("time", time / 1000);            // each canvas that has it is drawn again
    requestAnimationFrame(draw);
});
```

A shader without `backdrop` in it is drawn over the filtered one, if there is a `blur` or a `filter`.
`setUniform(name, value)` takes a number, an array or a typed array, or a color for a uniform of three or four
components. An error of the shader is thrown by the constructor, with its line.

### What it costs

- **What is kept.** The filtered backdrop is an image the canvas keeps, made again only when something changed
  **under** it (a canvas moved, was drawn...). What moves over it, next to it, or a uniform that changes, costs no blur.
  `document.getFrameStats().backdrops` counts how many times one was made.
- A change under a part of it draws all of it again, and what is over it: a blur over something that moves at each
  frame is made at each frame.
- Measured with a card of 461×259 pixels in a window of 1280×720, on the GPU of a Raspberry Pi 4 (a small one): a blur
  made at each frame 4 ms, kept 0.8 ms, a shader that reads nothing 1 ms; a blur of the whole window 14 ms. On an M5
  Max, 0.1 ms. **A large blur costs less than a small one**: from 16 pixels up it's made on a smaller image.
- A shader that reads `backdrop` runs on each pixel of the canvas each time that part of the window is drawn.

## The 2D context

`canvas.getContext("2d")` returns the same context each time (`CanvasRenderingContext2D`). A canvas has
one context: asking for another kind returns `null` with a warning. The context has no `canvas` property.

`getContext("2d", options)` says how the context is made: `record: true` for a context that records
([above](#surfaces-and-records-what-a-canvas-costs)), `surfaceSize: { width, height }` for a surface of
its own size ([below](#a-surface-of-its-own-size)). The options are read once, when the context is made:
a canvas that has its context returns it and doesn't look at them.

Units: drawing is in points; the surface has the pixels of the display (`ctx.width`, `ctx.height`,
read-only, are in pixels: 200 for a 100-point canvas on a Retina display). With a `surfaceSize` (see
below) a unit is a pixel of the surface.

### What it has from HTML

- Rectangles: `fillRect(x, y, w, h)`, `strokeRect(x, y, w, h)`, `clearRect(x, y, w, h)`. Nidium adds
  optional corner radii: `fillRect(x, y, w, h, rx, ry)`, and the same for `strokeRect()`.
- Paths: `beginPath()`, `moveTo()`, `lineTo()`, `quadraticCurveTo()`, `bezierCurveTo()`,
  `arc(x, y, r, start, end, ccw)`, `arcTo()`, `rect()`, `closePath()`, `fill()`, `stroke()`, `clip()`,
  `isPointInPath(x, y)`. `roundRect(x, y, w, h, radius)` takes one radius (a number), not a list.
- State: `save()`, `restore()`, `translate()`, `rotate()`, `scale()`, `transform(a, b, c, d, e, f)`,
  `setTransform(a, b, c, d, e, f)`. A stroke uses the transform of the time it's drawn (width and dashes
  are scaled by it), as in HTML.
- Styles: `fillStyle` (a color, a gradient or a pattern), `strokeStyle` (a color or a gradient: no
  pattern), `lineWidth`, `lineCap`, `lineJoin`, `miterLimit`, `setLineDash()`, `getLineDash()`,
  `lineDashOffset`, `globalAlpha`, `globalCompositeOperation`, `shadowColor`, `shadowBlur`,
  `shadowOffsetX`, `shadowOffsetY`, `imageSmoothingEnabled`. Unlike HTML, a shadow is only drawn when `shadowBlur` is
  above 0, and strokes have none.
- Colors are the ones of CSS: `#rgb`, `#rgba`, `#rrggbb`, `#rrggbbaa` (alpha last), `rgb()`, `rgba()`,
  `hsl()` with commas or spaces, the names, `transparent`. Not `oklch()` nor `color-mix()`. `fillStyle`
  reads back as `#rrggbb` or `rgba(r, g, b, a)`.
- Gradients and patterns: `createLinearGradient(x0, y0, x1, y1)`, `createRadialGradient(x0, y0, r0, x1,
  y1, r1)`, `gradient.addColorStop(offset, color)`, `createPattern(image, repetition)` with an `Image`
  (`"repeat"`, `"repeat-x"`, `"repeat-y"`, `"no-repeat"`, and nidium's `"repeat-mirror"`).
- Images: `drawImage(source, x, y)`, `drawImage(source, x, y, w, h)`,
  `drawImage(source, sx, sy, sw, sh, dx, dy, dw, dh)`. The source is an `Image` ([Window and input](window.md):
  a bitmap, or a file of SVG, which is drawn again at the size asked and stays sharp)
  or a `Canvas` with a 2D or a WebGL context (what it has now; a WebGL canvas gives its drawing buffer,
  empty after a frame unless `preserveDrawingBuffer`). A source without picture draws nothing.
- Pixels: `createImageData(w, h)`, `getImageData(x, y, w, h)`, `putImageData(data, x, y)` (no dirty
  rectangle). See [Reading pixels](#reading-pixels-and-exporting).
- Text: `fillText(text, x, y)`, `strokeText(text, x, y)`, `measureText(text)` (only `width`),
  `textAlign` (`"left"`/`"start"`, `"center"`, `"right"`/`"end"`), `textBaseline` (`"alphabetic"`,
  `"top"`, `"middle"`, `"bottom"`; `"hanging"` and `"ideographic"` are drawn as `"alphabetic"`).

`globalCompositeOperation` takes `"source-over"`, `"source-in"`, `"source-out"`, `"source-atop"`,
`"destination-over"`, `"destination-in"`, `"destination-out"`, `"destination-atop"`, `"lighter"`,
`"darker"`, `"copy"`, `"xor"`, `"lighten"` (drawn as a color dodge, not as CSS's `lighten`). Reading it
returns `undefined` with a "Not implemented" warning.

### Text in the 2D context

The 2D context draws a string in one font, without shaping, fallback fonts nor line breaking: no emoji
from another font, no ligatures, no right-to-left. For real text use a `Paragraph` and
`ctx.drawParagraph(paragraph, x, y)` ([Text](text.md)). The font of the context is set with nidium's
properties below, or all at once with `ctx.font` and a CSS font (`"bold 14px Menlo"`):

| Property | |
|---|---|
| `fontSize` | Size in points (12 by default). |
| `fontFamily` | A font loaded with `document.loadFont()`, or a font of the system (`"Menlo"`, `"Helvetica Neue"`); an unknown name gives the default font (on macOS, Menlo if the name contains `mono`, `consol` or `code`). Lookups are cached. |
| `fontStyle` | A string containing `"bold"` and/or `"italic"`: synthetic bold and slant, not the bold face of the family. |
| `fontSkew` | The slant used for `"italic"`. |
| `fontFile` | A path to a font file used directly (throws if it can't be read). |
| `fontText` | A string kept with the state and given back; the context doesn't read it. |

`fillText()` ignores a `maxWidth` argument. `breakText(text, maxWidth)` returns `{height, lines}`: the
text broken in lines that fit (simple word wrapping). Reading `fontSize`, `fontFamily`, `fontStyle`,
`fontSkew` or `fontFile` returns `undefined` with a warning.

### Nidium's additions

| Method | |
|---|---|
| `roundRect(x, y, w, h, radius)` | A rounded rectangle in the path (can be used as a clip). |
| `boxShadow(x, y, w, h, radius, offsetX, offsetY, blur, spread, color, inset)` | A shadow as CSS's `box-shadow` draws it: only around the box (nothing under a transparent box), or only inside it with `inset`. |
| `boxBorders(x, y, w, h, radius, widths, colors)` | Borders of a box: `widths` and `colors` are 4-element arrays (top, right, bottom, left); a side without color isn't drawn. Each side goes up to the diagonal of its corners. |
| `iTransform(a, b, c, d, e, f)` | Applies the inverse of this matrix. |
| `transform(a, b, c, d, e, f, angle)` | A seventh argument rotates after the transform. |
| `getPathBounds()` | `{left, right, top, bottom}` of the current path (in pixels of the surface, see Pitfalls). |
| `drawParagraph(paragraph, x, y)` | Draws a laid out paragraph, its top left corner at (x, y). |
| `attachFragmentShader(glsl)`, `setShader(glsl)`, `setVertexOffset(i, x, y)` | See [Shaders](#shaders-on-a-canvas). |

### Not there

`getTransform()`, `Path2D`, fill rules, `isPointInStroke()`, `createConicGradient()`, `filter`,
`direction`, `letterSpacing`, the metrics of `measureText()` other than `width`, `ctx.canvas`,
`toBlob()`.

### A surface of its own size

By default the surface follows the layout, in pixels of the display, and a unit is a point.
The `surfaceSize` option of `getContext()` gives the surface that many pixels whatever the layout does:
the frame stretches it to the canvas, and a unit of the context is a pixel of the surface (what the
bitmap of an HTML `<canvas>` is). It's an option of every kind of context (2D, WebGL, WebGPU). Such a
canvas has pixels: its 2D context doesn't record, whatever `record` says.

```js
const plot = new Canvas(300, 150);
const ctx = plot.getContext("2d", { surfaceSize: { width: 600, height: 300 } });   // sharp on a 2x display
ctx.width;                       // 600
```

`canvas.setSurfaceSize(width, height)` then gives the surface another size (what was drawn is kept, in
pixels). It returns `false` (and changes nothing) on a canvas whose context was made without a surface
size. Called before `getContext()`, it does what the option does.

## Shaders on a canvas

A fragment shader can process what the 2D context drew, at each frame the canvas is composed. It's
written in the GLSL of WebGL 1 (GLSL ES 1.00). nidium declares:

- `uniform sampler2D n_texture`: what the canvas drew (premultiplied colors);
- `varying vec2 n_TexCoord`: the coordinate of the pixel in `n_texture`;
- `uniform vec2 n_Resolution`: the size of the canvas in pixels;
- `gl_FragCoord`: relative to the canvas, from its bottom left corner, in pixels.

Write premultiplied colors to `gl_FragColor`; transparent output is allowed.

```js
const ctx = canvas.getContext("2d");
const uniforms = ctx.setShader(`
    uniform float amount;
    void main() {
        vec4 c = texture2D(n_texture, n_TexCoord);
        gl_FragColor = vec4(mix(c.rgb, vec3(dot(c.rgb, vec3(0.3, 0.59, 0.11))), amount), c.a);
    }`);
uniforms.amount = 0.5;           // sets the uniform
```

- `ctx.setShader(glsl)` (JS, `src/Embed/additions/Context.js`, loaded in every application) compiles the
  shader and returns an object with one property per active uniform of type `float`, `vec2`-`vec4`,
  `int`, `ivec2`-`ivec4`: assigning it sets the uniform (an array for the vectors). `setShaderFile(path)`
  reads the shader from a file.
- `ctx.attachFragmentShader(glsl)` is the native call: it throws "Failed to compile GLSL shader" on an
  error (the compiler's message, with the line, is in the log) and returns a program object with `getUniformLocation(name)` (-1 when there is none),
  `getActiveUniforms()` (`[{name, location, type}]`), `uniform1i`, `uniform1f`, `uniform1iv`...
  `uniform4iv`, `uniform1fv`... `uniform4fv` (`(location, value)`, arrays or typed arrays).
- `detachFragmentShader()` does nothing: a canvas keeps its shader. Use another canvas.
- `ctx.setVertexOffset(index, x, y)` moves a vertex of the 4×4 grid the canvas is drawn with (index =
  row × 4 + column, from the top left one). The offset is in the coordinates of the window: 1 is half of
  it, and y goes up. On macOS vertices can move out of the canvas.

Cost: a canvas with a shader or moved vertices always has a surface. On macOS (Metal) the program runs in
ANGLE into an image of its own, and only again when the canvas was drawn or a uniform changed. With
OpenGL (Linux) such a canvas is drawn directly, and the window is drawn again at every frame while it's
displayed (no frame skipping).

## Reading pixels and exporting

- `getImageData(x, y, w, h)` returns `{width, height, data}` (`data` is a `Uint8ClampedArray`, RGBA,
  not premultiplied). **Coordinates and sizes are pixels of the surface**, not points: on a 2x display the
  pixel under point (10, 10) is at (20, 20). It reads back from the GPU and gives a recording canvas a
  surface. A size of 0 or less throws.
- `putImageData(data, x, y)`: in pixels of the surface. `data` comes from `getImageData()` or
  `createImageData()`; a plain object is refused.
- `canvas.toDataURL()`: a PNG of what a 2D or a WebGL context has, as a `data:image/png;base64,...` string
  (`"data:,"` when there is nothing to read). Any type asked gives a PNG.
- The whole window: `document.getScreenData()` ([Window and input](window.md)).

## Performance rules

1. Create a context only for canvases that draw. A canvas used only for layout or events costs nothing
   to compose.
2. Use a context that records (`getContext("2d", { record: true })`) for canvases that are repainted as
   a whole, and draw in a `paint` listener with `requestPaint()` when something changes: `paint` isn't
   called while the canvas is hidden, so animations driven from `paint` stop by themselves.
3. Avoid what gives a recording canvas a surface (reading pixels, partial `clearRect()`, other blend
   modes) on canvases that are many or repainted often.
4. Translucent canvases are cheap when they draw one shape. Several shapes in a translucent recorded
   canvas cost a layer (20 µs each) in every frame where the canvas changes.
5. Animate with `left`/`top` or `setLayoutLength()`, not by redrawing: a canvas that only moves keeps its
   texture or record.
6. Stop `requestAnimationFrame()` loops and timers when nothing moves: any JS that runs causes a frame
   (layout included), even when nothing is drawn.
7. Set `fontFamily`/`fontSize` once per change rather than before each `fillText()` if you can; prefer
   `Paragraph` for text that is laid out.
8. Measure with `document.getFrameStats()` ([Window and input](window.md)): frames run versus frames drawn.

## Pitfalls

- A canvas added to the root with `document.addToRootCanvas()` must stay referenced from JS, or the GC
  collects it and it disappears.
- `getImageData()`, `putImageData()`, `isPointInPath()` and `getPathBounds()` work in pixels of the
  surface (points × `window.devicePixelRatio` unless the canvas has a `surfaceSize`), while drawing is in
  points.
- `drawImage(canvas, x, y)` draws the source at its size in its own units: a 40-point canvas is 40 points wide,
  whatever the display. The source rectangle (`sx`, `sy`, `sw`, `sh`) is in the same units. For a canvas with a
  `surfaceSize`, they are its pixels.
- `fontSize`, `fontFamily`, `fontStyle` and `globalCompositeOperation` can't be read back: use `save()` and
  `restore()` rather than keeping the old value yourself.
- `getDimensions()` and the `layout*` getters are the result of the last frame: `NaN` before the first
  layout, and stale right after `add()`, `bringToFront()`, `insertBefore()` or a style change, until the
  next frame.
- `position = "absolute"` is relative to the window and escapes the clip of the parents; `"relative"` is
  what places a child inside its parent. In `setLayout()`, `"absolute"` has its CSS meaning.
- Don't mix the layout properties and `setLayout()` on the same canvas: `setLayout()` replaces the whole
  style.
- Opacity isn't group opacity: overlapping children of a translucent parent show through each other.
- A transparent canvas without context still takes the mouse events of what is under it. There is no
  `click` event.
- `record` and `surfaceSize` are read by the `getContext()` that makes the context: the next ones return
  the same context, whatever they are given. (`canvas.ownSurface = false` and `canvas.setSurfaceSize()`
  before the first `getContext()` are the older way to say the same, and still work; setting
  `ownSurface = true` on a context that records gives it a surface, setting `false` after does nothing.)
- `strokeStyle` doesn't take a pattern; `createPattern()` of the native context only takes an `Image`.
- The context of a native canvas has no `canvas` property.
- `detachFragmentShader()` does nothing.
- `setZoom()` and `setScale()` are leftovers that the compositor doesn't apply consistently: don't use
  them; draw with a transform instead.
