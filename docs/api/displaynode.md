---
title: DisplayNode
description: "A node of a DisplayTree: an element, which has a style and children, or a text"
group: Style and display
---

# DisplayNode

A node of a `DisplayTree`: an element, which has a style and children, or a text.

As long as you hold a node, its parents and children aren't collected.

## Constructor

### new DisplayNode()

```ts
new DisplayNode(text?: string, data?: any)
```

Creates an element, or a text if you pass a string.

- `text`: The text of a text node. Leave it out for an element
- `data`: Any value you want to attach to the node

## Properties

### className

```ts
className: string
```

The classes of an element styled by its tree. Write only.

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### clientHeight

```ts
readonly clientHeight: number
```

The height of the box inside its borders. 0 for a node without a box. Reading it lays out what you just changed.

### clientWidth

```ts
readonly clientWidth: number
```

The width of the box inside its borders. 0 for a node without a box. Reading it lays out what you just changed.

### data

```ts
data: any
```

Any value you want to attach to the node.

### firstChild

```ts
readonly firstChild: DisplayNode | null
```

The first child, or null.

### hasCanvas

```ts
readonly hasCanvas: boolean
```

True for an element that has its own box.

### id

```ts
id: string
```

The id of an element styled by its tree. Write only.

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### isSpan

```ts
readonly isSpan: boolean
```

True for an inline element that is part of the text of the box around it: it has no canvas.

### isStyled

```ts
readonly isStyled: boolean
```

True for an element styled by its tree.

### isText

```ts
readonly isText: boolean
```

True for a text.

### lastChild

```ts
readonly lastChild: DisplayNode | null
```

The last child, or null.

### leaf

```ts
leaf: boolean
```

Set it to true to keep the children of an element from being displayed. Write only.

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### lineBreak

```ts
lineBreak: boolean
```

True for an element that ends a line of the text around it, and displays nothing else.

### namespace

```ts
namespace: string
```

The namespace of an element styled by its tree, if it isn't the one it was created with. Write only.

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### nextSibling

```ts
readonly nextSibling: DisplayNode | null
```

The next node in the parent, or null.

### image

```ts
image: Image | null
```

A loaded [`Image`](image.md) to show in the box of the element, inside its paddings and its borders. For an element
styled by a stylesheet, `object-fit` and `object-position` place it, and `border-radius` rounds its corners. The image
doesn't size the box: give it a width and a height. Setting an image that isn't loaded throws.

### noBackground

```ts
noBackground: boolean
```

Set it to true to keep the background of an element from being painted. Write only.

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### parent

```ts
readonly parent: DisplayNode | null
```

The parent element, or null.

### previousSibling

```ts
readonly previousSibling: DisplayNode | null
```

The previous node in the parent, or null.

### scrollHeight

```ts
readonly scrollHeight: number
```

The height of the content of the box, or `clientHeight` if that's larger. Reading it lays out what you just changed.

### scrollLeft

```ts
scrollLeft: number
```

How far the box is scrolled sideways. See `scrollTop`.

### scrollTop

```ts
scrollTop: number
```

How far the box is scrolled down, in points. Setting it scrolls an element whose style scrolls (`overflow: auto` or
`scroll`, or the `scrollY` of a [`DisplayStyle`](displaystyle.md)), and does nothing on any other. The position is
clamped after the next layout, so content you just added counts.

```js
list.appendChild(row);
list.scrollTop = 1e6;    // to the end
```

### scrollWidth

```ts
readonly scrollWidth: number
```

The width of the content of the box, or `clientWidth` if that's larger. Reading it lays out what you just changed.

### styleText

```ts
styleText: string
```

The declarations of an element styled by its tree, as in a style attribute. Write only.

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### text

```ts
text: string | null
```

The text of a text node, or null for an element.

## Methods

### appendChild()

```ts
appendChild(node: DisplayNode): DisplayNode
```

