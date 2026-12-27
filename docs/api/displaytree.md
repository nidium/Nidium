---
title: DisplayTree
description: "An interface made of nodes and styles, displayed in a canvas. Nodes are elements, which have a style, or texts, as in a document"
group: Style and display
---

# DisplayTree

An interface made of nodes and styles, displayed in a canvas. Nodes are elements, which have a style, or texts, as in a document. nidium creates their boxes (canvases laid out by Yoga, paragraphs for the text, the painting of each box) and keeps them up to date when the tree changes.

The canvas keeps its tree (`canvas.displayTree`). Anything the canvas draws itself is under the boxes.

```js
var tree = new DisplayTree(document.canvas);
var node = new DisplayNode();

node.setStyle(new DisplayStyle({
    layout: {paddingLeft: 12, paddingTop: 8},
    box: new BoxStyle({background: "#ffffff", radius: 8}),
    text: new TextStyle({size: 14, color: "#222222"})
}));
node.appendChild(new DisplayNode("Some text"));
tree.root.appendChild(node);
```

## Constructor

### new DisplayTree()

```ts
new DisplayTree(canvas: Canvas)
```

Creates a tree whose nodes are displayed in a canvas.

- `canvas`: The canvas. It can't have another tree

## Properties

### paragraphsBuilt

```ts
readonly paragraphsBuilt: number
```

The number of paragraphs built since the tree was created. A text that didn't change isn't built again.

### root

```ts
readonly root: DisplayNode
```

The node whose box is the canvas. It has no style.

See also: [`DisplayNode`](displaynode.md)

## Methods

### addSheet()

```ts
addSheet(css: string, options?: boolean | {
    userAgent?: boolean,
    url?: string,
    media?: string,
    before?: number,
    importer?: (url: string) => string | null
}): number
```

Adds a stylesheet. The tree computes the styles of the elements it creates (`createElement()`) from its sheets.
Only the elements the rules of the sheet can match are styled again.

- `css`: The stylesheet
- `options`: `true` is the same as `{ userAgent: true }`
  - `userAgent`: True for a user agent sheet: defaults that any other sheet overrides. Default: `false`
  - `url`: The URL of the sheet. Its `@import` and `url()` are relative to it
  - `media`: The media queries of the sheet (`"(min-width: 600px)"`): it applies while they match the window
  - `before`: The number of a sheet of the same kind, to add this one before it. By default, the sheet comes after the others
  - `importer`: Called during `addSheet()` for each `@import`, with the URL of the sheet. It returns the text, or null if the sheet can't be read. Without it, nothing is imported. If it throws, `addSheet()` throws the same error
- Returns: the number of the sheet, for `removeSheet()` and `before`

```js
var tree = new DisplayTree(document.canvas);

var sheet = tree.addSheet("p { display: block; padding: 8px; background: white } p.on { background: yellow }");

var p = tree.createElement("p");

p.className = "on";
p.appendChild(tree.createText("Some text"));
tree.root.appendChild(p);

// Later: another look, in place of this one
var dark = tree.addSheet("p { display: block; padding: 8px; background: #222; color: white }", { before: sheet });
tree.removeSheet(sheet);
```

### clearSheets()

```ts
clearSheets(): void
```

Removes all the stylesheets except the user agent ones. Every element is styled again.

### createElement()

```ts
createElement(name: string, data?: any, namespace?: string): DisplayNode
```

Creates an element that the tree styles from its stylesheets. You don't call `setStyle()` on it.

- `name`: The name of the element, for type selectors. Names keep their case: a `Card` is matched by `Card`, not by `card`
- `data`: Any value you want to attach to the node
- `namespace`: The namespace of the element. None by default. An element in `"http://www.w3.org/1999/xhtml"` is an HTML element: selectors match its name in any case

