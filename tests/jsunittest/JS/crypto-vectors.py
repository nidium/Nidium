#!/usr/bin/env python3
"""The vectors of tests/jsunittest/JS/JS_crypto.js that come from another implementation than nidium's : made by
pyca/cryptography (pip install cryptography), with new keys each time. Also checks the values of RFCs the tests have.

    python3 crypto-vectors.py > crypto-vectors.json
"""
import base64, hashlib, hmac, json
from cryptography.hazmat.primitives import hashes, serialization, keywrap
from cryptography.hazmat.primitives.asymmetric import rsa, ec, padding
from cryptography.hazmat.primitives.asymmetric.utils import decode_dss_signature
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

b64 = lambda b: base64.b64encode(b).decode()
b64u = lambda b: base64.urlsafe_b64encode(b).decode().rstrip("=")
h = lambda b: b.hex()
out = {}

# The RFC values the tests have : checked here
assert hashlib.sha1(b"abc").hexdigest() == "a9993e364706816aba3e25717850c26c9cd0d89d"
assert hmac.new(b"Jefe", b"what do ya want for nothing?", "sha1").hexdigest() == "effcdf6ae5eb2fa2d27416d5f184df9c259a7c79"
assert hashlib.pbkdf2_hmac("sha1", b"password", b"salt", 1, 20).hex() == "0c60c80f961f0e71f3a9b524af6012062fe037a6"
assert hashlib.pbkdf2_hmac("sha1", b"password", b"salt", 2, 20).hex() == "ea6c014dc72d6f8ccd1ed92ace1d41f0d8de8957"
key = bytes.fromhex("2b7e151628aed2a6abf7158809cf4f3c")
e = Cipher(algorithms.AES(key), modes.CBC(bytes.fromhex("000102030405060708090a0b0c0d0e0f"))).encryptor()
assert (e.update(bytes.fromhex("6bc1bee22e409f96e93d7e117393172a")) + e.finalize()).hex() == "7649abac8119b246cee98e9b12e9197d"
e = Cipher(algorithms.AES(key), modes.CTR(bytes.fromhex("f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff"))).encryptor()
assert (e.update(bytes.fromhex("6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51")) + e.finalize()).hex() == "874d6191b620e3261bef6864990db6ce9806f66b7970fdff8617187bb9fffdff"
assert keywrap.aes_key_wrap(bytes.fromhex("000102030405060708090a0b0c0d0e0f"), bytes.fromhex("00112233445566778899aabbccddeeff")).hex() == "1fa68b0a8112b447aef34bd8fb5a7b829d3e862371d2cfe5"
# AES-CBC of 16 bytes with the padding of PKCS #7 : the vector, then a block of 16
e = Cipher(algorithms.AES(key), modes.CBC(bytes.fromhex("000102030405060708090a0b0c0d0e0f"))).encryptor()
out["cbcPadded"] = h(e.update(bytes.fromhex("6bc1bee22e409f96e93d7e117393172a") + bytes([16] * 16)) + e.finalize())

# RSA (1024 bits : quick), its formats, and what pyca makes with it
rsaKey = rsa.generate_private_key(public_exponent=65537, key_size=1024)
n = rsaKey.private_numbers()
num = lambda x: b64u(x.to_bytes((x.bit_length() + 7) // 8, "big"))
out["rsa"] = {
    "pkcs8": b64(rsaKey.private_bytes(serialization.Encoding.DER, serialization.PrivateFormat.PKCS8, serialization.NoEncryption())),
    "spki": b64(rsaKey.public_key().public_bytes(serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo)),
    "jwk": {"kty": "RSA", "n": num(n.public_numbers.n), "e": num(n.public_numbers.e), "d": num(n.d), "p": num(n.p),
            "q": num(n.q), "dp": num(n.dmp1), "dq": num(n.dmq1), "qi": num(n.iqmp)},
    "pkcs1Sha256": h(rsaKey.sign(b"hello", padding.PKCS1v15(), hashes.SHA256())),
    "pssSha256Salt32": h(rsaKey.sign(b"hello", padding.PSS(mgf=padding.MGF1(hashes.SHA256()), salt_length=32), hashes.SHA256())),
    "oaepSha256Label": h(rsaKey.public_key().encrypt(b"hello", padding.OAEP(mgf=padding.MGF1(hashes.SHA256()), algorithm=hashes.SHA256(), label=b"label"))),
    "oaepSha1": h(rsaKey.public_key().encrypt(b"hello", padding.OAEP(mgf=padding.MGF1(hashes.SHA1()), algorithm=hashes.SHA1(), label=None))),
}

# The curves of NIST : ECDSA as IEEE P1363 (r || s), the formats, ECDH
curves = {"P-256": (ec.SECP256R1(), hashes.SHA256(), 32), "P-384": (ec.SECP384R1(), hashes.SHA384(), 48), "P-521": (ec.SECP521R1(), hashes.SHA512(), 66)}
out["ec"] = {}
for name, (curve, hashAlg, size) in curves.items():
    priv = ec.generate_private_key(curve)
    r, s = decode_dss_signature(priv.sign(b"hello", ec.ECDSA(hashAlg)))
    pn = priv.private_numbers()
    other = ec.generate_private_key(curve)
    out["ec"][name] = {
        "pkcs8": b64(priv.private_bytes(serialization.Encoding.DER, serialization.PrivateFormat.PKCS8, serialization.NoEncryption())),
        "spki": b64(priv.public_key().public_bytes(serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo)),
        "raw": h(priv.public_key().public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)),
        "compressed": h(priv.public_key().public_bytes(serialization.Encoding.X962, serialization.PublicFormat.CompressedPoint)),
        "jwk": {"kty": "EC", "crv": name, "x": b64u(pn.public_numbers.x.to_bytes(size, "big")),
                "y": b64u(pn.public_numbers.y.to_bytes(size, "big")), "d": b64u(pn.private_value.to_bytes(size, "big"))},
        "signature": h(r.to_bytes(size, "big") + s.to_bytes(size, "big")),
        "otherPublic": h(other.public_key().public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)),
        "shared": h(priv.exchange(ec.ECDH(), other.public_key())),
    }

print(json.dumps(out, indent=1))
