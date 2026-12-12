# Network

What an application uses to talk to the network: raw TCP and UDP sockets (`Socket`), an HTTP client (`HTTP`),
an HTTP server (`HTTPServer`), a WebSocket client and server, and how TLS and DNS behave. All of them exist in
both products (the frontend and `nidium-server`), as globals, and all are driven by the event loop: nothing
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
| Fetch a URL (GET, POST, PUT, DELETE, HEAD) | `new HTTP(url, options, callback)` |
| Read a whole file over HTTP, or stream it by packets | `File.read("https://...")`, `new Stream("https://...")` (see [files.md](files.md)) |
| Serve HTTP | `new HTTPServer(ip, port)` |
| A WebSocket connection | `new WebSocket("ws://..." or "wss://...")` |
| Accept WebSocket connections | `new WebSocketServer("ws://ip:port/")` |
| A raw TCP client or server, UDP | `new Socket(host, port)`, then `connect()` or `listen()` |

There is no same-origin policy and no CORS: an application can connect to any host and port, and listen on any
port the system lets it have. There is no `fetch()` and no `XMLHttpRequest` (see
[from-the-browser.md](../from-the-browser.md)).

Objects that wait for the network keep themselves alive: a connected or listening `Socket`, an `HTTP` with a
request in progress, a `WebSocket` until it's closed and the servers forever. You don't have to keep a reference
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
is taken. There is no TLS server: `"ssl"` isn't accepted by `listen()`.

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
| `ondrain()` | client socket: what was queued has been sent |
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
starts at once and the callback gets the response event; otherwise call `request()`.

```javascript
// Short form: GET, callback with the response
new HTTP("https://api.example.org/items?page=2", (ev) => {
    console.log(ev.statusCode, ev.headers["content-type"], ev.type);
    console.log(ev.data);                 // parsed JSON when the server says application/json (ASCII only, see Pitfalls)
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
    headers: { "Content-Type": "application/json" },
    data: JSON.stringify({ name: "x" }),
});
```

The callback only receives the `response` event: errors only go to the `error` listeners. Listen to `error` when
it matters.

### Options

Given to the constructor or to `request(options)` (they stay set for the next requests of the object).

