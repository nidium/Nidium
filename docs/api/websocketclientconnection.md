---
title: WebSocketClientConnection
description: "A client of a WebSocketServer."
group: Network
products: [frontend, server]
---

# WebSocketClientConnection

What the functions of a [`WebSocketServer`](websocketserver.md) are given. It's the same object each time: you can keep what you want on it.

## Methods

### send()

```ts
send(data: string | ArrayBuffer): number
```

Sends a message to the client.

- `data`: A string for a text message, an `ArrayBuffer` for a binary one
- Returns: 0, or -1 once the connection is closed

### close()

```ts
close(): void
```

Closes the connection.
