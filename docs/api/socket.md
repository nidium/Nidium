---
title: Socket
description: "An advanced non-blocking socket class"
group: Network
products: [frontend, server]
---

# Socket

An advanced non-blocking socket class.

Nidium Socket API was designed to connect to:

*  any host:port as a client
* to listen to a port as a server to handle incomming client connections.

The underlying system is powered by a powerful, non-blocking event-driven engine.

```js
//Client Example
var socket = new Socket("example.com", 80).connect();
socket.onconnect = function() {
    this.write("GET / HTTP/1.1\n");
    this.write("Host: www.example.com\n\n");
}
socket.ondisconnect = function() {
    console.log("Disconnected");
}
socket.onread = function(data) {
    //console.log("=>", data);
}
```

```js
//Server example
var socket = new Socket("0.0.0.0", 8000).listen();
socket.onaccept = function(clientSocket) {
    clientSocket.write("Hello");
}
socket.ondisconnect = function(clientSocket) {
    console.log("Client Disconnected");
}
socket.onread = function(clientSocket, data) {
    //console.log("=>", data);
}
```

## Constructor

### new Socket()

```ts
new Socket(host: string, port: number)
```

Create a new Socket object ready for connecting or listening.

- `host`: Hostname or ip-address. '0.0.0.0' as host means any host when used with 'listen()' (e.g. when the socket must be accessed from the Internet). If an name is given, the name is resolved asynchronously automatic.
- `port`: Port number

```js
//Client
var client = new Socket("google.com", 80);
client.connect();
```

```js
//Server
var server = new Socket("0.0.0.0", 8005);
server.listen();
```

