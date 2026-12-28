/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

import { Buffer } from "node:buffer";
import { Readable, Writable } from "node:stream";
import { pipeline } from "node:stream/promises";
import zlib, { gzipSync, gunzipSync } from "node:zlib";

const text = Buffer.from(Array.from({ length: 20000 }, (_, i) => `line ${i * 7919 % 1000}\n`).join(""));
const pairs = [["gzip", "gunzip"], ["deflate", "inflate"], ["deflateRaw", "inflateRaw"], ["gzip", "unzip"], ["deflate", "unzip"]];

const same = (a, b, what) => Assert(Buffer.compare(a, b) === 0, what);
const pieces = (bytes, size) => Array.from({ length: Math.ceil(bytes.length / size) }, (_, i) => bytes.subarray(i * size, (i + 1) * size));
const codeOf = (fn) => { try { fn(); } catch (e) { return e.code; } return "didn't throw"; };
const creator = (name) => zlib[`create${name[0].toUpperCase()}${name.slice(1)}`];

Tests.register("Node.zlib, what was compressed comes back", function() {
    for (const [compress, decompress] of pairs) {
        for (const data of [text, Buffer.alloc(0), Buffer.from("a")]) {
            same(zlib[`${decompress}Sync`](zlib[`${compress}Sync`](data)), data, compress + ", " + decompress);
        }
    }
    Assert(gzipSync(text).length < text.length / 4, "smaller");
    Assert(gzipSync(text, { level: 0 }).length > text.length, "level");
    Assert.strictEqual(gunzipSync(gzipSync("h\u00e9llo")).toString(), "h\u00e9llo");
    // Made by Node.js
    Assert.strictEqual(gunzipSync(Buffer.from("H4sIAAAAAAAAE8vLTMkszVXIzEvLBwAXasqrCwAAAA==", "base64")).toString(), "nidium info");
    Assert.strictEqual(zlib.brotliDecompressSync(Buffer.from("GxcA+KXL0Nje1CrAVAMokbodBg==", "base64")).toString(),
        "hello world, hello world");
});

Tests.registerAsync("Node.zlib, callbacks", function(next) {
    let after = false;

    zlib.gzip(text, (error, zipped) => {
        Assert(after, "called later");
        Assert.strictEqual(error, null);
        zlib.unzip(zipped, { maxOutputLength: text.length }, (error, data) => {
            same(data, text, "unzip");
            zlib.gunzip(zipped, { maxOutputLength: 100 }, (error, data) => {
                Assert.strictEqual(error.code, "ERR_BUFFER_TOO_LARGE");
                Assert.strictEqual(data, undefined);
                next();
            });
        });
    });
    after = true;
}, 5000);

Tests.registerAsync("Node.zlib, streams", async function(next) {
    for (const [compress, decompress] of pairs) {
        const parts = [], gunzip = creator(decompress)({ chunkSize: 1000 });

        await pipeline(Readable.from(pieces(text, 3000)), creator(compress)(), gunzip, new Writable({
            write(chunk, encoding, callback) {
                Assert(chunk.length <= 1000, "chunkSize");
                parts.push(chunk);
                Promise.resolve().then(callback);
            }
        }));
        same(Buffer.concat(parts), text, compress + ", " + decompress);
        Assert(gunzip.destroyed, "freed at its end");
    }
    next();
}, 10000);

Tests.registerAsync("Node.zlib, flush() and params()", async function(next) {
    const gzip = zlib.createGzip(), gunzip = zlib.createGunzip(), seen = [];

    gzip.pipe(gunzip).on("data", (data) => seen.push(String(data)));
    gzip.write("one");
    await new Promise((done) => {
        gunzip.once("data", done);
        gzip.flush();
    });
    Assert.strictEqual(seen.join(), "one", "before the end");
    gzip.end("two");
    await new Promise((done) => gunzip.on("end", done));
    Assert.strictEqual(seen.join(), "one,two");

    const deflate = zlib.createDeflate({ level: 9 }), parts = [];

    deflate.on("data", (data) => parts.push(data));
    deflate.write(text);
    await new Promise((done) => deflate.params(0, zlib.constants.Z_DEFAULT_STRATEGY, done));
    const before = Buffer.concat(parts).length;
    deflate.end(text);
    await new Promise((done) => deflate.on("end", done));
    const all = Buffer.concat(parts);

    Assert(before < text.length / 4 && all.length - before > text.length, "not compressed after params()");
    same(zlib.inflateSync(all), Buffer.concat([text, text]), "params");
    next();
}, 5000);

