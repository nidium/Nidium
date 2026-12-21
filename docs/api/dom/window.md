---
title: Window
description: "The global object of an application that has the DOM."
---

# Window

The global object of an application that has the DOM. It has everything the [native window](../window.md) has (its size, its title, dialogs, `requestAnimationFrame()`), the [globals of every script](../globals.md), and what is below.

It's an [`EventTarget`](eventtarget.md), and the last target of the events of the document that bubble.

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

Where the application is: its directory, as a `file:` URL in `href`, with the usual parts (`protocol`, `pathname`, `origin`...).

There are no pages to go to: `assign()`, `replace()` and `reload()` do nothing.

### history

```ts
readonly history: History
```

Keeps one state, which is what a router that has its own entries reads (`createMemoryHistory()` of Vue Router).

`pushState()` and `replaceState()` change `state`. `length` is always 1, and `back()`, `forward()` and `go()` do nothing.

### window

```ts
readonly window: Window
readonly self: Window
readonly frames: Window
readonly parent: Window
```

The global object itself, by all its names.

## Styles

### getComputedStyle()

```ts
getComputedStyle(element: Element, pseudo?: string | null): CSSStyleDeclaration
```

The computed style of an element. Read only.

Hex colors, color names, `rgb()` and `hsl()` are given as `rgb()`; the other notations (`oklch()`, `color()`...) keep their color space. Lengths are in pixels when they don't depend on the layout. A width of `50%` stays `"50%"`: use [`clientWidth`](element.md#clientwidth) for the size of a box.

```js
getComputedStyle(title).fontSize;      // "24px"
```

### matchMedia()

```ts
matchMedia(query: string): MediaQueryList
```

Tells whether a media query matches, and when that changes. See [`MediaQueryList`](mediaquerylist.md).

### CSS

```ts
readonly CSS: {
    supports(condition: string): boolean
    supports(property: string, value: string): boolean
    escape(text: string): string
}
```

`supports()` tells whether a declaration is understood, not whether it's applied: `CSS.supports("display", "grid")` is true, and a grid is laid out as a block. See [CSS properties](css-properties.md).

`escape()` makes any text an identifier for a selector.

## Elements

### new Image()

```ts
new Image(width?: number, height?: number)
```

Makes an `<img>` element. See [`HTMLImageElement`](htmlimageelement.md).

The native [`Image`](../image.md) class isn't a global of an application that has the DOM.

### new Audio()

```ts
new Audio(src?: string)
```

Makes an `<audio>` element. See [`HTMLMediaElement`](htmlmediaelement.md).

The functions of the native [`Audio`](../audio.md) are still on it: `Audio.getContext()`...

## Time

### requestIdleCallback()

```ts
requestIdleCallback(callback: (deadline: IdleDeadline) => void, options?: { timeout?: number }): number
cancelIdleCallback(id: number): void
```

Calls a function soon, after a timer of 1 ms: nidium doesn't know when it's idle.

## Errors

### reportError()

```ts
reportError(error: any): void
```

Reports an error the application caught as if nobody had: an `error` event, then the console.

## Events

### load

```ts
addEventListener("load", (event: Event) => void)
```

The layout is in the document and the module scripts ran. `ready`, the name nidium gives it, is fired just before.

### resize

```ts
addEventListener("resize", (event: Event) => void)
```

The size of the window changed. Fired before the layout of the frame.

### focus

```ts
addEventListener("focus" | "blur", (event: Event) => void)
```

The window got the focus of the system, or lost it (`blur`).

### error

```ts
addEventListener("error", (event: ErrorEvent) => void)
```

An exception nobody caught, with its `message` and `error`. `filename`, `lineno` and `colno` say where it was thrown (they are empty for `reportError()`: read `error.stack`). `preventDefault()` keeps it out of the console.

### unhandledrejection

```ts
addEventListener("unhandledrejection", (event: PromiseRejectionEvent) => void)
```

A promise was rejected and nothing handles it. The event has the `promise` and the `reason`.
