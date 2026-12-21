---
title: HTTP
description: "Makes HTTP requests"
group: Network
---

# HTTP

Makes HTTP requests.

For the API of the web, use [`fetch()`](globals.md#fetch), which is built on `HTTP`: a promise of a [`Response`](response.md), [`Headers`](headers.md), an `AbortSignal`. `HTTP` has what `fetch()` doesn't: events while the response comes (`headers`, `progress`), a body converted from its `Content-Type` (JSON parsed, an image as an `Image`), and a server whose certificate isn't valid (`rejectUnauthorized: false`, for tests).

```js
const http = new HTTP("https://example.org/api/notes");

http.addEventListener("response", ({ statusCode, data }) => {
    console.log(statusCode, data);      // JSON is converted
});
http.addEventListener("error", ({ error }) => console.log("failed", error));

http.request({
    method: "POST",
    headers: { Authorization: "Bearer ..." },
    data: { title: "A note" }           // sent as JSON
});
```

With a callback, the request is sent at once:

```js
new HTTP("https://example.org/", (event) => {
    console.log(event.error || event.data);
});
```

## Constructor

### new HTTP()

```ts
new HTTP(url: string, options?: HTTPOptions, callback?: (event: HTTPResponse | HTTPError) => void)

interface HTTPOptions {
  /** `GET` by default, `POST` when there is a body. Another method than the ones of HTTP throws */
  method?: "GET" | "POST" | "PUT" | "DELETE" | "PATCH" | "HEAD" | "OPTIONS"
  /** One that can't be a header throws. `null` and `undefined` are skipped */
  headers?: Record<string, string | null | undefined>
  /** The body. A string is sent as UTF-8, an object as JSON */
  data?: string | ArrayBuffer | ArrayBufferView | object
  /** Another path and query on the same server */
  path?: string
  /** How long nothing can be received before it fails, in milliseconds. 0 for no limit. Default: 15000 */
  timeout?: number
  /** Converts the response from its `Content-Type`: see the `response` event. Default: true */
  eval?: boolean
  /** The body as it came, an `ArrayBuffer` whatever its `Content-Type` (what `fetch()` reads). Default: false */
  raw?: boolean
  /** Follows the redirections. Default: true */
  followLocation?: boolean
  /** Default: 8 */
  maxRedirects?: number
  /** `false` accepts a server without a valid certificate: only for tests. Default: true */
  rejectUnauthorized?: boolean
}
```

With a `callback` the request is sent at once, and the callback is given the `response` event or the `error` one. Otherwise, listen to them and call `request()`.

Throws when the URL isn't valid.

- `url`: The url to fetch

## Methods

### request()

```ts
request(options?: HTTPOptions, callback?: (event: HTTPResponse | HTTPError) => void): HTTP
```

Sends a request.

Once it's finished (from the `response` or the `error` listener on), it can be called again: the connection is used again when it can be. Each request starts from the URL of the constructor and the options it's given.

Throws while a request is running, and for an option that can't be sent.

### stop()

```ts
stop(): HTTP
```

Stop a pending request, and close the connection.

 No event is fired.

```js
var h = new HTTP("http://www.example.com");

h.request();

setImmediate(function() {
    h.stop();
});
```

## Static methods

### get()

```ts
get(url: string, callback: (error?: HTTPError, response?: HTTPResponse) => void): void
```

A GET request in one call.

```js
HTTP.get("https://example.com/", (error, response) => {
    console.log(error ? error.error : response.data);
});
```

The callback receives `(undefined, event)` on success, with the `response` event, and `(event, null)` on failure, with the `error` event.

## Events

### error

```ts
addEventListener("error", (event: HTTPError) => void)

interface HTTPError {
  error: string
  errorCode: number
}
```

Event called if an error occurs.

The error codes: 1 timeout, 2 invalid response (not HTTP), 3 disconnected (connection refused, or closed before the end of the response), 4 socket error, 6 too many redirections, 7 invalid certificate.

### headers

```ts
addEventListener("headers", (event: {
  /**
   * An object representing the response headers: names in lower case, the values of a header
   * sent several times joined with `, `
   */
  headers: object
  /** HTTP status code */
  statusCode: number
  /** The reason the server gave with the status, as "Not Found" */
  statusText: string
  /** The URL of the response, after the redirections */
  url: string
  /** Whether a redirection was followed */
  redirected: boolean
}) => void)
```

Event called when all the headers has been received.

```js
var h = new HTTP("http://www.example.com");
h.addEventListener("headers", function(ev) {
    console.log("Received headers", JSON.stringify(ev.headers));
    console.log("Status code is ", ev.statusCode);
});

h.request();
```

### progress

```ts
addEventListener("progress", (event: {
  /** Total bytes (retrieved from the content-length or if no content-length is providen 0) */
  total: number
  /** Number of bytes read so far */
  read: number
  /** The type of the data: `string` or `binary` */
  type: string
  /**
   * What was just received: a string (never cut in the middle of a character) or an
   * ArrayBuffer
   */
  data: string | ArrayBuffer
}) => void)
```

Event called whenever new data is received (after the headers).

### response

```ts
addEventListener("response", (event: HTTPResponse) => void)

interface HTTPResponse {
  /** The status, as 200 */
  statusCode: number
  /** The reason the server gave with the status, as "OK" */
  statusText: string
  /** The URL of the response, after the redirections */
  url: string
  /** Whether a redirection was followed */
  redirected: boolean
  /** Names in lower case. The values of a header sent several times are joined with `, ` */
  headers: Record<string, string>
  /** How `data` was converted. `null` without body */
  type: "string" | "json" | "binary" | "image" | null
  /** The body, or null */
  data: any
}
```

Event called when all the data has been read.

A status of 404 or 500 is a response, not an error. Interim responses (100, 103) and the redirections that are followed aren't given.

`event.data` and `event.type` depend on the `Content-Type` of the response:
* `text/*`, `application/javascript`, XML: event.type='string' and event.data is the text, read as UTF-8 unless the charset is `iso-8859-1`.
* `application/json` (and `+json`) and valid data: event.type='json' and event.data is the parsed javascript value.
* `application/json` and invalid data: event.type='string' and event.data is the original string.
* `image/jpeg`, `image/png`, `image/webp`, `image/gif`: event.type='image' and event.data is set to an Image object.
* anything else, or no `Content-Type`: event.type='binary' and event.data is set to an ArrayBuffer object.
* no body: both are `null`.
* with `raw: true`: event.type='binary' and event.data is an ArrayBuffer, whatever the `Content-Type`.
