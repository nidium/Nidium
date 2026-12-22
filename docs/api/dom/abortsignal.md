---
title: AbortSignal
description: "Signals that something should stop, such as event listeners or a task of your own."
classes: AbortSignal AbortController
---

# AbortSignal

Signals that something should stop, such as event listeners or a task of your own. Created by an `AbortController`. Pass it to [`addEventListener()`](eventtarget.md#addeventlistener) to remove several listeners at once:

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

Creates a controller and its signal.

### signal

```ts
readonly signal: AbortSignal
```

The signal of the controller, to pass to the code that should stop.

### abort()

```ts
abort(reason?: any): void
```

Aborts the signal, which stops everything that uses it.

## AbortSignal

### aborted

```ts
readonly aborted: boolean
readonly reason: any
```

True if the signal was aborted, and the reason.

### throwIfAborted()

```ts
throwIfAborted(): void
```

Throws the reason if the signal was aborted.

### AbortSignal.timeout()

```ts
static timeout(ms: number): AbortSignal
```

Returns a signal that is aborted after a delay, in milliseconds.

### AbortSignal.any()

```ts
static any(signals: AbortSignal[]): AbortSignal
```

Returns a signal that is aborted as soon as one of the given signals is.

### AbortSignal.abort()

```ts
static abort(reason?: any): AbortSignal
```

Returns a signal that is already aborted.

## Events

### abort

```ts
addEventListener("abort", (event: Event) => void)
```

Fired when the signal is aborted.
