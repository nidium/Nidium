# Streams, HTTP, TLS, DNS

## Streams (`src/IO`, `src/Net`)

`Path::CreateStream()` picks the `Stream` class from the scheme: `file://`, `http://`,
`embed://`, `user://`, `private://`, ...

`HTTPStream` keeps the body in anonymous memory that never moves (packets are read by the audio thread while data
arrives). Without `Content-Length` it reserves 1 GB of address space; a stream read by packets discards what was read.

## HTTP

In `src/Net`. `HTTPParser` (`HTTPParser.h`) is the only code that calls llhttp, for the client (`HTTP`), the
connections of the server (`HTTPClientConnection`) and the handshake of a WebSocket client. `parse()` is given
what was received and stops at the end of each message (llhttp is paused in `on_message_complete`): what a
complete message leads to (a response to write, the next request, the connection closed, the object deleted) is
done by the caller once `parse()` returned, never from a callback of llhttp, which is what made the binding
fragile before 2026-12-15. The two hooks that run inside (`onHTTPHeaders()`, `onHTTPBody()`) can call `reset()`,
which is applied when llhttp returns (`kStatus_Aborted`), nothing more. It keeps the headers (`HTTPHeaders`:
lower case names, the values of a name joined; the trailers of a chunked body are read and dropped, merged
they would pass for headers), and has the limits (64 KB of headers, 512 of them, a body size).

`HTTPURL` (`HTTP.h`) is the URLs of `http(s)://` and `ws(s)://`, read by ada: nothing else parses one.

- Client (`HTTP`, one connection, one request at a time): the delegate is told last (`onRequest()`, `onError()`),
  and can start another request from there (`m_Generation` tells what follows that the request isn't the same
  anymore). Interim responses (1xx) are skipped, redirections (301, 302, 303, 307, 308) are followed in
  `responseEnded()`, the timeout is about silence (`m_LastActivity`), and a kept connection the server closed
  before any byte of the response is replaced once (`m_Reused`).
- Compressed responses (2026-12-26): the client asks for `gzip, deflate`, and `br` with TLS (as
  browsers: a proxy on a plain connection may only know gzip), and `onHTTPBody()` decodes them as they come
  (`HTTPDecoder`, zlib and brotli), so the delegates and the disk cache only see the content. The `Content-Length` is then the one of what is
  compressed: `m_ContentLength` and `getFileSize()` are 0, and `HTTPStream` reserves 1032 times that size (the
  most deflate gives) instead of 1 GB; brotli has no such limit (5 MB of zeros are 14 bytes). A request with a `Range`, and a stream read by packets (audio, video: they
  seek, and need the size), ask for `identity`; a 206 is never decoded, and fails a seek if it's compressed. A body
  that is cut or corrupt is an `ERROR_RESPONSE`; the 2 GB limit is on what is decoded. An encoding that wasn't asked for
  (zstd: not a dependency) is given as it came. The delegate can stop the request between two parts of
  what one read gave: `m_Generation` tells, the decoder is gone. `deflate` without the header of zlib is accepted.
- Streamed body (2026-12-27): `HTTP::pause()` makes the server wait and `resume()` goes on; between the two the delegate is told
  nothing, neither the end nor what was read already. That is kept as it came (`m_Held`), before the decoder: a read of the socket
  is 256 KB at most, but brotli makes 64 MB of 53 bytes. The decoder can have more to give with nothing left to read:
  `m_Held.body` says it, not the size of `m_Held.data`. `resume()` never calls the delegate itself (a timer of 0 ms), and the socket
  is read again only once `m_Held` is empty, or the order would be lost. The silence isn't counted during a pause.
  The binding (`stream: true`, `read()`) pauses at 1 MB (`kMaxWaiting`), and gives all that waits as one chunk. From the headers on, a
  `JSHTTP` with a stream is only rooted while a `read()` waits: a request nobody refers to is collected with its connection. An error
  is told in its place, after what was received (`holdEnd()`, and `fail()` that clears the body after the delegate): dropped, what a
  script got depended on how fast it read. Such a body has no size limit (`setMaxBody()`). Measured on an M5 Max, 32 MB from a
  server in the same process: 11 to 13 ms with `read()`, 14 to 17 whole.
