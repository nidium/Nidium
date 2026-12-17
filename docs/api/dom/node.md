---
title: Node
description: "What is in the tree of a document: an Element, a Text, a comment, a DocumentFragment or the Document itself."
---

# Node

What is in the tree of a document: an [`Element`](element.md), a [`Text`](text.md), a comment, a [`DocumentFragment`](documentfragment.md) or the [`Document`](document.md) itself. It's an [`EventTarget`](eventtarget.md).

## Position in the tree

### parentNode

```ts
readonly parentNode: Node | null
```

What it's in, or null.

### parentElement

```ts
readonly parentElement: Element | null
```

What it's in when that's an element, or null.

### childNodes

```ts
readonly childNodes: NodeList
```

Its children, texts and comments included. The list is live.

It's made again when it's read after a change of the tree: in a loop, read it once.

### firstChild

```ts
readonly firstChild: Node | null
readonly lastChild: Node | null
```

Its first and its last child, or null.

### nextSibling

```ts
readonly nextSibling: Node | null
readonly previousSibling: Node | null
```

The nodes next to it in its parent, or null.

### isConnected

```ts
readonly isConnected: boolean
```

True when it's in a document.

### ownerDocument

```ts
readonly ownerDocument: Document | null
```

The document it was made by. Null for a document.

### getRootNode()

```ts
getRootNode(): Node
```

The top of the tree it's in: the document, when it's connected.

### hasChildNodes()

```ts
hasChildNodes(): boolean
```

True when it has children.

### contains()

```ts
contains(other: Node | null): boolean
```

True for what is in it, and for itself.

```js
if (!menu.contains(event.target)) close();
```

### compareDocumentPosition()

```ts
compareDocumentPosition(other: Node): number
```

Where another node is: a sum of the `Node.DOCUMENT_POSITION_…` constants.

## Changing the tree

### appendChild()

```ts
appendChild(node: Node): Node
```

Adds a node at the end. One that is already somewhere is moved.

[`append()`](element.md#append) takes several nodes, and texts.

### insertBefore()

```ts
insertBefore(node: Node, child: Node | null): Node
```

Adds a node before one of the children, or at the end when `child` is null.

### removeChild()

```ts
removeChild(child: Node): Node
```

Takes out a child. [`remove()`](element.md#remove) is simpler.

### replaceChild()

```ts
replaceChild(node: Node, child: Node): Node
```

Puts a node in the place of a child, and returns the child.

### normalize()

```ts
normalize(): void
```

Joins the texts that follow each other, and removes the empty ones.

## Content

### textContent

```ts
textContent: string | null
```

The text of everything in it. Setting it replaces its children by one text.

```js
count.textContent = 12;
```

### nodeValue

```ts
nodeValue: string | null
```

The text of a text or a comment. Null for an element.

### nodeType

```ts
readonly nodeType: number
```

What it is: `Node.ELEMENT_NODE` (1), `TEXT_NODE` (3), `COMMENT_NODE` (8), `DOCUMENT_NODE` (9), `DOCUMENT_FRAGMENT_NODE` (11)...

### nodeName

```ts
readonly nodeName: string
```

The name of an element, in upper case in HTML (`"DIV"`), or `"#text"`, `"#comment"`, `"#document"`.

### baseURI

```ts
readonly baseURI: string
```

The URL of its document.

## Copying and comparing

### cloneNode()

```ts
cloneNode(deep?: boolean): Node
```

A copy, with what it has in it when `deep` is true. Listeners aren't copied.

### isEqualNode()

```ts
isEqualNode(other: Node | null): boolean
```

True when both are the same kind of node, with the same attributes and the same children.

### isSameNode()

```ts
isSameNode(other: Node | null): boolean
```

The same as `===`.

## Namespaces

### lookupNamespaceURI()

```ts
lookupNamespaceURI(prefix: string | null): string | null
lookupPrefix(namespace: string | null): string | null
isDefaultNamespace(namespace: string | null): boolean
```

The namespace of a prefix where the node is, and the other way round.
