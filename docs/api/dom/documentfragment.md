---
title: DocumentFragment
description: "A group of nodes without a parent, used to insert them all at once."
---

# DocumentFragment

A group of nodes without a parent, used to insert them all at once. It's a [`Node`](node.md). Inserting a fragment inserts its children, and empties it.

```js
const rows = document.createDocumentFragment();
for (const name of names) {
    const row = document.createElement("li");
    row.textContent = name;
    rows.append(row);
}
list.append(rows);
```

The `content` of a `<template>` is a fragment.

## Constructor

### new DocumentFragment()

```ts
new DocumentFragment()
```

The same as `document.createDocumentFragment()`.

## Its content

### append()

```ts
append(...nodes: (Node | string)[]): void
prepend(...nodes: (Node | string)[]): void
replaceChildren(...nodes: (Node | string)[]): void
```

Add nodes at the end or at the start, or replace all the children.

### children

```ts
readonly children: HTMLCollection
readonly childElementCount: number
readonly firstElementChild: Element | null
readonly lastElementChild: Element | null
```

The child elements of the fragment.

### querySelector()

```ts
querySelector(selectors: string): Element | null
querySelectorAll(selectors: string): NodeList
getElementById(id: string): Element | null
```

Find elements in the fragment.
