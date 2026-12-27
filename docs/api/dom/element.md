---
title: Element
description: "An element of the document, with its attributes, classes and content."
---

# Element

An element of the document, with its attributes, classes and content. It's a [`Node`](node.md), and HTML elements are also an [`HTMLElement`](htmlelement.md).

## Identity

### tagName

```ts
readonly tagName: string
```

The tag name, in upper case for HTML elements: `"DIV"`.

### localName

```ts
readonly localName: string
readonly namespaceURI: string | null
readonly prefix: string | null
```

The name in lower case, without prefix, and the namespace.

### id

```ts
id: string
```

The `id` attribute.

### className

```ts
className: string
```

The `class` attribute, as a string.

### classList

```ts
readonly classList: DOMTokenList
```

The list of classes. See [`DOMTokenList`](domtokenlist.md).

```js
row.classList.toggle("selected", isSelected);
```

## Attributes

### getAttribute()

```ts
getAttribute(name: string): string | null
getAttributeNS(namespace: string | null, localName: string): string | null
```

Returns the value of an attribute, or null if it isn't set.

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

Removes an attribute. Does nothing if it isn't set.

### toggleAttribute()

```ts
toggleAttribute(name: string, force?: boolean): boolean
```

Adds the attribute if it's missing, removes it otherwise. `force` chooses: true adds, false removes. Returns true if the attribute is set afterwards.

### hasAttribute()

```ts
hasAttribute(name: string): boolean
hasAttributeNS(namespace: string | null, localName: string): boolean
hasAttributes(): boolean
```

Returns true if the attribute is set. `hasAttributes()` returns true if the element has any attribute.

### getAttributeNames()

```ts
getAttributeNames(): string[]
```

Returns the names of the attributes.

### attributes

```ts
readonly attributes: NamedNodeMap
```

