---
title: Request
description: "A request for fetch(), as on the web"
group: Network
---

# Request

A request for [`fetch()`](globals.md#fetch), as on the web (https://fetch.spec.whatwg.org): what `fetch(url, init)` makes from its arguments, which can be made first and given to it.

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
  /** Not with GET nor HEAD */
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

A relative URL is relative to the document (`location.href`), or to the directory of the application without one. A URL with a user name or a password throws a `TypeError`.

`mode`, `credentials`, `cache`, `referrer`, `referrerPolicy`, `integrity`, `keepalive` and `priority` are kept on the request and do nothing: nidium has no cookies, no cache of HTTP and no origins to protect.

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

Whether the body was read, or given to `fetch()` or to another `Request`.

### cache

```ts
readonly cache: string
```

What `init` said, `default` otherwise.

### credentials

```ts
readonly credentials: string
```

What `init` said, `same-origin` otherwise.

### destination

```ts
readonly destination: string
```

Always the empty string.

### duplex

```ts
readonly duplex: "half"
```

Always `half`.

### headers

```ts
readonly headers: Headers
```

The headers. A string body adds `Content-Type: text/plain;charset=UTF-8` when there is none.

### integrity

```ts
readonly integrity: string
```

What `init` said, empty otherwise.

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

What `init` said, `false` otherwise.

### method

```ts
readonly method: string
```

The method.

### mode

```ts
readonly mode: string
```

What `init` said, `cors` otherwise.

### redirect

```ts
readonly redirect: "follow" | "error" | "manual"
```

What is done with a redirection: followed, an error, or given as a response of the type `opaqueredirect`.

### referrer

```ts
readonly referrer: string
```

What `init` said, `about:client` otherwise.

### referrerPolicy

```ts
readonly referrerPolicy: string
```

What `init` said, empty otherwise.

### signal

```ts
readonly signal: AbortSignal
```

Aborted when the signal given in `init` is.

### url

```ts
readonly url: string
```

The URL, absolute.

## Methods

### arrayBuffer()

```ts
arrayBuffer(): Promise<ArrayBuffer>
```

The body, as bytes.

### bytes()

```ts
bytes(): Promise<Uint8Array>
```

The body, as bytes.

### clone()

```ts
clone(): Request
```

A copy, with its own body. Throws a `TypeError` once the body was read.

### json()

```ts
json(): Promise<any>
```

The body, read as UTF-8 and parsed as JSON.

### text()

```ts
text(): Promise<string>
```

The body, read as UTF-8.

See also: [`Response`](response.md), [`Headers`](headers.md)
