---
title: Headers
description: "The headers of a request or a response, as on the web"
group: Network
---

# Headers

The headers of a [`Request`](request.md) or a [`Response`](response.md), as on the web (https://fetch.spec.whatwg.org). Names are case-insensitive and returned in lower case. When a name has several values, they're joined with `, `, except for `set-cookie` (see `getSetCookie()`).

```js
const headers = new Headers({ "Content-Type": "application/json" });
headers.append("Accept", "application/json");

for (const [name, value] of headers) {
    console.log(name, value);   // accept, then content-type: sorted
}
```

## Constructor

### new Headers()

```ts
new Headers(init?: Headers | Record<string, string> | [string, string][])
```

Throws a `TypeError` for a name that isn't a valid HTTP token, or a value with a line break or a null character. Spaces around a value are removed.

## Methods

### append()

```ts
append(name: string, value: string): void
```

Adds a value to `name`. Throws a `TypeError` on the headers of a `fetch()` response, which can't be changed.

### delete()

```ts
delete(name: string): void
```

Removes the values of `name`.

### entries()

```ts
entries(): IterableIterator<[string, string]>
```

Returns the names and their values, sorted by name. `for (const [name, value] of headers)` does the same.

### forEach()

```ts
forEach(callback: (value: string, name: string, headers: Headers) => void, thisArg?: any): void
```

Calls `callback` for each name, in the order of `entries()`.

### get()

```ts
get(name: string): string | null
```

Returns the values of `name` joined with `, `, or `null` if there are none.

### getSetCookie()

```ts
getSetCookie(): string[]
```

Returns the values of `set-cookie`, one per cookie. nidium joins the cookies of a response, so you get a single value for a `fetch()` response.

### has()

```ts
has(name: string): boolean
```

Returns true if `name` has a value.

### keys()

```ts
keys(): IterableIterator<string>
```

Returns the names, sorted.

### set()

```ts
set(name: string, value: string): void
```

Replaces the values of `name`.

### values()

```ts
values(): IterableIterator<string>
```

Returns the values, in the order of the names.
