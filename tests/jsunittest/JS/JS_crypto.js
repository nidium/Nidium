/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// Web Crypto (Binding/JSCrypto.cpp, on OpenSSL) : the vectors of the RFCs, the formats of keys, the errors

import vectors from "./crypto-vectors.json" with { type: "json" };

const fromB64 = (text) => Uint8Array.from(atob(text), (c) => c.charCodeAt(0));
const toB64 = (bytes) => btoa(String.fromCharCode(...new Uint8Array(bytes)));
const hex = (bytes) => Array.from(new Uint8Array(bytes), (x) => x.toString(16).padStart(2, "0")).join("");
const unhex = (text) => new Uint8Array(text.match(/../g).map((x) => parseInt(x, 16)));
const utf8 = (text) => new TextEncoder().encode(text);
const subtle = crypto.subtle;

// A failure in a promise is thrown in a callback : the runner reports it as the failure of the test
function test(name, fn) {
    Tests.registerAsync(`Crypto.${name}`, function(next) {
        fn().then(next, (e) => setTimeout(() => {
            throw e;
        }, 0));
    }, 5000);
}

// The name of the error a promise is rejected with
const errorOf = (promise) => promise.then(() => "resolved", (e) => e.name);

Tests.register("Crypto.globals", function() {
    Assert.equal(Object.prototype.toString.call(crypto), "[object Crypto]");
    Assert.equal(Object.prototype.toString.call(crypto.subtle), "[object SubtleCrypto]");
    Assert.strictEqual(crypto.subtle, crypto.subtle);

    for (const cls of [Crypto, SubtleCrypto, CryptoKey]) {
        let thrown = false;

        try {
            new cls();
        } catch (e) {
            thrown = e instanceof TypeError;
        }

        Assert(thrown, `${cls.name} can't be constructed`);
    }
});

Tests.register("Crypto.getRandomValues", function() {
    const bytes = new Uint8Array(64);

    Assert.strictEqual(crypto.getRandomValues(bytes), bytes, "The array given is returned");
    Assert(bytes.some((x) => x != 0), "It's filled");

    const words = crypto.getRandomValues(new Uint32Array(16));

    Assert(words.some((x) => x > 0xFFFF), "Every byte of the elements is filled");
    crypto.getRandomValues(new BigUint64Array(2));
    crypto.getRandomValues(new Uint8Array(65536));

    const names = [];

    for (const value of [new Float32Array(4), new DataView(new ArrayBuffer(4)), new Uint8Array(65537), [1, 2],
                         new Uint8Array(new SharedArrayBuffer(4))]) {
        try {
            crypto.getRandomValues(value);
            names.push("none");
        } catch (e) {
            names.push(e.name);
        }
    }

    Assert.equal(names.join(" "), "TypeMismatchError TypeMismatchError QuotaExceededError TypeError TypeError");
});

Tests.register("Crypto.randomUUID", function() {
    const uuid = crypto.randomUUID();

    Assert(/^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/.test(uuid), uuid);
    Assert.notEqual(uuid, crypto.randomUUID());
});

test("digest", async function() {
    Assert.equal(hex(await subtle.digest("SHA-256", utf8("abc"))),
                 "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    Assert.equal(hex(await subtle.digest("sha-384", utf8("abc"))),
                 "cb00753f45a35e8bb5a03d699ac65007272c32ab0eded1631a8b605a43ff5bed8086072ba1e7cc2358baeca134c825a7");
    Assert.equal(hex(await subtle.digest({ name: "SHA-512" }, new ArrayBuffer(0))),
                 "cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce47d0d13c5d85f2b0ff8318d2877eec2f63b931bd47417a81a538327af927da3e");
    Assert.equal(hex(await subtle.digest("SHA-1", utf8("abc"))), "a9993e364706816aba3e25717850c26c9cd0d89d");
    Assert.equal(await errorOf(subtle.digest("MD5", utf8("abc"))), "NotSupportedError");
    Assert.equal(await errorOf(subtle.digest("SHA-256", "abc")), "TypeError");
});

test("HMAC", async function() {
    // RFC 4231, test case 2
    const message = utf8("what do ya want for nothing?");
    const results = {
        "SHA-256": "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843",
        "SHA-384": "af45d2e376484031617f78d2b58a6b1b9c7ef464f5a01b47e42ec3736322445e8e2240ca5e69e2c78b3239ecfab21649",
        "SHA-512": "164b7a7bfcf819e2e395fbe73b56e0a387bd64222e831fd610270cd7ea2505549758bf75c05a994a6d034f65f8f0e6fdcaeab1a34d4a6b4b636e070a38bce737"
    };

    for (const hash in results) {
        const key = await subtle.importKey("raw", utf8("Jefe"), { name: "HMAC", hash }, false, ["sign", "verify"]);
        const signature = await subtle.sign("HMAC", key, message);

        Assert.equal(hex(signature), results[hash], hash);
        Assert.strictEqual(await subtle.verify("HMAC", key, signature, message), true);
        Assert.strictEqual(await subtle.verify("HMAC", key, signature, utf8("something else")), false);
    }

    // RFC 4231, test case 6 : a key longer than a block is hashed
    const long = await subtle.importKey("raw", new Uint8Array(131).fill(0xaa), { name: "HMAC", hash: "SHA-256" },
                                        false, ["sign"]);

    Assert.equal(hex(await subtle.sign("HMAC", long, utf8("Test Using Larger Than Block-Size Key - Hash Key First"))),
                 "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54");

    const generated = await subtle.generateKey({ name: "HMAC", hash: "SHA-512" }, true, ["sign"]);

    Assert.equal(JSON.stringify(generated.algorithm), '{"name":"HMAC","hash":{"name":"SHA-512"},"length":1024}');
    Assert.equal((await subtle.exportKey("raw", generated)).byteLength, 128);
    Assert.equal(await errorOf(subtle.verify("HMAC", generated, new Uint8Array(64), message)), "InvalidAccessError",
                 "A key without the usage");
});

