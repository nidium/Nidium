---
title: TextDecoder
description: "Decode UTF-8 bytes (an ArrayBuffer or a typed array) to a string"
group: Essentials
---

# TextDecoder

Decode UTF-8 bytes (an `ArrayBuffer` or a typed array) to a string. UTF-8 is the only encoding.

Invalid bytes become U+FFFD, or throw a `TypeError` with the `fatal` option. A byte order mark at the start is removed unless the `ignoreBOM` option is set. `decode(bytes, {stream: true})` keeps a character cut at the end of the bytes for the next call.

```js
var decoder = new TextDecoder();
console.log(decoder.decode(new Uint8Array([104, 195, 169, 108, 108, 111])));
```

## Constructor

### new TextDecoder()

```ts
new TextDecoder(label?: "utf-8", options?: { fatal?: boolean, ignoreBOM?: boolean })
```

Create a decoder. A `RangeError` is thrown for another encoding than UTF-8.

- `label`: The encoding. Default: `utf-8`
- `options`: `fatal` and `ignoreBOM`

```js
var decoder = new TextDecoder("utf-8", {fatal: true});
```

## Methods

### decode()

```ts
decode(bytes?: ArrayBuffer | ArrayBufferView, options?: { stream?: boolean }): string
```

The text of the bytes. With `stream: true`, a character cut at the end of the bytes is kept for the next call.

See also: [`TextEncoder`](textencoder.md)
