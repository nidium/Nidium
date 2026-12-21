---
title: HTTPRequest
description: "HTTP request object spawned by HTTPServer"
group: Network
---

# HTTPRequest

HTTP request object spawned by HTTPServer.

## Properties

### client

```ts
readonly client: { ip: string }
```

An object that describes the connected client.

### data

```ts
readonly data?: string | ArrayBuffer
```

The body of the request: a string (read as UTF-8), or an `ArrayBuffer` with the `binary` option of the server. Absent when the request has no body, unless it's a POST, a PUT or a PATCH (then it's empty).

### headers

```ts
readonly headers: Record<string, string>
```

An object of key/value pairs describing the headers. The names are in lower case, the values of a header sent several times are joined with `, `.

### method

```ts
readonly method: string
```

Http request Method that was received: 'GET', 'POST', 'PUT', 'DELETE', 'PATCH', 'HEAD', 'OPTIONS'...

### url

```ts
readonly url: string
```

The path and the query, not decoded: `/items?page=2`.
