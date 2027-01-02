---
title: Socket
description: "A TCP or UDP socket, client or server"
group: Network
---

# Socket

A TCP or UDP socket. As a client, it connects to a host and a port. As a server, it listens on a port and accepts connections.

Sockets are driven by the event loop: nothing blocks, and results arrive through the event callbacks.

```js
// A client
var socket = new Socket("example.com", 80).connect();
socket.onconnect = function() {
    this.write("GET / HTTP/1.1\n");
    this.write("Host: www.example.com\n\n");
}
socket.ondisconnect = function() {
    console.log("Disconnected");
}
socket.onread = function(data) {
    // console.log("=>", data);
}
```

```js
// A server
var socket = new Socket("0.0.0.0", 8000).listen();
socket.onaccept = function(clientSocket) {
    clientSocket.write("Hello");
}
socket.ondisconnect = function(clientSocket) {
    console.log("Client Disconnected");
}
socket.onread = function(clientSocket, data) {
    // console.log("=>", data);
}
```

## Constructor

### new Socket()

```ts
new Socket(host: string, port: number)
```

Creates a socket. Nothing happens until you call `connect()` or `listen()`.

- `host`: A host name or an IP address. Names are resolved asynchronously. With `listen()`, use '0.0.0.0' to accept connections on every network interface, for example from the Internet
- `port`: The port number

```js
// A client
var client = new Socket("google.com", 80);
client.connect();
```

```js
// A server
var server = new Socket("0.0.0.0", 8005);
server.listen();
```

See also: [`HTTPServer`](httpserver.md), [`SocketClientConnection`](socketclientconnection.md)

## Properties

### binary

```ts
binary: boolean
```

If true, `onread` receives an `ArrayBuffer` instead of a string.

```js
var socket = new Socket("0.0.0.0", 8001).listen()
socket.binary = true;
socket.onread = function(clientSocket, data) {
    console.log("=>", data); // data is an ArrayBuffer
}
```

### encoding

```ts
encoding: string
```

The encoding used to convert received bytes to a string: `"utf8"`, or any other value for one character per byte.

```js
var socket = new Socket("127.0.0.1", 6667).connect();
socket.binary = false;
socket.encoding = 'utf8';
// UTF-8 text sent by the server is decoded
socket.onread = function(data) {
    console.log("=>", data);
}
```

### readline

```ts
readline: boolean | number
```

With `true`, `onread` is called once per line. With a number, lines end with that byte instead of a line feed.

```js
var socket = new Socket("irc.libera.chat", 6667).connect();
socket.readline = true;
socket.onconnect = function() {
    this.write("NICK foo\n");
    this.write("USER A A A A\n");
}
// If the server sends HELLO\nPING 123\nFOOBAR, onread is called twice:
// with "HELLO", then with "PING 123".
// The rest (FOOBAR) is kept in memory until a "\n" arrives.
socket.onread = function(data) {
    console.log("=>", data);
}
```

### timeout

```ts
timeout: number
```

The time a connection can stay silent before it's checked with TCP keep-alive, in seconds. 0 disables the check.

## Methods

### connect()

```ts
connect(protocol?: "tcp" | "ssl" | "udp" | "unix", localPort?: number, options?: { rejectUnauthorized?: boolean }): Socket
```

Connects to the host and port passed to the constructor, as a client.

- `protocol`: The protocol, where `"ssl"` is TLS. Default: `tcp`
- `localPort`: The local port to use
- `options`: `rejectUnauthorized: false` accepts an invalid certificate, for tests only
- Returns: the socket, for chaining

```js
var client = new Socket("example.com", 80).connect();
```

```js
var client = new Socket("example.com", 443).connect("ssl");
```

