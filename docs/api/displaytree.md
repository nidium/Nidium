---
title: DisplayTree
description: "An interface made of nodes and styles, displayed in a canvas: elements that have a style, and texts, as a document describes them"
group: Style and display
products: [frontend]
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

See also: [`root`](#root)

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
addSheet(css: string, userAgent?: boolean): void
```

Adds a stylesheet: the tree computes the styles of the elements it makes (`createElement()`) from its sheets. An error is thrown without a style engine.

- `css`: The stylesheet
- `userAgent`: True for a sheet of the user agent: the defaults, which any other sheet wins over. Default: `false`

```js
var tree = new DisplayTree(document.canvas);

tree.addSheet("p { display: block; padding: 8px; background: white } p.on { background: yellow }");

var p = tree.createElement("p");

p.className = "on";
p.appendChild(tree.createText("Some text"));
tree.root.appendChild(p);
```

See also: [`canStyle()`](#canstyle), [`createElement()`](#createelement), [`clearSheets()`](#clearsheets)

### clearSheets()

```ts
clearSheets(): void
```

Forgets the stylesheets that aren't the ones of the user agent.

See also: [`addSheet()`](#addsheet)

### createElement()

```ts
createElement(name: string, data?: any): DisplayNode
```

Creates an element the tree styles from its stylesheets: `setStyle()` isn't called for it.

- `name`: The name of the element, as type selectors read it
- `data`: What the node stands for, for who makes it

See also: [`addSheet()`](#addsheet), [`DisplayNode.setAttribute()`](displaynode.md#setattribute), [`DisplayNode.setState()`](displaynode.md#setstate)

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

### nodeAt()

```ts
nodeAt(x: number, y: number): DisplayNode
```

The node that displays what is at a point of the window, as it was at the last frame: the deepest one, a span of a text included.

- `x`: Horizontal position in the window
- `y`: Vertical position in the window
- Returns: the node, or null

## Static methods

### canStyle()

```ts
canStyle(): boolean
```

Whether trees can compute styles from stylesheets: nidium has a style engine (Stylo, which is a part of the frontend unless it was built with `-DNIDIUM_STYLO=OFF`).

- Returns: true when they can

See also: [`addSheet()`](#addsheet)
