# Web Crypto (`crypto`, `crypto.subtle`)

Since 2026-12-19 (asked by the user, without RSA nor the curves of NIST for now). `docs/api/crypto.md` is what
applications are told.

## History: libsodium, then OpenSSL (2026-12-19)

It was first made on libsodium, with a module `sodium` that gave libsodium's own API (libsodium.js's, generated from
its descriptions). An independent review (a Fable subagent) found the module unsafe as made (sizes trusted from
JavaScript, writable states: out of bounds reads and writes from plain JavaScript; it's on the local branch
`sodium-experiment`, with `tools/sodium/REVIEW.md`), and advised OpenSSL for `crypto.subtle`. The user decided:
`crypto.subtle` on OpenSSL, no libsodium in nidium for now, a module of libsodium later. Measured that day on macmax,
on OpenSSL against libsodium: PBKDF2-SHA-256 with 600,000 iterations 38 ms against 146, SHA-256 of 1 MB 0.38 ms
against 1.8, AES-256-GCM the same (0.3 ms for 1 MB). OpenSSL also has every size of AES key, IVs of any length,
tags of 32 to 128 bits, and AES-GCM without the AES instructions of the processor; what was written by hand over
libsodium (SHA-384, HMAC, PBKDF2, HKDF) is gone.

## How it's made

As `JSWeb` (`URL`, `TextEncoder`): `Binding/JSCrypto.cpp` has the natives, on OpenSSL's libcrypto (linked for TLS
already, `apenetwork-deps`), and `Binding/JSCryptoScript.h` the classes (`Crypto`, `SubtleCrypto`, `CryptoKey`, the
global `crypto`) in JS, compiled when a global object is made: `JSGlobal` (the frontend, the server) and `JSThread`
(each `Thread`). Not the thread of the audio. The script does what the specification says: normalizing algorithms
(names without case, the parameters converted as WebIDL does, buffers copied when the call is made), the usages (in
the order of the specification, each once), JWK, which error is thrown, and promises (every method returns one, what
it throws rejects it, settled at once: what the specification does "in parallel" runs on the calling thread). Errors
are `DOMException`s when the global has the class (looked up when an error is made: the DOM defines it after the
script ran), an `Error` with the same `name` and `code` otherwise (the server, a `Thread`).

### Keys are native (2026-12-19)

A key is a `JSCryptoKey` (`ClassMapper`, exposed on the object of the natives, not on the global: nothing makes one
but them): its type, its algorithm, its hash (HMAC, RSA), its usages and whether it's extractable, all `const`, and
its material: the bytes of a secret key, or OpenSSL's `EVP_PKEY` of a public or private one (RSA, EC, Ed25519,
X25519). Its destructor wipes the bytes (`OPENSSL_cleanse`) and frees the key. The script keeps, in its `WeakMap`,
what `CryptoKey` shows (the same values) and the native key (`handle`); the natives are given the key, never its
bytes, and check themselves (`KeyFor()`): its algorithm (one of a list per native), its type, and the usage the script
names (a literal of the script: `"encrypt"`, `"wrapKey"`...). `exportKey` refuses a key that isn't extractable.
So JavaScript that replaces built-ins (`WeakMap.prototype.get`, `Array.prototype.includes`, the getters of typed
arrays...) reaches what the script keeps, but can't read a key that isn't extractable nor use one beyond its usages:
`JS_crypto.js` ("keys out of reach") does both. A secret key that is generated, and every pair, is made by the natives
(`RAND_bytes`, `EVP_PKEY_generate`): never in JavaScript. What goes through JavaScript is what the application gives or
could have anyway (imported bytes, derived bits: `deriveBits()` of the same key gives them; unwrapped keys:
`unwrapKey()` with `extractable` gives them).

### The natives

- `digest` (`EVP_Digest`: SHA-1, SHA-256, SHA-384, SHA-512).
- Keys: `importSecret`, `generateSecret`; `importKey` (SPKI with `d2i_PUBKEY`, PKCS#8 with
  `d2i_PKCS8_PRIV_KEY_INFO`, nothing after; a raw point of a curve or raw key of OKP; a JWK whose members the script
  decoded, with `EVP_PKEY_fromdata`, an `OSSL_PARAM_BLD` which refers to its numbers and its point until it builds the
  parameters: they live until then), checked to be of the algorithm and the curve (`KeyIsOf`: RSA is `rsaEncryption`
  only, as browsers) and valid (`EVP_PKEY_check` or `EVP_PKEY_public_check`: a point on its curve, an RSA key whose
  parts agree; a JWK of OKP whose `x` is the public key of `d`); `generatePair` (the public key is made of the
  SubjectPublicKeyInfo of the private one: alone); `info` (modulus and exponent of RSA, the curve); `exportKey`
  (`i2d_PUBKEY`, `EVP_PKEY2PKCS8`, the point, the members of a JWK as bytes the script encodes: an EC coordinate and
  `d` to the size of the curve, the numbers of RSA without the zeros before).
- AES: `aesGcm` (any IV but empty, tags of 4 to 16 bytes), `aesCbc` (PKCS #7, null on a wrong padding), `aesCtr` (the
  `length` bits on the right of the counter count the blocks modulo 2^length, the ones on their left don't change:
  OpenSSL carries into them, so a message that makes them go back to zero is done in two parts; 2^length blocks at
  most), `aesKw` (`EVP_aes_*_wrap`, `EVP_CIPHER_CTX_FLAG_WRAP_ALLOW`). What is longer than 1 GiB goes in parts.
- `rsaOaep` (the hash of the key for OAEP and MGF1, the label copied for OpenSSL, which frees it).
- `sign`, `verify`: HMAC (`EVP_Q_mac`, verified with `CRYPTO_memcmp`), Ed25519, RSASSA-PKCS1-v1_5, RSA-PSS (the salt
  given, MGF1 with the hash of the key), ECDSA (the hash given; OpenSSL's DER turned into `r || s` of the size of a
  coordinate, and back: a signature of another size is false).
- `pbkdf2` (`PKCS5_PBKDF2_HMAC`, counts in `int`), `hkdf` (`EVP_KDF` "HKDF"), `agree` (X25519 and ECDH: a public
  key of the same algorithm; a secret of zeros is null).

Measured on macmax (2026-12-19): an RSA key of 2048 bits 15 to 40 ms to generate, of 4096 bits 90 to 380; a pair of
P-256 0.3 ms; an ECDSA signature 16 µs.

## Tests

`tests/jsunittest/JS/JS_crypto.js` (server and frontend, 24 tests): the vectors of RFCs and of NIST (4231 and 2202
for HMAC, 5869 for HKDF, 6070 for PBKDF2-SHA-1, 8032 for Ed25519, 7748 for X25519, 3394 for AES-KW, SP 800-38A for
AES-CBC and AES-CTR, the cases of GCM), and what another implementation made (`crypto-vectors.json`, by
`crypto-vectors.py` with pyca/cryptography: RSA signatures and OAEP ciphertexts, ECDSA signatures and ECDH secrets
on the three curves, their keys in every format), both ways; the errors; keys in a `Thread`; the keys out of reach of
JavaScript that changes built-ins. Passes with the debug V8 and `--gc-interval=200`, `--stress-compaction
--verify-heap`, `--stress-scavenge=50`, `--stress-incremental-marking`.

## Not done

In `ROADMAP.md` ("A crypto API").
