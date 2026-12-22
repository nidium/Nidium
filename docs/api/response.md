---
title: Response
description: "The response of fetch(), as on the web"
group: Network
---

# Response

The response of [`fetch()`](globals.md#fetch), as on the web (https://fetch.spec.whatwg.org). A script can also create a `Response`.

```js
const response = await fetch("https://example.org/api/notes");

if (!response.ok) {
    throw new Error(`${response.status} ${response.statusText}`);
}

const notes = await response.json();
```

Unlike a browser, nidium has no streams, so `body` is `null` and you read the whole body with `text()`, `json()`, `arrayBuffer()` or `bytes()`. It also has no `Blob` or `FormData`, so `blob()` and `formData()` don't exist.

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

Unless `headers` contains a `Content-Type`, it's `text/plain;charset=UTF-8` for a string and `application/x-www-form-urlencoded;charset=UTF-8` for a `URLSearchParams`. Throws a `TypeError` for a body with a status that doesn't allow one (204, 205, 304).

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

True if the body was read. It can only be read once: to read it twice, call `clone()` first.

### headers

```ts
readonly headers: Headers
```

The headers. They can't be changed on a `fetch()` response.

### ok

```ts
readonly ok: boolean
```

True if the status is between 200 and 299.

### redirected

```ts
readonly redirected: boolean
```

True if `fetch()` followed a redirection to get the response.

### status

```ts
readonly status: number
```

The HTTP status, such as 200 or 404. It's 0 for `Response.error()` and for a redirection that wasn't followed (`redirect: "manual"`).

### statusText

```ts
readonly statusText: string
```

The reason the server sent with the status, such as "OK" or "Not Found".

### type

```ts
readonly type: "basic" | "default" | "error" | "opaqueredirect"
```

`basic` for a `fetch()` response, `default` for a response created by a script, `error` for `Response.error()`, `opaqueredirect` for a redirection that `redirect: "manual"` didn't follow.

### url

```ts
readonly url: string
```

The URL the response came from, after any redirections. It's empty for a response created by a script.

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
clone(): Response
```

Returns a copy, whose body can be read separately. Throws a `TypeError` if the body was already read.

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

## Static methods

### error()

```ts
error(): Response
```

Creates a response of type `error`, like the one a service worker gets for a network error.

### json()

```ts
json(data: any, init?: { status?: number, statusText?: string, headers?: Headers | Record<string, string> }): Response
```

Creates a response whose body is `data` as JSON, with the `Content-Type` `application/json`.

### redirect()

```ts
redirect(url: string, status?: 301 | 302 | 303 | 307 | 308): Response
```

Creates a redirection to `url`. The status is 302 by default. Throws a `RangeError` for a status that isn't in the list above.

See also: [`Request`](request.md), [`Headers`](headers.md)
