---
title: TextEncoder
description: "Encodes strings in UTF-8"
group: Essentials
---

# TextEncoder

Encodes strings in UTF-8.

`encode(string)` returns a `Uint8Array`. `encodeInto(string, array)` writes to an existing `Uint8Array` and returns `{read, written}`: the number of code units read from the string and the number of bytes written. A character is never cut.

```js
var bytes = new TextEncoder().encode("h\u00e9llo");
console.log(bytes.length); // 6
```
