---
title: Storage
description: "localStorage and sessionStorage: strings by name, kept between two runs of the application or not"
group: Web APIs
---

# Storage

Strings by name: `localStorage` keeps them between two runs of the application, `sessionStorage` until it ends or is reloaded. Both work as in a browser, for the libraries that expect them (the persisted stores of Zustand and Pinia, for example).

```js
localStorage.setItem("theme", "dark");
localStorage.theme;                                       // "dark": the keys are also properties
localStorage.setItem("recent", JSON.stringify(["a.txt"]));   // strings only
```

For your own code, [`DB`](db.md) stores objects, dates and bytes as they are.

- `localStorage` is a `DB` in `private://localStorage`, read into memory when it's first used. Give your application an `<identifier>`: without one, it shares its keys with every other application that has none.
- Only one instance of an application at a time can open it. In a second one, `localStorage` starts empty and keeps nothing, with a warning in the console.
- There's no size limit, and no `storage` event: it tells the other pages of a website, and there are none.
- Both exist with `<application dom="none">` too.

## Properties

### length

```ts
readonly length: number
```

The number of keys.

## Methods

### clear()

```ts
clear(): void
```

Removes every key.

### getItem()

```ts
getItem(key: string): string | null
```

Returns the value of a key, or `null` if it doesn't exist.

### key()

```ts
key(index: number): string | null
```

Returns the name of a key by its position, from 0 to `length - 1`, or `null` past the last one. The order can be different after a restart.

### removeItem()

```ts
removeItem(key: string): void
```

Removes a key, if it exists.

### setItem()

```ts
setItem(key: string, value: string): void
```

Sets the value of a key. Anything but a string is converted to one: an object becomes `"[object Object]"`. Throws a `QuotaExceededError` if it can't be written to the disk.
