---
title: Thread
description: "Runs a function on another thread, with its own JavaScript context."
group: Essentials
---

# Thread

For work that would block the event loop: parsing, compression, computation. The function has **no access to its closure** nor to the globals of the application: what it needs comes through its arguments, which are copied, as what it sends is.

```js
const worker = new Thread(function (items, factor) {
    let total = 0;
    for (const item of items) {
        total += item.weight * factor;
        if (total > 1e6) send({ progress: total });     // a message to the main thread
    }
    return total;                                       // the result, given to "complete"
});

worker.onmessage = (event) => console.log("progress", event.data.progress);
worker.oncomplete = (event) => console.log("result", event.data);
worker.start(items, 2);
```

A thread has the language, `send()`, `console`, `URL`, `URLSearchParams`, `TextEncoder`, `TextDecoder`, and `nativeModule()` for the [native modules](../guide/native/native-modules.md) linked into the application (it can't import). It has no timers, no files, no network and no canvas.

## Constructor

### new Thread()

```ts
new Thread(fn: (...args: any[]) => any)
```

Throws for a function that can't be copied: a bound one, a native one.

- `fn`: The function to run

## Methods

### start()

```ts
start(...args: any[]): void
```

Starts the thread. It can be called once.

- `args`: The arguments of the function, copied as `structuredClone()` does

## Events

### message

```ts
addEventListener("message", (event: { data: any }) => void)
```

Event fired for each `send()` of the thread. `onmessage` can be set instead.

### complete

```ts
addEventListener("complete", (event: { data: any }) => void)
```

Event fired when the function returns. `event.data` is its result, or `null` when it threw. `oncomplete` can be set instead.

## In the thread

### send()

```ts
send(data: any): void
```

Sends a message to the main thread.

- `data`: What to send, copied as `structuredClone()` does
