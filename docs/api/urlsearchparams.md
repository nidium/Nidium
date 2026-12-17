---
title: URLSearchParams
description: "The parameters of a query string (a=1&b=2), as on the web"
group: Essentials
products: [frontend, server]
---

# URLSearchParams

The parameters of a query string (`a=1&b=2`), as on the web.

Methods: `append(name, value)`, `set(name, value)`, `get(name)`, `getAll(name)`, `has(name)`, `delete(name)`, `sort()`, `forEach(callback)`, `keys()`, `values()`, `entries()`, `toString()`, and the `size` property. The object can be iterated: each item is a `[name, value]` pair.

```js
var params = new URLSearchParams("q=nidium&lang=en");
params.append("page", "2");
for (var [name, value] of params) {
    console.log(name, value);
}
console.log(params.toString()); // q=nidium&lang=en&page=2
```

## Constructor

### new URLSearchParams()

```ts
new URLSearchParams(init?: string | object | any[])
```

Create the parameters from a query string, an object or a list of pairs.

- `init`: A query string (with or without its `?`), an object, or an array of `[name, value]` pairs

```js
var params = new URLSearchParams({q: "a b", n: "1"});
console.log(params.toString()); // q=a+b&n=1
```

See also: [`URL`](url.md)
