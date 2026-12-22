---
title: HTTPRequest
description: "A request received by an HTTPServer"
group: Network
---

# HTTPRequest

A request received by an HTTPServer.

## Properties

### client

```ts
readonly client: { ip: string }
```

The connected client.

### data

```ts
readonly data?: string | ArrayBuffer
```

The body of the request: a string (read as UTF-8), or an `ArrayBuffer` with the `binary` option of the server. It's absent when the request has no body, except for a POST, a PUT or a PATCH, where it's empty.

### headers

```ts
readonly headers: Record<string, string>
```

The request headers. Names are in lower case, and the values of a header sent several times are joined with `, `.

### method

```ts
readonly method: string
```

The HTTP method of the request: 'GET', 'POST', 'PUT', 'DELETE', 'PATCH', 'HEAD', 'OPTIONS'...

### url

```ts
readonly url: string
```

The path and query, not decoded: `/items?page=2`.
