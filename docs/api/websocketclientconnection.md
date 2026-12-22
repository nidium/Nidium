---
title: WebSocketClientConnection
description: "A client of a WebSocketServer."
group: Network
---

# WebSocketClientConnection

A client connected to a [`WebSocketServer`](websocketserver.md), passed to the server's callbacks. You get the same object each time, so you can store your own properties on it.

## Methods

### send()

```ts
send(data: string | ArrayBuffer): number
```

Sends a message to the client.

- `data`: A string for a text message, an `ArrayBuffer` for a binary message
- Returns: 0, or -1 once the connection is closed

### close()

```ts
close(): void
```

Closes the connection.
