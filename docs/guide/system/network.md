---
title: Network
---

# Network

What an application uses to talk to the network: raw TCP and UDP sockets (`Socket`), an HTTP client (`HTTP`),
an HTTP server (`HTTPServer`), a WebSocket client and server, and how TLS and DNS behave. All of them are
globals, driven by the event loop: nothing
blocks, every result comes back in a callback or an event.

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
| Fetch a URL with progress events, or a body converted from its type | `new HTTP(url, options, callback)` |
| Read a whole file over HTTP, or stream it by packets | `File.read("https://...")`, `new Stream("https://...")` (see [Files and storage](files.md)) |
| Serve HTTP | `new HTTPServer(ip, port)` |
| A WebSocket connection | `new WebSocket("ws://..." or "wss://...")` |
| Accept WebSocket connections | `new WebSocketServer("ws://ip:port/")` |
| A raw TCP client or server, UDP | `new Socket(host, port)`, then `connect()` or `listen()` |

There is no same-origin policy and no CORS: an application can connect to any host and port, and listen on any
port the system lets it have. `fetch()` is the one of the web, over `HTTP`, without streams; there is no
`XMLHttpRequest` (see [Coming from the browser](../getting-started/from-the-browser.md)).

Objects that wait for the network keep themselves alive: a connected or listening `Socket`, an `HTTP` with a
request in progress, a `WebSocket` until it's closed and the servers forever (an `HTTPServer` until its
`stop()`). You don't have to keep a reference
to them.

## Socket: TCP and UDP

```javascript
new Socket(host, port)
```

