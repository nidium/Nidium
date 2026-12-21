---
title: MediaQueryList
description: "Tells whether a media query matches, and when that changes."
classes: MediaQueryList MediaQueryListEvent
---

# MediaQueryList

Tells whether a media query matches, and when that changes. Made by [`matchMedia()`](window.md#matchmedia).

```js
const narrow = matchMedia("(max-width: 600px)");
sidebar.hidden = narrow.matches;
narrow.addEventListener("change", () => { sidebar.hidden = narrow.matches; });
```

What a query can ask is in the [CSS guide](../../guide/dom/css.md#media-queries).

## Properties

### matches

```ts
readonly matches: boolean
```

Whether it matches now.

### media

```ts
readonly media: string
```

The query.

## Methods

### addListener()

```ts
addListener(listener: (event: MediaQueryListEvent) => void): void
removeListener(listener: (event: MediaQueryListEvent) => void): void
```

The old names of `addEventListener("change")` and `removeEventListener("change")`.

## Events

### change

```ts
addEventListener("change", (event: MediaQueryListEvent) => void)
```

The answer changed, because the window was resized or the system switched between light and dark. The event has `matches` and `media` too.
