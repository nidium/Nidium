---
title: HTTPServerResponse
description: "Object for handling HTTP response"
group: Network
products: [frontend]
---

# HTTPServerResponse

Object for handling HTTP response.

## Methods

### end()

```ts
end(data?: string | ArrayBuffer | ArrayBufferView): boolean
```

End a response to a client that made a request to the httpserver

If the headers were not send yet, a HTTP code 200 will be send. When nothing of the body was sent yet, the response is one message with its `Content-Length`.

- `data`: The data to send out. Default: `true`
- Returns: false when the response was already ended, or the client is gone

See also: [`HTTPServer`](httpserver.md), [`write()`](#write), [`writeHead()`](#writehead)

### setHeader()

```ts
setHeader(name: string, value: string | string[]): boolean
```

Set a header of a response, before its headers are sent.

- `name`: The name of the header. Default: `false`
- `value`: Its value. An array sends the header once per value. Default: `false`
- Returns: false when the headers were already sent

See also: [`HTTPServer`](httpserver.md), [`writeHead()`](#writehead)

### write()

```ts
write(data?: string | ArrayBuffer | ArrayBufferView): boolean
```

Send a part of the body. The headers are sent first if they weren't.

The response is then sent in chunks (`Transfer-Encoding: chunked`) unless its `Content-Length` was set.

- `data`: The data to send out. Default: `false`
- Returns: false when nothing was written: the response is ended, or the client is gone

See also: [`HTTPServer`](httpserver.md), [`end()`](#end), [`writeHead()`](#writehead)

### writeHead()

```ts
writeHead(status: number, headers?: Record<string, string | string[]>): boolean
```

Set the status and the headers of a response. They are sent with the first `write()`, with `end()`, or when `onrequest` returns.

A status that isn't one (100 to 999) and a header that can't be one (a line feed in its value...) throw.

- `statuscode`: The HTTP code to set (e.g. 200). Default: `false`
- `kvpairs`: Header data object. A value is converted to a string; an array sends the header once per value (`Set-Cookie`). Default: `true`
- Returns: false when the headers were already sent

See also: [`HTTPServer`](httpserver.md), [`write()`](#write), [`end()`](#end), [`setHeader()`](#setheader)

## Events

### onclose

```ts
onclose = (response: HTTPServerResponse) => void
```

Called when the client leaves before the response is ended: nothing more can be written.

See also: [`end()`](#end)
