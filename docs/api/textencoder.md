---
title: TextEncoder
description: "Encode strings in UTF-8"
group: Essentials
products: [frontend, server]
---

# TextEncoder

Encode strings in UTF-8.

`encode(string)` returns a `Uint8Array`. `encodeInto(string, array)` writes in an existing `Uint8Array` and returns `{read, written}`: the code units of the string that were read, and the bytes written (a character is never cut).

```js
var bytes = new TextEncoder().encode("h\u00e9llo");
console.log(bytes.length); // 6
```
