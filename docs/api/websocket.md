---
title: WebSocket
description: "A WebSocket client."
group: Network
products: [frontend, server]
---

# WebSocket

```js
const ws = new WebSocket("wss://example.org/socket");

ws.onopen = () => ws.send("hello");
ws.onmessage = (event) => console.log(event.data);
ws.onclose = () => console.log("closed");
```

It isn't the one of the browsers: there is no `readyState`, no `onerror` (a connection that fails calls `onclose` without `onopen`), and its events are only properties.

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

Connects at once. The options can be the second argument. Throws for a header that can't be sent, or that the handshake is made of.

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

Sends a message. **What is sent before `onopen` is lost.**

- `data`: A string for a text message, an `ArrayBuffer` for a binary one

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

Function that is called once it's connected.

### onmessage

```ts
onmessage = (event: { data: string | ArrayBuffer }) => void
```

Function that is called for each message: a string, or an `ArrayBuffer` for a binary one.

### onclose

```ts
onclose = () => void
```

Function that is called when the connection is closed, or couldn't be made.