See also: [`HTTPServer`](httpserver.md), [`encoding`](#encoding), [`readline`](#readline), [`binary`](#binary), [`SocketClientConnection`](socketclientconnection.md)

## Properties

### binary

```ts
binary: boolean
```

Whether `onread` is given an `ArrayBuffer` instead of a string.

```js
var socket = new Socket("0.0.0.0", 8001).listen()
socket.binary = true;
socket.onread = function(clientSocket, data) {
    console.log("=>", data); // data is an ArrayBuffer
}
```

See also: [`encoding`](#encoding), [`timeout`](#timeout), [`readline`](#readline)

### encoding

```ts
encoding: string
```

How the bytes received become a string: `"utf8"`, or anything else for one character per byte.

```js
var socket = new Socket("127.0.0.1", 6667).connect();
socket.binary = false;
socket.encoding = 'utf8';
// if the server sends something like :
socket.onread = function(data) {
    console.log("=>", data);
}
```

See also: [`readline`](#readline), [`binary`](#binary)

### readline

```ts
readline: boolean | number
```

`true`: `onread` is called once per line. A number: that byte ends the lines.

```js
var socket = new Socket("irc.libera.chat", 6667).connect();
socket.readline = true;
socket.onconnect = function(clientSocket) {
    clientSocket.write("NICKNAME foo\n");
    clientSocket.write("USER A A A A\n");
}
// if the server sends something like :
// HELLO\nPING 123\nFOOBAR, the "onread" callback is called twice (once with HELLO and once with PING).
// The remaining data (FOOBAR) is held in memory until a "\n" is encountered.
socket.onread = function(data) {
    console.log("=>", data);
}
```

See also: [`encoding`](#encoding), [`onread`](#onread), [`binary`](#binary)

### timeout

```ts
timeout: number
```

How long the connection can be silent before it's checked (TCP keep-alive), in seconds. 0 for never.

See also: [`encoding`](#encoding), [`readline`](#readline), [`binary`](#binary)

## Methods

### connect()

```ts
connect(protocol?: "tcp" | "ssl" | "udp" | "tcp-lz4"): Socket
```

Starts a client.

Connect the socket to the tuple host and port that were specified in the constructor.

- `mode`: Conncection mode. Allowed values are: 'tcp'|'udp'|'ssl'|'unix'|'tcp-lz4'. Default: `tcp`
- `localport`: Local port to use
- `options`: Options of the connection
- Returns: the socket, for chaining

```js
var client = new Socket("example.com", 80).connect();
```

```js
var client = new Socket("google.com", 80).connect("ssl");
```

See also: [`listen()`](#listen), [`write()`](#write), [`disconnect()`](#disconnect), [`sendTo()`](#sendto), [`SocketClientConnection.disconnect()`](socketclientconnection.md#disconnect)

### disconnect()

```ts
disconnect(): void
```

Close the socket, once what was written is sent. For a server: stop listening.

See also: [`listen()`](#listen), [`connect()`](#connect), [`write()`](#write), [`sendTo()`](#sendto), [`SocketClientConnection.write()`](socketclientconnection.md#write)

### listen()

```ts
listen(protocol?: "tcp" | "udp" | "tcp-lz4"): Socket
```

Starts a server.

The server will listen to the host and port that were specified in the constructor.

- `mode`: Connection mode. Allowed values are: 'tcp'|'udp'|'ssl'|'unix'|'tcp-lz4'. Default: `tcp`
- Returns: the socket, for chaining

```js
var socket = new Socket("0.0.0.0", 8006).listen();

socket.onaccept = function(clientSocket) {
    clientSocket.write("hello !\n");
    clientSocket.disconnect();
}
```

See also: [`connect()`](#connect), [`write()`](#write), [`disconnect()`](#disconnect), [`sendTo()`](#sendto), [`SocketClientConnection.disconnect()`](socketclientconnection.md#disconnect)

### sendTo()

```ts
sendTo(ip: string, port: number, data: string | ArrayBuffer): void
```

Send data from a socket server to a client via udp.

- `ip`: The Ip to send to
- `port`: Portnumber
- `data`: The data to send

```js
var s = new Socket("0.0.0.0", 8008).listen("udp");

s.onaccept = function(clientSocket) {
    clientSocket.sendTo( clientSocket.ip, clientSocket.port, "hello !\n");
    clientSocket.disconnect();
}
```

See also: [`listen()`](#listen), [`connect()`](#connect), [`write()`](#write), [`disconnect()`](#disconnect), [`SocketClientConnection.write()`](socketclientconnection.md#write)

### write()

```ts
write(data: string | ArrayBuffer): number
```

Write data.

- `data`: Data to send
- Returns: bytes written

See also: [`listen()`](#listen), [`connect()`](#connect), [`disconnect()`](#disconnect), [`sendTo()`](#sendto), [`SocketClientConnection.write()`](socketclientconnection.md#write)

## Events

### onaccept

```ts
onaccept = (clientSocket: SocketClientConnection) => void
```

Function to execute on a server when a client connects.

```js
var socket = new Socket("0.0.0.0", 8003).listen();
socket.onaccept = function(clientSocket) {
    clientSocket.write("hello !\n");
}
```

See also: [`onconnect`](#onconnect), [`onread`](#onread), [`ondrain`](#ondrain), [`onmessage`](#onmessage), [`ondisconnect`](#ondisconnect)

### onconnect

```ts
onconnect = () => void
```

Function to execute on a socket if client called connect and the connection has been established correctly.

This method is called when a new client connects on a listening Socket.

```js
var socket = new Socket("0.0.0.0", 8002).listen();
socket.onaccept = function(clientSocket) {
    clientSocket.write("hello !\n");
}
```

```js
var socket = new Socket("irc.libera.chat", 6667).connect();
socket.onconnect = function( clientSocket ) {
    clientSocket.write("NICKNAME foo\n");
    clientSocket.write("USER A A A A\n");
}
```

See also: [`onaccept`](#onaccept), [`onread`](#onread), [`ondrain`](#ondrain), [`onmessage`](#onmessage), [`ondisconnect`](#ondisconnect)

### ondisconnect

```ts
ondisconnect = (client?: SocketClientConnection) => void
```

Function to execute on a socket upon the disconnect event.

See also: [`SocketClientConnection.ondisconnect`](socketclientconnection.md#ondisconnect), [`onconnect`](#onconnect), [`onaccept`](#onaccept), [`onread`](#onread), [`ondrain`](#ondrain)

### ondrain

```ts
ondrain = () => void
```

Function to execute on a socket if it has been drained.

That is: after a `Socket.write` call, when everything was written, and the socket is ready for writing again.

See also: [`binary`](#binary), [`readline`](#readline), [`onconnect`](#onconnect), [`onaccept`](#onaccept), [`onread`](#onread)

### onmessage

```ts
onmessage = (data: string | ArrayBuffer, from: { ip: string, port: number }) => void
```

Function to execute when a message is available on a 'udp' socket.

```js
var socket = new Socket("0.0.0.0", 8004).listen("udp");
socket.onmessage = function(data, details) {
    console.log("A message has arrived from", details.ip, ":", details.port);
    console.log("=>", data);
}
```

See also: [`binary`](#binary), [`readline`](#readline), [`onconnect`](#onconnect), [`onaccept`](#onaccept), [`onread`](#onread)

### onread

```ts
onread = (data: string | ArrayBuffer) => void                                   // a client
onread = (client: SocketClientConnection, data: string | ArrayBuffer) => void   // a server
```

Function to execute on a socket upon the read event.

See also: [`binary`](#binary), [`readline`](#readline), [`onconnect`](#onconnect), [`onaccept`](#onaccept), [`ondrain`](#ondrain)
