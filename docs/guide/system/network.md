---
title: Network
---

# Network

This page covers the network APIs: raw TCP and UDP sockets (`Socket`), an HTTP client (`HTTP`), an HTTP server
(`HTTPServer`), a WebSocket client and server, and how TLS and DNS behave. All of them are globals, driven by the
event loop: nothing blocks, and every result arrives in a callback or an event.

- [Overview](#overview)
- [Socket: TCP and UDP](#socket-tcp-and-udp)
- [HTTP client](#http-client)
- [HTTPServer](#httpserver)
- [WebSocket client](#websocket-client)
- [WebSocketServer](#websocketserver)
- [TLS](#tls)
- [DNS](#dns)
- [Performance](#performance)
- [Pitfalls](#pitfalls)

## Overview

| Need | Use |
|---|---|
| Fetch a URL, as in a browser | [`fetch(url, init)`](../../api/globals.md#fetch) |
| Fetch a URL with progress events, or a body converted according to its type | `new HTTP(url, options, callback)` |
| Read a big or endless response as it comes | [`HTTP`](../../api/http.md#read) with `stream: true` |
| Read a whole file over HTTP, or stream it by packets | `File.read("https://...")`, `new Stream("https://...")` (see [Files and storage](files.md)) |
| Serve HTTP | `new HTTPServer(ip, port)` |
| A WebSocket connection | `new WebSocket("ws://..." or "wss://...")` |
| Accept WebSocket connections | `new WebSocketServer("ws://ip:port/")` |
| A raw TCP client or server, UDP | `new Socket(host, port)`, then `connect()` or `listen()` |

There is no same-origin policy and no CORS: an application can connect to any host and port, and listen on any port
the system allows. `fetch()` works as on the web, except that it has no streams. There is no `XMLHttpRequest` (see
[Coming from the browser](../getting-started/from-the-browser.md)).

Objects that wait for the network keep themselves alive, so you don't have to keep a reference to them: a connected
or listening `Socket`, an `HTTP` with a request in progress, a `WebSocket` until it's closed, and the servers
forever (an `HTTPServer` until its `stop()`).

## Socket: TCP and UDP

```javascript
new Socket(host, port)
```

This creates a socket object; nothing happens until `connect()` or `listen()`. `host` is an IPv4 address or a name
(resolved with DNS, IPv4 only), `port` a number.

### Client

```javascript
const sock = new Socket("127.0.0.1", 6379);
sock.encoding = "utf8";
sock.readline = true;                       // one onread per line

sock.onconnect = () => sock.write("PING\r\n");
sock.onread = (line) => {
    console.log("got", line);               // "+PONG\r" (the delimiter is removed, not the \r)
    sock.disconnect();
};
sock.ondisconnect = () => console.log("closed");

sock.connect();                              // returns the socket
```

`connect([protocol], [localPort], [options])`:

| Argument | Meaning |
|---|---|
| `protocol` | `"tcp"` (the default), `"ssl"` (TLS, see [TLS](#tls)), `"udp"`, `"unix"` (the host is the path of the socket, the port isn't used; not on Windows) |
| `localPort` | the local port to bind, 0 for any |
| `options` | the last argument when it's an object: `{ rejectUnauthorized: false }` disables certificate verification |

It throws when the protocol isn't one of these, the socket can't be created, the local port is taken, or the resolution fails at once. If the connection fails later (refused,
unreachable, name not found, certificate refused), `ondisconnect` is called without `onconnect`.

### Server

```javascript
const server = new Socket("0.0.0.0", 9000).listen();     // returns the socket

server.onaccept = (client) => {
    console.log("from", client.ip, client.port);
    client.write("welcome\n");
};
server.onread = (client, data) => {          // the client comes first
    client.write("echo: " + data);
};
server.ondisconnect = (client) => console.log("gone", client.ip);
```

`listen([protocol])`: `"tcp"` (default) or `"udp"`. It throws "Can't listen on socket" when the port
is taken. There is no TLS server: `listen("ssl")` throws, like any other protocol.

The `client` objects are `SocketClientConnection`s, with `ip`, `port`, `write(data)`, `disconnect()` and
`sendFile(path)` (sends a file on disk, by its system path, without reading it in JS). You can store your own
properties on them: every callback gets the same object. Data from all the clients arrives in the server's
`onread`, and follows the server's options (`binary`, `readline`, `encoding`).

### Properties

| Property | Default | Meaning |
|---|---|---|
| `binary` | `false` | `onread` gets an `ArrayBuffer` instead of a string |
| `readline` | `false` | `true`: `onread` is called once per line (`\n`), without the delimiter. A number: that byte is the delimiter (`sock.readline = 0` for NUL-delimited frames). A line longer than 8 KB is dropped |
| `encoding` | `"ascii"` | how received bytes are converted to a string: `"utf8"`, or anything else for one character per byte (Latin-1). Only the exact name `"utf8"` (any case) decodes UTF-8: `"utf-8"` does not |
| `timeout` | `0` | enables TCP keep-alive, with this idle time in seconds before the first probe (TCP only); 0 leaves keep-alive off |

Set them before data arrives (before `connect()`/`listen()` is simplest).

### Methods and events

| | |
|---|---|
| `write(data)` | `data` is a string (sent as UTF-8), an `ArrayBuffer`, a typed array or a `DataView` (their bytes). Returns `0` when the data was sent or gathered for sending, a positive number when it had to be queued in memory (the system buffer is full: wait for `ondrain` before writing more), `-1` when the socket isn't connected (with a warning) |
| `disconnect()` | closes the connection once the written data is sent |
| `sendTo(ip, port, data)` | UDP only, on a socket that `listen("udp")`ed: sends a datagram. A string is sent as UTF-8, as with `write()` |
| `onconnect()` | client connected |
| `onread(data)` / `onread(client, data)` | data received (client socket / server socket) |
| `ondisconnect()` / `ondisconnect(client)` | connection closed, refused or failed |
| `ondrain()` | client socket only: the queued data has been sent. On a server, no event reports that a client's queue is empty |
| `onaccept(client)` | server: a new connection |
| `onmessage(data, {ip, port})` | UDP: a datagram arrived |

### UDP

```javascript
const udp = new Socket("0.0.0.0", 5353).listen("udp");
udp.onmessage = (msg, remote) => udp.sendTo(remote.ip, remote.port, "pong");

const peer = new Socket("127.0.0.1", 5353).connect("udp");
peer.onmessage = (msg, remote) => console.log(msg, remote.ip, remote.port);
peer.write("ping");
```

A UDP "connected" socket sends with `write()` and receives in `onmessage`.

## HTTP client

```javascript
new HTTP(url [, options] [, callback])
```

One `HTTP` object is one connection to one server, used for one request at a time. If you pass a callback, the
request starts at once and the callback gets the response or the error; otherwise call `request()`. An invalid URL
throws.

```javascript
// Short form: GET, callback with the response, or with the error
new HTTP("https://api.example.org/items?page=2", (ev) => {
    if (ev.error) {
        console.log("failed:", ev.errorCode, ev.error);
        return;
    }
    console.log(ev.statusCode, ev.headers["content-type"], ev.type);
    console.log(ev.data);                 // parsed JSON when the server says application/json
});

// Long form, with events
const h = new HTTP("https://api.example.org");
h.addEventListener("headers", (ev) => console.log(ev.statusCode, ev.headers));
h.addEventListener("progress", (ev) => console.log(ev.read, "of", ev.total));
h.addEventListener("response", (ev) => console.log(ev.data));
h.addEventListener("error", (ev) => console.log(ev.errorCode, ev.error));
h.request({
    path: "/items",
    method: "POST",
    data: { name: "x" },                  // sent as JSON
});
```

The callback gets either the `response` event or the `error` event: test `ev.error`.

### Options

Pass them to `request(options)`, or to the constructor when you also give it a callback, since that starts a
request. Each `request()` starts again from the constructor's URL with its own options: nothing is kept from the
previous request, including its `path` and the server a redirection led to.

| Option | Meaning |
|---|---|
| `method` | `"GET"` (default), `"POST"`, `"PUT"`, `"DELETE"`, `"PATCH"`, `"HEAD"`, `"OPTIONS"`, in any case. Anything else throws |
| `path` | another path and query on the same server, resolved against the URL: `"/items?page=2"`, `"../other"`. A URL on another server throws |
| `headers` | an object of header names and values (converted to strings; `null` and `undefined` are skipped). An invalid header name or value (a line feed...) throws. `Content-Length` and `Transfer-Encoding` are ignored: they are set from the body |
| `data` | the body: a string (sent as UTF-8), an `ArrayBuffer`, a typed array or a `DataView` (their bytes), or any other object, sent as JSON with `Content-Type: application/json` unless you set one. Turns a GET or a HEAD into a POST |
| `timeout` | milliseconds without receiving anything before the request fails with the error 1; 15000 by default, 0 for no limit. A slow response isn't cut as long as data keeps arriving |
| `eval` | `true` by default: the body is converted according to its `Content-Type` (see below). `false`: the body is always a string |
| `raw` | `true`: the body as an `ArrayBuffer`, whatever its `Content-Type` |
| `followLocation` | `true` by default: follows redirections (301, 302, 303, 307, 308) |
| `maxRedirects` | 8 by default, for each request; more than that fails with the error 6 |
| `rejectUnauthorized` | `false` disables certificate verification (see [TLS](#tls)) |

nidium sends the headers `User-Agent`, `Accept-Charset: UTF-8`, `Accept`, `Accept-Encoding` and `Host`; yours are
added, or replace them. A POST, PUT or PATCH without a body sends `Content-Length: 0`. Credentials in the URL
(`http://user:password@host/`) are sent as `Authorization: Basic`. There is no cookie jar: set `Cookie` yourself.

In a redirection, the `Location` can be relative. A 303, and a 301 or a 302 in response to a POST, are followed
with a GET without a body, as browsers do; 307 and 308 keep the method and the body. `Authorization`, `Cookie` and
a `Host` you set aren't sent to another host, port or scheme. You don't get the response of a redirection that is
followed (it fires no `headers` or `progress` event).

### Events

| Event | Fields |
|---|---|
| `headers` | `statusCode`, `headers` (names in lower case; the values of a header sent several times are joined with `", "`; the trailers of a chunked body aren't included) |
| `progress` | `read` (bytes so far), `total` (`Content-Length`, 0 without it or for a compressed response), `type` (`"string"` or `"binary"`), `data` (the new part: a string, never cut inside a character, or an `ArrayBuffer`) |
| `response` | `statusCode`, `statusText`, `headers`, `type`, `data`, `url` and `redirected` |
| `error` | `errorCode`, `error` (a description) |

A status of 404 or 500 is a `response`, not an `error`. Interim responses (`100 Continue`, `103 Early Hints`) are
skipped. The error codes are 1 timeout, 2 invalid response (not HTTP), 3 disconnected (connection refused, or
closed before the end of the response), 4 socket error (the name can't be resolved...), 6 too many redirections, 7
invalid certificate (the description contains the reason, e.g. "self-signed certificate").

Compressed responses are asked for and decoded (gzip and deflate, and brotli over `https`): `data` and `read` are about the content, while
`headers` are the ones the server sent. A response cut in the middle, or corrupt, is the error 2. With a `Range`
header the request asks for an uncompressed response, and a partial response (206) is never decoded.

With `eval: true` (the default), the `type` and `data` of the response depend on the `Content-Type`:

| Content-Type | `type` | `data` |
|---|---|---|
| `text/*`, `application/javascript`, `application/xml`, `*/*+xml`, `application/x-www-form-urlencoded` | `"string"` | the body as text |
| `application/json`, `*/*+json` | `"json"` | the parsed value. A body that isn't valid JSON is returned as is, with the type `"string"` |
| `image/png`, `image/jpeg`, `image/webp`, `image/gif` | `"image"` | an `Image` (`"binary"` when it can't be decoded) |
| anything else, or none | `"binary"` | an `ArrayBuffer` |

Text is decoded as UTF-8 (invalid bytes become U+FFFD), or as one byte per character if the `Content-Type` contains
`charset=iso-8859-1` (or `latin1`, `windows-1252`, `us-ascii`). For a response without a body (a HEAD, a 204),
`data` and `type` are `null`.

### Methods

- `request([options] [, callback])`: starts a request. If one is already running, it throws "A request is already
  pending." and the running request isn't affected: create one `HTTP` per concurrent request. You can start a
  request from the `response` or `error` listener of the previous one.
- `stop()`: aborts the request and closes the connection. No event follows.

The connection is kept open after a response (keep-alive) and reused by the next `request()` of the same object
when it goes to the same server. If the server closed it in the meantime, it's replaced without an error. The whole
body is kept in memory until the `response` event (2 GB at most, once decompressed).

## HTTPServer

```javascript
new HTTPServer(ip, port [, options])
```

The server listens at once, and the constructor throws "HTTPServer() couldn't listen on <port>" when the port is
taken. The IP comes first: `"0.0.0.0"` for every interface, `"127.0.0.1"` for local connections only.

```javascript
const server = new HTTPServer("127.0.0.1", 8080);

server.onrequest = (req, res) => {
    const url = new URL(req.url, "http://localhost");      // req.url is the path and the query
    if (url.pathname == "/api/time") {
        res.writeHead(200, { "Content-Type": "application/json" });
        res.end(JSON.stringify({ now: Date.now() }));      // one message, with its Content-Length
        return;
    }
    if (req.method == "POST") {
        console.log("body", req.data);                    // a string
    }
    res.end("hello\n");                                    // 200, Content-Length, no Content-Type
};
```

| Option | Meaning |
|---|---|
| `reusePort` | sets `SO_REUSEPORT`, so that several processes can listen on the same port. On Linux the kernel spreads the connections over them; on macOS one process gets them all. Windows doesn't have it: the option is ignored |
| `binary` | `true`: `req.data` is an `ArrayBuffer` instead of a string |
| `maxBodySize` | the maximum size of a request body, in bytes: 64 MB by default. Larger bodies are answered with 413 |
| `timeout` | milliseconds a client can stay silent (between two requests, or in the middle of one) before its connection is closed: 10000 by default, 0 for no limit |

`server.stop()` stops listening and closes the connections; the port is free again. A listening server stays alive,
even if no script refers to it.

### The request

The request is a plain object: `method` (`"GET"`, `"POST"`, `"PUT"`, `"DELETE"`, `"PATCH"`, `"HEAD"`,
`"OPTIONS"`...), `url` (path and query, not decoded), `headers` (names in lower case; the values of a header sent
several times are joined with `", "`), `client` (the connection, with its `ip`), and `data`: the body, when the
request has one or is a POST, a PUT or a PATCH (`""` when empty), as a UTF-8 string (invalid bytes become
replacement characters) or an `ArrayBuffer` with the `binary` option.

`onrequest` is called once the whole request is received. Without `onrequest` the response is a 404; when it
throws, a 500 (the exception is reported like any other). Requests on the same connection are answered one at a
time: if a client sends the next one early, `onrequest` gets it once the previous response has ended.

Invalid requests never reach `onrequest`. nidium answers them itself, then closes the connection: 400 (not HTTP),
431 (more than 64 KB of headers, or more than 512 of them), 413 (the body is too big), 405 (`CONNECT`: this isn't a
proxy) or 417 (an `Expect` other than `100-continue`, which is answered `100 Continue`). A request for another
protocol (`Upgrade: h2c`) is handled as a plain request. The trailers of a chunked body are read and dropped: they
aren't in `headers`.

If a client keeps sending requests without reading the responses, nidium stops serving it: once 1 MB of responses
is waiting, its next requests are held back, and the connection is closed when 1 MB of requests has piled up.

### The response

| Method | |
|---|---|
| `setHeader(name, value)` | sets a response header; an array of values sends it once per value (`Set-Cookie`) |
| `writeHead(status [, headers])` | sets the status (100 to 999) and headers. Values are converted to strings, an array sends the header once per value. They are sent with the first `write()`, with `end()`, or when `onrequest` returns, whichever comes first |
| `write(data)` | sends a part of the body: a string (UTF-8), an `ArrayBuffer` or a typed array. The response is then sent in chunks (`Transfer-Encoding: chunked`), unless you set its `Content-Length` |
| `end([data])` | finishes the response. If no part of the body was sent yet, the response is one message with its `Content-Length` |

These four return `true`, or `false` when it's too late: the headers are sent (`setHeader()`, `writeHead()`), the
response is ended, or the client is gone. In that case nothing is written. An invalid header (a line feed in its
value...) throws.

`res.onclose = (res) => { ... }` is called when the client leaves before the response is ended. Use it to stop
whatever was producing the response (a timer, a stream).

`write()` never waits: what a slow client hasn't received yet stays in memory, without any limit. When a body is long
or endless, let the client set the pace with `await res.drained()`, which resolves to `true` once nothing is waiting,
and to `false` when the response is over (ended, client gone, server stopped). `res.bufferedAmount` is the number of
bytes waiting.

```javascript
server.onrequest = async (req, res) => {
    const http = new HTTP("https://example.org/big.bin");
    http.request({ stream: true });

    let chunk;
    while ((chunk = await http.read())) {         // passed on as it comes, whatever its size
        res.write(chunk);
        if (!await res.drained()) {
            http.stop();                           // the client is gone
            return;
        }
    }
    res.end();
};
```

The response always has `Server`, `Date`, and `Content-Length` or `Transfer-Encoding`. If you set a
`Content-Length` (digits only), it's kept and is then the length of the body in bytes: anything you write beyond
that length is dropped. If the body turns out shorter or longer than announced, the connection is closed. nidium
never sets `Content-Type` for you. The response to a HEAD has the headers of the body but no body, whatever you
write; a 204 and a 304 have no body either. An HTTP/1.0 client gets no chunks: closing the connection marks the end
of a body written in parts.

Connections are kept alive unless the client asks otherwise (`Connection: close`, HTTP/1.0). The `timeout` only
applies to the client: it doesn't run while `onrequest` prepares its response, however long it takes.

There is no TLS (HTTPS) server: put a reverse proxy in front for HTTPS.

## WebSocket client

```javascript
new WebSocket(url [, protocols] [, options])
```

This is the browser's `WebSocket`, with two additions: `ping()`, and the options. `url` is `ws://host[:port]/path` or
`wss://...` (TLS). `options` can contain `rejectUnauthorized: false`, and `headers`, an object of headers sent with the
handshake (`{ Authorization: "Bearer ..." }`; `null` and `undefined` are skipped). An invalid header throws, and so does
a header that belongs to the handshake itself (`Host`, `Connection`, `Upgrade`, `Sec-WebSocket-*`).

```javascript
const ws = new WebSocket("wss://echo.example.org/socket");

ws.addEventListener("open", () => ws.send("hello"));
ws.addEventListener("message", (event) => console.log(event.data));   // a string, or an ArrayBuffer for a binary message
ws.addEventListener("error", () => console.log("can't connect"));
ws.addEventListener("close", () => console.log("closed"));
```

A few things differ from a browser: binary messages are always `ArrayBuffer`s (there is no `Blob`), the code and the
reason sent by the server aren't known (`event.code` is 1005 after your `close()`, 1006 otherwise), and `close()` takes no
arguments. See the [reference](../../api/websocket.md).

## WebSocketServer

```javascript
const wss = new WebSocketServer("ws://0.0.0.0:9001/");
const clients = new Set();

wss.onopen = (client) => {
    clients.add(client);
    client.send("welcome");
};
wss.onmessage = (client, ev) => {                // a chat: send to everybody
    for (const other of clients) other.send(ev.data);
};
wss.onclose = (client) => clients.delete(client);   // client.send() now returns -1
```

The URL sets the address and the port; its path is ignored (a client can connect with any path). The
constructor throws when it can't bind, and for a `wss://` URL: there is no TLS server.

The `client` objects (`WebSocketClientConnection`) have `send(data)` (string or `ArrayBuffer`; returns 0, or -1
once the connection is closed) and `close()`. They have no `ip`. Keep your own set of clients: add them in
`onopen`, remove them in `onclose`.

## TLS

The clients (`HTTP` with `https://`, `WebSocket` with `wss://`, `Socket.connect("ssl")`, and everything that reads
`https://` URLs: `File.read()`, `Stream`, images) verify the server's certificate and its name:

- The trusted authorities are the system's, or those in the file named by the `SSL_CERT_FILE` environment variable.
- A refused certificate fires the `error` event with code 7 for `HTTP` (with the reason), `onclose` without
  `onopen` for a `WebSocket`, `ondisconnect` without `onconnect` for a `Socket` (the reason is logged).
- `rejectUnauthorized: false` in the options of a connection disables the verification, for a server with a
  self-signed certificate (a local test server). An unverified connection is never reused for a request that
  requires verification.
- TLS 1.3 offers a post-quantum key share (X25519MLKEM768), which makes the first message over 1 KB. A few old
  servers or middleboxes reset such connections, and you get "Disconnected" (error 3) instead of a certificate
  error.
- There is no TLS on the server side (no HTTPS server, no `wss://` server, no `listen("ssl")`), and client
  certificates aren't supported.

## DNS

Names are resolved asynchronously, **IPv4 only**: a host with only an IPv6 address can't be reached, and IPv6
literals aren't accepted. On macOS, iOS and Windows, the system resolves them, as for other applications (a VPN, encrypted
DNS, `/etc/hosts`, `.local` names). On Linux, c-ares queries the servers listed in `/etc/resolv.conf`, and an
unreachable server ends with an error after about 10 seconds.

## Performance

- Sockets have `TCP_NODELAY` (no Nagle delay): each write goes out at once. Writes made inside a socket callback
  (`onconnect`, `onread`, `onaccept`) are gathered and sent as one packet (one TLS record), up to 64 KB, so several
  `write()` calls in a callback cost one packet. Writes made from a timer or another object's callback are sent one
  by one: build the message, then write it once.
- `HTTPServer`: a response ended in the handler (`writeHead()` then `end(body)`, or `end(body)` alone) is sent in
  one write, headers and body. A response written in parts sends one chunk per `write()`, so prefer a few large
  parts to many small ones.
- An `HTTP` object reuses its connection (keep-alive). For many requests to the same server, run them one after the
  other on the same object (in the `response` event): a new object each time costs a new TCP (and TLS) handshake.
  For parallel requests, keep a small pool of objects.
- `HTTP` keeps the whole body in memory and converts it at the end (UTF-8 decoding, JSON parsing). For large
  downloads read the `progress` chunks, or use a `Stream` (see [Files and storage](files.md)), which reads by
  packets and discards the data it has read.
- `binary = true` on a socket avoids decoding bytes to a string; `readline` splits in native code.
- The loop sleeps when nothing happens: an idle server uses no CPU, and data is delivered as soon as it arrives (no
  polling).

## Pitfalls

- With the default `eval: true`, a response whose `Content-Type` isn't text, JSON or XML arrives as an
  `ArrayBuffer`. This includes responses without a `Content-Type`, which is what `HTTPServer` sends unless you set
  it.
- `HTTP`: the callback of the short form gets the errors too (`ev.error`), and `ev.data` is `null` when the
  response has no body.
- `HTTPServer`: a response that is never ended keeps its connection, and the requests waiting behind it, forever.
  End it on every path of the handler (`res.onclose` is called if the client leaves first).
- In server callbacks, the client comes first: `server.onread(client, data)`, `wss.onmessage(client, ev)`.
- Socket `encoding` must be `"utf8"` to decode UTF-8; the default decodes one byte per character. `write()` always
  sends a string as UTF-8: send binary data as an `ArrayBuffer` or a typed array.
- Messages sent with `WebSocket.send()` before `onopen` are lost. The client has no `readyState` or `onerror`.
- No HTTPS or WSS server, no IPv6, no HTTP/2, no cookie handling, no zstd. `HTTPServer` doesn't
  compress its responses, nor decompress requests: [`node:zlib`](../../api/node-zlib.md) does it, with the
  `Content-Encoding` header.
