---
title: HTTPServer
description: "Answers HTTP requests"
group: Network
---

# HTTPServer

Answers HTTP requests.

```js
var http = new HTTPServer("127.0.0.1", 8080);
http.onrequest = function(request, response) {
    console.log(request.method + " " + request.url);
    console.log(JSON.stringify(request.headers));
    response.write("Hello! ");
    response.end("This is Nidium");
};
```

## Constructor

### new HTTPServer()

```ts
new HTTPServer(ip: string, port: number, options?: {
  /** Allows multiple HTTPServer to bind to the same port. Default: false */
  reusePort?: boolean
  /**
   * The body of a request (`request.data`) is an `ArrayBuffer` instead of a string. Default:
   * false
   */
  binary?: boolean
  /** The biggest body of a request, in bytes. A bigger one is answered 413. Default: 67108864 */
  maxBodySize?: number
  /**
   * How long a client can stay silent (between two requests, or in the middle of one) before
   * its connection is closed, in milliseconds. 0 for no limit. It doesn't run while a response
   * is prepared. Default: 10000
   */
  timeout?: number
})
```

The server starts listening immediately, and stays alive until you call `stop()`.

- `ip`: The IP address to bind to
- `port`: The port to listen to

## Methods

### stop()

```ts
stop(): void
```

Stops listening and closes the client connections. The port can then be used again.

## Events

### onrequest

```ts
onrequest = (request: HTTPRequest, response: HTTPServerResponse) => void
```

Called when the server has read a complete HTTP request.

Without this handler, requests are answered with a 404. If it throws, the answer is a 500. Requests on the same connection are handled one at a time: you get the next one once you end the response to the previous one.
