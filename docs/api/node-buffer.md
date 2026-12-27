---
title: "node:buffer"
description: "Bytes with encodings, as in Node.js"
group: Node.js modules
---

# node:buffer

The `Buffer` of [the `buffer` of Node.js](https://nodejs.org/api/buffer.html), whose documentation applies. It's a `Uint8Array` that also converts to and from text, and reads and writes numbers.

```js
import { Buffer } from "node:buffer";

Buffer.from("hello").toString("base64");       // aGVsbG8=
Buffer.from("ff00", "hex")[0];                 // 255
Buffer.concat([Buffer.from("a"), new Uint8Array([98])]).toString();    // ab
```

It's what `node:fs` and `node:child_process` give when no encoding is asked. What takes a `Uint8Array` takes a `Buffer`.

The encodings are `utf8`, `utf16le`, `latin1`, `ascii`, `base64`, `base64url` and `hex`.

The module also has `isUtf8()`, `isAscii()`, `isLatin1()`, `transcode()`, `atob()`, `btoa()`, `constants`, `kMaxLength`, `kStringMaxLength`, `INSPECT_MAX_BYTES` and `SlowBuffer`.

`Buffer` isn't a global: import it. `Blob`, `File` and `resolveObjectURL()` of this module don't exist. `node:string_decoder` has the `StringDecoder` of Node.js, for text that comes in pieces.
