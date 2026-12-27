---
title: WebSocket
description: "A WebSocket client."
group: Network
---

# WebSocket

```js
const ws = new WebSocket("wss://example.org/socket");

ws.addEventListener("open", () => ws.send("hello"));
ws.addEventListener("message", (event) => console.log(event.data));
ws.addEventListener("close", () => console.log("closed"));
```

It works like the browser's `WebSocket`, and adds [`ping()`](#ping) and [options](#new-websocket) for the handshake. Binary messages are always `ArrayBuffer`s.

## Constructor

### new WebSocket()

```ts
new WebSocket(url: string, protocols?: string | string[], options?: {
  /** Headers sent with the handshake */
  headers?: Record<string, string>
  /** `false` accepts a server without a valid certificate: only for tests. Default: true */
  rejectUnauthorized?: boolean
})
```

Connects immediately. You can pass the options as the second argument. Throws for a header that can't be sent, or that is part of the handshake itself.

- `url`: `ws://` or `wss://`
- `protocols`: The subprotocols the server can choose from

```js
new WebSocket("wss://example.org/socket", { headers: { Authorization: "Bearer ..." } });
```

## Properties

### readyState

```ts
readonly readyState: number
```

`WebSocket.CONNECTING` (0), `WebSocket.OPEN` (1), `WebSocket.CLOSING` (2) or `WebSocket.CLOSED` (3).

### url

```ts
readonly url: string
```

The URL it connects to.

### protocol

```ts
readonly protocol: string
```

The subprotocol the server chose, `""` if it chose none.

### binaryType

```ts
readonly binaryType: "arraybuffer"
```

Always `"arraybuffer"`.

## Methods

### send()

```ts
send(data: string | ArrayBuffer | ArrayBufferView): void
```

Sends a message. Throws an `InvalidStateError` while it's connecting: wait for `open`. Does nothing once it's closed.

- `data`: A string for a text message, an `ArrayBuffer` or a typed array for a binary message

### ping()

```ts
ping(): void
```

Sends a ping. Not in browsers.

### close()

```ts
close(): void
```

Closes the connection.

## Event handlers

Set these properties, or use `addEventListener()` with `"open"`, `"message"`, `"error"` and `"close"`.

### onopen

```ts
onopen = (event: Event) => void
```

Called once it's connected.

### onmessage

```ts
onmessage = (event: MessageEvent) => void
```

Called for each message. `event.data` is a string, or an `ArrayBuffer` for a binary message.

### onerror

```ts
onerror = (event: Event) => void
```

Called when the connection can't be established. `onclose` follows.

### onclose

```ts
onclose = (event: CloseEvent) => void
```

Called when the connection is closed. `event.wasClean` is true after your `close()`. `event.code` is 1005 in that case, 1006 otherwise: the code sent by the server isn't known. A server that doesn't follow the protocol, or sends a text that isn't valid UTF-8, has its connection closed.