See also: [`DisplayNode.setAttribute()`](displaynode.md#setattribute), [`DisplayNode.setState()`](displaynode.md#setstate)

### createText()

```ts
createText(text: string, data?: any): DisplayNode
```

Creates a text, as `new DisplayNode(text, data)` does.

- `data`: Any value you want to attach to the node

### flush()

```ts
flush(): boolean
```

Processes the changes now, instead of at the next frame.

- Returns: false if nothing had changed

### matchMedia()

```ts
matchMedia(queries: string): boolean
```

Checks if media queries match the window right now: its size, its pixel ratio, and the system appearance
(`prefers-color-scheme`). The media type is `screen`.

- `queries`: Media queries, written as in `@media` (`"(min-width: 600px) and (orientation: landscape)"`)
- Returns: true if they match, false if they don't or can't be read

### nodeAt()

```ts
nodeAt(x: number, y: number): DisplayNode | null
```

Returns the deepest node displayed at a point of the window, as of the last frame. It can be a span in a text. Nodes with
`pointer-events: none` (or `pointerEvents: "none"` in their [`DisplayStyle`](displaystyle.md)) aren't found: what is under them is.

- `x`: Horizontal position in the window
- `y`: Vertical position in the window
- Returns: the node, or null

### removeSheet()

```ts
removeSheet(sheet: number): void
```

Removes a stylesheet. Only the elements its rules can match are styled again.

- `sheet`: The number returned by `addSheet()`

### scrollBarEvent()

```ts
scrollBarEvent(type: string, x?: number, y?: number, button?: number): DisplayNode | null
```

Passes a mouse event to the scroll bars. The scroll bar of a box shows by itself while the box is scrolled. To also show
it under the mouse, and to let the user drag its thumb or press beside it, call this from the mouse listeners of the
canvas, before anything else.

- `type`: `"mousemove"`, `"mousedown"`, `"mouseup"`, `"dblclick"`, `"mousewheel"`, or `"mouseleave"` when the mouse leaves the window (without a position)
- `x`, `y`: The position in the window
- `button`: 0 for the left button (the default)
- Returns: the node whose scroll bar took the event, which you should then ignore, or null

```js
for (const type of ["mousemove", "mousedown", "mouseup"]) {
    canvas.addEventListener(type, (event) => {
        if (tree.scrollBarEvent(type, event.x, event.y, event.which - 1) === null) {
            // Not on a scroll bar: the event is for what tree.nodeAt(event.x, event.y) returns
        }
    });
}
```

### takeScrolled()

```ts
takeScrolled(): DisplayNode[]
```

Returns the nodes that were scrolled since the last call, whether by the wheel, a finger, their scroll bar or a script.
Call it once per frame. It includes `tree.root` if the canvas of the tree scrolls (`canvas.scrollableY`).

## Static methods

These methods ask the style engine about CSS, without a tree.

### declared()

```ts
declared(declarations: string, property: string): string
```

Returns the value that a list of declarations sets for a property, however it's written: a longhand that a shorthand sets,
or a shorthand when all its longhands are there.

- `declarations`: Declarations, written as in a `style` attribute
- `property`: The name of a property
- Returns: the value, or an empty string if the declarations don't set one

```js
DisplayTree.declared("margin: 1px 2px", "margin-left");            // "2px"
DisplayTree.declared("font: italic 12px/20px serif", "font-size");  // "12px"
DisplayTree.declared("font: not a font", "font-size");              // "": not a value of the property
```

### longhands()

```ts
longhands(): string[]
```

Returns the names of the properties that have a computed value (`margin-top`, not `margin`), sorted. You can pass them to
[`node.computed()`](displaynode.md#computed).

### supports()

```ts
supports(condition: string): boolean
```

Checks an `@supports` condition: a declaration the engine can parse, or a selector it knows.

- `condition`: `"(display: flex) and (not (display: grid))"`, `"selector(a:has(> b))"`, or a declaration alone (`"display: flex"`)

The engine can parse a declaration that nidium doesn't apply: `display: grid` is parsed, but laid out as a block.
