---
title: HTTPServerResponse
description: "The response to a request received by an HTTPServer"
group: Network
---

# HTTPServerResponse

The response to a request received by an [`HTTPServer`](httpserver.md), passed to its `onrequest` handler.

## Methods

### end()

```ts
end(data?: string | ArrayBuffer | ArrayBufferView): boolean
```

Ends the response.

If the headers haven't been sent yet, they are sent first, with the status 200 unless you set another one. If no part of the body has been sent yet, the response is sent as one message with its `Content-Length`.

- `data`: The last part of the body, or all of it
- Returns: false if the response was already ended, or if the client disconnected

See also: [`HTTPServer`](httpserver.md)

### setHeader()

```ts
setHeader(name: string, value: string | string[]): boolean
```

Sets a header of the response. Call it before the headers are sent.

- `name`: The name of the header
- `value`: The value of the header. An array sends the header once per value
- Returns: false if the headers were already sent

See also: [`HTTPServer`](httpserver.md)

### write()

```ts
write(data: string | ArrayBuffer | ArrayBufferView): boolean
```

Sends a part of the body. If the headers haven't been sent yet, they are sent first.

The response is then sent in chunks (`Transfer-Encoding: chunked`), unless you set its `Content-Length`.

- `data`: The data to send
- Returns: false if nothing was written, because the response was ended or the client disconnected

See also: [`HTTPServer`](httpserver.md)

### writeHead()

```ts
writeHead(status: number, headers?: Record<string, string | string[]>): boolean
```

Sets the status and the headers of the response. They are sent with the first `write()`, with `end()`, or when `onrequest` returns.

Throws for a status outside 100 to 999, or an invalid header (one with a line feed in its value, for example).

- `status`: The HTTP status code, such as 200
- `headers`: The headers, by name. Values are converted to strings. An array sends the header once per value (`Set-Cookie`)
- Returns: false if the headers were already sent

See also: [`HTTPServer`](httpserver.md)

## Events

### onclose

```ts
onclose = (response: HTTPServerResponse) => void
```

Called when the client disconnects before the response is ended. Nothing more can be written.