See also: [`SocketClientConnection.disconnect()`](socketclientconnection.md#disconnect)

### disconnect()

```ts
disconnect(): void
```

Closes the socket, once the data already written is sent. A server stops listening.

See also: [`SocketClientConnection.write()`](socketclientconnection.md#write)

### listen()

```ts
listen(protocol?: "tcp" | "udp"): Socket
```

Listens on the host and port passed to the constructor, as a server.

- `protocol`: The protocol. TLS servers aren't supported: `"ssl"` throws. Default: `tcp`
- Returns: the socket, for chaining

```js
var socket = new Socket("0.0.0.0", 8006).listen();

socket.onaccept = function(clientSocket) {
    clientSocket.write("hello !\n");
    clientSocket.disconnect();
}
```

See also: [`SocketClientConnection.disconnect()`](socketclientconnection.md#disconnect)

### sendTo()

```ts
sendTo(ip: string, port: number, data: string | ArrayBuffer | ArrayBufferView): void
```

Sends data to a client over UDP, from a listening socket.

- `ip`: The IP address to send to
- `port`: The port to send to
- `data`: The data to send: a string (sent as UTF-8), an `ArrayBuffer`, a typed array or a `DataView`

```js
var s = new Socket("0.0.0.0", 8008).listen("udp");

s.onmessage = function(data, from) {
    s.sendTo(from.ip, from.port, "hello !\n");
};
```

See also: [`SocketClientConnection.write()`](socketclientconnection.md#write)

### write()

```ts
write(data: string | ArrayBuffer | ArrayBufferView): number
```

Sends data. When the system buffer is full, the rest waits in memory. On a client socket, wait for `ondrain` before writing more.

- `data`: The data to send: a string, an `ArrayBuffer`, a typed array or a `DataView`
- Returns: 0 if the data was sent, a positive number if some of it had to be queued, or -1 if the socket isn't connected

See also: [`SocketClientConnection.write()`](socketclientconnection.md#write)

## Events

### onaccept

```ts
onaccept = (clientSocket: SocketClientConnection) => void
```

Called on a server when a client connects.

```js
var socket = new Socket("0.0.0.0", 8003).listen();
socket.onaccept = function(clientSocket) {
    clientSocket.write("hello !\n");
}
```

### onconnect

```ts
onconnect = () => void
```

Called on a client when the connection is established.

```js
var socket = new Socket("irc.libera.chat", 6667).connect();
socket.onconnect = function() {
    this.write("NICK foo\n");
    this.write("USER A A A A\n");
}
```

### ondisconnect

```ts
ondisconnect = (client?: SocketClientConnection) => void
```

Called when a connection is closed. A server receives the client that disconnected, unless that client has an `ondisconnect` of its own. A client socket receives no argument.

### ondrain

```ts
ondrain = (client?: SocketClientConnection) => void
```

Called when everything that `write()` had to queue has been given to the system. The socket is then ready for more. Not called for what was sent at once.

A server receives the client whose socket drained, unless that client has an `ondrain` of its own.

### onmessage

```ts
onmessage = (data: string | ArrayBuffer, from: { ip: string, port: number }) => void
```

Called when a message arrives on a 'udp' socket.

```js
var socket = new Socket("0.0.0.0", 8004).listen("udp");
socket.onmessage = function(data, details) {
    console.log("A message has arrived from", details.ip, ":", details.port);
    console.log("=>", data);
}
```

### onread

```ts
onread = (data: string | ArrayBuffer) => void                                   // a client
onread = (client: SocketClientConnection, data: string | ArrayBuffer) => void   // a server
```

Called when data is received. A server reads for the clients it accepted, and is given the one that sent the data.

A client that has an `onread` of its own reads for itself instead, as a connected socket does, and the server isn't called for it:

```js
var server = new Socket("0.0.0.0", 8005).listen();

server.onaccept = function(clientSocket) {
    // This connection answers for itself, and keeps what it needs
    var lines = 0;

    clientSocket.onread = function(data) {
        lines++;
        this.write("you said " + data);
    };
};

// Every client that was given none is read here
server.onread = function(clientSocket, data) {
    clientSocket.write("the server says " + data);
};
```

`binary`, `readline` and `encoding` are the server's, whichever of them reads: they're the same for every client it accepts.

See also: [`SocketClientConnection.onread`](socketclientconnection.md#onread)
