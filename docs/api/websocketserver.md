---
title: WebSocketServer
description: "A WebSocket server."
group: Network
products: [frontend, server]
---

# WebSocketServer

```js
const server = new WebSocketServer("ws://0.0.0.0:9001/");
const clients = new Set();

server.onopen = (client) => clients.add(client);
server.onclose = (client) => clients.delete(client);
server.onmessage = (client, event) => {
    for (const other of clients) other.send(event.data);
};
```

## Constructor

### new WebSocketServer()

```ts
new WebSocketServer(url: string)
```

Listens at once. Throws when it can't.

- `url`: `ws://` with the address and the port to listen on. Its path is ignored, and there is no TLS

## Events

### onopen

```ts
onopen = (client: WebSocketClientConnection) => void
```

Function that is called when a client is connected.

### onmessage

```ts
onmessage = (client: WebSocketClientConnection, event: { data: string | ArrayBuffer }) => void
```

Function that is called for each message of a client.

### onclose

```ts
onclose = (client: WebSocketClientConnection) => void
```

Function that is called when a client is gone.
