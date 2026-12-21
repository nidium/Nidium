---
title: Element
description: "An element of the document: its attributes, its classes, what is in it."
---

# Element

An element of the document: its attributes, its classes, what is in it. It's a [`Node`](node.md), and the elements of HTML are also an [`HTMLElement`](htmlelement.md).

## Identity

### tagName

```ts
readonly tagName: string
```

Its name, in upper case in HTML: `"DIV"`.

### localName

```ts
readonly localName: string
readonly namespaceURI: string | null
readonly prefix: string | null
```

Its name in lower case, without prefix, and its namespace.

### id

```ts
id: string
```

Its `id` attribute.

### className

```ts
className: string
```

Its `class` attribute, as a text.

### classList

```ts
readonly classList: DOMTokenList
```

Its classes, one by one. See [`DOMTokenList`](domtokenlist.md).

```js
row.classList.toggle("selected", isSelected);
```

## Attributes

### getAttribute()

```ts
getAttribute(name: string): string | null
getAttributeNS(namespace: string | null, localName: string): string | null
```

The value of an attribute, or null when it isn't there.

### setAttribute()

```ts
setAttribute(name: string, value: string): void
setAttributeNS(namespace: string | null, name: string, value: string): void
```

Adds an attribute, or changes it.

### removeAttribute()

```ts
removeAttribute(name: string): void
removeAttributeNS(namespace: string | null, localName: string): void
```

Removes an attribute. Nothing happens when it isn't there.

### toggleAttribute()

```ts
toggleAttribute(name: string, force?: boolean): boolean
```

Adds an attribute that isn't there, removes one that is. `force` says which of the two. Returns whether it's there afterwards.

### hasAttribute()

```ts
hasAttribute(name: string): boolean
hasAttributeNS(namespace: string | null, localName: string): boolean
hasAttributes(): boolean
```

True when an attribute is there. `hasAttributes()` is for any of them.

### getAttributeNames()

```ts
getAttributeNames(): string[]
```

The names of its attributes.

### attributes

```ts
readonly attributes: NamedNodeMap
```

