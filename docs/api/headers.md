---
title: Headers
description: "The headers of a request or a response, as on the web"
group: Network
---

# Headers

The headers of a [`Request`](request.md) or a [`Response`](response.md), as on the web (https://fetch.spec.whatwg.org). Names are case-insensitive and read in lower case; a name given several times reads as its values joined with `, `, but `set-cookie` (`getSetCookie()`).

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

A name that isn't a token of HTTP, and a value with a line break or a null character, throw a `TypeError`. The spaces around a value are removed.

## Methods

### append()

```ts
append(name: string, value: string): void
```

Adds a value to the ones of `name`. The headers of a response of `fetch()` can't be changed: it throws a `TypeError`.

### delete()

```ts
delete(name: string): void
```

Removes the values of `name`.

### entries()

```ts
entries(): IterableIterator<[string, string]>
```

The names and their values, sorted by name: `for (const [name, value] of headers)` reads them too.

### forEach()

```ts
forEach(callback: (value: string, name: string, headers: Headers) => void, thisArg?: any): void
```

Calls `callback` for each name, in the order of `entries()`.

### get()

```ts
get(name: string): string | null
```

The values of `name` joined with `, `, or `null`.

### getSetCookie()

```ts
getSetCookie(): string[]
```

The values of `set-cookie`, one per cookie. nidium joins the ones of a response, so a response of `fetch()` has one.

### has()

```ts
has(name: string): boolean
```

Whether there is a value for `name`.

### keys()

```ts
keys(): IterableIterator<string>
```

The names, sorted.

### set()

```ts
set(name: string, value: string): void
```

Replaces the values of `name`.

### values()

```ts
values(): IterableIterator<string>
```

The values, in the order of the names.
