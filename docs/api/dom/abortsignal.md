---
title: AbortSignal
description: "Says to stop something: the listeners of an element, a task of yours."
classes: AbortSignal AbortController
---

# AbortSignal

Says to stop something: the listeners of an element, a task of yours. Made by an `AbortController`, and given to [`addEventListener()`](eventtarget.md#addeventlistener) to remove several listeners at once:

```js
const controller = new AbortController();
const { signal } = controller;

document.addEventListener("mousemove", drag, { signal });
document.addEventListener("mouseup", () => controller.abort(), { signal });
```

## AbortController

### new AbortController()

```ts
new AbortController()
```

Makes a controller, with its signal.

### signal

```ts
readonly signal: AbortSignal
```

Its signal, to give around.

### abort()

```ts
abort(reason?: any): void
```

Stops everything the signal was given to.

## AbortSignal

### aborted

```ts
readonly aborted: boolean
readonly reason: any
```

Whether it was aborted, and why.

### throwIfAborted()

```ts
throwIfAborted(): void
```

Throws the reason when it was aborted.

### AbortSignal.timeout()

```ts
static timeout(ms: number): AbortSignal
```

A signal that is aborted after a time.

### AbortSignal.any()

```ts
static any(signals: AbortSignal[]): AbortSignal
```

A signal that is aborted when one of the others is.

### AbortSignal.abort()

```ts
static abort(reason?: any): AbortSignal
```

A signal that is aborted already.

## Events

### abort

```ts
addEventListener("abort", (event: Event) => void)
```

It was aborted.