Its attributes as nodes ([`Attr`](nodelist.md#attr)). `getAttributeNames()` is cheaper.

### getAttributeNode()

```ts
getAttributeNode(name: string): Attr | null
getAttributeNodeNS(namespace: string | null, localName: string): Attr | null
setAttributeNode(attribute: Attr): Attr | null
setAttributeNodeNS(attribute: Attr): Attr | null
removeAttributeNode(attribute: Attr): Attr
```

The same with attribute nodes.

## Its content

### innerHTML

```ts
innerHTML: string
```

What is in it, as markup. **It's read as XML**: tags are closed (`<br/>`), and attributes have a value, in quotes.

```js
list.innerHTML = '<li class="done">milk</li><li>bread &amp; butter</li>';
```

Markup that isn't well formed throws a `SyntaxError`. See [Markup](../../guide/dom/nodes-and-events.md#markup-is-xml).

### outerHTML

```ts
outerHTML: string
```

The same with the element itself. Setting it replaces the element.

### insertAdjacentHTML()

```ts
insertAdjacentHTML(position: InsertPosition, markup: string): void
insertAdjacentElement(position: InsertPosition, element: Element): Element | null
insertAdjacentText(position: InsertPosition, text: string): void

type InsertPosition = "beforebegin" | "afterbegin" | "beforeend" | "afterend"
```

Adds markup, an element or a text before or after the element, or at the start or the end of what it has.

### append()

```ts
append(...nodes: (Node | string)[]): void
prepend(...nodes: (Node | string)[]): void
```

Adds nodes at the end of its children, or at the start. A string becomes a text.

### replaceChildren()

```ts
replaceChildren(...nodes: (Node | string)[]): void
```

Puts these nodes in the place of everything it has. Without argument, empties it.

### children

```ts
readonly children: HTMLCollection
readonly childElementCount: number
```

Its children that are elements, as a live list, and how many there are.

### firstElementChild

```ts
readonly firstElementChild: Element | null
readonly lastElementChild: Element | null
```

Its first and its last child that is an element, or null.

## Its place

### nextElementSibling

```ts
readonly nextElementSibling: Element | null
readonly previousElementSibling: Element | null
```

The elements next to it in its parent, or null.

### before()

```ts
before(...nodes: (Node | string)[]): void
after(...nodes: (Node | string)[]): void
```

Adds nodes just before it, or just after.

### replaceWith()

```ts
replaceWith(...nodes: (Node | string)[]): void
```

Puts nodes in its place.

### remove()

```ts
remove(): void
```

Takes it out of where it is.

## Selectors

### querySelector()

```ts
querySelector(selectors: string): Element | null
querySelectorAll(selectors: string): NodeList
```

The first element in it that matches a [selector](selectors.md), or all of them.

### matches()

```ts
matches(selectors: string): boolean
```

True when the element matches a selector.

### closest()

```ts
closest(selectors: string): Element | null
```

The closest element that matches, from itself up to the root. Finds which row of a list was clicked:

```js
list.addEventListener("click", (event) => {
    const row = event.target.closest(".row");
    if (row) select(row.dataset.id);
});
```

### getElementsByClassName()

```ts
getElementsByClassName(classNames: string): HTMLCollection
getElementsByTagName(name: string): HTMLCollection
getElementsByTagNameNS(namespace: string | null, localName: string): HTMLCollection
```

The elements in it that have these classes, or this name, as live lists.

## Size and scrolling

The sizes are in points, and are the ones of the last layout: what was just added has its size at the next frame. `getBoundingClientRect()` and the `offset…` properties don't exist.

### clientWidth

```ts
readonly clientWidth: number
readonly clientHeight: number
```

The size of its box, inside its borders.

### scrollWidth

```ts
readonly scrollWidth: number
readonly scrollHeight: number
```

The size of what it has, with what is scrolled out of its box. For a `<textarea>`, `scrollHeight` is the height of the field, not of its text.

### scrollTop

```ts
scrollTop: number
scrollLeft: number
```

How far it's scrolled. A position that is set is kept in its limits after the next layout, so this goes to the end of what was just added:

```js
log.append(line);
log.scrollTop = log.scrollHeight;
```

### scrollIntoView()

```ts
scrollIntoView(alignToTop?: boolean): void
scrollIntoView(options: { block?: string, inline?: string }): void
```

Scrolls the boxes around it, then the window, for it to be seen. `block` (vertically) and `inline` (horizontally) say where: `"start"`, `"center"`, `"end"`, or `"nearest"`, which scrolls just enough and not at all when it's already seen. By default `block` is `"start"` and `inline` is `"nearest"`; `false` is `{ block: "end" }`. It's done at the next frame, once what was just added is laid out, and at once: there is no smooth scrolling.

```js
list.append(item);
item.scrollIntoView({ block: "nearest" });
```

### scrollTo()

```ts
scrollTo(x: number, y: number): void
scrollTo(options: { left?: number, top?: number }): void
scroll(x: number, y: number): void
```

Scrolls to a position, at once: there is no smooth scrolling. `scroll()` is the same function.

### scrollBy()

```ts
scrollBy(x: number, y: number): void
scrollBy(options: { left?: number, top?: number }): void
```

Scrolls from where it is.

### setPointerCapture()

```ts
setPointerCapture(pointerId: number): void
releasePointerCapture(pointerId: number): void
hasPointerCapture(pointerId: number): boolean
```

The pointer events of `pointerId` go to the element, wherever the pointer is, until it's lifted (`pointerup`, `pointercancel`) or released: `gotpointercapture` and `lostpointercapture` are fired. The mouse is only captured while a button is down. Throws a `NotFoundError` for a pointer that isn't there, and an `InvalidStateError` when the element isn't in the document.

```js
knob.addEventListener("pointerdown", (event) => knob.setPointerCapture(event.pointerId));
```
