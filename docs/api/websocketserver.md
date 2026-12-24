---
title: WebSocketServer
description: "A WebSocket server."
group: Network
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

Starts listening immediately. Throws if it can't.

- `url`: `ws://` with the address and the port to listen on. The path is ignored. A `wss://` URL throws, because the server has no TLS

## Events

### onopen

```ts
onopen = (client: WebSocketClientConnection) => void
```

Called when a client connects.

### onmessage

```ts
onmessage = (client: WebSocketClientConnection, event: { data: string | ArrayBuffer }) => void
```

Called for each message from a client.

### onclose

```ts
onclose = (client: WebSocketClientConnection) => void
```

Called when a client disconnects.
