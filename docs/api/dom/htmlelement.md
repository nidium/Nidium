---
title: HTMLElement
description: "The base class of every HTML element, with its style, its data and the focus."
---

# HTMLElement

The base class of every HTML element, with its style, its data and the focus. It's an [`Element`](element.md). The members each tag adds are in [HTML elements](htmlelements.md).

It has an `on…` property for each event (`onclick`, `oninput`...). Set it to a function. The `onclick="…"` attributes of markup aren't compiled.

## Look

### style

```ts
readonly style: CSSStyleDeclaration
```

The inline style, set by the `style` attribute. See [`CSSStyleDeclaration`](cssstyledeclaration.md).

```js
box.style.left = "40px";
```

Changing a position, a size or an opacity this way is the cheapest way to animate an element.

### hidden

```ts
hidden: boolean
```

True if the element isn't displayed.

### title

```ts
title: string
lang: string
dir: string
```

The attributes with the same names. No tooltip is shown for `title`. `:lang()` matches `lang`. To set the text direction, use the CSS `direction` property.

## Data

### dataset

```ts
readonly dataset: DOMStringMap
```

The `data-…` attributes, by their camel case names.

```js
row.dataset.userId = 12;        // data-user-id="12"
```

### offsetWidth

```ts
readonly offsetWidth: number
readonly offsetHeight: number
```

The size of the box, borders included, as it was laid out: transforms don't change it. Rounded to a whole number, and 0 for an element that isn't displayed. It includes what you just changed.

### offsetLeft

```ts
readonly offsetLeft: number
readonly offsetTop: number
```

The position of the box in its `offsetParent`, from the inside of its borders. Scrolling and transforms don't change it.

### offsetParent

```ts
readonly offsetParent: Element | null
```

The closest element around this one that has a `position` or a transform, or else the body. `null` for an element that isn't displayed, for one with `position: fixed`, and for the body.

### innerText

```ts
innerText: string
readonly outerText: string
```

In nidium, the same as [`textContent`](node.md#textcontent): text that isn't displayed is included too.

## Focus

### focus()

```ts
focus(): void
```

Focuses the element. Does nothing if the element can't have the focus: see [The focus](../../guide/dom/forms-and-focus.md#the-focus).

### blur()

```ts
blur(): void
```

Removes the focus from the element.

### tabIndex

```ts
tabIndex: number
```

The position in the Tab order. 0 makes any element focusable, and -1 makes it focusable but skipped by the Tab key.

### autofocus

```ts
autofocus: boolean
```

True if the element gets the focus when the application starts.

## Interaction

### click()

```ts
click(): void
```

Clicks the element, as the user would. Does nothing on a disabled control.

## Attributes without effect

### draggable

```ts
draggable: boolean
spellcheck: boolean
inert: boolean
accessKey: string
nonce: string
contentEditable: string
readonly isContentEditable: false
```

These are kept as attributes, for libraries that set them. On a phone, `spellcheck` turns keyboard correction on or off in a text field. nidium has no drag and drop, no spell checking of its own, and no page editing. To edit text, use a [text field](htmlinputelement.md).
