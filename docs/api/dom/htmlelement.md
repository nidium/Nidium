---
title: HTMLElement
description: "What every element of HTML has: its style, its data, the focus."
---

# HTMLElement

What every element of HTML has: its style, its data, the focus. It's an [`Element`](element.md). What each tag adds is in [HTML elements](htmlelements.md).

It has an `on…` property for each event (`onclick`, `oninput`...), which takes a function. The `onclick="…"` attributes of markup aren't compiled.

## Look

### style

```ts
readonly style: CSSStyleDeclaration
```

Its own style, the one of the `style` attribute. See [`CSSStyleDeclaration`](cssstyledeclaration.md).

```js
box.style.left = "40px";
```

Changing a position, a size or an opacity this way is the cheapest way to animate an element.

### hidden

```ts
hidden: boolean
```

Not displayed.

### title

```ts
title: string
lang: string
dir: string
```

The attributes of the same name. No tooltip is shown for a title, `lang` is what `:lang()` matches, and the direction of a text is the `direction` of CSS.

## Data

### dataset

```ts
readonly dataset: DOMStringMap
```

Its `data-…` attributes, by their names in camel case.

```js
row.dataset.userId = 12;        // data-user-id="12"
```

### innerText

```ts
innerText: string
readonly outerText: string
```

The same as [`textContent`](node.md#textcontent) here: what isn't displayed is in it too.

## Focus

### focus()

```ts
focus(): void
```

Gives it the focus. Nothing happens for an element that can't have it: see [The focus](../../guide/dom/forms-and-focus.md#the-focus).

### blur()

```ts
blur(): void
```

Takes the focus away from it.

### tabIndex

```ts
tabIndex: number
```

Its place in the order of the Tab key. 0 lets any element have the focus, -1 only from a script.

### autofocus

```ts
autofocus: boolean
```

It gets the focus when the application starts.

## Interaction

### click()

```ts
click(): void
```

Clicks it, as the user does. Nothing happens for a disabled control.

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

These are kept as attributes, for the libraries that set them. On a phone, `spellcheck` turns the correction of the keyboard on or off in a text field. nidium has no drag and drop, no spell checking of its own, and no editing of the page: use a [text field](htmlinputelement.md).