Adds a node at the end of this element. The node is removed from its previous parent.

### closest()

```ts
closest(selector: string): DisplayNode | null
```

Returns the closest element that matches a selector: this element, or the first of its parents that does. For an element styled by its tree.

- `selector`: A CSS selector, or a list of selectors. An error is thrown if it's invalid
- Returns: the element, or null

```js
// Which row was pressed, from what is under the mouse
var row = tree.nodeAt(x, y)?.closest(".row");
```

See also: [`matches()`](#matches), [`DisplayTree.nodeAt()`](displaytree.md#nodeat)

### computed()

```ts
computed(property: string, pseudo?: string | null, displayed?: boolean): string
```

Returns the computed value of a property, as CSS writes it. For an element styled by its tree, once a frame has styled it.

- `property`: The name of a property (the value of a shorthand is built from the computed values of its longhands)
- `pseudo`: The name of a pseudo-element, without colons (`before`, `after`, `placeholder`, `marker`, `selection`, `first-letter`, `first-line`, `backdrop`, `file-selector-button`), to get its value instead of the element's
- `displayed`: True to get colors as they are painted: in sRGB, as `rgb()` or `rgba()`, however they were written (`oklch()`, `color(display-p3 ...)`). Default: `false`, the computed value as it is
- Returns: the value, or an empty string

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### fromWindow()

```ts
fromWindow(x: number, y: number): { x: number, y: number } | null
```

Converts a point of the window to a point of the box of the node, such as the position of the mouse. Transforms are undone: the result is relative to the top left corner of the box as it was laid out.

- `x`: The point, from the left of the window
- `y`: The point, from the top of the window
- Returns: the point in the box, or null if the node isn't displayed

See also: [`toWindow()`](#towindow)

### getBounds()

```ts
getBounds(now?: boolean): {
  /** Left */
  left: number
  /** Top */
  top: number
  /** Width */
  width: number
  /** Height */
  height: number
} | null
```

Returns the area where the node is displayed, as of the last frame. With `getBounds(true)`, what changed since is styled and laid out first. For a span, it's the area its text covers. For a node with a transform, or in one, it's the smallest rectangle around what is displayed.

- `now`: True to include what changed since the last frame. False by default
- Returns: the area in the window, or null if the node isn't displayed

### toImage()

```ts
toImage(options?: {
  /** Pixels per point. Default: the pixel ratio of the display */
  scale?: number
  /** Default: "image/png" */
  type?: "image/png" | "image/jpeg"
  /** Quality of a JPEG, from 0 to 1. Default: 0.9 */
  quality?: number
  /** Color under the node. Default: transparent for a PNG, white for a JPEG */
  background?: string
}): {
  /** Width in pixels */
  width: number
  /** Height in pixels */
  height: number
  /** Type of the image */
  type: string
  /** The encoded image */
  data: ArrayBuffer
} | null
```

Draws the node with everything in it, and returns it as an encoded image. What changed since the last frame is styled and laid out first.

The node is drawn again at the scale you ask for, so text and shapes stay sharp. It doesn't have to be visible in the window: its own transform, what clips it and what covers it don't matter. Content outside its box is cut.

- Returns: the image, or null if the node has no box
- Throws if the image would be larger than 16384 pixels on a side, or than 64 million pixels, or in a `paint` event

On Linux, a canvas with a shader isn't drawn.

### getOffset()

```ts
getOffset(from?: DisplayNode | null): {
  /** Left */
  left: number
  /** Top */
  top: number
  /** Width */
  width: number
  /** Height */
  height: number
} | null
```

Returns the area where the node was laid out, without transforms or scrolling. It includes what changed since the last frame.

- `from`: The node around this one whose content the position is in, from the inside of its borders. By default, the position is in everything the tree displays
- Returns: the area, or null if the node isn't displayed

### getRuns()

```ts
getRuns(): object[]
```

Returns the texts in the box of the node, as they were laid out at the last frame, before any transform. Each one contains the text and inline elements between two blocks. Meant for code that inspects the display (tests, tools).

Each text is an object with `left`, `top`, `width` and `height` (its canvas, in the window), `textLeft` and `textTop` (the start of its text, in the window), `textHeight` (the height of its lines), `lineCount`, `truncated` (true if it has more lines than it may show) and `placeholders` (the position of its inline boxes in the text: left, top, width and height of each, one after the other).

- Returns: one object per text, in document order

### insertBefore()

```ts
insertBefore(node: DisplayNode, before?: DisplayNode): DisplayNode
```

Adds a node to this element, before one of its children.

- `before`: A child of this element, or null to add the node at the end

### matches()

```ts
matches(selector: string): boolean
```

Checks if the element matches a selector. It supports the same selectors as the stylesheets of its tree, and reads the same data: the name, the `id`, the classes, the attributes and states set on the element, and its position in the tree. The element doesn't have to be styled or displayed first.

- `selector`: A CSS selector, or a list of selectors. An error is thrown if it's invalid
- Returns: false for a node that isn't styled by a tree

```js
var item = tree.createElement("item");

item.className = "row on";
item.setState("hover", true);

item.matches("item.on:hover");        // true
item.matches("list > item");          // false: it's nowhere yet
```

### querySelector()

```ts
querySelector(selector: string): DisplayNode | null
```

Returns the first element under this one that matches a selector, in tree order. Call it on `tree.root` to search the whole tree.

- `selector`: A CSS selector, or a list of selectors. `:scope` is this element. An error is thrown if it's invalid
- Returns: the element, or null

### querySelectorAll()

```ts
querySelectorAll(selector: string): DisplayNode[]
```

Returns every element under this one that matches a selector, in tree order.

- `selector`: A CSS selector, or a list of selectors. `:scope` is this element. An error is thrown if it's invalid
- Returns: an array, which isn't updated when the tree changes

```js
for (const row of tree.root.querySelectorAll(".row:not(.on)")) {
    row.className = "row on";
}
```

### remove()

```ts
remove(): void
```

Removes the node from its parent.

### scrollIntoView()

```ts
scrollIntoView(block?: string, inline?: string, margin?: number): boolean
```

Scrolls the scrolling boxes around the node until it's visible, using the positions of the last frame.

- `block`: Where to put it vertically: `"start"`, `"center"`, `"end"`, or `"nearest"` (the default: as little as possible, and not at all if it's already visible)
- `inline`: The same horizontally
- `margin`: Space to keep around the node, in points. Default: 0
- Returns: false if the node isn't displayed yet

### scrollTo()

```ts
scrollTo(left?: number, top?: number): void
```

Sets `scrollLeft` and `scrollTop`. An axis you leave out (`undefined` or null) doesn't move.

### setAttribute()

```ts
setAttribute(name: string, value: string | null): void
```

Sets an attribute of an element styled by its tree, for the selectors that read it.

- `name`: The name of the attribute
- `value`: The value, or null to remove the attribute

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### setState()

```ts
setState(name: string, on: boolean): void
```

Sets a state of an element styled by its tree, for the pseudo-class that matches it: 'hover', 'active', 'focus', 'checked', 'disabled'...

- `name`: The name of the pseudo-class
- `on`: True if the element is in that state

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### setStyle()

```ts
setStyle(style: DisplayStyle | null): void
```

Sets the style of an element. Without a style, the element and its children aren't displayed.

- `style`: The style, or null

See also: [`DisplayStyle`](displaystyle.md)

### toWindow()

```ts
toWindow(x: number, y: number): { x: number, y: number } | null
```

Converts a point of the box of the node to a point of the window, where it's displayed with its transforms.

- `x`: The point, from the left of the box
- `y`: The point, from the top of the box
- Returns: the point in the window, or null if the node isn't displayed

See also: [`fromWindow()`](#fromwindow)
