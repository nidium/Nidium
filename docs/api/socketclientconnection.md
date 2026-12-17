---
title: SocketClientConnection
description: "A connected client"
group: Network
products: [frontend, server]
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

socket.onconnect = function(clientSocket) {
    clientSocket.write("NICKNAME foo\n");
    clientSocket.write("USER A A A A\n");
    clientSocket.disconnect()
}
```

See also: [`sendFile()`](#sendfile), [`write()`](#write), [`HTTPServer`](httpserver.md), [`Socket.connect()`](socket.md#connect), [`Socket.listen()`](socket.md#listen)

### sendFile()

```ts
sendFile(path: string): void
```

Send a file of the disk, without reading it in JavaScript.

- `path`: The path of the file on the system

See also: [`write()`](#write), [`disconnect()`](#disconnect)

### write()

```ts
write(data: string | ArrayBuffer): number
```

Write data to a connected server/client socket.

If `Socket.write` returns 0, the data is internally saved and sent as soon as possible.
In order to avoid high memory usage, one should stop calling `Socket.write` when a previous call to `Socket.write` returned '0' and wait for the `Socket.ondrain` event to be sent.

- `data`: Data to send
- Returns: bytes written

## Events

### ondisconnect

```ts
ondisconnect = (clientSocket: SocketClientConnection) => void
```

Function to execute on a 'SocketClient' upon the disconnect event.

```js
var socket = new Socket("irc.libera.chat", 6667).connect();
socket.onconnect = function(clientSocket) {
    clientSocket.write("NICKNAME foo\n");
    clientSocket.disconnect( );
}
socket.ondisconnect=  function( clientSocket ) {
    console.log( "Disconnected from: " + clientSocket.ip );
}
```

See also: [`Socket.binary`](socket.md#binary), [`Socket.readline`](socket.md#readline), [`Socket.onconnect`](socket.md#onconnect), [`Socket.onaccept`](socket.md#onaccept), [`Socket.onread`](socket.md#onread)

### onread

```ts
onread = (socketClient: SocketClientConnection, data: string) => void
```

Function to execute on a 'SocketClient', if it is not binary and not-readline.

See also: [`Socket.binary`](socket.md#binary), [`Socket.readline`](socket.md#readline), [`Socket.onconnect`](socket.md#onconnect), [`Socket.onaccept`](socket.md#onaccept), [`Socket.onread`](socket.md#onread)
