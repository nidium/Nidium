/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

import { Buffer } from "node:buffer";
import { StringDecoder } from "node:string_decoder";

Tests.register("Node.Buffer, encodings", function() {
    const text = "h\u00e9llo \u20ac \u{1f600}";

    Assert(Buffer.from("a") instanceof Uint8Array);
    for (const encoding of ["utf8", "utf16le", "base64", "base64url", "hex"]) {
        const encoded = Buffer.from(text).toString(encoding);

        Assert.strictEqual(encoding == "utf8" || encoding == "utf16le" ? Buffer.from(text, encoding).toString(encoding)
            : Buffer.from(encoded, encoding).toString(), text, encoding);
    }
    Assert.strictEqual(Buffer.from("\u00e9", "latin1").toString("hex"), "e9");
    Assert.strictEqual(Buffer.from([0xff, 0x41]).toString(), "\ufffdA");
    Assert.strictEqual(Buffer.byteLength(text), 15);
    Assert.strictEqual(Buffer.from("abc").toString("base64"), "YWJj");
});

Tests.register("Node.Buffer, numbers", function() {
    const b = Buffer.alloc(16);

    b.writeUInt16BE(0x1234, 0);
    b.writeInt32LE(-2, 2);
    b.writeDoubleBE(1.5, 6);
    Assert.strictEqual(b.toString("hex", 0, 6), "1234feffffff");
    Assert.strictEqual(b.readInt32LE(2), -2);
    Assert.strictEqual(b.readDoubleBE(6), 1.5);
    try {
        b.readUInt32BE(14);
        Assert(false, "didn't throw");
    } catch (e) {
        Assert.strictEqual(e.code, "ERR_OUT_OF_RANGE");
    }
});

Tests.register("Node.Buffer, concat, compare, search, slice", function() {
    const b = Buffer.concat([Buffer.from("abc"), new Uint8Array([100])]);

    Assert.strictEqual(b.toString(), "abcd");
    Assert.strictEqual(b.indexOf("cd"), 2);
    Assert.strictEqual(b.includes("x"), false);
    Assert.strictEqual(Buffer.compare(Buffer.from("a"), Buffer.from("b")), -1);
    Assert.strictEqual(b.equals(Buffer.from("abcd")), true);
    b.subarray(1, 2)[0] = 0x58;
    Assert.strictEqual(b.toString(), "aXcd", "the same memory");
    Assert.strictEqual(JSON.stringify(Buffer.from("a")), '{"type":"Buffer","data":[97]}');
});

Tests.register("Node.StringDecoder, a character in two pieces", function() {
    const d = new StringDecoder("utf8"), bytes = Buffer.from("\u20ac");

    Assert.strictEqual(d.write(bytes.subarray(0, 1)), "");
    Assert.strictEqual(d.write(bytes.subarray(1)), "\u20ac");
    d.write(bytes.subarray(0, 2));
    Assert.strictEqual(d.end(), "\ufffd");
});
