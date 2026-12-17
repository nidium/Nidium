---
title: HTTPServer
description: "Answers HTTP requests"
group: Network
products: [frontend, server]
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
  /** Allows multiple HTTPServer to bind to the same port,. Default: false */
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

Constructor for HTTPServer object. The server listens at once, and is kept alive until `stop()`.

- `ip`: The ip address to bind to
- `port`: The port to listen to

## Methods

### stop()

```ts
stop(): void
```

Stop listening, and close the connections of the clients. The port is free again.

See also: [`onrequest`](#onrequest)

## Events

### onrequest

```ts
onrequest = (request: HTTPRequest, response: HTTPServerResponse) => void
```

Event that fires when the server has read the complete http request.

Without it the request is answered 404; when it throws, 500. The requests of a connection are answered one at a time: the next one is given once the response of the one before is ended.

See also: [`stop()`](#stop)
