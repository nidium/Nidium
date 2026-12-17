---
title: NodeList
description: "The lists the document gives: nodes, elements, attributes."
classes: NodeList HTMLCollection NamedNodeMap Attr DocumentType
---

# NodeList

The lists the document gives: nodes, elements, attributes. They aren't arrays: use `[...list]`, or `Array.from(list)`, to have one.

## NodeList

What `childNodes` (live) and `querySelectorAll()` (which doesn't change) give.

### length

```ts
readonly length: number
item(index: number): Node | null
```

How many nodes there are, and one of them. `list[0]` works too.

### forEach()

```ts
forEach(callback: (node: Node, index: number, list: NodeList) => void): void
keys(): Iterator<number>
values(): Iterator<Node>
entries(): Iterator<[number, Node]>
```

Go through the nodes, as `for (const node of list)` does.

## HTMLCollection

What `children` and the `getElementsBy…()` functions give: elements only, always live. It has `length`, `item()`, and can be gone through with `for…of`.

### namedItem()

```ts
namedItem(name: string): Element | null
```

The element that has this `id` or this `name`.

## NamedNodeMap

What `element.attributes` gives.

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

Its name and its value.

### localName

```ts
readonly localName: string
readonly namespaceURI: string | null
readonly prefix: string | null
readonly ownerElement: Element | null
readonly specified: true
```

Its name without prefix, its namespace, and the element that has it.

## DocumentType

The doctype of a document, as a [`Node`](node.md).

### publicId

```ts
readonly name: string
readonly publicId: string
readonly systemId: string
```

What it says: `"html"`, and two empty texts for the document of an application. It also has `before()`, `after()`, `replaceWith()` and `remove()`.
