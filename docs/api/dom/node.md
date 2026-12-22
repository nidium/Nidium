---
title: Node
description: "The base class of everything in a document tree: an Element, a Text, a comment, a DocumentFragment or the Document itself."
---

# Node

The base class of everything in a document tree: an [`Element`](element.md), a [`Text`](text.md), a comment, a [`DocumentFragment`](documentfragment.md) or the [`Document`](document.md) itself. It's an [`EventTarget`](eventtarget.md).

## Position in the tree

### parentNode

```ts
readonly parentNode: Node | null
```

The parent of the node, or null.

### parentElement

```ts
readonly parentElement: Element | null
```

The parent of the node if it's an element, or null.

### childNodes

```ts
readonly childNodes: NodeList
```

The children of the node, including texts and comments. The list is live.

The list is rebuilt when you read it after the tree changed, so in a loop, read it once.

### firstChild

```ts
readonly firstChild: Node | null
readonly lastChild: Node | null
```

The first and the last child, or null.

### nextSibling

```ts
readonly nextSibling: Node | null
readonly previousSibling: Node | null
```

The next and the previous node in the same parent, or null.

### isConnected

```ts
readonly isConnected: boolean
```

True if the node is in a document.

### ownerDocument

```ts
readonly ownerDocument: Document | null
```

The document the node belongs to. Null for a document.

### getRootNode()

```ts
getRootNode(): Node
```

Returns the root of the tree that contains the node: the document, if the node is connected.

### hasChildNodes()

```ts
hasChildNodes(): boolean
```

Returns true if the node has children.

### contains()

```ts
contains(other: Node | null): boolean
```

Returns true if the other node is a descendant, or the node itself.

```js
if (!menu.contains(event.target)) close();
```

### compareDocumentPosition()

```ts
compareDocumentPosition(other: Node): number
```

Returns the position of another node relative to this one, as a sum of the `Node.DOCUMENT_POSITION_…` constants.

## Changing the tree

### appendChild()

```ts
appendChild(node: Node): Node
```

Adds a node after the last child. If the node already has a parent, it's moved.

[`append()`](element.md#append) accepts several nodes, and strings.

### insertBefore()

```ts
insertBefore(node: Node, child: Node | null): Node
```

Adds a node before one of the children, or at the end when `child` is null.

### removeChild()

```ts
removeChild(child: Node): Node
```

Removes a child. [`remove()`](element.md#remove) is simpler.

### replaceChild()

```ts
replaceChild(node: Node, child: Node): Node
```

Replaces a child with a node, and returns the child.

### normalize()

```ts
normalize(): void
```

Joins adjacent text nodes, and removes empty text nodes.

## Content

### textContent

```ts
textContent: string | null
```

All the text in the node and its descendants. Setting it replaces the children with a single text node.

```js
count.textContent = 12;
```

### nodeValue

```ts
nodeValue: string | null
```

The content of a text node or a comment. Null for an element.

### nodeType

```ts
readonly nodeType: number
```

The type of the node: `Node.ELEMENT_NODE` (1), `TEXT_NODE` (3), `COMMENT_NODE` (8), `DOCUMENT_NODE` (9), `DOCUMENT_FRAGMENT_NODE` (11)...

### nodeName

```ts
readonly nodeName: string
```

The tag name of an element, in upper case for HTML elements (`"DIV"`), or `"#text"`, `"#comment"`, `"#document"`.

### baseURI

```ts
readonly baseURI: string
```

The URL of the node's document.

## Copying and comparing

### cloneNode()

```ts
cloneNode(deep?: boolean): Node
```

Returns a copy of the node, including its descendants if `deep` is true. Listeners aren't copied.

### isEqualNode()

```ts
isEqualNode(other: Node | null): boolean
```

Returns true if both nodes have the same type, the same attributes and the same children.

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

`lookupNamespaceURI()` returns the namespace of a prefix at this node, and `lookupPrefix()` the prefix of a namespace. `isDefaultNamespace()` returns true if a namespace is the default one.
