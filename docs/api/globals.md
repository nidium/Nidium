---
title: Globals
description: "The functions and values available everywhere."
group: Essentials
---

# Globals

An application also gets the members of [`window`](window.md), and the DOM's globals.

## Properties

### global

```ts
readonly global: typeof globalThis
```

The global object. `self` and `window` are the same.

### \_\_dirname

```ts
readonly __dirname: string
```

The directory of the script that reads it, with a `/` at the end. In a module, prefer `import.meta.dirname`, which
has no `/` at the end.

### \_\_filename

```ts
readonly __filename: string
```

The path of the script that reads it. In a module, prefer `import.meta.filename`.

### performance

```ts
readonly performance: {
  /** Milliseconds since the process started, with decimals */
  now(): number
  /** When the process started, as `Date.now()` counts */
  timeOrigin: number
}
```

The application's clock, also used by `requestAnimationFrame()`.

### process

```ts
readonly process: NidiumProcess
```

See [`process`](process.md).

### self

```ts
readonly self: typeof globalThis
```

The same as `global`.

### window

```ts
readonly window: Window
```

See [`window`](window.md).

### Debug

```ts
readonly Debug: NidiumDebug
```

See [`Debug`](debug.md).

## Methods

### setTimeout()

```ts
setTimeout(fn: (...args: any[]) => void, delay?: number, ...args: any[]): number
```

Calls a function once, after a delay.

- `delay`: In milliseconds. With 0, the default, the function runs as soon as the current code is done. As in browsers, once timers are nested five deep, the next ones wait at least 4 ms
- `args`: The arguments passed to the function
- Returns: an identifier for `clearTimeout()`

### setInterval()

```ts
setInterval(fn: (...args: any[]) => void, delay?: number, ...args: any[]): number
```

Calls a function again and again, at a steady pace: a call that is late doesn't delay the ones that follow.

- `delay`: In milliseconds, 1 at least, and 4 at least from its fifth call (as in browsers)
- `args`: The arguments passed to the function
- Returns: an identifier for `clearInterval()`

### clearTimeout()

```ts
clearTimeout(id: number): void
```

Cancels a timer started with `setTimeout()`.

### clearInterval()

```ts
clearInterval(id: number): void
```

Stops a timer started with `setInterval()`.

### fetch()

```ts
fetch(input: string | URL | Request, init?: RequestInit): Promise<Response>
```

Fetches a URL, as on the web. `init` takes the same options as [`Request`](request.md). The promise resolves with the [`Response`](response.md) once its body has arrived, or rejects with a `TypeError` (a network error, an invalid certificate) or the reason of its `signal`.

```js
const response = await fetch("https://example.org/api/notes", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ title: "A note" }),
    signal: AbortSignal.timeout(10000)
});
const note = await response.json();
```

It can fetch:

- `http:` and `https:`, through [`HTTP`](http.md). A request fails after 5 minutes without anything from the server (as in Firefox); a `signal` is the way to wait less.
- The application's files: a relative URL (to the document, or to the directory of the application without one), `file:` in that directory, and nidium's locations (`private://`, `user://`, `system://`, `embed://`), through `File.read()`. `GET` and `HEAD` only; the `Content-Type` comes from the extension.
- `data:` URLs.

The differences from a browser: no streams (`response.body` is `null`, and the promise resolves once the whole body has arrived), no `Blob` or `FormData` bodies, no cookies, no HTTP cache, and no CORS. There are no origins to protect from each other, so a response is never opaque. Compressed responses are asked for and decompressed: gzip and deflate, and brotli over `https`.

### setImmediate()

```ts
setImmediate(fn: (...args: any[]) => void, ...args: any[]): void
```

Calls a function at the next turn of the event loop. It can't be cancelled.

### queueMicrotask()

```ts
queueMicrotask(fn: () => void): void
```

Calls a function once the current script or callback returns, like promise reactions.

### structuredClone()

```ts
structuredClone<T>(value: T): T
```

Returns a deep copy of a value: objects, arrays, `Map`, `Set`, `Date`, typed arrays... Throws for values that can't be copied (a function, a native object).

### atob()

```ts
atob(encoded: string): string
```

Decodes base64 to a binary string (one character per byte).

### btoa()

```ts
btoa(binary: string): string
```

Encodes a binary string in base64. Throws for a character that isn't a byte: for text, use `new TextEncoder().encode(text).toBase64()`.

### load()

```ts
load(location: string): void
```

Runs a classic script in the global scope, at once. Local files only. Prefer `import`.
