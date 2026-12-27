---
title: "node:stream"
description: "Readable, Writable, Transform and pipeline(), as in Node.js"
group: Node.js modules
---

# node:stream

The streams of [the `stream` of Node.js](https://nodejs.org/api/stream.html), whose documentation applies: they are the ones of its package [readable-stream](https://github.com/nodejs/readable-stream). `node:fs` and `node:child_process` give them.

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

They aren't the [`Stream`](stream.md) of nidium, which reads a location by packets, nor the `ReadableStream` of browsers, which doesn't exist.
