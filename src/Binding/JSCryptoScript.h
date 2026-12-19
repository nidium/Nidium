/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jscryptoscript_h__
#define binding_jscryptoscript_h__

/*
    The classes of Web Crypto (JSCrypto.cpp has the cryptography) : the body of
    a function that returns the function to call with the natives, the global
    object as |this|. Kept here, and not in src/Embed, because the server and
    the threads have them too.

    What the specification says of the algorithms nidium has, on OpenSSL :
    SHA-1, SHA-256, SHA-384, SHA-512, HMAC, AES-GCM, AES-CBC, AES-CTR, AES-KW,
    RSASSA-PKCS1-v1_5, RSA-PSS, RSA-OAEP, ECDSA and ECDH (P-256, P-384, P-521),
    Ed25519, X25519, PBKDF2, HKDF. Ed448 and X448 are a NotSupportedError.

    The bytes of a key are the native's (a JSCryptoKey, its handle), which
    checks what it's used for itself : what this script does is what the
    specification says, and the errors it says.
*/
static const char g_CryptoScript[] = R"NIDIUMJS(
return function(native) {
"use strict";

const global = this;

// {{{ Errors, arguments
// The codes of the legacy names (a DOMException without the DOM has them too)
const CODES = { SyntaxError: 12, NotSupportedError: 9, InvalidAccessError: 15, TypeMismatchError: 17,
                QuotaExceededError: 22 };

// A DOMException : the class of the DOM when there is one (the frontend), an Error of the same name otherwise
function domError(name, message) {
    const DOMException = global.DOMException;

    if (typeof DOMException == "function") {
        return new DOMException(message, name);
    }

    const error = new Error(message);

    Object.defineProperty(error, "name", { value: name, writable: true, configurable: true });
    Object.defineProperty(error, "code", { value: CODES[name] || 0, configurable: true });

    return error;
}

function fail(name, message) {
    throw domError(name, message);
}

function need(count, min, what) {
    if (count < min) {
        throw new TypeError(`${what} : ${min} argument${min > 1 ? "s" : ""} required, but only ${count} given`);
    }
}

const isShared = (buffer) => typeof SharedArrayBuffer == "function" && buffer instanceof SharedArrayBuffer;

// A copy of the bytes of a BufferSource, in a Uint8Array : what the application changes after doesn't count
function bytesOf(value, what) {
    if (ArrayBuffer.isView(value) && !isShared(value.buffer)) {
        return new Uint8Array(value.buffer, value.byteOffset, value.byteLength).slice();
    }

    if (value instanceof ArrayBuffer) {
        return new Uint8Array(value).slice();
    }

    throw new TypeError(`${what} isn't an ArrayBuffer nor a view of one`);
}

const bufferOf = (bytes) => bytes.buffer.byteLength == bytes.byteLength && bytes.byteOffset == 0
                            ? bytes.buffer : bytes.slice().buffer;

// An integer of WebIDL with [EnforceRange]
function integer(value, what, max) {
    const number = Number(value);

    if (!Number.isFinite(number)) {
        throw new TypeError(`${what} isn't a finite number`);
    }

    const whole = Math.trunc(number);

    if (whole < 0 || whole > max) {
        throw new TypeError(`${what} is out of range`);
    }

    return whole;
}

function bitsToBytes(bytes, bits) {
    const out = bytes.slice(0, Math.ceil(bits / 8));

    if (bits % 8) {
        out[out.length - 1] &= 0xFF << (8 - bits % 8);
    }

    return out;
}

// Base 64 of URLs, without padding (JWK)
const B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

function base64url(bytes) {
    let out = "";

    for (let i = 0; i < bytes.length; i += 3) {
        const n = (bytes[i] << 16) | ((bytes[i + 1] || 0) << 8) | (bytes[i + 2] || 0);

        out += B64[(n >> 18) & 63] + B64[(n >> 12) & 63];

        if (i + 1 < bytes.length) out += B64[(n >> 6) & 63];
        if (i + 2 < bytes.length) out += B64[n & 63];
    }

    return out;
}

function fromBase64url(text, what) {
    if (typeof text != "string" || !/^[A-Za-z0-9_-]*$/.test(text) || text.length % 4 == 1) {
        fail("DataError", `${what} isn't base64url`);
    }

    const out = new Uint8Array(Math.floor(text.length * 3 / 4));
    let bits = 0, count = 0, at = 0;

    for (const c of text) {
        bits = (bits << 6) | B64.indexOf(c);
        count += 6;

        if (count >= 8) {
            count -= 8;
            out[at++] = (bits >> count) & 0xFF;
        }
    }

    return out;
}

// }}}

// {{{ Algorithms
const HASHES = { "SHA-1": 3, "SHA-256": 0, "SHA-384": 1, "SHA-512": 2 };
const HASH_BYTES = { "SHA-1": 20, "SHA-256": 32, "SHA-384": 48, "SHA-512": 64 };
// The size of the blocks of a hash, the length of an HMAC key by default
const HASH_BLOCK_BITS = { "SHA-1": 512, "SHA-256": 512, "SHA-384": 1024, "SHA-512": 1024 };

const AES = ["AES-GCM", "AES-CBC", "AES-CTR", "AES-KW"];
const RSA = ["RSASSA-PKCS1-v1_5", "RSA-PSS", "RSA-OAEP"];
const EC = ["ECDSA", "ECDH"];
const OKP = ["Ed25519", "X25519"];
const CURVES = ["P-256", "P-384", "P-521"];

// What each operation takes. The names of the specification nidium has none of are known, to say so
const SUPPORTED = {
    digest: ["SHA-1", "SHA-256", "SHA-384", "SHA-512"],
    encrypt: ["AES-GCM", "AES-CBC", "AES-CTR", "RSA-OAEP"],
    decrypt: ["AES-GCM", "AES-CBC", "AES-CTR", "RSA-OAEP"],
    sign: ["HMAC", "Ed25519", "RSASSA-PKCS1-v1_5", "RSA-PSS", "ECDSA"],
    verify: ["HMAC", "Ed25519", "RSASSA-PKCS1-v1_5", "RSA-PSS", "ECDSA"],
    generateKey: [...AES, "HMAC", ...OKP, ...RSA, ...EC],
    importKey: [...AES, "HMAC", ...OKP, ...RSA, ...EC, "PBKDF2", "HKDF"],
    deriveBits: ["PBKDF2", "HKDF", "X25519", "ECDH"],
    "get key length": [...AES, "HMAC", "PBKDF2", "HKDF"],
    wrapKey: ["AES-KW"],
    unwrapKey: ["AES-KW"]
};
const NAMES = [...new Set([...Object.values(SUPPORTED).flat(), "Ed448", "X448"])];

const USAGES = ["encrypt", "decrypt", "sign", "verify", "deriveKey", "deriveBits", "wrapKey", "unwrapKey"];
// What the keys of an algorithm may be used for : [public, private] for the pairs
const KEY_USAGES = {
    "AES-GCM": ["encrypt", "decrypt", "wrapKey", "unwrapKey"], "AES-CBC": ["encrypt", "decrypt", "wrapKey", "unwrapKey"],
    "AES-CTR": ["encrypt", "decrypt", "wrapKey", "unwrapKey"], "AES-KW": ["wrapKey", "unwrapKey"],
    HMAC: ["sign", "verify"], PBKDF2: ["deriveKey", "deriveBits"], HKDF: ["deriveKey", "deriveBits"]
};
const PAIR_USAGES = {
    Ed25519: [["verify"], ["sign"]], ECDSA: [["verify"], ["sign"]], "RSASSA-PKCS1-v1_5": [["verify"], ["sign"]],
    "RSA-PSS": [["verify"], ["sign"]], "RSA-OAEP": [["encrypt", "wrapKey"], ["decrypt", "unwrapKey"]],
    X25519: [[], ["deriveKey", "deriveBits"]], ECDH: [[], ["deriveKey", "deriveBits"]]
};
const allUsages = (name) => KEY_USAGES[name] || [...PAIR_USAGES[name][0], ...PAIR_USAGES[name][1]];

// A sequence of KeyUsage, in the order of the specification, each once
function usagesOf(list) {
    if (list === null || typeof list != "object" || typeof list[Symbol.iterator] != "function") {
        throw new TypeError("keyUsages isn't a sequence");
    }

    const seen = new Set();

    for (const one of list) {
        const usage = `${one}`;

        if (!USAGES.includes(usage)) {
            throw new TypeError(`"${usage}" isn't a usage of a key`);
        }

        seen.add(usage);
    }

    return USAGES.filter((usage) => seen.has(usage));
}

function onlyUsages(usages, allowed) {
    for (const usage of usages) {
        if (!allowed.includes(usage)) {
            fail("SyntaxError", `A key of this kind can't be used to ${usage}`);
        }
    }
}

const intersection = (usages, allowed) => usages.filter((usage) => allowed.includes(usage));

function required(dict, member, what) {
    const value = dict[member];

    if (value === undefined) {
        throw new TypeError(`${what} : ${member} is required`);
    }

    return value;
}

/*
    "Normalizing an algorithm" : the dictionary of an operation, from a name or an object that has one.
    The parameters are converted as WebIDL does, buffers copied.
*/
function normalize(op, algorithm) {
    let dict;

    if (typeof algorithm == "string") {
        dict = { name: algorithm };
    } else if (algorithm !== null && (typeof algorithm == "object" || typeof algorithm == "function")) {
        dict = algorithm;
    } else {
        throw new TypeError("An algorithm is a name or an object with one");
    }

    const name = `${required(dict, "name", "Algorithm")}`;
    const known = NAMES.find((one) => one.toLowerCase() == name.toLowerCase());

    if (known === undefined) {
        fail("NotSupportedError", `Unknown algorithm "${name}"`);
    }

    if (!SUPPORTED[op].includes(known)) {
        fail("NotSupportedError", `${known} can't be used for ${op}`);
    }

    const out = { name: known };
    const what = `${known} (${op})`;
    const kind = AES.includes(known) ? "AES" : RSA.includes(known) ? "RSA" : known;

    switch (`${kind} ${op}`) {
        case "AES encrypt":
        case "AES decrypt":
            if (known == "AES-GCM") {
                out.iv = bytesOf(required(dict, "iv", what), "iv");
                out.additionalData = dict.additionalData === undefined ? new Uint8Array(0)
                                     : bytesOf(dict.additionalData, "additionalData");
                out.tagLength = dict.tagLength === undefined ? 128 : integer(dict.tagLength, "tagLength", 255);
            } else if (known == "AES-CBC") {
                out.iv = bytesOf(required(dict, "iv", what), "iv");
            } else {
                out.counter = bytesOf(required(dict, "counter", what), "counter");
                out.length = integer(required(dict, "length", what), "length", 255);
            }
            break;
        case "AES generateKey":
        case "AES get key length":
            out.length = integer(required(dict, "length", what), "length", 65535);
            break;
        case "HMAC generateKey":
        case "HMAC importKey":
        case "HMAC get key length":
            out.hash = normalize("digest", required(dict, "hash", what));
            out.length = dict.length === undefined ? undefined : integer(dict.length, "length", 0xFFFFFFFF);
            break;
        case "RSA generateKey": {
            out.modulusLength = integer(required(dict, "modulusLength", what), "modulusLength", 0xFFFFFFFF);

            const exponent = required(dict, "publicExponent", what);

            if (!(exponent instanceof Uint8Array)) {
                throw new TypeError("publicExponent is a Uint8Array");
            }

            out.publicExponent = exponent.slice();
            out.hash = normalize("digest", required(dict, "hash", what));
            break;
        }
        case "RSA importKey":
            out.hash = normalize("digest", required(dict, "hash", what));
            break;
        case "RSA sign":
        case "RSA verify":
            if (known == "RSA-PSS") {
                out.saltLength = integer(required(dict, "saltLength", what), "saltLength", 0xFFFFFFFF);
            }
            break;
        case "RSA encrypt":
        case "RSA decrypt":
            out.label = dict.label === undefined ? new Uint8Array(0) : bytesOf(dict.label, "label");
            break;
        case "ECDSA generateKey":
        case "ECDSA importKey":
        case "ECDH generateKey":
        case "ECDH importKey":
            out.namedCurve = `${required(dict, "namedCurve", what)}`;
            break;
        case "ECDSA sign":
        case "ECDSA verify":
            out.hash = normalize("digest", required(dict, "hash", what));
            break;
        case "PBKDF2 deriveBits":
            out.salt = bytesOf(required(dict, "salt", what), "salt");
            out.iterations = integer(required(dict, "iterations", what), "iterations", 0xFFFFFFFF);
            out.hash = normalize("digest", required(dict, "hash", what));
            break;
        case "HKDF deriveBits":
            out.hash = normalize("digest", required(dict, "hash", what));
            out.salt = bytesOf(required(dict, "salt", what), "salt");
            out.info = bytesOf(required(dict, "info", what), "info");
            break;
        case "X25519 deriveBits":
        case "ECDH deriveBits": {
            const key = required(dict, "public", what);

            if (!keys.has(key)) {
                throw new TypeError("public isn't a CryptoKey");
            }

            out.public = key;
            break;
        }
    }

    return out;
}

function aesLength(bits) {
    if (bits != 128 && bits != 192 && bits != 256) {
        fail("OperationError", "An AES key has 128, 192 or 256 bits");
    }
}

function hmacLength(algorithm) {
    if (algorithm.length === undefined) {
        return HASH_BLOCK_BITS[algorithm.hash.name];
    }

    if (algorithm.length == 0) {
        fail("OperationError", "An HMAC key has a length");
    }

    return algorithm.length;
}

// "Get key length" : what deriveKey() derives for a key of this algorithm, null when it's anything
function keyLength(algorithm) {
    if (AES.includes(algorithm.name)) {
        aesLength(algorithm.length);
        return algorithm.length;
    }

    return algorithm.name == "HMAC" ? hmacLength(algorithm) : null;
}

function checkCurve(curve) {
    if (!CURVES.includes(curve)) {
        fail("NotSupportedError", `The curves are ${CURVES.join(", ")}`);
    }
}

// What a native refuses (it throws) : an error of the specification, OperationError unless said
function operation(fn, name = "OperationError") {
    try {
        return fn();
    } catch (e) {
        fail(name, e && e.message ? e.message : "The operation failed");
    }
}
// }}}

// {{{ CryptoKey
/*
    What a key is : { type, extractable, algorithm, usages, handle }. |handle| is the native key (JSCrypto.cpp), which
    has the bytes, and checks its algorithm, its type, its usages and whether it's extractable itself : what is here
    is what the specification says to the application, and the errors it says.
*/
const keys = new WeakMap();
const s_Make = Symbol("make");

function slotsOf(key) {
    const slots = keys.get(key);

    if (slots === undefined) {
        throw new TypeError("Not a CryptoKey");
    }

    return slots;
}

class CryptoKey {
    constructor(token) {
        if (token !== s_Make) {
            throw new TypeError("Illegal constructor");
        }
    }

    get type() {
        return slotsOf(this).type;
    }

    get extractable() {
        return slotsOf(this).extractable;
    }

    // The same object each time, as the specification caches it
    get algorithm() {
        const slots = slotsOf(this);

        if (slots.algorithmView === undefined) {
            const view = { ...slots.algorithm };

            if (view.hash !== undefined) {
                view.hash = { name: view.hash.name };
            }

            if (view.publicExponent !== undefined) {
                view.publicExponent = view.publicExponent.slice();
            }

            slots.algorithmView = view;
        }

        return slots.algorithmView;
    }

    get usages() {
        const slots = slotsOf(this);

        if (slots.usagesView === undefined) {
            slots.usagesView = [...slots.usages];
        }

        return slots.usagesView;
    }
}

function makeKey(type, extractable, algorithm, usages, handle) {
    const key = new CryptoKey(s_Make);

    keys.set(key, { type, extractable: Boolean(extractable), algorithm, usages, handle });

    return key;
}

function checkKey(key, name, usage) {
    const slots = slotsOf(key);

    if (slots.algorithm.name != name) {
        fail("InvalidAccessError", `The key is one of ${slots.algorithm.name}, not of ${name}`);
    }

    if (usage !== null && !slots.usages.includes(usage)) {
        fail("InvalidAccessError", `The key can't be used to ${usage}`);
    }

    return slots;
}

const hashOf = (algorithm) => algorithm.hash ? HASHES[algorithm.hash.name] : -1;
// }}}

// {{{ The operations
// encrypt() and decrypt(), also for wrapKey() and unwrapKey() : |usage| is the one the key is checked for
function encrypt(params, slots, data, usage) {
    switch (params.name) {
        case "AES-GCM":
            checkGcm(params);
            return new Uint8Array(operation(() => native.aesGcm(slots.handle, usage, true, params.iv, data,
                                                                 params.additionalData, params.tagLength / 8)));
        case "AES-CBC":
            checkCbc(params);
            return new Uint8Array(operation(() => native.aesCbc(slots.handle, usage, true, params.iv, data)));
        case "AES-CTR":
            checkCtr(params);
            return new Uint8Array(operation(() => native.aesCtr(slots.handle, usage, true, params.counter,
                                                                 params.length, data)));
        case "RSA-OAEP":
            if (slots.type != "public") {
                fail("InvalidAccessError", "RSA-OAEP encrypts with a public key");
            }

            return new Uint8Array(operation(() => native.rsaOaep(slots.handle, usage, true, params.label, data)));
    }
}

function decrypt(params, slots, data, usage) {
    let plain;

    switch (params.name) {
        case "AES-GCM":
            checkGcm(params);

            if (data.length < params.tagLength / 8) {
                fail("OperationError", "The data is shorter than its tag");
            }

            plain = operation(() => native.aesGcm(slots.handle, usage, false, params.iv, data, params.additionalData,
                                                  params.tagLength / 8));
            break;
        case "AES-CBC":
            checkCbc(params);
            plain = operation(() => native.aesCbc(slots.handle, usage, false, params.iv, data));
            break;
        case "AES-CTR":
            checkCtr(params);
            plain = operation(() => native.aesCtr(slots.handle, usage, false, params.counter, params.length, data));
            break;
        case "RSA-OAEP":
            if (slots.type != "private") {
                fail("InvalidAccessError", "RSA-OAEP decrypts with a private key");
            }

            plain = operation(() => native.rsaOaep(slots.handle, usage, false, params.label, data));
            break;
    }

    if (plain === null) {
        fail("OperationError", "The data can't be decrypted with this key, or was changed");
    }

    return new Uint8Array(plain);
}

// The parameters of AES-GCM : a tag of the lengths of the specification, an IV that isn't empty
function checkGcm(params) {
    if (![32, 64, 96, 104, 112, 120, 128].includes(params.tagLength)) {
        fail("OperationError", "tagLength is 32, 64, 96, 104, 112, 120 or 128");
    }

    if (params.iv.length == 0) {
        fail("OperationError", "The IV of AES-GCM isn't empty");
    }
}

function checkCbc(params) {
    if (params.iv.length != 16) {
        fail("OperationError", "The IV of AES-CBC has 16 bytes");
    }
}

function checkCtr(params) {
    if (params.counter.length != 16) {
        fail("OperationError", "The counter of AES-CTR has 16 bytes");
    }

    if (params.length == 0 || params.length > 128) {
        fail("OperationError", "The length of the counter of AES-CTR is 1 to 128 bits");
    }
}

function sign(params, slots, data) {
    if (slots.type == "public") {
        fail("InvalidAccessError", "A signature is made with a private key");
    }

    return new Uint8Array(operation(() => native.sign(slots.handle, hashOf(params), params.saltLength ?? -1, data)));
}

function verify(params, slots, signature, data) {
    if (slots.type == "private") {
        fail("InvalidAccessError", "A signature is verified with a public key");
    }

    return operation(() => native.verify(slots.handle, hashOf(params), params.saltLength ?? -1, data, signature));
}

// deriveBits() and deriveKey() : |usage| is the one the base key is checked for
function deriveBits(params, slots, length, usage) {
    switch (params.name) {
        case "PBKDF2":
        case "HKDF": {
            if (length === null || length % 8 != 0) {
                fail("OperationError", `${params.name} derives a number of bits that is a multiple of 8`);
            }

            if (params.name == "PBKDF2") {
                if (params.iterations == 0) {
                    fail("OperationError", "PBKDF2 needs one iteration at least");
                }

                return new Uint8Array(operation(() => native.pbkdf2(slots.handle, usage, HASHES[params.hash.name],
                                                                     params.salt, params.iterations, length / 8)));
            }

            if (length / 8 > 255 * HASH_BYTES[params.hash.name]) {
                fail("OperationError", "HKDF derives 255 times the size of its hash at most");
            }

            return new Uint8Array(operation(() => native.hkdf(slots.handle, usage, HASHES[params.hash.name],
                                                               params.salt, params.info, length / 8)));
        }
        case "X25519":
        case "ECDH": {
            if (slots.type != "private") {
                fail("InvalidAccessError", `${params.name} derives from a private key`);
            }

            const other = slotsOf(params.public);

            if (other.type != "public") {
                fail("InvalidAccessError", "public is a public key");
            }

            if (other.algorithm.name != params.name) {
                fail("InvalidAccessError", `public is a key of ${params.name}`);
            }

            if (params.name == "ECDH" && other.algorithm.namedCurve != slots.algorithm.namedCurve) {
                fail("InvalidAccessError", "public is a key of another curve");
            }

            const shared = operation(() => native.agree(slots.handle, usage, other.handle));

            if (shared === null) {
                fail("OperationError", "The secret is zero (the public key has a small order)");
            }

            const bytes = new Uint8Array(shared);

            if (length === null) {
                return bytes;
            }

            if (length > bytes.length * 8) {
                fail("OperationError", `${params.name} derives ${bytes.length * 8} bits at most`);
            }

            return bitsToBytes(bytes, length);
        }
    }
}

// The algorithm of a pair of keys, as CryptoKey.algorithm says it
function pairAlgorithm(name, params, handle) {
    if (RSA.includes(name)) {
        const info = native.info(handle);

        return { name, modulusLength: info.modulusLength, publicExponent: new Uint8Array(info.publicExponent),
                 hash: params.hash };
    }

    return EC.includes(name) ? { name, namedCurve: params.namedCurve } : { name };
}

function generateKey(algorithm, extractable, usages) {
    const name = algorithm.name;

    if (KEY_USAGES[name]) {
        onlyUsages(usages, KEY_USAGES[name]);

        let length, view;

        if (name == "HMAC") {
            length = hmacLength(algorithm);
            view = { name, hash: algorithm.hash, length };
        } else {
            aesLength(algorithm.length);
            length = algorithm.length;
            view = { name, length };
        }

        const handle = operation(() => native.generateSecret(name, hashOf(algorithm), length, extractable, usages));

        return makeKey("secret", extractable, view, usages, handle);
    }

    onlyUsages(usages, allUsages(name));

    const [publicUsages, privateUsages] = PAIR_USAGES[name];
    let curve = "", bits = 0, exponent = new Uint8Array(0);

    if (RSA.includes(name)) {
        bits = algorithm.modulusLength;

        // What browsers take : 65537 or 3, a modulus of 256 to 16384 bits by 8
        const e = Array.from(algorithm.publicExponent).join(",").replace(/^(0,)+/, "");

        if (e != "1,0,1" && e != "3") {
            fail("OperationError", "The public exponent of RSA is 65537 or 3");
        }

        if (bits < 256 || bits > 16384 || bits % 8 != 0) {
            fail("OperationError", "The modulus of RSA has 256 to 16384 bits, by 8");
        }

        exponent = algorithm.publicExponent;
    } else if (EC.includes(name)) {
        checkCurve(algorithm.namedCurve);
        curve = algorithm.namedCurve;
    }

    const [publicHandle, privateHandle] = operation(() => native.generatePair(
        name, hashOf(algorithm), curve, bits, exponent, extractable, intersection(usages, publicUsages),
        intersection(usages, privateUsages)));
    const view = pairAlgorithm(name, algorithm, publicHandle);

    return {
        publicKey: makeKey("public", true, view, intersection(usages, publicUsages), publicHandle),
        privateKey: makeKey("private", extractable, { ...view }, intersection(usages, privateUsages), privateHandle)
    };
}

// {{{ The formats of keys
// The "alg" of a JWK : of the algorithm and the hash, or of the length of an AES key
const JWK_ALG = {
    HMAC: { "SHA-1": "HS1", "SHA-256": "HS256", "SHA-384": "HS384", "SHA-512": "HS512" },
    "RSASSA-PKCS1-v1_5": { "SHA-1": "RS1", "SHA-256": "RS256", "SHA-384": "RS384", "SHA-512": "RS512" },
    "RSA-PSS": { "SHA-1": "PS1", "SHA-256": "PS256", "SHA-384": "PS384", "SHA-512": "PS512" },
    "RSA-OAEP": { "SHA-1": "RSA-OAEP", "SHA-256": "RSA-OAEP-256", "SHA-384": "RSA-OAEP-384", "SHA-512": "RSA-OAEP-512" }
};
const ECDSA_ALG = { "P-256": "ES256", "P-384": "ES384", "P-521": "ES512" };
const aesAlg = (name, bits) => `A${bits}${name.slice(4)}`;
// The "use" of a JWK : "sig" for what signs, "enc" for the rest
const jwkUse = (name) => ["HMAC", "Ed25519", "ECDSA", "RSASSA-PKCS1-v1_5", "RSA-PSS"].includes(name) ? "sig" : "enc";

// What a JWK says of its key that is checked whatever its kind (RFC 7517)
function checkJwk(jwk, kty, use, usages, extractable) {
    if (jwk.kty !== kty) {
        fail("DataError", `The JWK of such a key has the kty "${kty}"`);
    }

    if (jwk.use !== undefined && jwk.use !== use) {
        fail("DataError", `The use of the JWK isn't "${use}"`);
    }

    if (jwk.key_ops !== undefined) {
        if (new Set(jwk.key_ops).size != jwk.key_ops.length) {
            fail("DataError", "key_ops of the JWK has an operation twice");
        }

        for (const usage of usages) {
            if (!jwk.key_ops.includes(usage)) {
                fail("DataError", `key_ops of the JWK doesn't allow ${usage}`);
            }
        }
    }

    if (jwk.ext === false && extractable) {
        fail("DataError", "The JWK isn't extractable");
    }
}

// A JsonWebKey of WebIDL : an object, whose members are copied
const JWK_STRINGS = ["kty", "use", "alg", "crv", "x", "y", "d", "k", "n", "e", "p", "q", "dp", "dq", "qi"];

function jwkOf(value) {
    if (value === null || typeof value != "object" || ArrayBuffer.isView(value) || value instanceof ArrayBuffer) {
        throw new TypeError("A JWK is an object");
    }

    const jwk = {};

    for (const member of JWK_STRINGS) {
        if (value[member] !== undefined) {
            jwk[member] = `${value[member]}`;
        }
    }

    if (value.key_ops !== undefined) {
        if (value.key_ops === null || typeof value.key_ops != "object"
            || typeof value.key_ops[Symbol.iterator] != "function") {
            throw new TypeError("key_ops of a JWK is a sequence");
        }

        jwk.key_ops = Array.from(value.key_ops, String);
    }

    if (value.ext !== undefined) {
        jwk.ext = Boolean(value.ext);
    }

    return jwk;
}

// The members of a JWK that are bytes, decoded, for the natives (missing ones aren't there)
function jwkBytes(jwk, members) {
    const out = {};

    for (const member of members) {
        if (jwk[member] !== undefined) {
            out[member] = fromBase64url(jwk[member], `${member} of the JWK`);
        }
    }

    return out;
}

function importSecret(format, data, algorithm, extractable, usages) {
    const name = algorithm.name;

    onlyUsages(usages, KEY_USAGES[name]);

    if (name == "PBKDF2" || name == "HKDF") {
        if (format != "raw") {
            fail("NotSupportedError", `A key of ${name} is imported from "raw"`);
        }

        if (extractable) {
            fail("SyntaxError", `A key of ${name} can't be extractable`);
        }

        return makeKey("secret", false, { name }, usages,
                       operation(() => native.importSecret(name, -1, data, false, usages)));
    }

    let bytes;

    if (format == "raw") {
        bytes = data;
    } else if (format == "jwk") {
        checkJwk(data, "oct", jwkUse(name), usages, extractable);
        bytes = fromBase64url(data.k === undefined ? "" : data.k, "k of the JWK");

        const alg = name == "HMAC" ? JWK_ALG.HMAC[algorithm.hash.name] : aesAlg(name, bytes.length * 8);

        if (data.alg !== undefined && data.alg !== alg) {
            fail("DataError", `The alg of the JWK isn't "${alg}"`);
        }
    } else {
        fail("NotSupportedError", `A key of ${name} is imported from "raw" or "jwk"`);
    }

    let view;

    if (name == "HMAC") {
        let length = bytes.length * 8;

        if (length == 0) {
            fail("DataError", "The key is empty");
        }

        if (algorithm.length !== undefined) {
            if (algorithm.length > length || algorithm.length <= length - 8) {
                fail("DataError", "The length isn't the one of the key");
            }

            length = algorithm.length;
        }

        view = { name, hash: algorithm.hash, length };
    } else {
        if (![16, 24, 32].includes(bytes.length)) {
            fail("DataError", "An AES key has 128, 192 or 256 bits");
        }

        view = { name, length: bytes.length * 8 };
    }

    return makeKey("secret", extractable, view, usages,
                   operation(() => native.importSecret(name, hashOf(algorithm), bytes, extractable, usages)));
}

// A public or private key : RSA, a curve of NIST, Ed25519, X25519
function importPair(format, data, algorithm, extractable, usages) {
    const name = algorithm.name;
    const [publicUsages, privateUsages] = PAIR_USAGES[name];
    const curve = EC.includes(name) ? algorithm.namedCurve : "";
    let type, payload;

    if (EC.includes(name)) {
        checkCurve(curve);
    }

    if (format == "raw") {
        if (RSA.includes(name)) {
            fail("NotSupportedError", "An RSA key isn't imported from \"raw\"");
        }

        type = "public";
        payload = data;
    } else if (format == "spki" || format == "pkcs8") {
        type = format == "spki" ? "public" : "private";
        payload = data;
    } else {
        type = data.d !== undefined ? "private" : "public";

        if (RSA.includes(name)) {
            checkJwk(data, "RSA", jwkUse(name), usages, extractable);

            const alg = JWK_ALG[name][algorithm.hash.name];

            if (data.alg !== undefined && data.alg !== alg) {
                fail("DataError", `The alg of the JWK isn't "${alg}"`);
            }

            payload = jwkBytes(data, ["n", "e", "d", "p", "q", "dp", "dq", "qi"]);
        } else if (EC.includes(name)) {
            checkJwk(data, "EC", jwkUse(name), usages, extractable);

            if (data.crv !== curve) {
                fail("DataError", `The crv of the JWK isn't "${curve}"`);
            }

            if (name == "ECDSA" && data.alg !== undefined && data.alg !== ECDSA_ALG[curve]) {
                fail("DataError", `The alg of the JWK isn't "${ECDSA_ALG[curve]}"`);
            }

            payload = jwkBytes(data, ["x", "y", "d"]);
        } else {
            checkJwk(data, "OKP", jwkUse(name), usages, extractable);

            if (data.crv !== name) {
                fail("DataError", `The crv of the JWK isn't "${name}"`);
            }

            if (name == "Ed25519" && data.alg !== undefined && data.alg !== "Ed25519" && data.alg !== "EdDSA") {
                fail("DataError", "The alg of the JWK isn't \"Ed25519\"");
            }

            payload = jwkBytes(data, ["x", "d"]);
        }
    }

    onlyUsages(usages, type == "public" ? publicUsages : privateUsages);

    const handle = operation(() => native.importKey(name, hashOf(algorithm), format, payload, curve, extractable,
                                                    usages), "DataError");

    return makeKey(type, extractable, pairAlgorithm(name, algorithm, handle), usages, handle);
}

function importKey(format, data, algorithm, extractable, usages) {
    return KEY_USAGES[algorithm.name] ? importSecret(format, data, algorithm, extractable, usages)
                                      : importPair(format, data, algorithm, extractable, usages);
}

function exportKey(format, slots) {
    if (!slots.extractable) {
        fail("InvalidAccessError", "The key isn't extractable");
    }

    const name = slots.algorithm.name, type = slots.type;

    if (type == "secret") {
        if (format == "raw") {
            return operation(() => native.exportKey(slots.handle, "raw"));
        }

        if (format != "jwk") {
            fail("NotSupportedError", `A key of ${name} is exported as "raw" or "jwk"`);
        }

        const k = operation(() => native.exportKey(slots.handle, "jwk")).k;

        return {
            kty: "oct", k: base64url(k),
            alg: name == "HMAC" ? JWK_ALG.HMAC[slots.algorithm.hash.name] : aesAlg(name, slots.algorithm.length),
            key_ops: [...slots.usages], ext: slots.extractable
        };
    }

    if (format == "raw" && RSA.includes(name)) {
        fail("NotSupportedError", "An RSA key isn't exported as \"raw\"");
    }

    if ((format == "raw" || format == "spki") && type != "public") {
        fail("InvalidAccessError", `A private key isn't exported as "${format}"`);
    }

    if (format == "pkcs8" && type != "private") {
        fail("InvalidAccessError", "A public key isn't exported as \"pkcs8\"");
    }

    if (format != "jwk") {
        return operation(() => native.exportKey(slots.handle, format));
    }

    const fields = operation(() => native.exportKey(slots.handle, "jwk"));
    const jwk = {};

    if (RSA.includes(name)) {
        jwk.kty = "RSA";
        jwk.alg = JWK_ALG[name][slots.algorithm.hash.name];
    } else if (EC.includes(name)) {
        jwk.kty = "EC";
        jwk.crv = slots.algorithm.namedCurve;
    } else {
        jwk.kty = "OKP";
        jwk.crv = name;

        if (name == "Ed25519") {
            jwk.alg = "Ed25519";
        }
    }

    for (const member of ["n", "e", "x", "y", "d", "p", "q", "dp", "dq", "qi"]) {
        if (fields[member] !== undefined) {
            jwk[member] = base64url(fields[member]);
        }
    }

    jwk.key_ops = [...slots.usages];
    jwk.ext = slots.extractable;

    return jwk;
}
// }}}

const FORMATS = ["raw", "spki", "pkcs8", "jwk"];

function formatOf(value) {
    const format = `${value}`;

    if (!FORMATS.includes(format)) {
        throw new TypeError(`"${format}" isn't a format of keys`);
    }

    return format;
}

// The key data importKey() takes : a JWK for "jwk", bytes otherwise
const keyDataOf = (format, data) => format == "jwk" ? jwkOf(data) : bytesOf(data, "keyData");

function imported(format, data, algorithm, extractable, usages) {
    const key = importKey(format, data, algorithm, Boolean(extractable), usages);
    const slots = keys.get(key);

    if ((slots.type == "secret" || slots.type == "private") && slots.usages.length == 0) {
        fail("SyntaxError", "A secret or private key has a usage");
    }

    return key;
}

const jsonBytes = (jwk) => new TextEncoder().encode(JSON.stringify(jwk));

function jsonOf(bytes) {
    try {
        return JSON.parse(new TextDecoder("utf-8", { fatal: true }).decode(bytes));
    } catch (e) {
        fail("DataError", "The key that was unwrapped isn't a JWK");
    }
}

// The algorithm of wrapKey() and unwrapKey() : one that wraps (AES-KW), else one that encrypts
function wrapAlgorithm(op, algorithm) {
    try {
        return normalize(op, algorithm);
    } catch (e) {
        if (e && e.name == "NotSupportedError") {
            return normalize(op == "wrapKey" ? "encrypt" : "decrypt", algorithm);
        }

        throw e;
    }
}
// }}}

// {{{ SubtleCrypto, Crypto
const s_Subtle = Symbol("subtle");

function checkSubtle(obj) {
    if (obj === null || typeof obj != "object" || obj[s_Subtle] !== true) {
        throw new TypeError("Not a SubtleCrypto");
    }
}

// What the specification does "in parallel" is done at once : a promise is always returned, errors reject it
function settle(fn) {
    try {
        return Promise.resolve(fn());
    } catch (e) {
        return Promise.reject(e);
    }
}

class SubtleCrypto {
    constructor(token) {
        if (token !== s_Make) {
            throw new TypeError("Illegal constructor");
        }

        Object.defineProperty(this, s_Subtle, { value: true });
    }

    encrypt(algorithm, key, data) {
        return settle(() => {
            checkSubtle(this);
            need(arguments.length, 3, "SubtleCrypto.encrypt");

            const params = normalize("encrypt", algorithm), bytes = bytesOf(data, "data");

            return bufferOf(encrypt(params, checkKey(key, params.name, "encrypt"), bytes, "encrypt"));
        });
    }

    decrypt(algorithm, key, data) {
        return settle(() => {
            checkSubtle(this);
            need(arguments.length, 3, "SubtleCrypto.decrypt");

            const params = normalize("decrypt", algorithm), bytes = bytesOf(data, "data");

            return bufferOf(decrypt(params, checkKey(key, params.name, "decrypt"), bytes, "decrypt"));
        });
    }

    sign(algorithm, key, data) {
        return settle(() => {
            checkSubtle(this);
            need(arguments.length, 3, "SubtleCrypto.sign");

            const params = normalize("sign", algorithm), bytes = bytesOf(data, "data");

            return bufferOf(sign(params, checkKey(key, params.name, "sign"), bytes));
        });
    }

    verify(algorithm, key, signature, data) {
        return settle(() => {
            checkSubtle(this);
            need(arguments.length, 4, "SubtleCrypto.verify");

            const params = normalize("verify", algorithm);
            const signatureBytes = bytesOf(signature, "signature"), bytes = bytesOf(data, "data");

            return verify(params, checkKey(key, params.name, "verify"), signatureBytes, bytes);
        });
    }

    digest(algorithm, data) {
        return settle(() => {
            checkSubtle(this);
            need(arguments.length, 2, "SubtleCrypto.digest");

            const params = normalize("digest", algorithm), bytes = bytesOf(data, "data");

            return native.digest(HASHES[params.name], bytes);
        });
    }

    generateKey(algorithm, extractable, keyUsages) {
        return settle(() => {
            checkSubtle(this);
            need(arguments.length, 3, "SubtleCrypto.generateKey");

            const params = normalize("generateKey", algorithm), usages = usagesOf(keyUsages);
            const result = generateKey(params, Boolean(extractable), usages);

            if (result instanceof CryptoKey && result.usages.length == 0) {
                fail("SyntaxError", "A secret key has a usage");
            }

            if (!(result instanceof CryptoKey) && result.privateKey.usages.length == 0) {
                fail("SyntaxError", "A private key has a usage");
            }

            return result;
        });
    }

    deriveKey(algorithm, baseKey, derivedKeyType, extractable, keyUsages) {
        return settle(() => {
            checkSubtle(this);
            need(arguments.length, 5, "SubtleCrypto.deriveKey");

            const params = normalize("deriveBits", algorithm);
            const importParams = normalize("importKey", derivedKeyType);
            const lengthParams = normalize("get key length", derivedKeyType);
            const usages = usagesOf(keyUsages);
            const slots = checkKey(baseKey, params.name, "deriveKey");
            const bits = deriveBits(params, slots, keyLength(lengthParams), "deriveKey");

            return imported("raw", bits, importParams, extractable, usages);
        });
    }

    deriveBits(algorithm, baseKey, length = null) {
        return settle(() => {
            checkSubtle(this);
            need(arguments.length, 2, "SubtleCrypto.deriveBits");

            const params = normalize("deriveBits", algorithm);
            const bits = length === null || length === undefined ? null : integer(length, "length", 0xFFFFFFFF);

            return bufferOf(deriveBits(params, checkKey(baseKey, params.name, "deriveBits"), bits, "deriveBits"));
        });
    }

    importKey(format, keyData, algorithm, extractable, keyUsages) {
        return settle(() => {
            checkSubtle(this);
            need(arguments.length, 5, "SubtleCrypto.importKey");

            const kind = formatOf(format), data = keyDataOf(kind, keyData);
            const params = normalize("importKey", algorithm), usages = usagesOf(keyUsages);

            return imported(kind, data, params, extractable, usages);
        });
    }

    exportKey(format, key) {
        return settle(() => {
            checkSubtle(this);
            need(arguments.length, 2, "SubtleCrypto.exportKey");

            const kind = formatOf(format);

            return exportKey(kind, slotsOf(key));
        });
    }

    // The key, exported, then wrapped (AES-KW) or encrypted
    wrapKey(format, key, wrappingKey, wrapAlgorithmIdentifier) {
        return settle(() => {
            checkSubtle(this);
            need(arguments.length, 4, "SubtleCrypto.wrapKey");

            const kind = formatOf(format), params = wrapAlgorithm("wrapKey", wrapAlgorithmIdentifier);
            const slots = checkKey(wrappingKey, params.name, "wrapKey");
            const exported = exportKey(kind, slotsOf(key));
            const bytes = kind == "jwk" ? jsonBytes(exported) : new Uint8Array(exported);

            if (params.name == "AES-KW") {
                if (bytes.length % 8 != 0) {
                    fail("OperationError", "AES-KW wraps a number of bytes that is a multiple of 8");
                }

                return operation(() => native.aesKw(slots.handle, "wrapKey", true, bytes));
            }

            return bufferOf(encrypt(params, slots, bytes, "wrapKey"));
        });
    }

    unwrapKey(format, wrappedKey, unwrappingKey, unwrapAlgorithmIdentifier, unwrappedKeyAlgorithm, extractable,
              keyUsages) {
        return settle(() => {
            checkSubtle(this);
            need(arguments.length, 7, "SubtleCrypto.unwrapKey");

            const kind = formatOf(format), wrapped = bytesOf(wrappedKey, "wrappedKey");
            const params = wrapAlgorithm("unwrapKey", unwrapAlgorithmIdentifier);
            const importParams = normalize("importKey", unwrappedKeyAlgorithm), usages = usagesOf(keyUsages);
            const slots = checkKey(unwrappingKey, params.name, "unwrapKey");
            let bytes;

            if (params.name == "AES-KW") {
                const plain = operation(() => native.aesKw(slots.handle, "unwrapKey", false, wrapped));

                if (plain === null) {
                    fail("OperationError", "The key can't be unwrapped with this key, or was changed");
                }

                bytes = new Uint8Array(plain);
            } else {
                bytes = decrypt(params, slots, wrapped, "unwrapKey");
            }

            const data = kind == "jwk" ? jwkOf(jsonOf(bytes)) : bytes;

            return imported(kind, data, importParams, extractable, usages);
        });
    }
}

const subtle = new SubtleCrypto(s_Make);

// The kinds of typed arrays whose elements are integers : what getRandomValues() fills
const INTEGER_ARRAYS = ["Int8Array", "Uint8Array", "Uint8ClampedArray", "Int16Array", "Uint16Array", "Int32Array",
                        "Uint32Array", "BigInt64Array", "BigUint64Array"];
const kindOfArray = Object.getOwnPropertyDescriptor(Object.getPrototypeOf(Int8Array.prototype),
                                                    Symbol.toStringTag).get;

class Crypto {
    constructor(token) {
        if (token !== s_Make) {
            throw new TypeError("Illegal constructor");
        }
    }

    get subtle() {
        if (this !== crypto) {
            throw new TypeError("Not a Crypto");
        }

        return subtle;
    }

    getRandomValues(array) {
        need(arguments.length, 1, "Crypto.getRandomValues");

        if (!ArrayBuffer.isView(array) || isShared(array.buffer)) {
            throw new TypeError("Crypto.getRandomValues : not a typed array (of a buffer that isn't shared)");
        }

        if (!INTEGER_ARRAYS.includes(kindOfArray.call(array))) {
            fail("TypeMismatchError", "Crypto.getRandomValues : a typed array of integers is filled");
        }

        if (array.byteLength > 65536) {
            fail("QuotaExceededError", "Crypto.getRandomValues : 65536 bytes at most");
        }

        native.random(array);

        return array;
    }

    // A UUID of version 4 (RFC 9562), random
    randomUUID() {
        const bytes = new Uint8Array(16);

        native.random(bytes);
        bytes[6] = (bytes[6] & 0x0F) | 0x40;
        bytes[8] = (bytes[8] & 0x3F) | 0x80;

        const hex = Array.from(bytes, (byte) => byte.toString(16).padStart(2, "0")).join("");

        return `${hex.slice(0, 8)}-${hex.slice(8, 12)}-${hex.slice(12, 16)}-${hex.slice(16, 20)}-${hex.slice(20)}`;
    }
}

const crypto = new Crypto(s_Make);

// As interfaces of WebIDL : enumerable members, a name for Object.prototype.toString, the class on the global
for (const [cls, name] of [[CryptoKey, "CryptoKey"], [SubtleCrypto, "SubtleCrypto"], [Crypto, "Crypto"]]) {
    for (const key of Object.getOwnPropertyNames(cls.prototype)) {
        if (key != "constructor") {
            Object.defineProperty(cls.prototype, key, { enumerable: true });
        }
    }

    Object.defineProperty(cls.prototype, Symbol.toStringTag, { value: name, configurable: true });
    Object.defineProperty(global, name, { value: cls, writable: true, configurable: true });
}

Object.defineProperty(global, "crypto", { get: () => crypto, enumerable: true, configurable: true });
// }}}
};
)NIDIUMJS";

#endif
