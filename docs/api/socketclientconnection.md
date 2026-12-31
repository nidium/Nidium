---
title: SocketClientConnection
description: "A client connected to a listening Socket"
group: Network
---

# SocketClientConnection

A client connected to a listening [`Socket`](socket.md). The server receives it in `Socket.onaccept`.

## Properties

### ip

```ts
readonly ip: string
```

The IP address of the client.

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

Closes the connection, once the data already written is sent.

Either side can close it: the server after `Socket.onaccept`, or the client after `Socket.connect`.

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

Sends a file from disk, without reading it in JavaScript.

- `path`: The system path of the file

### write()

```ts
write(data: string | ArrayBuffer | ArrayBufferView): number
```

Sends data to the client.

When the system buffer is full, the rest of the data waits in memory and `write()` returns a positive number. Slow down when this happens.

- `data`: The data to send: a string, an `ArrayBuffer`, a typed array or a `DataView`
- Returns: 0 if the data was sent, a positive number if some of it had to be queued, or -1 if the socket isn't connected

## Events

A connection handles its own events once you give it a handler, and the [`Socket`](socket.md) that accepted it handles the ones it was given none of — with `onread(client, data)`, `ondisconnect(client)` and `ondrain(client)`, which take the connection as their first argument.

### ondisconnect

```ts
ondisconnect = () => void
```

Called when the connection is closed, by either side.

### ondrain

```ts
ondrain = () => void
```

Called when everything that `write()` had to queue has been given to the system. The connection is then ready for more. Not called for what was sent at once.

### onread

```ts
onread = (data: string | ArrayBuffer) => void
```

Called when the client sends data. The `onread` of the server isn't called for a connection that has one of its own, so a connection can answer for itself and keep what it needs in its own scope:

```js
var server = new Socket("0.0.0.0", 8008).listen();

server.onaccept = function(clientSocket) {
    var lines = 0;

    clientSocket.onread = function(data) {
        lines++;
    };

    clientSocket.ondisconnect = function() {
        console.log("it sent", lines, "lines");
    };
}
```

What it receives is what the server asked for: [`Socket.binary`](socket.md#binary), [`Socket.readline`](socket.md#readline) and [`Socket.encoding`](socket.md#encoding) are the server's, and the same for every client it accepts.

See also: [`Socket.binary`](socket.md#binary), [`Socket.readline`](socket.md#readline), [`Socket.onconnect`](socket.md#onconnect), [`Socket.onaccept`](socket.md#onaccept), [`Socket.onread`](socket.md#onread)
