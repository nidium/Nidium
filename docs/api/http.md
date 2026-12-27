---
title: HTTP
description: "Makes HTTP requests"
group: Network
---

# HTTP

Makes HTTP requests.

If you want the standard web API, use [`fetch()`](globals.md#fetch), which is built on `HTTP`. Use `HTTP` when you need what `fetch()` doesn't have: events while the response arrives (`headers`, `progress`), a body read as it comes (`stream`), a body converted according to its `Content-Type` (parsed JSON, an `Image` for an image), and servers without a valid certificate (`rejectUnauthorized: false`, for tests).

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

With a callback, the request is sent immediately:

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
  /** `GET` by default, `POST` when there is a body. Throws for an unknown method */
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
  /** The body is taken with `read()`, as it comes, instead of being kept whole. Default: false */
  stream?: boolean
  /** Follows the redirections. Default: true */
  followLocation?: boolean
  /** Default: 8 */
  maxRedirects?: number
  /** `false` accepts a server without a valid certificate: only for tests. Default: true */
  rejectUnauthorized?: boolean
}
```

With a `callback`, the request is sent immediately, and the callback receives the `response` or the `error` event. Otherwise, listen to these events and call `request()`.

Throws if the URL isn't valid.

- `url`: The URL to fetch

## Methods

### request()

```ts
request(options?: HTTPOptions, callback?: (event: HTTPResponse | HTTPError) => void): HTTP
```

Sends a request.

You can call it again once the request is finished, starting from the `response` or `error` listener. The connection is reused when possible. Each request starts from the constructor's URL and the options you pass.

Throws while a request is running, or if an option can't be sent.

### read()

```ts
read(): Promise<Uint8Array | null>
```

Reads the next part of the body, for a request made with `stream: true`.

- Returns: what arrived since the last call, as soon as there is something, or `null` at the end of the body

```js
const http = new HTTP("https://example.org/big.bin");

http.addEventListener("headers", ({ statusCode }) => console.log(statusCode));
http.request({ stream: true });

let size = 0;

for (let chunk; (chunk = await http.read()) !== null;) {
    size += chunk.length;
}
console.log(size);
```

About 1 MB of the body waits in memory at most: when you don't read, the server has to wait. So a body can be of any size, or have no end. The `timeout` doesn't count the time during which the server waits for you.

The parts have the size of what arrived, and can cut a character in two: to read text, use one `TextDecoder` with `decode(chunk, { stream: true })`.

If the request fails before the end of the body, `read()` first gives everything that was received, then its promise is rejected, with an `Error` whose `errorCode` is the one of the `error` event. It's also rejected if you call `stop()`, which drops what you haven't read.

Throws if the request wasn't made with `stream: true`, or while another `read()` is pending.

Start reading from the `headers` event, or right after `request()`: `response` only comes once the whole body was received, so never for a big one that nobody reads.

Once the headers have arrived, a request that no script refers to anymore, and that no `read()` waits for, is closed without any event. If you don't want the rest of a body, call `stop()`: it closes the connection at once.

### stop()

```ts
stop(): HTTP
```

Stops a pending request and closes the connection. No event is fired, and a pending `read()` is rejected.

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

Sends a GET request in one call.

```js
HTTP.get("https://example.com/", (error, response) => {
    console.log(error ? error.error : response.data);
});
```

On success, the callback receives `(undefined, event)`, where `event` is the `response` event. On failure, it receives `(event, null)`, where `event` is the `error` event.

## Events

### error

```ts
addEventListener("error", (event: HTTPError) => void)

interface HTTPError {
  error: string
  errorCode: number
}
```

Fired when an error occurs.

The error codes: 1 timeout, 2 invalid response (not HTTP), 3 disconnected (connection refused, or closed or lost before the end of the response), 4 socket error, 6 too many redirections, 7 invalid certificate.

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

Fired when all the headers have been received.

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
  /** Total bytes, from the Content-Length header, or 0 without it */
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

Fired each time data is received, after the headers. Not with `stream: true`.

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

Fired when the whole response has been read. With `stream: true`, `data` and `type` are `null`, and `read()` can still have the end of the body to give.

A status of 404 or 500 is a response, not an error. The event isn't fired for interim responses (100, 103) or for the redirections that are followed.

`event.data` and `event.type` depend on the `Content-Type` of the response:
* `text/*`, `application/javascript`, XML: event.type='string' and event.data is the text, read as UTF-8 unless the charset is `iso-8859-1`.
* `application/json` (and `+json`) and valid data: event.type='json' and event.data is the parsed JavaScript value.
* `application/json` and invalid data: event.type='string' and event.data is the original string.
* `image/jpeg`, `image/png`, `image/webp`, `image/gif`: event.type='image' and event.data is set to an Image object.
* Anything else, or no `Content-Type`: event.type='binary' and event.data is set to an ArrayBuffer object.
* No body: both are `null`.
* With `raw: true`: event.type='binary' and event.data is an ArrayBuffer, whatever the `Content-Type`.
