---
title: Window
description: "The global object of an application that uses the DOM."
---

# Window

The global object of an application that uses the DOM. It has all the members of the [native window](../window.md) (its size, its title, dialogs, `requestAnimationFrame()`), the [globals of every script](../globals.md), and the members below.

It's an [`EventTarget`](eventtarget.md), and the last target of document events that bubble.

## Document

### document

```ts
readonly document: Document
```

The [document](document.md) of the application.

### location

```ts
readonly location: Location
```

The location of the application: its directory, as a `file:` URL in `href`, with the usual parts (`protocol`, `pathname`, `origin`...).

There are no pages to go to: `assign()`, `replace()` and `reload()` do nothing.

### history

```ts
readonly history: History
```

Keeps one state, for routers that manage their own entries (Vue Router's `createMemoryHistory()`).

`pushState()` and `replaceState()` change `state`. `length` is always 1, and `back()`, `forward()` and `go()` do nothing.

### localStorage

```ts
readonly localStorage: Storage
readonly sessionStorage: Storage
```

Strings kept by name, after the application ends (`localStorage`) or not ([Storage](../storage.md)).

### window

```ts
readonly window: Window
readonly self: Window
readonly frames: Window
readonly parent: Window
```

The global object itself, under all its names.

## Styles

### scrollX

```ts
readonly scrollX: number
readonly scrollY: number
```

How far the window is scrolled, in points. `pageXOffset` and `pageYOffset` are the same numbers. Set `document.documentElement.scrollTop` to scroll it.

### getComputedStyle()

```ts
getComputedStyle(element: Element, pseudo?: string | null): CSSStyleDeclaration
```

Returns the computed style of an element. It's read-only.

Hex colors, color names, `rgb()` and `hsl()` are returned as `rgb()`; the other notations (`oklch()`, `color()`...) keep their color space. Lengths are in pixels when they don't depend on the layout. A width of `50%` stays `"50%"`: use [`clientWidth`](element.md#clientwidth) for the size of a box.

```js
getComputedStyle(title).fontSize;      // "24px"
```

### matchMedia()

```ts
matchMedia(query: string): MediaQueryList
```

Evaluates a media query. The result has an event fired when it changes. See [`MediaQueryList`](mediaquerylist.md).

### CSS

```ts
readonly CSS: {
    supports(condition: string): boolean
    supports(property: string, value: string): boolean
    escape(text: string): string
}
```

`supports()` returns true if a declaration is understood, even if it isn't applied: `CSS.supports("display", "grid")` is true, but a grid is laid out as a block. See [CSS properties](css-properties.md).

`escape()` turns any text into an identifier you can use in a selector.

## Elements

### new Image()

```ts
new Image(width?: number, height?: number)
```

Creates an `<img>` element. See [`HTMLImageElement`](htmlimageelement.md).

The native [`Image`](../image.md) class isn't a global in an application that uses the DOM.

### new Audio()

```ts
new Audio(src?: string)
```

Creates an `<audio>` element. See [`HTMLMediaElement`](htmlmediaelement.md).

It keeps the functions of the native [`Audio`](../audio.md): `Audio.getContext()`...

## Time

### requestIdleCallback()

```ts
requestIdleCallback(callback: (deadline: IdleDeadline) => void, options?: { timeout?: number }): number
cancelIdleCallback(id: number): void
```

Calls a function soon, after a 1 ms timer, because nidium doesn't know when it's idle.

## Errors

### reportError()

```ts
reportError(error: any): void
```

Reports an error your application caught as if it were uncaught: it fires an `error` event, then writes to the console.

## Events

### load

```ts
addEventListener("load", (event: Event) => void)
```

Fired when the layout is in the document and the module scripts have run. `ready`, nidium's own name for it, is fired just before.

### resize

```ts
addEventListener("resize", (event: Event) => void)
```

Fired when the size of the window changes, before the layout of the frame.

### focus

```ts
addEventListener("focus" | "blur", (event: Event) => void)
```

Fired when the window gets the system focus, or loses it (`blur`).

### error

```ts
addEventListener("error", (event: ErrorEvent) => void)
```

Fired for an uncaught exception, with its `message` and `error`. `filename`, `lineno` and `colno` are the place where it was thrown (they are empty for `reportError()`: read `error.stack`). `preventDefault()` keeps the error out of the console.

### unhandledrejection

```ts
addEventListener("unhandledrejection", (event: PromiseRejectionEvent) => void)
```

Fired when a promise is rejected and nothing handles it. The event has the `promise` and the `reason`.
