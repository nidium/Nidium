---
title: NodeList
description: "The lists returned by the document: nodes, elements and attributes."
classes: NodeList HTMLCollection NamedNodeMap Attr DocumentType
---

# NodeList

The lists returned by the document: nodes, elements and attributes. They aren't arrays. Use `[...list]` or `Array.from(list)` to get an array.

## NodeList

The type of `childNodes`, which is live, and of the result of `querySelectorAll()`, which isn't.

### length

```ts
readonly length: number
item(index: number): Node | null
```

The number of nodes, and the node at an index. `list[0]` works too.

### forEach()

```ts
forEach(callback: (node: Node, index: number, list: NodeList) => void): void
keys(): Iterator<number>
values(): Iterator<Node>
entries(): Iterator<[number, Node]>
```

Iterate over the nodes, as `for (const node of list)` does.

## HTMLCollection

The type of `children`, and of the lists returned by the `getElementsBy…()` functions. It contains only elements, and is always live. It has `length` and `item()`, and you can iterate over it with `for…of`.

### namedItem()

```ts
namedItem(name: string): Element | null
```

Returns the element with this `id` or this `name`.

## NamedNodeMap

The type of `element.attributes`.

### getNamedItem()

```ts
getNamedItem(name: string): Attr | null
getNamedItemNS(namespace: string | null, localName: string): Attr | null
setNamedItem(attribute: Attr): Attr | null
setNamedItemNS(attribute: Attr): Attr | null
removeNamedItem(name: string): Attr
removeNamedItemNS(namespace: string | null, localName: string): Attr
```

Read, change and remove attributes. The functions of the [element](element.md#attributes) are simpler.

## Attr

An attribute, as a [`Node`](node.md).

### name

```ts
readonly name: string
value: string
```

The name and the value of the attribute.

### localName

```ts
readonly localName: string
readonly namespaceURI: string | null
readonly prefix: string | null
readonly ownerElement: Element | null
readonly specified: true
```

The name without prefix, the namespace, and the element the attribute belongs to.

## DocumentType

The doctype of a document, as a [`Node`](node.md).

### publicId

```ts
readonly name: string
readonly publicId: string
readonly systemId: string
```

The name and the identifiers of the doctype: `"html"` and two empty strings for the document of an application. It also has `before()`, `after()`, `replaceWith()` and `remove()`.