| Option | Meaning |
|---|---|
| `method` | `"GET"` (default), `"POST"`, `"PUT"`, `"DELETE"`, `"HEAD"`. Anything else becomes GET |
| `path` | replaces the path and query of the URL: `"/items?page=2"` |
| `headers` | an object of header names and values (values are converted to strings, Latin-1) |
| `data` | the body: a string (sent as UTF-8) or an `ArrayBuffer`. Sets `Content-Length`, and makes a GET a POST (a PUT and a DELETE keep their method, and send it) |
| `eval` | `true` by default: the body is converted from its `Content-Type` (see below). `false`: the body is always a UTF-8 string |
| `followLocation` | `true` by default: follows 301 and 302 redirections (not 303, 307, 308) |
| `maxRedirects` | 8 by default; more gives the error 6 |
| `rejectUnauthorized` | `false` disables the verification of the certificate (see [TLS](#tls)) |
| `timeout` | accepted but has no effect: see Pitfalls |

The request has the headers `User-Agent` (`Mozilla/5.0 (Unknown arch) nidium/0.2 ...`), `Accept-Charset: UTF-8`,
`Accept` and `Host`; yours are added. There is no cookie jar: set `Cookie` yourself. After a redirection to
another host, port or scheme, `Authorization` and `Cookie` are removed (http to https on the same host keeps them).

### Events

| Event | Fields |
|---|---|
| `headers` | `statusCode`, `headers` (names in lower case) |
| `progress` | `read` (bytes so far), `total` (`Content-Length`, 0 without it), `type` (`"string"` or `"binary"`), `data` (the new chunk: a string or an `ArrayBuffer`) |
| `response` | `statusCode`, `headers`, `type`, `data` |
| `error` | `errorCode`, `error` (a description) |

A status of 404 or 500 is a `response`, not an `error`. The error codes: 1 timeout, 2 invalid response,
3 disconnected (also connection refused), 4 socket error, 5 failed to parse, 6 too many redirections,
7 invalid certificate (the description says why, e.g. "self-signed certificate").

`type` and `data` of the response, with `eval: true` (the default), from the start of `Content-Type`:

| Content-Type | `type` | `data` |
|---|---|---|
| `text/plain`, `text/html`, `application/javascript` | `"string"` | the body decoded as UTF-8 |
| `application/json` | `"json"` | the parsed value (an invalid body gives an `error` event). **Non-ASCII text is decoded wrongly** (as Latin-1: `"é"` becomes `"Ã©"`): see Pitfalls |
| `image/png`, `image/jpeg` (frontend only) | `"image"` | an `Image` |
| anything else, or none | `"binary"` | an `ArrayBuffer` |

`text/css`, `text/xml`, `application/xml`, `text/csv`, or a server that sends no `Content-Type` give an
`ArrayBuffer`: decode it with `new TextDecoder().decode(ev.data)` or ask for `eval: false`. A response without
a body (a HEAD request) has an empty `ArrayBuffer` as `data`.

### Methods

- `request([options])`: starts a request. Throws "A request is already pending." if one is running: create
  one `HTTP` per concurrent request.
- `stop()`: aborts the request and closes the connection.

The connection is kept open after a response (keep-alive) and reused by the next `request()` of the same object.
The whole body is kept in memory until the `response` event (2 GB at most).

## HTTPServer

```javascript
new HTTPServer(ip, port [, { reusePort: true }])
```

Listens at once; throws "HTTPServer() couldn't listener on <port>" when the port is taken. The IP comes first:
`"0.0.0.0"` for every interface, `"127.0.0.1"` for local connections only.

```javascript
const server = new HTTPServer("127.0.0.1", 8080);

server.onrequest = (req, res) => {
    const url = new URL(req.url, "http://localhost");      // req.url is the path and the query
    if (url.pathname == "/api/time") {
        res.writeHead(200, { "Content-Type": "application/json" });
        res.end(JSON.stringify({ now: Date.now() }));
        return;
    }
    if (req.method == "POST") {
        console.log("body", req.data);                    // a string
    }
    res.end("hello\n");                                    // 200, Content-Length, no Content-Type
};
```

### The request

A plain object: `method` (`"GET"`, `"POST"`, `"PUT"`; every other method, HEAD and DELETE included, is the string
`"UNKOWN"`, sic), `url` (path and query, not decoded), `headers` (names in lower case), `client` (the connection,
with its `ip`), and `data` for POST only: the body as a UTF-8 string (`""` when empty). The body of a PUT is
not given to JS, and a binary body is decoded as UTF-8 (replacement characters for what isn't).

`onrequest` is called once the whole request is received.

### The response

| Method | |
|---|---|
| `writeHead(status [, headers])` | sets the status and headers and **sends them at once, in chunked mode**: what follows is sent with `Transfer-Encoding: chunked`. Header values must be strings: `{ "X-Count": 5 }` is silently dropped, write `"5"`. Does nothing if the headers were sent |
| `write(data)` | a string (UTF-8) or an `ArrayBuffer`, sent as one chunk (chunked mode, the headers go first if needed) |
| `end([data])` | finishes the response. Without a `writeHead()` or `write()` before, the response is sent in one go with `Content-Length` |

The response always has `Server`, `Date`, and `Content-Length` or `Transfer-Encoding`. Nothing sets
`Content-Type` for you. There is no `setHeader()`: custom headers go through `writeHead()`, which makes the
response chunked.

The connections are kept alive (HTTP/1.1) unless the client sends `Connection: close`. A connection with no
traffic for 10 seconds is closed by the server, even if the handler hasn't answered yet.

`reusePort: true` sets `SO_REUSEPORT`, so that several processes can listen on the same port: what the workers
of `nidium-server -w N` need (see [server.md](../server.md)). On Linux the kernel spreads the connections over
them; on macOS one process gets them all.

There is no way to stop an `HTTPServer` once created, nor a TLS (HTTPS) server: put a reverse proxy in front for
HTTPS.

## WebSocket client

```javascript
new WebSocket(url [, protocol] [, options])
```

`url` is `ws://host[:port]/path` or `wss://...` (TLS). `protocol` is accepted and ignored (no subprotocol is
sent). `options`: `{ rejectUnauthorized: false }`.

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

Names are resolved asynchronously (c-ares), **IPv4 only**: a host with only an IPv6 address can't be reached, and
IPv6 literals aren't accepted. An unreachable resolver ends with an error after about 10 seconds.

## Performance

- Sockets have `TCP_NODELAY` (no Nagle delay): each write goes out at once. What a callback of a socket
  (`onconnect`, `onread`, `onaccept`) writes is gathered and sent as one packet (one TLS record), up to 64 KB:
  several `write()` calls in a callback cost one packet. Writes made from a timer or another object's callback are
  sent one by one: build the message, then write it once.
- `HTTPServer`: `res.end(body)` alone is one write with the headers. `writeHead()` + `end(body)` sends the headers,
  then a chunk, then the end of the chunks (up to three packets): use it when you need the headers, and send the
  body in one `end()` or a few large `write()`s rather than many small ones.
- One `HTTP` object reuses its connection (keep-alive): for many requests to the same server, run them one after
  the other on the same object (in the `response` event) rather than creating a new object each time, which costs
  a new TCP (and TLS) handshake. For parallel requests, keep a small pool of objects.
- `HTTP` keeps the whole body in memory and converts it at the end (UTF-8 decoding, JSON parsing). For large
  downloads read the `progress` chunks, or use a `Stream` (see [files.md](files.md)), which reads by packets and
  discards what was read.
- `binary = true` on a socket avoids decoding bytes to a string; `readline` splits in native code.
- The loop sleeps when nothing happens: an idle server uses no CPU, and data is delivered as soon as it arrives
  (no polling).

## Pitfalls

- `HTTP`'s `timeout` option does nothing (it is written in the wrong field). A request fails with error 1
  ("Timeout") when the server hasn't started to answer within 15 seconds; there is no limit once the response
  has begun. Use `setTimeout()` and `stop()` for your own limit.
- JSON responses are parsed without decoding UTF-8 first: any non-ASCII character comes out wrong. Ask for
  `eval: false` and parse yourself: `JSON.parse(ev.data)` (the body is then decoded as UTF-8).
- The callback of `new HTTP(url, cb)` doesn't get errors: a refused connection never calls it. Add an `error`
  listener.
- With the default `eval: true`, a response whose `Content-Type` isn't `text/plain`, `text/html`,
  `application/javascript` or `application/json` arrives as an `ArrayBuffer`, including `text/css`, XML, and
  responses without `Content-Type` (which is what `HTTPServer` sends unless you set it).
- `HTTPServer`: header values must be strings; `writeHead()` makes the response chunked; `req.data` exists for
  POST only; methods other than GET, POST and PUT are `"UNKOWN"`; a connection without traffic for 10 seconds is
  closed, even while the handler is still preparing its answer.
- The server-side objects come first in the server callbacks: `server.onread(client, data)`,
  `wss.onmessage(client, ev)`.
- Socket `encoding` must be `"utf8"` to decode UTF-8; the default decodes one byte per character. `write()` of a
  string always sends UTF-8, and stops at the first NUL character: send binary data as an `ArrayBuffer`.
- `WebSocket.send()` before `onopen` is lost. The client has no `readyState` nor `onerror`.
- No HTTPS or WSS server, no IPv6, no HTTP/2, no cookie handling, no redirections other than 301 and 302.
- `connect("unix")` exists in the code (the host is the path of the socket) but didn't connect in a test: don't
  rely on it.
