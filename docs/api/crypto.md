---
title: Crypto
description: "Random values, hashes, encryption and signatures: Web Crypto"
group: Web APIs
---

# Crypto

`crypto` is the Web Crypto API of browsers: random values, and `crypto.subtle` for hashes, encryption, signatures
and keys, with the same classes (`Crypto`, `SubtleCrypto`, `CryptoKey`), the same algorithm and key format names,
and the same errors. Code written for a browser runs as it is, with the algorithms below. It's available in every
context: the application and a `Thread`. The cryptography comes from [OpenSSL](https://www.openssl.org), which
nidium also uses for TLS.

```js
const key = await crypto.subtle.generateKey({ name: "AES-GCM", length: 256 }, false, ["encrypt", "decrypt"]);
const iv = crypto.getRandomValues(new Uint8Array(12));
const sealed = await crypto.subtle.encrypt({ name: "AES-GCM", iv }, key, new TextEncoder().encode("hello"));
const text = new TextDecoder().decode(await crypto.subtle.decrypt({ name: "AES-GCM", iv }, key, sealed));
```

## crypto

| | |
|---|---|
| `getRandomValues(array)` | fills a typed array of integers with random values from the system, and returns it. 65536 bytes at most (`QuotaExceededError`); a `Float32Array` or a `DataView` is a `TypeMismatchError` |
| `randomUUID()` | a random UUID (version 4): `"6f1c0a4e-3b2d-4c55-9a0e-7d1b2f3c4a5b"` |
| `subtle` | the application's `SubtleCrypto` |

## crypto.subtle

Its methods return a promise, rejected with a `DOMException` when an operation fails (a `TypeError` for an argument
of the wrong type): `encrypt()`, `decrypt()`, `sign()`, `verify()`, `digest()`, `generateKey()`, `deriveKey()`,
`deriveBits()`, `importKey()`, `exportKey()`, `wrapKey()`, `unwrapKey()`.

| Algorithm | Operations | Keys |
|---|---|---|
| `SHA-1`, `SHA-256`, `SHA-384`, `SHA-512` | `digest()`, the hash of HMAC, RSA, ECDSA, PBKDF2 and HKDF | |
| `HMAC` | `sign()`, `verify()` | `generateKey()`, `"raw"`, `"jwk"` |
| `AES-GCM`, `AES-CBC`, `AES-CTR` | `encrypt()`, `decrypt()`, `wrapKey()`, `unwrapKey()` | 128, 192 or 256 bits; `"raw"`, `"jwk"` |
| `AES-KW` | `wrapKey()`, `unwrapKey()` | 128, 192 or 256 bits; `"raw"`, `"jwk"` |
| `RSASSA-PKCS1-v1_5`, `RSA-PSS` | `sign()`, `verify()` | pairs; `"spki"` (public), `"pkcs8"` (private), `"jwk"` |
| `RSA-OAEP` | `encrypt()`, `decrypt()`, `wrapKey()`, `unwrapKey()` | pairs; `"spki"`, `"pkcs8"`, `"jwk"` |
| `ECDSA` | `sign()`, `verify()` | pairs on `P-256`, `P-384`, `P-521`; `"raw"` (a public point, compressed or not), `"spki"`, `"pkcs8"`, `"jwk"` |
| `ECDH` | `deriveBits()`, `deriveKey()` | the same |
| `Ed25519` | `sign()`, `verify()` | pairs; `"raw"` and `"spki"` (public), `"pkcs8"` (private), `"jwk"` |
| `X25519` | `deriveBits()`, `deriveKey()` | the same |
| `PBKDF2` | `deriveBits()`, `deriveKey()` | `"raw"` only, never extractable |
| `HKDF` | `deriveBits()`, `deriveKey()` | `"raw"` only, never extractable |

The limits are the same as in browsers:

- RSA keys are generated with a modulus of 256 to 16384 bits (by 8) and a public exponent of 65537 or 3. They are
  `rsaEncryption` keys (the `RSASSA-PSS` keys of RFC 4055 can't be imported). A private key in JWK has all of its
  parts (`p`, `q`, `dp`, `dq`, `qi`).
- An ECDSA signature is `r` and `s` one after the other, as in browsers (not in OpenSSL's DER format).
- `Ed448` and `X448` fail with a `NotSupportedError`.

## CryptoKey

The key returned by `generateKey()`, `importKey()`, `deriveKey()` and `unwrapKey()`, with the same properties as on
the web: `type` (`"secret"`, `"public"` or `"private"`), `extractable`, `algorithm`
(`{ name: "HMAC", hash: { name: "SHA-256" }, length: 512 }`, `{ name: "ECDSA", namedCurve: "P-256" }`,
`{ name: "RSA-PSS", modulusLength: 2048, publicExponent, hash }`) and `usages`. A key can't be sent to a `Thread`:
it arrives as an empty object. Send the exported key instead, or make the key in the thread.

nidium keeps the bytes of a key out of reach of JavaScript. `exportKey()` returns them only when the key is
extractable, and a key can only be used as its usages allow, even if other code in the application changes the
built-in classes. JavaScript never sees the bytes of a generated key that isn't extractable.

## Threads

An operation runs on the thread that asks for it, before its promise is settled: hashing or encrypting a megabyte
takes a millisecond or less, and signing with ECDSA a few microseconds, but some operations take longer. On an
Apple M-series processor, PBKDF2 with 600,000 iterations of SHA-256, as advised for a password, takes 40 ms.
Generating an RSA key takes 15 to 40 ms with 2048 bits, and up to 400 ms with 4096 bits. Do these in a
[Thread](thread.md), which has `crypto` too: its promises are settled before it ends.

```js
const thread = new Thread(function(password) {
    const subtle = crypto.subtle;

    subtle.importKey("raw", new TextEncoder().encode(password), "PBKDF2", false, ["deriveBits"])
        .then((key) => subtle.deriveBits({ name: "PBKDF2", salt: new Uint8Array(16), iterations: 600000,
                                           hash: "SHA-256" }, key, 256))
        .then((bits) => this.send(bits));
});

thread.addEventListener("message", (event) => console.log(new Uint8Array(event.data)));
thread.start("correct horse battery staple");
```
