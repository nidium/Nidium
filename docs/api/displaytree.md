---
title: DisplayTree
description: "An interface made of nodes and styles, displayed in a canvas: elements that have a style, and texts, as a document describes them"
group: Style and display
---

# DisplayTree

An interface made of nodes and styles, displayed in a canvas: elements that have a style, and texts, as a document describes them. Nidium makes their boxes (canvases laid out by Yoga, the paragraphs of the text, what each box paints) and keeps them up to date when the tree changes.

The canvas keeps its tree (`canvas.displayTree`). What the canvas draws itself is under the boxes.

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

- `canvas`: The canvas, which has no other tree

## Properties

### paragraphsBuilt

```ts
readonly paragraphsBuilt: number
```

The number of paragraphs made since the tree exists: a text that didn't change isn't made again.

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

Adds a stylesheet: the tree computes the styles of the elements it makes (`createElement()`) from its sheets.
Only the elements its rules can be about are styled again.

- `css`: The stylesheet
- `options`: `true` is `{ userAgent: true }`
  - `userAgent`: A sheet of the user agent: the defaults, which any other sheet wins over. Default: `false`
  - `url`: Where the sheet comes from: what its `@import` and its `url()` are relative to
  - `media`: The media queries the sheet is for (`"(min-width: 600px)"`): it applies while they match the window
  - `before`: The number of a sheet of the same kind, which this one goes before. Without it the sheet comes after the others
  - `importer`: Called during `addSheet()` for each sheet an `@import` names, with its URL: it returns the text, or null for one that can't be read. Without it nothing is imported. What it throws is thrown by `addSheet()`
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

Forgets the stylesheets that aren't the ones of the user agent: every element is styled again.

### createElement()

```ts
createElement(name: string, data?: any, namespace?: string): DisplayNode
```

Creates an element the tree styles from its stylesheets: `setStyle()` isn't called for it.

- `name`: The name of the element, as type selectors read it. Names keep their case: a `Card` is matched by `Card`, not by `card`
- `data`: What the node stands for, for who makes it
- `namespace`: The namespace of the element. None by default. An element of `"http://www.w3.org/1999/xhtml"` is one of HTML: selectors match its name whatever their case

See also: [`DisplayNode.setAttribute()`](displaynode.md#setattribute), [`DisplayNode.setState()`](displaynode.md#setstate)

### createText()

```ts
createText(text: string, data?: any): DisplayNode
```

Creates a text, as `new DisplayNode(text, data)` does.

- `data`: What the node stands for, for who makes it

### flush()

```ts
flush(): boolean
```

Looks at what changed now, instead of at the next frame.

- Returns: false when nothing had changed

### matchMedia()

```ts
matchMedia(queries: string): boolean
```

Tells whether media queries are true of the window, now: its size, its pixel ratio, and what nidium answers
for the rest (`prefers-color-scheme` is `light`, the media is `screen`).

- `queries`: Media queries, as `@media` has them (`"(min-width: 600px) and (orientation: landscape)"`)
- Returns: true if they match; false also for what can't be read

### nodeAt()

```ts
nodeAt(x: number, y: number): DisplayNode
```

The node that displays what is at a point of the window, as it was at the last frame: the deepest one, a span of a text included.

- `x`: Horizontal position in the window
- `y`: Vertical position in the window
- Returns: the node, or null

### removeSheet()

```ts
removeSheet(sheet: number): void
```

A stylesheet isn't applied anymore. Only the elements its rules can be about are styled again.

- `sheet`: The number `addSheet()` gave

## Static methods

What CSS says, asked to the style engine without a tree.

### declared()

```ts
declared(declarations: string, property: string): string
```

The value a list of declarations gives a property, whichever way it's written: a longhand that a shorthand sets,
or a shorthand when all its longhands are there.

- `declarations`: Declarations as a `style` attribute has them
- `property`: The name of a property
- Returns: the value, or an empty string when the declarations don't give one

```js
DisplayTree.declared("margin: 1px 2px", "margin-left");            // "2px"
DisplayTree.declared("font: italic 12px/20px serif", "font-size");  // "12px"
DisplayTree.declared("font: not a font", "font-size");              // "": not a value of the property
```

### longhands()

```ts
longhands(): string[]
```

The names of the properties that have a computed value (`margin-top`, not `margin`), sorted: what
[`node.computed()`](displaynode.md#computed) can be asked.

### supports()

```ts
supports(condition: string): boolean
```

Tells whether a condition of `@supports` is true: a declaration the engine reads, a selector it knows.

- `condition`: `"(display: flex) and (not (display: grid))"`, `"selector(a:has(> b))"`, or a declaration alone (`"display: flex"`)

That a declaration is read doesn't mean nidium applies it: `display: grid` is read, and laid out as a block.
