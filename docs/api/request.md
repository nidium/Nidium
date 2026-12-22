---
title: Request
description: "A request for fetch(), as on the web"
group: Network
---

# Request

A request for [`fetch()`](globals.md#fetch), as on the web (https://fetch.spec.whatwg.org). `fetch(url, init)` creates one from its arguments, but you can also create it first and pass it to `fetch()`.

```js
const request = new Request("https://example.org/api/notes", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ title: "A note" })
});

const response = await fetch(request);
```

## Constructor

### new Request()

```ts
new Request(input: string | URL | Request, init?: {
  /** GET by default. DELETE, GET, HEAD, OPTIONS, POST and PUT are written in capitals; CONNECT, TRACE and TRACK throw */
  method?: string
  headers?: Headers | Record<string, string> | [string, string][]
  /** Not allowed with GET or HEAD */
  body?: string | ArrayBuffer | ArrayBufferView | URLSearchParams | null
  /** Aborts the request: fetch() rejects with its reason */
  signal?: AbortSignal | null
  /** Default: "follow" (20 redirections at most) */
  redirect?: "follow" | "error" | "manual"
  mode?: string
  credentials?: string
  cache?: string
  referrer?: string
  referrerPolicy?: string
  integrity?: string
  keepalive?: boolean
  priority?: string
})
```

A relative URL is resolved against the document (`location.href`), or against the application's directory without a document. Throws a `TypeError` for a URL with a user name or a password.

`mode`, `credentials`, `cache`, `referrer`, `referrerPolicy`, `integrity`, `keepalive` and `priority` are stored on the request but have no effect: nidium has no cookies, no HTTP cache and no origins to protect.

## Properties

### body

```ts
readonly body: null
```

Always `null`: nidium has no `ReadableStream`.

### bodyUsed

```ts
readonly bodyUsed: boolean
```

True if the body was read, or passed to `fetch()` or to another `Request`.

### cache

```ts
readonly cache: string
```

The value from `init`, or `default` by default.

### credentials

```ts
readonly credentials: string
```

The value from `init`, or `same-origin` by default.

### destination

```ts
readonly destination: string
```

Always an empty string.

### duplex

```ts
readonly duplex: "half"
```

Always `half`.

### headers

```ts
readonly headers: Headers
```

The headers. A string body adds `Content-Type: text/plain;charset=UTF-8` if you didn't set a type.

### integrity

```ts
readonly integrity: string
```

The value from `init`, or an empty string by default.

### isHistoryNavigation

```ts
readonly isHistoryNavigation: boolean
```

Always `false`.

### isReloadNavigation

```ts
readonly isReloadNavigation: boolean
```

Always `false`.

### keepalive

```ts
readonly keepalive: boolean
```

The value from `init`, or `false` by default.

### method

```ts
readonly method: string
```

The HTTP method.

### mode

```ts
readonly mode: string
```

The value from `init`, or `cors` by default.

### redirect

```ts
readonly redirect: "follow" | "error" | "manual"
```

How a redirection is handled: followed, treated as an error, or returned as a response of type `opaqueredirect`.

### referrer

```ts
readonly referrer: string
```

The value from `init`, or `about:client` by default.

### referrerPolicy

```ts
readonly referrerPolicy: string
```

The value from `init`, or an empty string by default.

### signal

```ts
readonly signal: AbortSignal
```

A signal that is aborted when the signal in `init` is.

### url

```ts
readonly url: string
```

The absolute URL.

## Methods

### arrayBuffer()

```ts
arrayBuffer(): Promise<ArrayBuffer>
```

Reads the body as bytes.

### bytes()

```ts
bytes(): Promise<Uint8Array>
```

Reads the body as bytes.

### clone()

```ts
clone(): Request
```

Returns a copy, with its own body. Throws a `TypeError` if the body was already read.

### json()

```ts
json(): Promise<any>
```

Reads the body as UTF-8 and parses it as JSON.

### text()

```ts
text(): Promise<string>
```

Reads the body as UTF-8.

See also: [`Response`](response.md), [`Headers`](headers.md)