Tests.registerAsync("Node.zlib, data that is damaged, cut or followed by something", async function(next) {
    const zipped = gzipSync(text), damaged = Buffer.from(zipped), cut = zipped.subarray(0, 500);

    damaged[zipped.length - 6] ^= 1;
    Assert.strictEqual(codeOf(() => gunzipSync("nothing of a gzip")), "Z_DATA_ERROR");
    Assert.strictEqual(codeOf(() => gunzipSync(damaged)), "Z_DATA_ERROR");
    Assert.strictEqual(codeOf(() => gunzipSync(cut)), "Z_BUF_ERROR");
    Assert.strictEqual(codeOf(() => zlib.brotliDecompressSync(Buffer.from([255, 255, 255]))).slice(0, 4), "ERR_");
    Assert(gunzipSync(cut, { finishFlush: zlib.constants.Z_SYNC_FLUSH }).length > 0, "what there is");

    // Several, one after the other, and the zeros of a tape
    same(gunzipSync(Buffer.concat([zipped, zipped, Buffer.alloc(10)])), Buffer.concat([text, text]), "two");
    Assert.strictEqual(codeOf(() => zlib.inflateSync(Buffer.concat([zlib.deflateSync("a"), Buffer.from("b")]),
        { rejectGarbageAfterEnd: true })), "ERR_TRAILING_JUNK_AFTER_STREAM_END");

    const error = await pipeline(Readable.from(pieces(damaged, 100)), zlib.createGunzip(), new Writable({
        write(chunk, encoding, callback) { callback(); }
    })).then(() => null, (e) => e);
    Assert.strictEqual(error.code, "Z_DATA_ERROR");
    Assert.strictEqual(error.errno, zlib.constants.Z_DATA_ERROR);
    next();
}, 5000);

Tests.registerAsync("Node.zlib, a stream closed while a thread works for it", function(next) {
    const gzip = zlib.createGzip();

    gzip.on("data", () => Assert(false, "data after close()"));
    gzip.write(Buffer.concat(Array(20).fill(text)));
    gzip.close(() => {
        Assert.strictEqual(codeOf(() => gzip.reset()), "ERR_STREAM_DESTROYED");
        setTimeout(next, 50);
    });
}, 5000);

Tests.register("Node.zlib, dictionaries, crc32() and arguments", function() {
    const dictionary = Buffer.from("hello world"), zipped = zlib.deflateSync("hello hello world", { dictionary });

    Assert.strictEqual(zlib.inflateSync(zipped, { dictionary }).toString(), "hello hello world");
    Assert.strictEqual(codeOf(() => zlib.inflateSync(zipped)), "Z_NEED_DICT");
    Assert.strictEqual(codeOf(() => zlib.inflateSync(zipped, { dictionary: Buffer.from("other") })), "Z_NEED_DICT");

    Assert.strictEqual(zlib.crc32("hello"), 0x3610a686);
    Assert.strictEqual(zlib.crc32("lo", zlib.crc32("hel")), 0x3610a686);

    Assert.strictEqual(codeOf(() => gzipSync(5)), "ERR_INVALID_ARG_TYPE");
    Assert.strictEqual(codeOf(() => zlib.gzip("a")), "ERR_INVALID_ARG_TYPE");
    Assert.strictEqual(codeOf(() => gzipSync("a", { level: 10 })), "ERR_OUT_OF_RANGE");
    Assert(zlib.createGzip() instanceof zlib.Gzip);
    Assert.strictEqual(zlib.brotliCompress, undefined);
});