The attributes, as nodes ([`Attr`](nodelist.md#attr)). `getAttributeNames()` is cheaper.

### getAttributeNode()

```ts
getAttributeNode(name: string): Attr | null
getAttributeNodeNS(namespace: string | null, localName: string): Attr | null
setAttributeNode(attribute: Attr): Attr | null
setAttributeNodeNS(attribute: Attr): Attr | null
removeAttributeNode(attribute: Attr): Attr
```

The same functions, with attribute nodes.

## Its content

### innerHTML

```ts
innerHTML: string
```

The content of the element, as markup. **It's read as XML**: close every tag (`<br/>`), and give every attribute a value, in quotes.

```js
list.innerHTML = '<li class="done">milk</li><li>bread &amp; butter</li>';
```

Markup that isn't well formed throws a `SyntaxError`. See [Markup](../../guide/dom/nodes-and-events.md#markup-is-xml).

### outerHTML

```ts
outerHTML: string
```

The same, including the element itself. Setting it replaces the element.

### insertAdjacentHTML()

```ts
insertAdjacentHTML(position: InsertPosition, markup: string): void
insertAdjacentElement(position: InsertPosition, element: Element): Element | null
insertAdjacentText(position: InsertPosition, text: string): void

type InsertPosition = "beforebegin" | "afterbegin" | "beforeend" | "afterend"
```

Adds markup, an element or a text before or after the element, or at the start or the end of its content.

### append()

```ts
append(...nodes: (Node | string)[]): void
prepend(...nodes: (Node | string)[]): void
```

Adds nodes after the last child, or before the first one. A string becomes a text node.

### replaceChildren()

```ts
replaceChildren(...nodes: (Node | string)[]): void
```

Replaces all the children with these nodes. Without arguments, removes them all.

### children

```ts
readonly children: HTMLCollection
readonly childElementCount: number
```

The child elements, as a live list, and how many there are.

### firstElementChild

```ts
readonly firstElementChild: Element | null
readonly lastElementChild: Element | null
```

The first and the last child element, or null.

## Its place

### nextElementSibling

```ts
readonly nextElementSibling: Element | null
readonly previousElementSibling: Element | null
```

The next and the previous element in the same parent, or null.

### before()

```ts
before(...nodes: (Node | string)[]): void
after(...nodes: (Node | string)[]): void
```

Adds nodes just before the element, or just after it.

### replaceWith()

```ts
replaceWith(...nodes: (Node | string)[]): void
```

Replaces the element with these nodes.

### remove()

```ts
remove(): void
```

Removes the element from its parent.

## Selectors

### querySelector()

```ts
querySelector(selectors: string): Element | null
querySelectorAll(selectors: string): NodeList
```

Returns the first descendant that matches a [selector](selectors.md), or all of them.

### matches()

```ts
matches(selectors: string): boolean
```

Returns true if the element matches a selector.

### closest()

```ts
closest(selectors: string): Element | null
```

Returns the closest element that matches, from the element itself up to the root. For example, to find which row of a list was clicked:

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

Returns the descendants with these classes, or this tag name, as live lists.

## Size and scrolling

Sizes are in points. `clientWidth` and `clientHeight` come from the last layout: an element you just added gets its size at the next frame. `getBoundingClientRect()`, `scrollWidth`, `scrollHeight` and the scroll positions include what you just changed. The [`offset…` properties](htmlelement.md#offsetwidth) are on `HTMLElement`.

### getBoundingClientRect()

```ts
getBoundingClientRect(): DOMRect
```

Returns where the element is in the window and its size, borders included, as it's displayed: scrolled, and with the transforms of the element and of the ones around it. For a turned element, it's the smallest rectangle around it. For an inline element, it's the area its text covers. Everything is 0 for an element that isn't displayed.

It includes what you just changed: the document is laid out first if needed. Read all the elements you need, then change them, rather than one after the other.

```js
const rect = button.getBoundingClientRect();

menu.style.left = `${rect.left}px`;
menu.style.top = `${rect.bottom + 4}px`;
```

- Returns: a [`DOMRect`](domrect.md)

### toImage()

```ts
toImage(options?: {
  /** Pixels per point. Default: the pixel ratio of the display */
  scale?: number
  /** Default: "image/png" */
  type?: "image/png" | "image/jpeg"
  /** Quality of a JPEG, from 0 to 1. Default: 0.9 */
  quality?: number
  /** Color under the element. Default: transparent for a PNG, white for a JPEG */
  background?: string
}): {
  /** Width in pixels */
  width: number
  /** Height in pixels */
  height: number
  /** Type of the image */
  type: string
  /** The encoded image */
  data: ArrayBuffer
} | null
```

Draws the element with everything in it, and returns it as an encoded image. Not on the web.

The element is drawn again at the scale you ask for, so text and shapes stay sharp. It doesn't have to be visible in the window: its own transform, what clips it and what covers it don't matter. Content outside its box is cut, shadows included.

```js
const { data } = document.querySelector(".card").toImage({ scale: 3 });
const file = new File("user://card.png");

file.openSync("w");
file.writeSync(data);
file.closeSync();
```

- Returns: the image, or null if the element has no box: it isn't in the document, isn't displayed, or is inline text (a `<span>`)
- Throws if the image would be larger than 16384 pixels on a side, or than 64 million pixels

What you just changed is included, except images that haven't loaded yet, and form controls you just added: wait for the next frame.
The call waits for the GPU (a few milliseconds): don't call it at each frame.

### clientWidth

```ts
readonly clientWidth: number
readonly clientHeight: number
```

The size of the box, inside its borders.

### clientLeft

```ts
readonly clientLeft: number
readonly clientTop: number
```

The width of the left border and of the top one.

### scrollWidth

```ts
readonly scrollWidth: number
readonly scrollHeight: number
```

The size of the content, including the parts scrolled out of the box. For a `<textarea>`, `scrollHeight` is the height of the field, not of its text.

### scrollTop

```ts
scrollTop: number
scrollLeft: number
```

The scroll position. It follows the content in view when something above it changes, unless `overflow-anchor` is `none`. This scrolls to the end of the content you just added:

```js
log.append(line);
log.scrollTop = log.scrollHeight;
```

### scrollIntoView()

```ts
scrollIntoView(alignToTop?: boolean): void
scrollIntoView(options: { block?: string, inline?: string }): void
```

Scrolls the boxes around the element, then the window, to make it visible. `block` (vertical) and `inline` (horizontal) set its position: `"start"`, `"center"`, `"end"`, or `"nearest"`, which scrolls just enough, and not at all if the element is already visible. By default `block` is `"start"` and `inline` is `"nearest"`; `false` means `{ block: "end" }`. The scroll happens at the next frame, once new elements are laid out, and in one step: there is no smooth scrolling.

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

Scrolls to a position, in one step: there is no smooth scrolling. `scroll()` is the same function.

### scrollBy()

```ts
scrollBy(x: number, y: number): void
scrollBy(options: { left?: number, top?: number }): void
```

Scrolls by a distance from the current position.

### setPointerCapture()

```ts
setPointerCapture(pointerId: number): void
releasePointerCapture(pointerId: number): void
hasPointerCapture(pointerId: number): boolean
```

Sends the pointer events of `pointerId` to the element, wherever the pointer is, until it's lifted (`pointerup`, `pointercancel`) or released. `gotpointercapture` and `lostpointercapture` fire when the capture starts and ends. The mouse is only captured while a button is down. While it is, its mouse events and `:hover` are for the element too, and so is the `click` when it's lifted, whatever was pressed. Throws a `NotFoundError` for a pointer that doesn't exist, and an `InvalidStateError` if the element isn't in the document.

```js
knob.addEventListener("pointerdown", (event) => knob.setPointerCapture(event.pointerId));
```

### animate()

```ts
animate(keyframes: Keyframe[] | { [property: string]: any }, options?: number | KeyframeOptions): Animation

interface KeyframeOptions {
  /** In milliseconds. 0 by default */
  duration?: number;
  delay?: number;
  endDelay?: number;
  /** Infinity to repeat it forever. 1 by default */
  iterations?: number;
  direction?: "normal" | "reverse" | "alternate" | "alternate-reverse";
  /** As in CSS: "ease-out", "cubic-bezier(…)", "steps(…)". "linear" by default */
  easing?: string;
  /** Whether the first and last values apply before and after the animation. "none" by default */
  fill?: "none" | "forwards" | "backwards" | "both";
  composite?: "replace" | "add" | "accumulate";
  id?: string;
}
```

Animates the element and returns an [`Animation`](web-animation.md). A number instead of `options` is the duration.

`keyframes` is an array of steps, or an object with the values of each property. Properties are written as in `style` (`backgroundColor`), and values as in CSS. Leave out the first step to start from the current styles.

```js
row.animate([{ opacity: 0, transform: "translateY(8px)" }, { opacity: 1, transform: "none" }], 200);
row.animate({ backgroundColor: ["gold", "white"] }, { duration: 600, easing: "ease-out" });
```

A step can have an `offset` (from 0 to 1, evenly spread by default) and an `easing`, which applies until the next step:

```js
bell.animate([
    { transform: "rotate(0deg)" },
    { transform: "rotate(20deg)", offset: 0.2, easing: "ease-in-out" },
    { transform: "rotate(0deg)" }
], { duration: 500, iterations: 3 });
```

### getAnimations()

```ts
getAnimations(options?: { subtree?: boolean }): Animation[]
```

Returns the animations of the element started with `animate()` that are playing, paused, or keeping their last value. With `subtree`, the ones of its descendants are included.
