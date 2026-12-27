---
title: HTTPServerResponse
description: "The response to a request received by an HTTPServer"
group: Network
---

# HTTPServerResponse

The response to a request received by an [`HTTPServer`](httpserver.md), passed to its `onrequest` handler.

A long body is written in parts, at the speed of the client:

```js
server.onrequest = async (request, response) => {
    for await (const chunk of source) {
        response.write(chunk);
        if (!await response.drained()) break;     // the client is gone
    }
    response.end();
};
```

## Properties

### bufferedAmount

```ts
readonly bufferedAmount: number
```

How many bytes wait in memory to be sent, because the client reads more slowly than you write. It's 0 when the system took everything, and once the response is ended or the client is gone.

See also: [`drained()`](#drained)

## Methods

### drained()

```ts
drained(): Promise<boolean>
```

Waits until nothing is left in memory to send. Without it, what you write to a slow client piles up in memory, without any limit.

The promise resolves at once if nothing is waiting. It never rejects. Calls made while one is waiting get the same promise.

- Returns: true when you can write more, false once the response is ended, the client is gone or the server is stopped

See also: [`bufferedAmount`](#bufferedamount)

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

What the client isn't ready to receive is kept in memory: for a long body, wait for [`drained()`](#drained) between two parts.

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