test("PBKDF2", async function() {
    const key = await subtle.importKey("raw", utf8("password"), "PBKDF2", false, ["deriveBits", "deriveKey"]);
    const bits = (iterations, hash, length) => subtle.deriveBits({ name: "PBKDF2", salt: utf8("salt"), iterations, hash },
                                                                 key, length);

    Assert.equal(hex(await bits(1, "SHA-256", 256)), "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
    Assert.equal(hex(await bits(4096, "SHA-256", 256)), "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
    Assert.equal(hex(await bits(1, "SHA-512", 512)),
                 "867f70cf1ade02cff3752599a3a53dc4af34c7a669815ae5d513554e1c8cf252c02d470a285a0501bad999bfe943c08f050235d7d68b1da55e63f73b60a57fce");
    Assert.equal(await errorOf(bits(0, "SHA-256", 256)), "OperationError");
    Assert.equal(await errorOf(bits(1, "SHA-256", null)), "OperationError");
    Assert.equal(await errorOf(bits(1, "SHA-256", 12)), "OperationError");
    Assert.equal(await errorOf(subtle.importKey("raw", utf8("password"), "PBKDF2", true, ["deriveBits"])),
                 "SyntaxError", "Never extractable");

    // An AES key from a password
    const aes = await subtle.deriveKey({ name: "PBKDF2", salt: utf8("salt"), iterations: 1, hash: "SHA-256" }, key,
                                       { name: "AES-GCM", length: 256 }, true, ["encrypt"]);

    Assert.equal(hex(await subtle.exportKey("raw", aes)), "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
});

test("HKDF", async function() {
    // RFC 5869, A.1
    const key = await subtle.importKey("raw", unhex("0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b"), "HKDF", false,
                                       ["deriveBits"]);
    const params = { name: "HKDF", hash: "SHA-256", salt: unhex("000102030405060708090a0b0c"),
                     info: unhex("f0f1f2f3f4f5f6f7f8f9") };

    Assert.equal(hex(await subtle.deriveBits(params, key, 42 * 8)),
                 "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865");

    // A.3 : no salt, no info
    Assert.equal(hex(await subtle.deriveBits({ name: "HKDF", hash: "SHA-256", salt: new Uint8Array(0),
                                               info: new Uint8Array(0) }, key, 42 * 8)),
                 "8da4e775a563c18f715f802a063c5a31b8a11f5c5ee1879ec3454e5f3c738d2d9d201395faa4b61a96c8");
    Assert.equal(await errorOf(subtle.deriveBits(params, key, 255 * 256 + 8)), "OperationError");
    Assert.equal(await errorOf(subtle.deriveBits({ name: "HKDF", hash: "SHA-256", salt: new Uint8Array(0) }, key, 256)),
                 "TypeError", "info is required");
});

test("AES-GCM", async function() {
    // The test case 16 of the specification of GCM (McGrew & Viega) : AES-256, 96 bits of IV, additional data
    const raw = unhex("feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308");
    const iv = unhex("cafebabefacedbaddecaf888");
    const plain = unhex("d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39");
    const additionalData = unhex("feedfacedeadbeeffeedfacedeadbeefabaddad2");
    const key = await subtle.importKey("raw", raw, "AES-GCM", true, ["encrypt", "decrypt"]);
    const sealed = await subtle.encrypt({ name: "AES-GCM", iv, additionalData }, key, plain);

    Assert.equal(hex(sealed),
                 "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662" +
                 "76fc6ece0f4e1768cddf8853bb2d551b");
    Assert.equal(hex(await subtle.decrypt({ name: "AES-GCM", iv, additionalData }, key, sealed)), hex(plain));

    const changed = new Uint8Array(sealed).slice();

    changed[0] ^= 1;
    Assert.equal(await errorOf(subtle.decrypt({ name: "AES-GCM", iv, additionalData }, key, changed)), "OperationError");
    Assert.equal(await errorOf(subtle.decrypt({ name: "AES-GCM", iv }, key, sealed)), "OperationError",
                 "Without its additional data");

    // AES-128, the test case 2 of GCM (zeros) : a tag of 96 bits is the first 12 bytes of the whole one
    const zero = await subtle.importKey("raw", new Uint8Array(16), "AES-GCM", true, ["encrypt", "decrypt"]);
    const zeros = { name: "AES-GCM", iv: new Uint8Array(12) };

    Assert.equal(hex(await subtle.encrypt(zeros, zero, new Uint8Array(16))),
                 "0388dace60b6a392f328c2b971b2fe78" + "ab6e47d42cec13bdf53a67b21257bddf");
    Assert.equal(hex(await subtle.encrypt({ ...zeros, tagLength: 96 }, zero, new Uint8Array(16))),
                 "0388dace60b6a392f328c2b971b2fe78" + "ab6e47d42cec13bdf53a67b2");
    Assert.equal(JSON.stringify(zero.algorithm), '{"name":"AES-GCM","length":128}');
    Assert.equal((await subtle.exportKey("jwk", zero)).alg, "A128GCM");

    // Every size of key, IVs of any length, the other tags
    for (const [length, ivLength] of [[192, 16], [256, 1], [128, 64]]) {
        const other = await subtle.generateKey({ name: "AES-GCM", length }, false, ["encrypt", "decrypt"]);
        const params = { name: "AES-GCM", iv: crypto.getRandomValues(new Uint8Array(ivLength)), tagLength: 104 };

        Assert.equal(hex(await subtle.decrypt(params, other, await subtle.encrypt(params, other, plain))), hex(plain),
                     `${length} bits, an IV of ${ivLength} bytes`);
    }

    Assert.equal(await errorOf(subtle.encrypt({ name: "AES-GCM", iv: new Uint8Array(0) }, key, plain)), "OperationError");
    Assert.equal(await errorOf(subtle.encrypt({ name: "AES-GCM", iv, tagLength: 100 }, key, plain)), "OperationError");
    Assert.equal(await errorOf(subtle.decrypt({ name: "AES-GCM", iv }, key, new Uint8Array(15))), "OperationError");
    Assert.equal(await errorOf(subtle.generateKey({ name: "AES-GCM", length: 100 }, true, ["encrypt"])),
                 "OperationError");
    Assert.equal(await errorOf(subtle.generateKey({ name: "AES-XTS", length: 256 }, true, ["encrypt"])),
                 "NotSupportedError");
    Assert.equal(await errorOf(subtle.generateKey({ name: "AES-GCM", length: 256 }, true, ["sign"])), "SyntaxError");
    Assert.equal(await errorOf(subtle.generateKey({ name: "AES-GCM", length: 256 }, true, [])), "SyntaxError");

    const jwk = await subtle.exportKey("jwk", key);

    Assert.equal(JSON.stringify(jwk),
                 '{"kty":"oct","k":"_v_pkoZlcxxtao-UZzCDCP7_6ZKGZXMcbWqPlGcwgwg","alg":"A256GCM","key_ops":["encrypt","decrypt"],"ext":true}');

    const again = await subtle.importKey("jwk", jwk, { name: "AES-GCM" }, false, ["decrypt"]);

    Assert.equal(hex(await subtle.decrypt({ name: "AES-GCM", iv, additionalData }, again, sealed)), hex(plain));
    Assert.equal(await errorOf(subtle.exportKey("raw", again)), "InvalidAccessError", "Not extractable");
    Assert.equal(await errorOf(subtle.importKey("jwk", { ...jwk, alg: "A128GCM" }, "AES-GCM", false, ["decrypt"])),
                 "DataError");
    Assert.equal(await errorOf(subtle.importKey("jwk", { ...jwk, key_ops: ["encrypt"] }, "AES-GCM", false, ["decrypt"])),
                 "DataError");
});

test("Ed25519", async function() {
    // RFC 8032, 7.1, test 2
    const jwk = { kty: "OKP", crv: "Ed25519", d: base64url(unhex("4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb")),
                  x: base64url(unhex("3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c")) };
    const privateKey = await subtle.importKey("jwk", jwk, "Ed25519", true, ["sign"]);
    const signature = await subtle.sign("Ed25519", privateKey, unhex("72"));

    Assert.equal(hex(signature), "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da" +
                                 "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00");

    const publicKey = await subtle.importKey("raw", unhex(hex(fromBase64url(jwk.x))), { name: "ed25519" }, true,
                                             ["verify"]);

    Assert.strictEqual(await subtle.verify("Ed25519", publicKey, signature, unhex("72")), true);
    Assert.strictEqual(await subtle.verify("Ed25519", publicKey, signature, unhex("73")), false);
    Assert.strictEqual(await subtle.verify("Ed25519", publicKey, signature.slice(1), unhex("72")), false);
    Assert.equal(await errorOf(subtle.sign("Ed25519", publicKey, unhex("72"))), "InvalidAccessError");

    // The formats of RFC 8410 and of RFC 8037, and back
    const spki = await subtle.exportKey("spki", publicKey), pkcs8 = await subtle.exportKey("pkcs8", privateKey);

    Assert.equal(hex(spki), "302a300506032b6570032100" + "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c");
    Assert.equal(hex(pkcs8), "302e020100300506032b657004220420" + "4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb");

    const fromPkcs8 = await subtle.importKey("pkcs8", pkcs8, "Ed25519", true, ["sign"]);
    const exported = await subtle.exportKey("jwk", fromPkcs8);

    Assert.equal(`${exported.x} ${exported.d} ${exported.alg} ${exported.key_ops}`, `${jwk.x} ${jwk.d} Ed25519 sign`);
    Assert.equal(await errorOf(subtle.importKey("jwk", { ...jwk, x: base64url(new Uint8Array(32)) }, "Ed25519", true,
                                                ["sign"])), "DataError", "x that isn't the public key of d");
    Assert.equal(await errorOf(subtle.exportKey("raw", privateKey)), "InvalidAccessError");
    Assert.equal(await errorOf(subtle.importKey("raw", new Uint8Array(31), "Ed25519", true, ["verify"])), "DataError");
    Assert.equal(await errorOf(subtle.importKey("raw", new Uint8Array(32), "Ed25519", true, ["sign"])), "SyntaxError");

    const pair = await subtle.generateKey("Ed25519", false, ["sign", "verify"]);

    Assert.equal(`${pair.publicKey.type} ${pair.publicKey.usages} ${pair.publicKey.extractable}`, "public verify true");
    Assert.equal(`${pair.privateKey.type} ${pair.privateKey.usages} ${pair.privateKey.extractable}`, "private sign false");
    Assert.strictEqual(await subtle.verify("Ed25519", pair.publicKey,
                                           await subtle.sign("Ed25519", pair.privateKey, utf8("hello")), utf8("hello")), true);
    Assert.equal(await errorOf(subtle.generateKey("Ed25519", true, ["verify"])), "SyntaxError",
                 "A private key without a usage");
});

test("X25519", async function() {
    // RFC 7748, 6.1
    const alice = await subtle.importKey("pkcs8", unhex("302e020100300506032b656e04220420" +
                                         "77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a"), "X25519", true,
                                         ["deriveBits", "deriveKey"]);
    const bob = await subtle.importKey("raw", unhex("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f"),
                                       "X25519", true, []);
    const shared = "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742";

    Assert.equal(hex(await subtle.deriveBits({ name: "X25519", public: bob }, alice, 256)), shared);
    Assert.equal(hex(await subtle.deriveBits({ name: "X25519", public: bob }, alice, null)), shared);
    Assert.equal(hex(await subtle.deriveBits({ name: "X25519", public: bob }, alice, 12)), "4a50", "Bits, not bytes");
    Assert.equal(await errorOf(subtle.deriveBits({ name: "X25519", public: bob }, alice, 264)), "OperationError");
    Assert.equal((await subtle.exportKey("jwk", alice)).x,
                 base64url(unhex("8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a")), "Its public key");

    // A public key of a small order : the secret is zero
    const zero = await subtle.importKey("raw", new Uint8Array(32), "X25519", true, []);

    Assert.equal(await errorOf(subtle.deriveBits({ name: "X25519", public: zero }, alice, 256)), "OperationError");
    Assert.equal(await errorOf(subtle.deriveBits({ name: "X25519", public: alice }, alice, 256)), "InvalidAccessError");
    Assert.equal(await errorOf(subtle.importKey("raw", new Uint8Array(32), "X25519", true, ["deriveBits"])), "SyntaxError");

    // Both sides agree, on an AES key
    const a = await subtle.generateKey("X25519", false, ["deriveKey"]);
    const b = await subtle.generateKey({ name: "X25519" }, false, ["deriveKey"]);
    const keyA = await subtle.deriveKey({ name: "X25519", public: b.publicKey }, a.privateKey,
                                        { name: "AES-GCM", length: 256 }, true, ["encrypt"]);
    const keyB = await subtle.deriveKey({ name: "X25519", public: a.publicKey }, b.privateKey,
                                        { name: "AES-GCM", length: 256 }, true, ["encrypt"]);

    Assert.equal(hex(await subtle.exportKey("raw", keyA)), hex(await subtle.exportKey("raw", keyB)));
    Assert.equal(`${a.publicKey.usages.length} ${a.privateKey.usages}`, "0 deriveKey");
});

test("wrapKey and unwrapKey", async function() {
    const wrapping = await subtle.generateKey({ name: "AES-GCM", length: 256 }, false, ["wrapKey", "unwrapKey"]);
    const hmac = await subtle.importKey("raw", utf8("Jefe"), { name: "HMAC", hash: "SHA-256" }, true, ["sign"]);
    const iv = crypto.getRandomValues(new Uint8Array(12));

    for (const format of ["raw", "jwk"]) {
        const wrapped = await subtle.wrapKey(format, hmac, wrapping, { name: "AES-GCM", iv });
        const key = await subtle.unwrapKey(format, wrapped, wrapping, { name: "AES-GCM", iv },
                                           { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);

        Assert.equal(hex(await subtle.sign("HMAC", key, utf8("what do ya want for nothing?"))),
                     "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843", format);
    }

    Assert.equal(await errorOf(subtle.wrapKey("raw", wrapping, wrapping, { name: "AES-GCM", iv })), "InvalidAccessError",
                 "A key that isn't extractable");
});

test("CryptoKey", async function() {
    const key = await subtle.generateKey({ name: "HMAC", hash: { name: "SHA-256" }, length: 128 }, true,
                                         ["verify", "sign", "sign"]);

    Assert.equal(Object.prototype.toString.call(key), "[object CryptoKey]");
    Assert(key instanceof CryptoKey);
    Assert.strictEqual(key.algorithm, key.algorithm, "The same object each time");
    Assert.strictEqual(key.usages, key.usages);
    Assert.equal(key.usages.join(), "sign,verify", "Once each, in the order of the specification");
    Assert.equal(`${key.type} ${key.extractable} ${key.algorithm.length}`, "secret true 128");
    Assert.equal(await errorOf(subtle.sign("HMAC", {}, utf8("x"))), "TypeError");
    Assert.equal(await errorOf(subtle.generateKey({ name: "HMAC", hash: "SHA-256" }, true, ["fly"])), "TypeError");
    Assert.equal(await errorOf(subtle.generateKey({ name: "RSA-PSS" }, true, ["sign"])), "TypeError",
                 "Without modulusLength");
    Assert.equal(await errorOf(subtle.generateKey({ name: "Ed448" }, true, ["sign"])), "NotSupportedError");
    Assert.equal(await errorOf(subtle.importKey("pem", new Uint8Array(4), "HKDF", false, ["deriveBits"])), "TypeError");

    // A DOMException where the DOM has the class (the frontend), an Error of the same name and code otherwise
    const error = await subtle.digest("SHA-3", utf8("x")).then(() => null, (e) => e);

    Assert.equal(`${error.name} ${error.code}`, "NotSupportedError 9");

    if (typeof DOMException != "undefined") {
        Assert(error instanceof DOMException);
    }
});

// SHA-1 for HMAC (RFC 2202) and PBKDF2 (RFC 6070)
test("SHA-1", async function() {
    const key = await subtle.importKey("raw", utf8("Jefe"), { name: "HMAC", hash: "SHA-1" }, true, ["sign"]);

    Assert.equal(hex(await subtle.sign("HMAC", key, utf8("what do ya want for nothing?"))),
                 "effcdf6ae5eb2fa2d27416d5f184df9c259a7c79");
    Assert.equal((await subtle.exportKey("jwk", key)).alg, "HS1");

    const password = await subtle.importKey("raw", utf8("password"), "PBKDF2", false, ["deriveBits"]);

    for (const [iterations, expected] of [[1, "0c60c80f961f0e71f3a9b524af6012062fe037a6"],
                                          [2, "ea6c014dc72d6f8ccd1ed92ace1d41f0d8de8957"]]) {
        Assert.equal(hex(await subtle.deriveBits({ name: "PBKDF2", salt: utf8("salt"), iterations, hash: "SHA-1" },
                                                 password, 160)), expected);
    }
});

test("AES-CBC", async function() {
    // SP 800-38A, F.2.1, and the block of the padding of PKCS #7 (pyca)
    const key = await subtle.importKey("raw", unhex("2b7e151628aed2a6abf7158809cf4f3c"), "AES-CBC", true,
                                       ["encrypt", "decrypt"]);
    const iv = unhex("000102030405060708090a0b0c0d0e0f");
    const sealed = await subtle.encrypt({ name: "AES-CBC", iv }, key, unhex("6bc1bee22e409f96e93d7e117393172a"));

    Assert.equal(hex(sealed), vectors.cbcPadded);
    Assert.equal(hex(sealed).slice(0, 32), "7649abac8119b246cee98e9b12e9197d");
    Assert.equal(hex(await subtle.decrypt({ name: "AES-CBC", iv }, key, sealed)), "6bc1bee22e409f96e93d7e117393172a");
    // Its first block alone ends with 0x2a once decrypted, which isn't a padding
    Assert.equal(await errorOf(subtle.decrypt({ name: "AES-CBC", iv }, key, sealed.slice(0, 16))), "OperationError");
    Assert.equal(await errorOf(subtle.encrypt({ name: "AES-CBC", iv: new Uint8Array(12) }, key, sealed)), "OperationError");
    Assert.equal((await subtle.exportKey("jwk", key)).alg, "A128CBC");
});

test("AES-CTR", async function() {
    // SP 800-38A, F.5.1
    const key = await subtle.importKey("raw", unhex("2b7e151628aed2a6abf7158809cf4f3c"), "AES-CTR", false,
                                       ["encrypt", "decrypt"]);
    const counter = unhex("f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff");
    const plain = unhex("6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51");
    const expected = "874d6191b620e3261bef6864990db6ce9806f66b7970fdff8617187bb9fffdff";

    Assert.equal(hex(await subtle.encrypt({ name: "AES-CTR", counter, length: 128 }, key, plain)), expected);
    Assert.equal(hex(await subtle.encrypt({ name: "AES-CTR", counter, length: 64 }, key, plain)), expected);
    Assert.equal(hex(await subtle.decrypt({ name: "AES-CTR", counter, length: 128 }, key, unhex(expected))), hex(plain));

    // The |length| bits on the right go back to zero, the ones on their left don't change
    const zeros = new Uint8Array(32);
    const wrapped = await subtle.encrypt({ name: "AES-CTR", counter, length: 8 }, key, zeros);
    const restart = counter.slice();

    restart[15] = 0;
    Assert.equal(hex(wrapped.slice(16)),
                 hex(await subtle.encrypt({ name: "AES-CTR", counter: restart, length: 8 }, key, new Uint8Array(16))));
    Assert.notEqual(hex(wrapped.slice(16)),
                    hex((await subtle.encrypt({ name: "AES-CTR", counter, length: 128 }, key, zeros)).slice(16)));
    Assert.equal(await errorOf(subtle.encrypt({ name: "AES-CTR", counter, length: 1 }, key, new Uint8Array(48))),
                 "OperationError", "More blocks than the counter counts");
    Assert.equal(await errorOf(subtle.encrypt({ name: "AES-CTR", counter, length: 0 }, key, zeros)), "OperationError");
});

test("AES-KW", async function() {
    // RFC 3394, 4.1
    const kek = await subtle.importKey("raw", unhex("000102030405060708090a0b0c0d0e0f"), "AES-KW", false,
                                       ["wrapKey", "unwrapKey"]);
    const key = await subtle.importKey("raw", unhex("00112233445566778899aabbccddeeff"), "AES-GCM", true, ["encrypt"]);
    const wrapped = await subtle.wrapKey("raw", key, kek, "AES-KW");

    Assert.equal(hex(wrapped), "1fa68b0a8112b447aef34bd8fb5a7b829d3e862371d2cfe5");

    const unwrapped = await subtle.unwrapKey("raw", wrapped, kek, "AES-KW", "AES-GCM", true, ["encrypt"]);

    Assert.equal(hex(await subtle.exportKey("raw", unwrapped)), "00112233445566778899aabbccddeeff");

    const changed = new Uint8Array(wrapped).slice();

    changed[3] ^= 1;
    Assert.equal(await errorOf(subtle.unwrapKey("raw", changed, kek, "AES-KW", "AES-GCM", true, ["encrypt"])),
                 "OperationError");
    Assert.equal(await errorOf(subtle.encrypt("AES-KW", kek, new Uint8Array(16))), "NotSupportedError", "It only wraps");
    Assert.equal(await errorOf(subtle.generateKey({ name: "AES-KW", length: 256 }, true, ["encrypt"])), "SyntaxError");
});

// RSA and the curves of NIST : what pyca made (crypto-vectors.json, crypto-vectors.py), both ways
test("RSASSA-PKCS1-v1_5", async function() {
    const v = vectors.rsa, algorithm = { name: "RSASSA-PKCS1-v1_5", hash: "SHA-256" };
    const privateKey = await subtle.importKey("pkcs8", fromB64(v.pkcs8), algorithm, true, ["sign"]);
    const publicKey = await subtle.importKey("spki", fromB64(v.spki), algorithm, true, ["verify"]);

    Assert.equal(hex(await subtle.sign("RSASSA-PKCS1-v1_5", privateKey, utf8("hello"))), v.pkcs1Sha256, "As pyca signs");
    Assert.strictEqual(await subtle.verify("RSASSA-PKCS1-v1_5", publicKey, unhex(v.pkcs1Sha256), utf8("hello")), true);
    Assert.strictEqual(await subtle.verify("RSASSA-PKCS1-v1_5", publicKey, unhex(v.pkcs1Sha256), utf8("hellO")), false);
    Assert.equal(JSON.stringify({ ...publicKey.algorithm, publicExponent: hex(publicKey.algorithm.publicExponent) }),
                 '{"name":"RSASSA-PKCS1-v1_5","modulusLength":1024,"publicExponent":"010001","hash":{"name":"SHA-256"}}');
    Assert.equal(toB64(await subtle.exportKey("spki", publicKey)), v.spki);

    const jwk = await subtle.exportKey("jwk", privateKey);

    for (const member of ["n", "e", "d", "p", "q", "dp", "dq", "qi"]) {
        Assert.equal(jwk[member], v.jwk[member], member);
    }

    Assert.equal(`${jwk.kty} ${jwk.alg} ${jwk.key_ops} ${jwk.ext}`, "RSA RS256 sign true");

    const fromJwk = await subtle.importKey("jwk", v.jwk, algorithm, false, ["sign"]);

    Assert.equal(hex(await subtle.sign("RSASSA-PKCS1-v1_5", fromJwk, utf8("hello"))), v.pkcs1Sha256);
    Assert.equal(await errorOf(subtle.importKey("jwk", { ...v.jwk, alg: "RS384" }, algorithm, false, ["sign"])),
                 "DataError");
    Assert.equal(await errorOf(subtle.importKey("jwk", { ...v.jwk, dp: undefined }, algorithm, false, ["sign"])),
                 "DataError", "Without all its parts");
    Assert.equal(await errorOf(subtle.importKey("jwk", { ...v.jwk, q: v.jwk.p }, algorithm, false, ["sign"])),
                 "DataError", "Parts that don't agree");
    Assert.equal(await errorOf(subtle.importKey("spki", fromB64(v.spki), algorithm, true, ["sign"])), "SyntaxError");
    Assert.equal(await errorOf(subtle.importKey("pkcs8", fromB64(vectors.ec["P-256"].pkcs8), algorithm, true, ["sign"])),
                 "DataError", "A key of a curve");
    Assert.equal(await errorOf(subtle.importKey("raw", fromB64(v.spki), algorithm, true, ["verify"])), "NotSupportedError");
    Assert.equal(await errorOf(subtle.sign("RSASSA-PKCS1-v1_5", publicKey, utf8("hello"))), "InvalidAccessError");
});

test("RSA-PSS", async function() {
    const v = vectors.rsa, algorithm = { name: "RSA-PSS", hash: "SHA-256" };
    const publicKey = await subtle.importKey("spki", fromB64(v.spki), algorithm, false, ["verify"]);
    const privateKey = await subtle.importKey("pkcs8", fromB64(v.pkcs8), algorithm, false, ["sign"]);
    const pss = (saltLength) => ({ name: "RSA-PSS", saltLength });

    Assert.strictEqual(await subtle.verify(pss(32), publicKey, unhex(v.pssSha256Salt32), utf8("hello")), true, "As pyca");
    Assert.strictEqual(await subtle.verify(pss(20), publicKey, unhex(v.pssSha256Salt32), utf8("hello")), false);

    const signature = await subtle.sign(pss(32), privateKey, utf8("hello"));

    Assert.notEqual(hex(signature), v.pssSha256Salt32, "Random");
    Assert.strictEqual(await subtle.verify(pss(32), publicKey, signature, utf8("hello")), true);
    Assert.equal(await errorOf(subtle.sign(pss(200), privateKey, utf8("hello"))), "OperationError", "A salt too long");
    Assert.equal(await errorOf(subtle.verify("RSA-PSS", publicKey, signature, utf8("hello"))), "TypeError");
});

test("RSA-OAEP", async function() {
    const v = vectors.rsa;
    const privateKey = await subtle.importKey("pkcs8", fromB64(v.pkcs8), { name: "RSA-OAEP", hash: "SHA-256" }, false,
                                              ["decrypt", "unwrapKey"]);

    Assert.equal(new TextDecoder().decode(await subtle.decrypt({ name: "RSA-OAEP", label: utf8("label") }, privateKey,
                                                               unhex(v.oaepSha256Label))), "hello", "As pyca encrypts");
    Assert.equal(await errorOf(subtle.decrypt("RSA-OAEP", privateKey, unhex(v.oaepSha256Label))), "OperationError",
                 "Without its label");

    const sha1 = await subtle.importKey("jwk", v.jwk, { name: "RSA-OAEP", hash: "SHA-1" }, false, ["decrypt"]);

    Assert.equal(new TextDecoder().decode(await subtle.decrypt("RSA-OAEP", sha1, unhex(v.oaepSha1))), "hello");

    // A pair : the public key encrypts and wraps, the private one decrypts and unwraps
    const pair = await subtle.generateKey({ name: "RSA-OAEP", modulusLength: 1024, publicExponent: new Uint8Array([1, 0, 1]),
                                            hash: "SHA-256" }, true, ["encrypt", "decrypt", "wrapKey", "unwrapKey"]);
    const aes = await subtle.generateKey({ name: "AES-GCM", length: 128 }, true, ["encrypt"]);
    const back = await subtle.unwrapKey("raw", await subtle.wrapKey("raw", aes, pair.publicKey, "RSA-OAEP"),
                                        pair.privateKey, "RSA-OAEP", "AES-GCM", true, ["encrypt"]);

    Assert.equal(`${pair.publicKey.usages} | ${pair.privateKey.usages}`, "encrypt,wrapKey | decrypt,unwrapKey");
    Assert.equal(hex(await subtle.exportKey("raw", back)), hex(await subtle.exportKey("raw", aes)));
    Assert.equal(await errorOf(subtle.generateKey({ name: "RSA-OAEP", modulusLength: 1024,
                                                    publicExponent: new Uint8Array([7]), hash: "SHA-256" }, true,
                                                  ["encrypt"])), "OperationError");
});

test("ECDSA", async function() {
    for (const [curve, hash, size] of [["P-256", "SHA-256", 32], ["P-384", "SHA-384", 48], ["P-521", "SHA-512", 66]]) {
        const v = vectors.ec[curve], algorithm = { name: "ECDSA", namedCurve: curve }, params = { name: "ECDSA", hash };
        const publicKey = await subtle.importKey("raw", unhex(v.raw), algorithm, true, ["verify"]);
        const privateKey = await subtle.importKey("pkcs8", fromB64(v.pkcs8), algorithm, true, ["sign"]);

        Assert.strictEqual(await subtle.verify(params, publicKey, unhex(v.signature), utf8("hello")), true,
                           `${curve} : as pyca signs`);
        Assert.strictEqual(await subtle.verify(params, publicKey, unhex(v.signature), utf8("hellO")), false);
        Assert.strictEqual(await subtle.verify(params, publicKey, unhex(v.signature).slice(1), utf8("hello")), false);

        const signature = await subtle.sign(params, privateKey, utf8("hello"));

        Assert.equal(signature.byteLength, 2 * size, "r and s, of the size of a coordinate");
        Assert.strictEqual(await subtle.verify(params, publicKey, signature, utf8("hello")), true);

        // A compressed point, and the formats as pyca writes them
        const compressed = await subtle.importKey("raw", unhex(v.compressed), algorithm, true, ["verify"]);
        const jwk = await subtle.exportKey("jwk", privateKey);

        Assert.equal(hex(await subtle.exportKey("raw", compressed)), v.raw, "Exported uncompressed");
        Assert.equal(toB64(await subtle.exportKey("spki", publicKey)), v.spki);
        Assert.equal(`${jwk.kty} ${jwk.crv} ${jwk.x == v.jwk.x} ${jwk.y == v.jwk.y} ${jwk.d == v.jwk.d}`,
                     `EC ${curve} true true true`);

        const fromJwk = await subtle.importKey("jwk", v.jwk, algorithm, false, ["sign"]);

        Assert.strictEqual(await subtle.verify(params, publicKey, await subtle.sign(params, fromJwk, utf8("x")), utf8("x")),
                           true);
    }

    const v = vectors.ec["P-256"], p256 = { name: "ECDSA", namedCurve: "P-256" };
    const off = unhex(v.raw);

    off[64] ^= 1;
    Assert.equal(await errorOf(subtle.importKey("raw", off, p256, true, ["verify"])), "DataError", "A point off the curve");
    Assert.equal(await errorOf(subtle.importKey("spki", fromB64(v.spki), { name: "ECDSA", namedCurve: "P-384" }, true,
                                                ["verify"])), "DataError", "Another curve");
    Assert.equal(await errorOf(subtle.importKey("jwk", { ...v.jwk, alg: "ES384" }, p256, true, ["sign"])), "DataError");
    Assert.equal(await errorOf(subtle.generateKey({ name: "ECDSA", namedCurve: "P-192" }, true, ["sign"])),
                 "NotSupportedError");

    const pair = await subtle.generateKey({ name: "ECDSA", namedCurve: "P-384" }, false, ["sign", "verify"]);

    Assert.equal(`${pair.privateKey.algorithm.namedCurve} ${pair.publicKey.usages} ${pair.privateKey.usages}`,
                 "P-384 verify sign");
});

test("ECDH", async function() {
    for (const curve of ["P-256", "P-384", "P-521"]) {
        const v = vectors.ec[curve], algorithm = { name: "ECDH", namedCurve: curve };
        const mine = await subtle.importKey("pkcs8", fromB64(v.pkcs8), algorithm, false, ["deriveBits"]);
        const theirs = await subtle.importKey("raw", unhex(v.otherPublic), algorithm, true, []);

        Assert.equal(hex(await subtle.deriveBits({ name: "ECDH", public: theirs }, mine, null)), v.shared, `${curve} : as pyca`);
    }

    const a = await subtle.generateKey({ name: "ECDH", namedCurve: "P-256" }, false, ["deriveKey", "deriveBits"]);
    const b = await subtle.generateKey({ name: "ECDH", namedCurve: "P-256" }, false, ["deriveKey"]);
    const keyA = await subtle.deriveKey({ name: "ECDH", public: b.publicKey }, a.privateKey, { name: "AES-CBC", length: 256 },
                                        true, ["encrypt"]);
    const keyB = await subtle.deriveKey({ name: "ECDH", public: a.publicKey }, b.privateKey, { name: "AES-CBC", length: 256 },
                                        true, ["encrypt"]);
    const other = await subtle.generateKey({ name: "ECDH", namedCurve: "P-384" }, false, ["deriveBits"]);

    Assert.equal(hex(await subtle.exportKey("raw", keyA)), hex(await subtle.exportKey("raw", keyB)));
    Assert.equal(await errorOf(subtle.deriveBits({ name: "ECDH", public: other.publicKey }, a.privateKey, 128)),
                 "InvalidAccessError", "A key of another curve");
});

/*
    The bytes of a key are the native's : JavaScript that changes the built-in classes reaches what the script keeps of
    a key, but can't read one that isn't extractable, nor use one for what it doesn't allow
*/
test("keys out of reach", async function() {
    const key = await subtle.generateKey({ name: "AES-GCM", length: 256 }, false, ["decrypt"]);
    const get = WeakMap.prototype.get, includes = Array.prototype.includes;
    let slots = null;

    WeakMap.prototype.get = function(k) {
        const value = get.call(this, k);

        if (k === key) {
            slots = value;
        }

        return value;
    };

    try {
        key.type;
    } finally {
        WeakMap.prototype.get = get;
    }

    Assert(slots !== null, "What the script keeps was reached");
    Assert.equal(Object.getOwnPropertyNames(slots.handle).length, 0, "The native key shows nothing");

    slots.extractable = true;
    Assert.equal(await errorOf(subtle.exportKey("raw", key)), "OperationError", "Made extractable : the native refuses");

    let encrypted;

    Array.prototype.includes = () => true;

    try {
        encrypted = errorOf(subtle.encrypt({ name: "AES-GCM", iv: new Uint8Array(12) }, key, new Uint8Array(4)));
    } finally {
        Array.prototype.includes = includes;
    }

    Assert.equal(await encrypted, "OperationError", "A usage it hasn't : the native refuses");
});

Tests.registerAsync("Crypto.in a Thread", function(next) {
    const thread = new Thread(function() {
        const bytes = crypto.getRandomValues(new Uint8Array(8));

        return [typeof crypto.subtle.digest, bytes.length, crypto.randomUUID().length].join(" ");
    });

    thread.oncomplete = function(e) {
        Assert.equal(e.data, "function 8 36");
        next();
    };

    thread.start();
}, 2000);

// Keys made and used in a Thread (its own natives, its own class of keys)
Tests.registerAsync("Crypto.keys in a Thread", function(next) {
    const thread = new Thread(function() {
        const subtle = crypto.subtle, message = new Uint8Array([1, 2, 3]), params = { name: "ECDSA", hash: "SHA-256" };

        subtle.generateKey({ name: "ECDSA", namedCurve: "P-256" }, false, ["sign", "verify"])
            .then((pair) => subtle.sign(params, pair.privateKey, message)
                .then((signature) => subtle.verify(params, pair.publicKey, signature, message)))
            .then((valid) => this.send(`verified ${valid}`), (e) => this.send(`${e.name} ${e.message}`));
    });

    thread.onmessage = function(e) {
        Assert.equal(e.data, "verified true");
        next();
    };

    thread.start();
}, 5000);

function base64url(bytes) {
    return btoa(String.fromCharCode(...bytes)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
}

function fromBase64url(text) {
    return Uint8Array.from(atob(text.replace(/-/g, "+").replace(/_/g, "/")), (c) => c.charCodeAt(0));
}
