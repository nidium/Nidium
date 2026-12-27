---
title: Thread
description: "Runs a function on another thread, with its own JavaScript context."
group: Essentials
---

# Thread

Use a thread for work that would block the event loop, such as parsing, compression or computation. The function has **no access to its closure** or to the application's globals. Pass the data it needs as arguments. Arguments are copied, and so are the messages it sends.

```js
const worker = new Thread(function (items, factor) {
    let total = 0;
    for (const item of items) {
        total += item.weight * factor;
        if (total > 1e6) send({ progress: total });     // a message to the main thread
    }
    return total;                                       // the result, given to "complete"
});

worker.addEventListener("message", (event) => console.log("progress", event.data.progress));
worker.addEventListener("complete", (event) => console.log("result", event.data));
worker.start(items, 2);
```

A thread has the JavaScript language, `send()`, `console`, `URL`, `URLSearchParams`, `TextEncoder`, `TextDecoder`, [`crypto`](crypto.md), and `nativeModule()` for the [native modules](../guide/native/native-modules.md) linked into the application. It can't import modules, and has no timers, files, network or canvas.

## Constructor

### new Thread()

```ts
new Thread(fn: (...args: any[]) => any)
```

Throws for a bound function. A native function, or a method written as `{ run() {} }`, is accepted but fails when the thread starts: the error is written to the console, and `event.data` of `complete` is `null`.

- `fn`: The function to run

## Methods

### start()

```ts
start(...args: any[]): void
```

Starts the thread. You can only call it once, and there is no way to stop the thread.

- `args`: The arguments of the function, which are copied. They can be plain values, objects, arrays, `Map`, `Set`, `Date`, typed arrays. A function can be passed on its own (it loses its closure), but not inside an object. A native object (`Canvas`, `ImageData`, `CryptoKey`) arrives as an empty object: pass its data instead (`image.data`)

## Events

### message

```ts
addEventListener("message", (event: { data: any }) => void)
```

Fired each time the thread calls `send()`. You can set `onmessage` instead.

### complete

```ts
addEventListener("complete", (event: { data: any }) => void)
```

Fired when the function returns. `event.data` is its result, or `null` if it threw (the error is written to the console). You can set `oncomplete` instead.

An `async` function returns a promise, which can't be copied, so `event.data` is `null`. Send its result with `send()`.

## In the thread

### send()

```ts
send(data: any): void
```

Sends a message to the main thread.

- `data`: The message, copied like the arguments of `start()`
