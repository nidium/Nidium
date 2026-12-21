---
title: SocketClientConnection
description: "A connected client"
group: Network
---

# SocketClientConnection

A connected client.

## Properties

### ip

```ts
readonly ip: string
```

The ip address of the connected Socket.

See also: [`Socket`](socket.md), [`HTTPServer`](httpserver.md)

### port

```ts
readonly port: number
```

The port of the client.

## Methods

### disconnect()

```ts
disconnect(): void
```

Close the socket on an existing connection.

This can be done by both the server (after the `Socket.onaccept`) and the client (after the `Socket.connect`).

```js
var s = new Socket("0.0.0.0", 8007).listen();

s.onaccept = function(clientSocket) {
    clientSocket.write("hello !\n");
    clientSocket.disconnect();
}
```

```js
var socket = new Socket("irc.libera.chat", 6667).connect();

socket.onconnect = function() {
    this.write("NICK foo\n");
    this.write("USER A A A A\n");
    this.disconnect();
}
```

See also: [`HTTPServer`](httpserver.md), [`Socket.connect()`](socket.md#connect), [`Socket.listen()`](socket.md#listen)

### sendFile()

```ts
sendFile(path: string): void
```

Send a file of the disk, without reading it in JavaScript.

- `path`: The path of the file on the system

### write()

```ts
write(data: string | ArrayBuffer): number
```

Write data to a connected server/client socket.

When the system buffer is full, the rest of the data waits in memory and `write()` returns a positive number: slow down.

- `data`: Data to send
- Returns: 0 when the data was sent, a positive number when some of it had to be queued, -1 when the socket isn't connected

## Events

The events of a client are handled on the server: `onread(client, data)` and `ondisconnect(client)` of the [`Socket`](socket.md) that accepted it.

See also: [`Socket.binary`](socket.md#binary), [`Socket.readline`](socket.md#readline), [`Socket.onconnect`](socket.md#onconnect), [`Socket.onaccept`](socket.md#onaccept), [`Socket.onread`](socket.md#onread)
