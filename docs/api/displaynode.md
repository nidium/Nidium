---
title: DisplayNode
description: "A node of a DisplayTree: an element, which has a style and children, or a text"
group: Style and display
products: [frontend]
---

# DisplayNode

A node of a `DisplayTree`: an element, which has a style and children, or a text.

A node keeps what it's in and what it has alive.

## Constructor

### new DisplayNode()

```ts
new DisplayNode(text?: string, data?: any)
```

Creates an element, or a text when a string is given.

- `text`: The text of a text node. Nothing for an element
- `data`: What the node stands for, for who makes it

See also: [`setStyle()`](#setstyle)

## Properties

### className

```ts
className: string
```

The classes of an element its tree styles. Only set.

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### data

```ts
data: any
```

What the node stands for, for who makes it.

### firstChild

```ts
readonly firstChild: DisplayNode
```

Its first child, or null.

### hasCanvas

```ts
readonly hasCanvas: boolean
```

True for an element that has a box of its own.

### id

```ts
id: string
```

The id of an element its tree styles. Only set.

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### isSpan

```ts
readonly isSpan: boolean
```

True for an inline element that is a part of the text of the box it's in: it has no canvas.

### isStyled

```ts
readonly isStyled: boolean
```

True for an element its tree styles.

### isText

```ts
readonly isText: boolean
```

True for a text.

### lastChild

```ts
readonly lastChild: DisplayNode
```

Its last child, or null.

### leaf

```ts
leaf: boolean
```

True for an element that isn't made of what it has: its children aren't displayed. Only set.

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### lineBreak

```ts
lineBreak: boolean
```

True for an element that ends a line of the text it's in, and displays nothing else.

### namespace

```ts
namespace: string
```

The namespace of an element its tree styles. Only set.

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### nextSibling

```ts
readonly nextSibling: DisplayNode
```

The node after it, or null.

### noBackground

```ts
noBackground: boolean
```

True for an element whose background isn't painted. Only set.

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### parent

```ts
readonly parent: DisplayNode
```

The element it's in, or null.

### previousSibling

```ts
readonly previousSibling: DisplayNode
```

The node before it, or null.

### styleText

```ts
styleText: string
```

What an element its tree styles declares itself, as a style attribute does. Only set.

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### text

```ts
text: string
```

The text of a text node, null for an element.

## Methods

### appendChild()

```ts
appendChild(node: DisplayNode): DisplayNode
```

Puts a node at the end of this element. It's taken from where it was.

See also: [`insertBefore()`](#insertbefore), [`remove()`](#remove)

### computed()

```ts
computed(property: string, pseudo?: string): string
```

The computed value of a property of an element its tree styles, as CSS writes it. Known once a frame styled the element.

- `property`: The name of a property (a shorthand is written from what its longhands computed to)
- `pseudo`: A pseudo-element of the element, by its name without colons (`before`, `after`, `placeholder`, `marker`, `selection`, `first-letter`, `first-line`, `backdrop`, `file-selector-button`): the value is then the one of that pseudo-element
- Returns: the value, or an empty string

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### getBounds()

```ts
getBounds(): {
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

Where the node is displayed, as of the last frame. For a span, what its text covers.

- Returns: its place in the window, or null when it isn't displayed

### getRuns()

```ts
getRuns(): object[]
```

The texts of the box of the node (what it has of text and inline elements between two blocks), as they were laid out at the last frame: for what looks at what is displayed (tests, tools).

Each one is an object: `left`, `top`, `width` and `height` (its canvas, in the window), `textLeft` and `textTop` (where its text starts, in the window), `textHeight` (the height of its lines), `lineCount`, `truncated` (it has more lines than it may show) and `placeholders` (where its inline boxes are in the text: left, top, width and height of each, one after the other).

- Returns: one object per text, in the order of the document

### insertBefore()

```ts
insertBefore(node: DisplayNode, before?: DisplayNode): DisplayNode
```

Puts a node in this element, before one of its children.

- `before`: A child of this element, or null for the end

See also: [`appendChild()`](#appendchild)

### remove()

```ts
remove(): void
```

Takes the node out of what it's in.

### setAttribute()

```ts
setAttribute(name: string, value: string): void
```

Tells an element its tree styles one of its attributes, for the selectors that read it.

- `name`: The name of the attribute
- `value`: Its value, or null when the element doesn't have it anymore

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### setState()

```ts
setState(name: string, on: boolean): void
```

Tells an element its tree styles a state a pseudo-class asks for: 'hover', 'active', 'focus', 'checked', 'disabled'...

- `name`: The name of the pseudo-class
- `on`: Whether the element is in that state

See also: [`DisplayTree.createElement()`](displaytree.md#createelement)

### setStyle()

```ts
setStyle(style: DisplayStyle): void
```

Gives an element its style. Without one it isn't displayed, nor what it has.

- `style`: The style, or null

See also: [`DisplayStyle`](displaystyle.md)