- Server: the requests of a connection are handled one at a time. What a client sends while its response isn't
  ended waits in `m_Backlog` (1 MB at most) and is read from a timer of 0 ms once it is (`ReadBacklog`). It also
  waits while the client has more than 1 MB of responses to read (`outputBlocked()`, what the socket still has
  to send: libapenetwork queues what can't be written without any limit), until `on_drain` says that all of it is sent
  (`HTTPClientConnection::onDrain()`; a poll every 20 ms until 2026-12-27). A `CONNECT` is answered 405 and closed: llhttp ends it at its headers. A connection
  is never deleted while one of its functions runs (`m_Busy`, `m_Destroyed`): JS called from there can stop the
  server. `HTTPResponse` is detached from its connection when either goes: `write()` and `end()` then do
  nothing and return false. The headers `writeHead()` gives are sent with the first write, with `end()`, or when
  the handler returns.
- A body at the speed of the client (2026-12-27): `response.bufferedAmount` is `current_buffer_memory_bytes` of the socket, and
  `response.drained()` a promise that `on_drain` resolves. `on_drain` isn't called for what was sent at once: with nothing in the
  queue the promise resolves immediately. What is corked (a handler's writes, 64 KB at most) isn't counted, nor would a queued
  `sendfile` be. `onRelease()` resolves it to false: every way a response ends goes there, `server.stop()` included, which doesn't
  call `onclose`. At the end of the engine it finds `m_Instance` null, and touches neither the promise nor JS.
  On Windows one send takes the whole buffer it's given, whatever its size, unless what was sent before still fills the socket: 32 MB
  written at once don't wait for a client that doesn't read, the next write does (a test has to write until it waits).
  A client that never reads keeps its response waiting: nothing times it out (ROADMAP, "slow on purpose").
- Tests: `tests/gunittest/http.cpp` (the parser fed any number of bytes at a time, the limits, the URLs, the
  request line), and `tests/jsunittest/HTTP`: the client against servers that are sockets, which answer exact
  bytes (`fakeServer()`), the server with clients that are sockets (`raw()`). A new case goes there, not to the
  tests server.

## TLS

Clients (`HTTP`, `WebSocket`, `Socket.connect("ssl")`, images, ...) verify the certificate and the name of the server, see
`ape_ssl_setup_client()`. On Linux the authorities are the ones of the system (`ca_files` in `ape_ssl.c`). On macOS
and iOS the system checks the certificate itself (2026-12-19, `ape_ssl_system_verify()`, the verify callback of the
context: the chain the server sent and the name asked for go to `SecTrust` with an SSL policy), so its trust store
counts, with what the user added (iOS has no file of authorities) and what it knows to be revoked; a refusal is the
error of OpenSSL that says it (expired, not yet valid, name, revoked, self-signed, not trusted). Its answer may need
the network (an intermediate authority the server didn't send), and the loop waits for it: measured on the Mac,
a request to a server whose chain is complete answers as fast as before. `SSL_CERT_FILE` (or `SSL_CERT_DIR`), when
set, is used instead everywhere. The `rejectUnauthorized: false` option of a connection disables the verification.
On Windows the chain goes to `CertGetCertificateChain()` and its SSL policy the same way (2026-12-25), without asking whether it was revoked.
The certificate of the tests server is self-signed, so its tests use this option.

A client keeps the sessions the servers give it and offers one at its next connection to the same name, which then
skips the certificates and their verification (what a handshake costs most: 10 ms and more of the main thread on a
small processor, for each picture of a page when each one has its connection). They're kept with the `SSL_CTX` of the
clients (`ape_ssl_sessions_t` in `ape_ssl.c`): 16 names, 8 sessions each, the name used the longest ago goes first.
Only a session of a connection that was verified is kept, and only such a connection is offered one: nothing is
resumed with `rejectUnauthorized: false`, nor to an address without a name. A session of TLS 1.3 is used once, but
the last one of a name, which stays until the server gives another (a burst of connections would find none
otherwise). OpenSSL forgets the session of a connection freed without a shutdown, also the one kept here (the same
object): when the server closes, `ape_socket_read()` answers with ours before it destroys the socket (2026-12-26, no
session was resumed after a server that closed first). `tests/unittest_ssl.cpp` has both ends closing first, with TLS 1.2
and 1.3, with a server and a certificate of its own.

## OpenSSL, DNS, llhttp

- OpenSSL is built with `no-deprecated` and nidium with `OPENSSL_NO_DEPRECATED`: only the current API compiles. The default
  key share of TLS 1.3 is now post-quantum (X25519MLKEM768, a ClientHello over 1 kB): a few old servers reset such
  connections, which gives "Disconnected" instead of a TLS error.
- SHA-1, HMAC and Base64 are the ones of OpenSSL (`Core::Utils`, WebSocket handshake).
- DNS (`ape_dns.c`), IPv4 only (the sockets only handle it). `APE_socket_connect()` returns -1 when the resolution fails
  synchronously; the status of the callback is `APE_DNS_SUCCESS` or the error of the resolver.
  - macOS and iOS (since 2026-12-19): the system, `DNSServiceGetAddrInfo()` (`dns_sd.h`, in libSystem): mDNSResponder
    resolves, with what it knows (a VPN and its domains, encrypted DNS of a profile, Private Relay, `/etc/hosts`,
    `.local`). c-ares sent its queries to the server of the network itself: iOS counts that as using the local
    network, and asks the user first (refused, no name was resolved). One connection to mDNSResponder per loop, made at
    the first query, shared by the queries (`kDNSServiceFlagsShareConnection`): its Unix socket is in the kqueue, and
    `DNSServiceProcessResult()` reads an answer when it's readable. The first answer ends a query (an address, a name
    that doesn't exist, which `kDNSServiceFlagsReturnIntermediates` says at once, or the timeout of the system,
    `kDNSServiceFlagsTimeout`). `ape_dns_invalidate()` cancels the query at once. If mDNSResponder goes away (it is
    restarted), the pending queries end with its error and the next query connects again. Measured: `localhost` and
    a name that doesn't exist in 1 ms, `example.org` in about 25 ms. On the iPhone with the access to the local network
    refused in the settings, names resolve as before (2026-12-19). Still asking the local network: an address of
    the local network itself, and `.local` names (multicast).
  - Windows (2026-12-25): the system, `GetAddrInfoExW()`, whose answer comes on a thread of its own and is given to the callback by the loop.
  - Linux: c-ares, `ares_getaddrinfo()`. A timer runs while queries are pending, so an unreachable resolver ends with
    an error after about 10s. The servers are read again when `/etc/resolv.conf` changes.
- llhttp is only called by `Net::HTTPParser` (see HTTP, above). It stays in error after a parse error
  (the connection is closed), and what it reports by pausing (the end of a message, an upgrade) leaves the rest
  of the data at `llhttp_get_error_pos()`.

## fetch() (2026-12-20)

`fetch()`, `Headers`, `Request` and `Response` are JS, in the frontend: `src/Embed/additions/fetch.js`, loaded by
`preload.js` with or without a DOM (not in nidium-server, which has no `src/Embed`). `http:` and `https:` go through
`HTTP` with `raw: true` (the bytes, whatever the type), `followLocation` from `redirect`, 20 redirections, and a
`timeout` of 5 minutes of silence (Firefox's); the files of the application (a relative URL, `file:` in its
directory, `private://`...) through `File.read()`, which refuses what is outside the directory; `data:` URLs are
decoded in JS. A relative URL is relative to `location.href`, or to `process.cwd()` without a DOM. The response
comes once the body is whole (`HTTP`'s `response` event): `body` is `null` (no streams), no `Blob` nor `FormData`.
`HTTP` gives what the `Response` needs: `statusText` (llhttp's `on_status`, kept by `HTTPParser`), `url` (after the
redirections) and `redirected`. Each request of an `HTTP` starts from its own options: `eval`, the timeout,
`followLocation` and `maxRedirects` of the one before were kept until then. `tests/jsunittest/HTTP/Fetch.js`
(frontend list); the web-platform-tests harness keeps reading the data of a test relative to the test
(`tests/dom/wpt-harness.js`), the real `fetch()` only gets URLs with a scheme.

## Sockets, what isn't obvious

- What the server sent before the loop knew that the connection was made is told with it, and only once: the socket is
  read right after `on_connected` (2026-12-26). With epoll the two are one event, and the data was never read. The same read
  starts the handshake of TLS, which a server that speaks first waits for.
- An event can be for a socket that another event of the same turn closed: `APE_loop_step()` skips it, for all the systems.
- `APE_socket_connect()` returns -1 once the socket is destroyed (its memory goes at the next turn): who made it forgets it.
- A cork does nothing for UDP: a datagram is what was given to one write.
- The descriptors are closed in the programs nidium runs (`SOCK_CLOEXEC`).
- Writing: with kqueue, that a socket can be written is asked once at the start, then only by who finds it full
  (`ape_socket_full()`, `events_want_write()`): it was told after each write, a turn of the loop for nothing. A write that
  finds `EAGAIN` has to go through it, or it never ends.
- Reading: `on_read` gets pieces of about 256 KB, and after 1 MB a socket goes on at the next turn (`read_timer`): what a fast
  peer sent was gathered whole first (23 MB at once for 400 MB received; the process now takes 9 MB, instead of 34).
- A socket can stop reading (`APE_socket_pause_read()`, 2026-12-27): its events still come and are ignored, so `resume` reads
  without waiting for one (edge-triggered: what came won't be told again; and OpenSSL can hold decrypted data), from a timer of
  0 ms. The end of the connection waits too: it's found again by that read. Writing goes on, a TLS write that waits for a read included.
- `APE_socket_is_broken()` says to `on_disconnect` that the connection was lost (a reset, a write that failed): a body without length
  that ends so is an error, it was a complete response until 2026-12-27. TLS that ends without `close_notify` is still taken for an end,
  as browsers do (RFC 9112 calls it incomplete). On macOS the reset of a server that closed on an upload can take a few
  seconds to be seen (the next retransmission): the request ends then.
- `on_drain` is called each time what waited to be written is all given to the system (`ape_socket_drain()`). Until 2026-12-27 it was only
  when a turn ended exactly one job: a file and what was written after it, sent in the same turn, were never told.
- The ports of the tests of libapenetwork are under 32768: Linux gives the ones above to outgoing connections.
- `sendfile()` is given all of the file, not 4096 bytes at a time: 200 MB from JS to JS in 30 ms on an M5 Max (2026-12-26;
  the calls alone took 166 ms). A WebSocket frame is copied by runs: 32 MB in 5 ms, 17 with a mask (64 before).
- `"tcp-lz4"` was removed on 2026-12-26 (its receiver corrupted what came in small pieces, and nothing used it), with the lz4
  library and about 1000 lines of libapenetwork that nidium didn't call (`ape_array`, gzip in `ape_buffer`, statistics...).
  A protocol that `connect()` doesn't know throws: it spoke in clear.
- WebSocket: the server lets the client close the TCP connection first, and does it itself after 2 s
  (`APE_socket_shutdown_delay()`): the end that closes first has the `TIME_WAIT`. Autobahn counts that as unclean.
- WebSocket is strict since 2026-12-26 (`ape_websocket.c`): 1002 for reserved bits, opcodes that don't exist, control frames in
  parts, frames out of order and close codes that can't be sent; 1007 for a text that isn't UTF-8, checked as it comes
  (`ape_ws_utf8()`), and refused before its end; 1009 for more than 64 MB. The check of ASCII doesn't show in the measures (32 MB in 3 ms,
  11 with a mask); text with only accents takes 22 ms. A mask that is missing (server) or that shouldn't be there (client) is
  accepted. `tests/autobahn/run.sh` runs the suite of Autobahn on both sides (in Docker, 80 s): 301 of 301, about 203 before.
- WebSocket: before the handshake is done, `close()` destroys the connection without a frame, `send()` and `ping()` do nothing.
- The events of a client of a server are the client's when it has the handler, and the server's otherwise, which is then given
  the client (`JSSocketBase::getEventHandler()`, 2026-12-31): `onread`, `ondisconnect` and `ondrain` (issue 76). The server
  handled all of them before, and what a client was given was never called. `binary`, `readline` and `encoding` stay the
  server's, whichever of them reads: `getFlags()` and `getEncoding()` answer for the parent.
- A server had no `on_drain` at all until 2026-12-31 (a TODO of the initial import): the one callback is called with whichever
  socket drained, and it read every one of them as the socket of a server. That only worked because a client of a server and a
  socket that connected both begin with `JSSocketBase`, which the read of a client counted on too.
- `WebSocketServer` has the same shape and not the same answer: `onmessage(client, event)` is the server's, whatever the
  client was given (`JSWebSocket.cpp`).

## Bugs fixed on 2026-12-20

Each was reproduced before it was fixed. A listen that fails leaves the socket without
descriptor (-1), and `JSSocket` releases it at once (the number closed a second time at the collection was another
descriptor). On macOS `sendfile()` counts what it sent before EAGAIN (`ape_socket_sendfile_bsd()`). A job slot of a
socket gets the type of its new job only, and a slot done goes after the spare ones (`ape_socket_do_jobs()`): a
write after a file that blocked was dropped. WebSocket: the frames of a message are joined (`message`), a client
masks in a copy, a frame's buffer grows as its payload comes (`data_size`), `ape_ws_release()` in the destructors of
`WebSocketClientConnection` and `WebSocketClient`. Hash tables compare keys with their case, and a key given again
cleans the value it replaces. `File` frees the buffer of an async read whole (`buffer_destroy()`), and a 304 whose
`Cache-Control` says `no-store` isn't stored again (`HTTPCache::Renew()` returns false).

2026-12-25: a `Socket` that listens has the disconnect callback of the clients it accepts, which returned before it
detached a server: after `server.disconnect()` the object kept a pointer to the socket the loop had freed. It couldn't
`listen()` again, and its destructor crashed when the window was closed (`process.exit()` doesn't destroy the
context, so a test that ends with it sees nothing: quit with a SIGTERM). The callbacks of a disconnection detach first,
whatever they do next. A server that is closed stays rooted until the application ends: the clients it accepted
have a pointer to it (`m_ParentServer`) that nothing traces.