Creates a socket object; nothing happens until `connect()` or `listen()`. `host` is an IPv4 address or a name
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
| `protocol` | `"tcp"` (the default), `"ssl"` (TLS, see [TLS](#tls)), `"udp"`, `"tcp-lz4"` (both ends must use it, see below) |
| `localPort` | the local port to bind, 0 for any |
| `options` | the last argument when it's an object: `{ rejectUnauthorized: false }` disables the verification of the certificate |

It throws when the socket can't be created or the resolution fails at once; a connection that fails later (refused,
unreachable, name not found, certificate refused) calls `ondisconnect` without `onconnect`.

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

`listen([protocol])`: `"tcp"` (default), `"udp"` or `"tcp-lz4"`. It throws "Can't listen on socket" when the port
is taken. There is no TLS server: `listen("ssl")` doesn't throw, but listens in plain TCP.

The `client` objects are `SocketClientConnection`s: `ip`, `port`, `write(data)`, `disconnect()`,
`sendFile(path)` (sends a file of the disk, by its system path, without reading it in JS). You can store your own
properties on them, they are the same object in every callback. The data of all the clients arrives in the
`onread` of the server, with the options (`binary`, `readline`, `encoding`) of the server.

### Properties

| Property | Default | Meaning |
|---|---|---|
| `binary` | `false` | `onread` gets an `ArrayBuffer` instead of a string |
| `readline` | `false` | `true`: `onread` is called once per line (`\n`), without the delimiter. A number: that byte is the delimiter (`sock.readline = 0` for NUL-delimited frames). A line longer than 8 KB is dropped |
| `encoding` | `"ascii"` | how received bytes become a string: `"utf8"`, or anything else for one character per byte (Latin-1). Only the exact name `"utf8"` (any case) decodes UTF-8: `"utf-8"` does not |
| `timeout` | `0` | enables TCP keep-alive, with this idle time in seconds before the first probe (TCP only); 0 leaves keep-alive off |

Set them before data arrives (before `connect()`/`listen()` is simplest).

### Methods and events

| | |
|---|---|
| `write(data)` | `data` is a string (sent as UTF-8) or an `ArrayBuffer`. Returns `0` when it was sent or gathered for sending, a positive number when it had to be queued in memory (the system buffer is full: wait for `ondrain` before writing more), `-1` when the socket isn't connected (with a warning) |
| `disconnect()` | closes after what was written is sent |
| `sendTo(ip, port, data)` | UDP only, on a socket that `listen("udp")`ed: sends a datagram. A string is sent as Latin-1 (one byte per character, unlike `write()`): send text as an `ArrayBuffer` from `TextEncoder` |
| `onconnect()` | client connected |
| `onread(data)` / `onread(client, data)` | data received (client socket / server socket) |
| `ondisconnect()` / `ondisconnect(client)` | connection closed, refused or failed |
| `ondrain()` | client socket only: what was queued has been sent. A server has no event that says a client's queue is empty |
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

### LZ4 sockets

`listen("tcp-lz4")` and `connect("tcp-lz4")` compress everything in both directions with LZ4 (a stream format of
libapenetwork, not a standard): only useful between two nidium processes, for large text-like payloads over a slow
link. `sendFile()` goes through the compression too.

## HTTP client

```javascript
new HTTP(url [, options] [, callback])
```

One `HTTP` object is one connection to one server, used for one request at a time. With a callback, the request
starts at once and the callback gets how it ended; otherwise call `request()`. An invalid URL throws.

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

The callback gets the `response` event or the `error` one: test `ev.error`.

### Options

Given to the constructor (with a callback: they are the ones of the request it starts) or to
`request(options)`. Each `request()` starts again from the URL of the constructor with the options it's given:
no option is kept from the request before, neither its `path` nor the server a redirection led to. The callback is: a
`request()` without one calls the last one given.

| Option | Meaning |
|---|---|
| `method` | `"GET"` (default), `"POST"`, `"PUT"`, `"DELETE"`, `"PATCH"`, `"HEAD"`, `"OPTIONS"`, in any case. Anything else throws |
| `path` | another path and query on the same server, read from the URL: `"/items?page=2"`, `"../other"`. A URL of another server throws |
| `headers` | an object of header names and values (converted to strings; `null` and `undefined` are skipped). A name or a value that can't be a header (a line feed...) throws. `Content-Length` and `Transfer-Encoding` are ignored: the body says them |
| `data` | the body: a string (sent as UTF-8), an `ArrayBuffer`, a typed array or a `DataView` (their bytes), or any other object, sent as JSON with `Content-Type: application/json` unless you set one. Makes a GET or a HEAD a POST |
| `timeout` | milliseconds without anything received before the request fails with the error 1; 15000 by default, 0 for no limit. It's about silence: a response that keeps coming isn't cut |
| `eval` | `true` by default: the body is converted from its `Content-Type` (see below). `false`: the body is always a string |
| `raw` | `true`: the body as an `ArrayBuffer`, whatever its `Content-Type` |
| `followLocation` | `true` by default: follows the redirections (301, 302, 303, 307, 308) |
| `maxRedirects` | 8 by default, for each request; more gives the error 6 |
| `rejectUnauthorized` | `false` disables the verification of the certificate (see [TLS](#tls)) |

The request has the headers `User-Agent`, `Accept-Charset: UTF-8`, `Accept` and `Host`; yours are added, or
replace them. A POST, a PUT or a PATCH without body says `Content-Length: 0`. Credentials in the URL
(`http://user:password@host/`) are sent as `Authorization: Basic`. There is no cookie jar: set `Cookie`
yourself.

Redirections: the `Location` can be relative. A 303, and a 301 or a 302 that answers a POST, are followed with
a GET without body, as browsers do; 307 and 308 keep the method and the body. To another host, port or scheme,
`Authorization`, `Cookie` and a `Host` you set aren't sent. The response of a redirection that is followed isn't given to the
application (no `headers` nor `progress` event for it).

### Events

| Event | Fields |
|---|---|
| `headers` | `statusCode`, `headers` (names in lower case; a header sent several times has its values joined with `", "`; the trailers of a chunked body aren't there) |
| `progress` | `read` (bytes so far), `total` (`Content-Length`, 0 without it), `type` (`"string"` or `"binary"`), `data` (the new part: a string, cut between two characters, or an `ArrayBuffer`) |
| `response` | `statusCode`, `statusText`, `headers`, `type`, `data`, `url` and `redirected` |
| `error` | `errorCode`, `error` (a description) |

A status of 404 or 500 is a `response`, not an `error`. Interim responses (`100 Continue`, `103 Early Hints`)
are skipped. The error codes: 1 timeout, 2 invalid response (not HTTP), 3 disconnected (connection refused, or
closed before the end of the response), 4 socket error (the name can't be resolved...), 6 too many
redirections, 7 invalid certificate (the description says why, e.g. "self-signed certificate").

`type` and `data` of the response, with `eval: true` (the default), from the `Content-Type`:

| Content-Type | `type` | `data` |
|---|---|---|
| `text/*`, `application/javascript`, `application/xml`, `*/*+xml`, `application/x-www-form-urlencoded` | `"string"` | the body as text |
| `application/json`, `*/*+json` | `"json"` | the parsed value. A body that isn't JSON is given as it is: `"string"` |
| `image/png`, `image/jpeg`, `image/webp`, `image/gif` | `"image"` | an `Image` (`"binary"` when it can't be decoded) |
| anything else, or none | `"binary"` | an `ArrayBuffer` |

Text is UTF-8 (what isn't becomes U+FFFD) unless the `Content-Type` says `charset=iso-8859-1` (or `latin1`,
`windows-1252`, `us-ascii`): one byte per character then. A response without body (a HEAD, a 204) has `null`
as `data` and as `type`.

### Methods

- `request([options] [, callback])`: starts a request. Throws "A request is already pending." if one is
  running, and changes nothing of it: create one `HTTP` per concurrent request. A request can be started from
  the `response` or the `error` listener of the one before.
- `stop()`: aborts the request and closes the connection. No event follows.

The connection is kept open after a response (keep-alive) and reused by the next `request()` of the same object
when it goes to the same server. A kept connection the server closed meanwhile is replaced without an error.
The whole body is kept in memory until the `response` event (2 GB at most). Bodies aren't decompressed: no
`Accept-Encoding` is sent.

## HTTPServer

```javascript
new HTTPServer(ip, port [, options])
```

Listens at once; throws "HTTPServer() couldn't listener on <port>" when the port is taken. The IP comes first:
`"0.0.0.0"` for every interface, `"127.0.0.1"` for local connections only.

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
| `reusePort` | sets `SO_REUSEPORT`, so that several processes can listen on the same port. On Linux the kernel spreads the connections over them; on macOS one process gets them all |
| `binary` | `true`: `req.data` is an `ArrayBuffer` instead of a string |
| `maxBodySize` | the biggest body of a request, in bytes: 64 MB by default. Bigger is answered 413 |
| `timeout` | milliseconds a client can stay silent (between two requests, or in the middle of one) before its connection is closed: 10000 by default, 0 for no limit |

`server.stop()` stops listening and closes the connections; the port is free again. A server that listens is
kept alive, whether a script refers to it or not.

### The request

A plain object: `method` (`"GET"`, `"POST"`, `"PUT"`, `"DELETE"`, `"PATCH"`, `"HEAD"`, `"OPTIONS"`...), `url`
(path and query, not decoded), `headers` (names in lower case; a header sent several times has its values
joined with `", "`), `client` (the connection, with its `ip`), and `data`: the body, when the request has one
or is a POST, a PUT or a PATCH (`""` when empty), as a UTF-8 string (replacement characters for what isn't) or
an `ArrayBuffer` with the `binary` option.

`onrequest` is called once the whole request is received. Without `onrequest` the answer is a 404; when it
throws, a 500 (the exception is reported as any other). The requests of a connection are answered one at a
time: the next one a client sent ahead is given to `onrequest` once the response of the one before is ended.

What isn't a valid request never reaches `onrequest`: it's answered 400 (not HTTP), 431 (more than 64 KB of
headers, or more than 512 of them), 413 (the body is too big), 405 (`CONNECT`: this isn't a proxy) or 417 (an
`Expect` that isn't `100-continue`, which is answered `100 Continue`), and the connection is closed. A request
for another protocol (`Upgrade: h2c`) is handled as a plain request. The trailers of a chunked body are read
and dropped: they aren't in `headers`.

A client that asks without reading what it's answered isn't served further: once it has more than 1 MB to read,
its next requests wait until it did, and it's closed when 1 MB of them wait.

### The response

| Method | |
|---|---|
| `setHeader(name, value)` | sets a header of the response; an array of values sends it once per value (`Set-Cookie`) |
| `writeHead(status [, headers])` | sets the status (100 to 999) and headers. Values are converted to strings, an array sends the header once per value. They are sent with the first `write()`, with `end()`, or when `onrequest` returns, whichever comes first |
| `write(data)` | a part of the body: a string (UTF-8), an `ArrayBuffer` or a typed array. The response is then sent in chunks (`Transfer-Encoding: chunked`), unless you set its `Content-Length` |
| `end([data])` | finishes the response. When nothing of the body was sent yet, the response is one message with its `Content-Length` |

All four return `true`, or `false` when it's too late: the headers are sent (`setHeader()`, `writeHead()`),
the response is ended, or the client is gone. Nothing is written then. A header that can't be one (a line feed
in its value...) throws.

`res.onclose = (res) => { ... }` is called when the client leaves before the response is ended: the place to
stop what was producing it (a timer, a stream).

The response always has `Server`, `Date`, and `Content-Length` or `Transfer-Encoding`. A `Content-Length` you
set is kept (digits only) and is then the length in bytes of what is sent: what is written past it is dropped,
and the connection closed after a body that isn't the one announced. Nothing sets `Content-Type` for you. The answer to a HEAD has the headers of the body and no
body, whatever is written; a 204 and a 304 have none either. An HTTP/1.0 client gets no chunks: a body written
in parts ends with the connection.

The connections are kept alive unless the client asks otherwise (`Connection: close`, HTTP/1.0). The `timeout`
is about the client: it doesn't run while `onrequest` prepares its answer, however long it takes.

There is no TLS (HTTPS) server: put a reverse proxy in front for HTTPS.

## WebSocket client

```javascript
new WebSocket(url [, protocol] [, options])
```

`url` is `ws://host[:port]/path` or `wss://...` (TLS). `protocol` is accepted and ignored (no subprotocol is
sent). `options`: `{ rejectUnauthorized: false }`, and `headers`, an object of headers sent with the handshake
(`{ Authorization: "Bearer ..." }`; `null` and `undefined` are skipped). One that can't be a header throws, and so
does one the handshake is made of (`Host`, `Connection`, `Upgrade`, `Sec-WebSocket-*`).

```javascript
const ws = new WebSocket("wss://echo.example.org/socket");
ws.onopen = () => ws.send("hello");
ws.onmessage = (ev) => console.log(ev.data);   // a string, or an ArrayBuffer for a binary frame
ws.onclose = () => console.log("closed");
```

| | |
|---|---|
| `send(data)` | a string (a text frame, UTF-8) or an `ArrayBuffer` (a binary frame). Returns 0 |
| `close()` | closes the connection |
| `ping()` | sends a ping frame |
| `onopen()`, `onmessage(ev)`, `onclose()` | handlers (properties only, no `addEventListener`) |

This is not the WebSocket of the browsers: no `readyState`, no `onerror` (a refused connection or certificate
calls `onclose` without `onopen`), no close code or reason, no `bufferedAmount`, no `binaryType` (binary frames
are always `ArrayBuffer`s). **`send()` before `onopen` drops the message silently**: send from `onopen` on.
A string is cut at its first `\0`: send an `ArrayBuffer` if the data can contain one. A typed array throws: send its
`buffer`.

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

The URL gives the address and the port; its path is ignored (a client can connect with any path). `wss://` is
accepted but the server still speaks plain WebSocket: there is no TLS server. Throws when it can't bind.

The `client` objects (`WebSocketClientConnection`) have `send(data)` (string or `ArrayBuffer`; returns 0, or -1
once the connection is closed) and `close()`. They have no `ip`. Keep your own set of clients: add in `onopen`,
remove in `onclose`.

## TLS

The clients (`HTTP` with `https://`, `WebSocket` with `wss://`, `Socket.connect("ssl")`, and everything that reads
`https://` URLs: `File.read()`, `Stream`, images) verify the certificate of the server and its name:

- The authorities are the ones of the system, or the file named by the `SSL_CERT_FILE` environment variable.
- A refused certificate is the `error` event 7 for `HTTP` (with the reason), `onclose` without `onopen` for a
  `WebSocket`, `ondisconnect` without `onconnect` for a `Socket` (the reason is logged).
- `rejectUnauthorized: false` in the options of a connection disables the verification, for a server with a
  self-signed certificate (a local test server). A connection that wasn't verified is never reused for a request
  that wants verification.
- TLS 1.3 offers a post-quantum key share (X25519MLKEM768), which makes the first message over 1 KB: a few old
  servers or middleboxes reset such connections, which gives "Disconnected" (error 3), not a certificate error.
- There is no TLS on the server side (no HTTPS server, no `wss://` server, no `listen("ssl")`), and no client
  certificates.

## DNS

Names are resolved asynchronously, **IPv4 only**: a host with only an IPv6 address can't be reached, and IPv6
literals aren't accepted. On macOS and iOS, the system resolves them, as for the other applications (a VPN,
encrypted DNS, `/etc/hosts`, `.local` names); on Linux, c-ares asks the servers of `/etc/resolv.conf`, and an
unreachable server ends with an error after about 10 seconds.

## Performance

- Sockets have `TCP_NODELAY` (no Nagle delay): each write goes out at once. What a callback of a socket
  (`onconnect`, `onread`, `onaccept`) writes is gathered and sent as one packet (one TLS record), up to 64 KB:
  several `write()` calls in a callback cost one packet. Writes made from a timer or another object's callback are
  sent one by one: build the message, then write it once.
- `HTTPServer`: a response ended in the handler (`writeHead()` then `end(body)`, or `end(body)` alone) is one
  write, headers and body. One written in parts is a chunk per `write()`: a few large ones rather than many
  small ones.
- One `HTTP` object reuses its connection (keep-alive): for many requests to the same server, run them one after
  the other on the same object (in the `response` event) rather than creating a new object each time, which costs
  a new TCP (and TLS) handshake. For parallel requests, keep a small pool of objects.
- `HTTP` keeps the whole body in memory and converts it at the end (UTF-8 decoding, JSON parsing). For large
  downloads read the `progress` chunks, or use a `Stream` (see [Files and storage](files.md)), which reads by packets and
  discards what was read.
- `binary = true` on a socket avoids decoding bytes to a string; `readline` splits in native code.
- The loop sleeps when nothing happens: an idle server uses no CPU, and data is delivered as soon as it arrives
  (no polling).

## Pitfalls

- With the default `eval: true`, a response whose `Content-Type` isn't text, JSON or XML arrives as an
  `ArrayBuffer`, including the responses without `Content-Type` (which is what `HTTPServer` sends unless you
  set it).
- `HTTP`: the callback of the short form gets the errors too (`ev.error`), and `ev.data` is `null` when the
  response has no body.
- `HTTPServer`: a response nobody ends keeps its connection, and the requests that wait behind it, forever:
  end it on every path of the handler (`res.onclose` tells when the client left).
- The server-side objects come first in the server callbacks: `server.onread(client, data)`,
  `wss.onmessage(client, ev)`.
- Socket `encoding` must be `"utf8"` to decode UTF-8; the default decodes one byte per character. `write()` of a
  string always sends UTF-8, and stops at the first NUL character: send binary data as an `ArrayBuffer`.
- `WebSocket.send()` before `onopen` is lost. The client has no `readyState` nor `onerror`.
- No HTTPS or WSS server, no IPv6, no HTTP/2, no cookie handling, no compressed bodies (gzip).
- `connect("unix")` exists in the code (the host is the path of the socket) but didn't connect in a test: don't
  rely on it.
