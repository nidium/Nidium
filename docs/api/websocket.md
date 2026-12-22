---
title: WebSocket
description: "A WebSocket client."
group: Network
---

# WebSocket

```js
const ws = new WebSocket("wss://example.org/socket");

ws.onopen = () => ws.send("hello");
ws.onmessage = (event) => console.log(event.data);
ws.onclose = () => console.log("closed");
```

It differs from the browser's `WebSocket`. There is no `readyState` and no `onerror` (a connection that fails calls `onclose` without `onopen`), and you can only listen to events through properties.

## Constructor

### new WebSocket()

```ts
new WebSocket(url: string, protocol?: string, options?: {
  /** Headers sent with the handshake */
  headers?: Record<string, string>
  /** `false` accepts a server without a valid certificate: only for tests. Default: true */
  rejectUnauthorized?: boolean
})
```

Connects immediately. You can pass the options as the second argument. Throws for a header that can't be sent, or that is part of the handshake itself.

- `url`: `ws://` or `wss://`
- `protocol`: Not used

```js
new WebSocket("wss://example.org/socket", { headers: { Authorization: "Bearer ..." } });
```

## Methods

### send()

```ts
send(data: string | ArrayBuffer): number
```

Sends a message. **Messages sent before `onopen` are lost.**

- `data`: A string for a text message, an `ArrayBuffer` for a binary message

### ping()

```ts
ping(): void
```

Sends a ping.

### close()

```ts
close(): void
```

Closes the connection.

## Events

### onopen

```ts
onopen = () => void
```

Called once it's connected.

### onmessage

```ts
onmessage = (event: { data: string | ArrayBuffer }) => void
```

Called for each message. `event.data` is a string, or an `ArrayBuffer` for a binary message.

### onclose

```ts
onclose = () => void
```

Called when the connection is closed, or can't be established.
