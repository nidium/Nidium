---
title: "node:stream"
description: "Readable, Writable, Transform and pipeline(), as in Node.js"
group: Node.js modules
---

# node:stream

The streams of Node.js 18, from its package [readable-stream](https://github.com/nodejs/readable-stream): [the documentation of that version](https://nodejs.org/dist/v18.19.0/docs/api/stream.html) applies. What came later, such as `duplexPair()`, doesn't exist. `node:fs` and `node:child_process` give them.

```js
import { createReadStream, createWriteStream } from "node:fs";
import { Transform } from "node:stream";
import { pipeline } from "node:stream/promises";

const upper = new Transform({
    transform(chunk, encoding, callback) {
        callback(null, chunk.toString("latin1").toUpperCase());
    }
});

await pipeline(createReadStream("/tmp/a"), upper, createWriteStream("/tmp/b"));

for await (const chunk of createReadStream("/tmp/b", { encoding: "utf8" })) {
    console.log(chunk);
}
```

- The classes `Readable`, `Writable`, `Duplex`, `Transform`, `PassThrough` and `Stream`.
- `pipeline()` and `finished()`, with a callback, or with a promise in `node:stream/promises` (also `promises`).
- `compose()`, `destroy()`, `addAbortSignal()`, `isReadable()`, `isWritable()`, `isDisturbed()`, `isErrored()`, `isDestroyed()`, `getDefaultHighWaterMark()` and `setDefaultHighWaterMark()`.

They aren't the [`Stream`](stream.md) of nidium, which reads a location by packets, nor the `ReadableStream` of browsers, which doesn't exist (`toWeb()` and `fromWeb()` don't work).
