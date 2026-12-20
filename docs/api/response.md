---
title: Response
description: "The response of fetch(), as on the web"
group: Network
---

# Response

The response of [`fetch()`](globals.md#fetch), as on the web (https://fetch.spec.whatwg.org). A `Response` can also be made by a script.

```js
const response = await fetch("https://example.org/api/notes");

if (!response.ok) {
    throw new Error(`${response.status} ${response.statusText}`);
}

const notes = await response.json();
```

What differs from a browser: there are no streams, so `body` is `null` and the body is read whole with `text()`, `json()`, `arrayBuffer()` or `bytes()`; there is no `blob()` nor `formData()` (nidium has no `Blob` nor `FormData`).

## Constructor

### new Response()

```ts
new Response(body?: string | ArrayBuffer | ArrayBufferView | URLSearchParams | null, init?: {
  /** Default: 200. Between 200 and 599, otherwise a RangeError */
  status?: number
  statusText?: string
  headers?: Headers | Record<string, string> | [string, string][]
})
```

A string gets the `Content-Type` `text/plain;charset=UTF-8`, a `URLSearchParams` `application/x-www-form-urlencoded;charset=UTF-8`, unless `headers` has one. A body with a status that has none (204, 205, 304) throws a `TypeError`.

## Properties

### body

```ts
readonly body: null
```

Always `null`: nidium has no `ReadableStream`. Read the body with the methods below.

### bodyUsed

```ts
readonly bodyUsed: boolean
```

Whether the body was read: it can be read once (`clone()` before for twice).

### headers

```ts
readonly headers: Headers
```

The headers. They can't be changed on a response of `fetch()`.

### ok

```ts
readonly ok: boolean
```

Whether the status is between 200 and 299.

### redirected

```ts
readonly redirected: boolean
```

Whether `fetch()` followed a redirection to get it.

### status

```ts
readonly status: number
```

The status, as 200 or 404. 0 for `Response.error()` and a redirection not followed (`redirect: "manual"`).

### statusText

```ts
readonly statusText: string
```

The reason the server gave with the status, as "OK" or "Not Found".

### type

```ts
readonly type: "basic" | "default" | "error" | "opaqueredirect"
```

`basic` for what `fetch()` got, `default` for one made by a script, `error` for `Response.error()`, `opaqueredirect` for a redirection that `redirect: "manual"` didn't follow.

### url

```ts
readonly url: string
```

The URL the response came from, after the redirections. Empty for one made by a script.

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
clone(): Response
```

A copy, whose body can be read too. Throws a `TypeError` once the body was read.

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

## Static methods

### error()

```ts
error(): Response
```

A response of the type `error`, as a network error gives in a service worker.

### json()

```ts
json(data: any, init?: { status?: number, statusText?: string, headers?: Headers | Record<string, string> }): Response
```

A response whose body is `data` as JSON, with the `Content-Type` `application/json`.

### redirect()

```ts
redirect(url: string, status?: 301 | 302 | 303 | 307 | 308): Response
```

A redirection to `url`. 302 by default; another status throws a `RangeError`.

See also: [`Request`](request.md), [`Headers`](headers.md)
