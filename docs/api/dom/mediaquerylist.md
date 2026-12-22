---
title: MediaQueryList
description: "The result of a media query, with an event fired when it changes."
classes: MediaQueryList MediaQueryListEvent
---

# MediaQueryList

The result of a media query, with an event fired when it changes. Returned by [`matchMedia()`](window.md#matchmedia).

```js
const narrow = matchMedia("(max-width: 600px)");
sidebar.hidden = narrow.matches;
narrow.addEventListener("change", () => { sidebar.hidden = narrow.matches; });
```

The supported queries are listed in the [CSS guide](../../guide/dom/css.md#media-queries).

## Properties

### matches

```ts
readonly matches: boolean
```

True if the query currently matches.

### media

```ts
readonly media: string
```

The query, as text.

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

Fired when the result changes, because the window was resized or the system switched between light and dark. The event also has `matches` and `media`.
