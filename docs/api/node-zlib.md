---
title: "node:zlib"
description: "Compress and decompress: gzip, deflate, and brotli to decompress, as in Node.js"
group: Node.js modules
---

# node:zlib

The gzip and the deflate of [the `zlib` of Node.js](https://nodejs.org/api/zlib.html), whose documentation applies: same functions, options and errors.

```js
import { gzipSync, gunzip, createGzip } from "node:zlib";
import { createReadStream, createWriteStream } from "node:fs";
import { pipeline } from "node:stream/promises";

const small = gzipSync("some text");                       // a Buffer

gunzip(small, (error, data) => console.log(String(data))); // some text

// A big file, without having it in memory
await pipeline(createReadStream("/tmp/log"), createGzip(), createWriteStream("/tmp/log.gz"));
```

| Format | Compress | Decompress |
|---|---|---|
| gzip (`.gz` files, HTTP) | `gzip()`, `gzipSync()`, `createGzip()` | `gunzip()`, `gunzipSync()`, `createGunzip()` |
| deflate, with the header of zlib | `deflate()`, `deflateSync()`, `createDeflate()` | `inflate()`, `inflateSync()`, `createInflate()` |
| deflate, without header (what a zip file has) | `deflateRaw()`, `deflateRawSync()`, `createDeflateRaw()` | `inflateRaw()`, `inflateRawSync()`, `createInflateRaw()` |
| gzip or deflate, whichever it is | | `unzip()`, `unzipSync()`, `createUnzip()` |
| brotli | | `brotliDecompress()`, `brotliDecompressSync()`, `createBrotliDecompress()` |

- **With a callback**, `gzip(data[, options], callback)`: the work is done in another thread, and the application goes on meanwhile. Several run at the same time.
- **`Sync`**: the result is returned. Nothing is drawn until it's done: for small data.
- **`create`**: a [stream](node-stream.md), to give or take the data in pieces. It works in another thread too. They are of the classes `Gzip`, `Gunzip`, `Deflate`, `Inflate`, `DeflateRaw`, `InflateRaw`, `Unzip` and `BrotliDecompress`, with `flush()`, `params()`, `reset()`, `close()` and `bytesWritten`.

The data is a string, a `Buffer`, a typed array, a `DataView` or an `ArrayBuffer`. The most useful options are `level` (from 0, no compression, to 9, the smallest; 6 by default) and `maxOutputLength`: a few KB can decompress to gigabytes, so set it for data you don't trust. More than that is the error `ERR_BUFFER_TOO_LARGE`.

The module also has `crc32()`, `constants` and `codes`.

## What differs from Node.js

- No compression with brotli, no zstd, and no zip archives (`ZipFile`, `createZipArchive()`...).
- `gzip(null, callback)` and the others throw for data that isn't bytes nor a string.

[`fetch()`](globals.md) and [`HTTP`](http.md) decompress the responses by themselves.
