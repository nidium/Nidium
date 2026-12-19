/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSCrypto.h"

#include <limits.h>
#include <string.h>

#include <memory>
#include <vector>

#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/param_build.h>
#include <openssl/params.h>
#include <openssl/rand.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>

#include "Binding/JSUtils.h"
#include "Binding/JSCryptoScript.h"

/*
    The cryptography of Web Crypto (JSCryptoScript.h has the rest), on OpenSSL's libcrypto : the library TLS
    links already. Keys are JSCryptoKey objects, which only the natives read : they check the algorithm, the type,
    the usages and the extractable flag of a key at each operation, whatever the script asks. The lengths of
    buffers are the ones V8 gives. What OpenSSL refuses throws, and the script makes the error of the
    specification of it.
*/

namespace Nidium {
namespace Binding {

JSCryptoKey::~JSCryptoKey()
{
    if (!m_Secret.empty()) {
        OPENSSL_cleanse(m_Secret.data(), m_Secret.size());
    }

    EVP_PKEY_free(m_Key);
}

namespace {

// {{{ Helpers
enum HashKind {
    kHash_SHA256 = 0,
    kHash_SHA384 = 1,
    kHash_SHA512 = 2,
    kHash_SHA1   = 3
};

const EVP_MD *HashOf(int kind)
{
    switch (kind) {
        case kHash_SHA256:
            return EVP_sha256();
        case kHash_SHA384:
            return EVP_sha384();
        case kHash_SHA512:
            return EVP_sha512();
        case kHash_SHA1:
            return EVP_sha1();
    }

    return nullptr;
}

const char *HashName(int kind)
{
    switch (kind) {
        case kHash_SHA256:
            return "SHA256";
        case kHash_SHA384:
            return "SHA384";
        case kHash_SHA512:
            return "SHA512";
        case kHash_SHA1:
            return "SHA1";
    }

    return nullptr;
}

/* The curves of NIST : their names in the specification and in OpenSSL, and the bytes of a coordinate */
const struct
{
    const char *name;
    const char *group;
    size_t size;
} kCurves[] = { { "P-256", "prime256v1", 32 },
                { "P-384", "secp384r1", 48 },
                { "P-521", "secp521r1", 66 } };

const char *GroupOf(const std::string &curve)
{
    for (const auto &one : kCurves) {
        if (curve == one.name) {
            return one.group;
        }
    }

    return nullptr;
}

/* The curve of an EC key : its name in the specification, and the bytes of a coordinate (0 : not one of NIST) */
const char *CurveOf(EVP_PKEY *key, size_t *size)
{
    char group[64];
    size_t len = 0;

    *size = 0;

    if (EVP_PKEY_get_utf8_string_param(key, OSSL_PKEY_PARAM_GROUP_NAME, group,
                                       sizeof(group), &len)
        != 1) {
        return nullptr;
    }

    for (const auto &one : kCurves) {
        /* (OpenSSL may give the name of NIST too) */
        if (strcmp(group, one.group) == 0 || strcmp(group, one.name) == 0) {
            *size = one.size;
            return one.name;
        }
    }

    return nullptr;
}

/* A byte that is there, for what is empty (a buffer of no length may have no memory) */
const unsigned char kNothing = 0;

/* The bytes of an ArrayBuffer or a view : valid until JS runs or memory is asked to the engine */
bool BytesOf(v8::Local<v8::Value> value,
             const unsigned char **data,
             size_t *len)
{
    uint8_t *bytes = nullptr;

    if (value.IsEmpty() || !JSUtils::GetBufferData(value, &bytes, len)) {
        return false;
    }

    *data = bytes != nullptr ? bytes : &kNothing;

    return true;
}

bool HashKindOf(v8::Local<v8::Value> value, int *kind)
{
    *kind = value->IsInt32() ? value.As<v8::Int32>()->Value() : -1;

    return HashOf(*kind) != nullptr;
}

std::string StringOf(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    if (!value->IsString()) {
        return "";
    }

    JSAutoByteString str(cx, value.As<v8::String>());

    return str.ptr() ? str.ptr() : "";
}

/* A secret of C++, wiped when it goes */
struct Secret
{
    std::vector<unsigned char> bytes;

    explicit Secret(size_t len) : bytes(len)
    {
    }

    ~Secret()
    {
        if (!bytes.empty()) {
            OPENSSL_cleanse(bytes.data(), bytes.size());
        }
    }

    unsigned char *data()
    {
        return bytes.empty() ? const_cast<unsigned char *>(&kNothing)
                             : bytes.data();
    }
};

template<typename T, void (*Free)(T *)>
struct Deleter
{
    void operator()(T *object) const
    {
        Free(object);
    }
};

void FreeBN(BIGNUM *bn)
{
    BN_clear_free(bn);
}

typedef std::unique_ptr<EVP_PKEY, Deleter<EVP_PKEY, EVP_PKEY_free>> Pkey;
typedef std::unique_ptr<EVP_MD_CTX, Deleter<EVP_MD_CTX, EVP_MD_CTX_free>> MdCtx;
typedef std::unique_ptr<EVP_PKEY_CTX, Deleter<EVP_PKEY_CTX, EVP_PKEY_CTX_free>>
    PkeyCtx;
typedef std::unique_ptr<EVP_CIPHER_CTX,
                        Deleter<EVP_CIPHER_CTX, EVP_CIPHER_CTX_free>>
    CipherCtx;
typedef std::unique_ptr<EVP_KDF_CTX, Deleter<EVP_KDF_CTX, EVP_KDF_CTX_free>>
    KdfCtx;
typedef std::unique_ptr<BIGNUM, Deleter<BIGNUM, FreeBN>> Bignum;
typedef std::unique_ptr<OSSL_PARAM_BLD,
                        Deleter<OSSL_PARAM_BLD, OSSL_PARAM_BLD_free>>
    ParamBld;
typedef std::unique_ptr<OSSL_PARAM, Deleter<OSSL_PARAM, OSSL_PARAM_free>>
    Params;
typedef std::unique_ptr<ECDSA_SIG, Deleter<ECDSA_SIG, ECDSA_SIG_free>> EcdsaSig;
typedef std::unique_ptr<PKCS8_PRIV_KEY_INFO,
                        Deleter<PKCS8_PRIV_KEY_INFO, PKCS8_PRIV_KEY_INFO_free>>
    P8Info;

v8::Local<v8::ArrayBuffer> BufferOf(v8::Isolate *cx,
                                    const unsigned char *data,
                                    size_t len)
{
    return JSUtils::NewArrayBufferWithCopiedContents(cx, len, data);
}

bool Returns(v8::Isolate *cx,
             JSCallArgs &args,
             const unsigned char *data,
             size_t len)
{
    v8::Local<v8::ArrayBuffer> buffer = BufferOf(cx, data, len);

    if (buffer.IsEmpty()) {
        return false;
    }

    args.rval().setObject(buffer);

    return true;
}

/* What the script should never give, or what OpenSSL refused : the script makes the error of it */
bool Fail(v8::Isolate *cx, const char *what)
{
    return JSUtils::ThrowTypeError(cx, what);
}

/* OpenSSL counts in int : what is longer goes in parts */
const size_t kPart = 1 << 30;

uint32_t UsageOf(const std::string &name)
{
    static const struct
    {
        const char *name;
        uint32_t usage;
    } kUsages[] = { { "encrypt", JSCryptoKey::kUsage_Encrypt },
                    { "decrypt", JSCryptoKey::kUsage_Decrypt },
                    { "sign", JSCryptoKey::kUsage_Sign },
                    { "verify", JSCryptoKey::kUsage_Verify },
                    { "deriveKey", JSCryptoKey::kUsage_DeriveKey },
                    { "deriveBits", JSCryptoKey::kUsage_DeriveBits },
                    { "wrapKey", JSCryptoKey::kUsage_WrapKey },
                    { "unwrapKey", JSCryptoKey::kUsage_UnwrapKey } };

    for (const auto &one : kUsages) {
        if (name == one.name) {
            return one.usage;
        }
    }

    return 0;
}

/* The usages of an array of their names */
bool UsagesOf(v8::Isolate *cx, v8::Local<v8::Value> value, uint32_t *usages)
{
    *usages = 0;

    if (!value->IsArray()) {
        return false;
    }

    v8::Local<v8::Array> array     = value.As<v8::Array>();
    v8::Local<v8::Context> context = cx->GetCurrentContext();

    for (uint32_t i = 0; i < array->Length(); i++) {
        v8::Local<v8::Value> item;

        if (!array->Get(context, i).ToLocal(&item)) {
            return false;
        }

        const uint32_t usage = UsageOf(StringOf(cx, item));

        if (usage == 0) {
            return false;
        }

        *usages |= usage;
    }

    return true;
}

/*
    The key of an argument, for an operation : of |algorithm| (one of a list, separated by commas), of |type| (any
    when -1), and allowed to |usage| (its name, from the script : never what the application gives)
*/
JSCryptoKey *KeyFor(v8::Isolate *cx,
                    v8::Local<v8::Value> value,
                    const char *algorithms,
                    int type,
                    v8::Local<v8::Value> usage)
{
    JSCryptoKey *key = JSCryptoKey::GetInstance(value, cx);

    if (!key) {
        Fail(cx, "crypto : not a key");
        return nullptr;
    }

    /* The algorithm : one of |algorithms|, whole */
    bool found = false;

    for (const char *at = algorithms; *at;) {
        const char *end  = strchr(at, ',');
        const size_t len = end ? static_cast<size_t>(end - at) : strlen(at);

        if (key->m_Algorithm.size() == len
            && key->m_Algorithm.compare(0, len, at, len) == 0) {
            found = true;
            break;
        }

        at += len + (end ? 1 : 0);
    }

    if (!found) {
        Fail(cx, "crypto : a key of another algorithm");
        return nullptr;
    }

    if (type >= 0 && key->m_Type != type) {
        Fail(cx, "crypto : a key of another type");
        return nullptr;
    }

    const uint32_t needed = UsageOf(StringOf(cx, usage));

    if (needed == 0 || !(key->m_Usages & needed)) {
        Fail(cx, "crypto : the key can't be used for that");
        return nullptr;
    }

    return key;
}

/* An object of the script for a new key */
bool ReturnsKey(v8::Isolate *cx, JSCallArgs &args, JSCryptoKey *key)
{
    v8::Local<v8::Object> obj = JSCryptoKey::CreateObject(cx, key);

    if (obj.IsEmpty()) {
        return false;
    }

    args.rval().setObject(obj);

    return true;
}

/* The public key of a private one, alone : what is made of its SubjectPublicKeyInfo */
EVP_PKEY *PublicPart(EVP_PKEY *key)
{
    unsigned char *der = nullptr;
    const int len      = i2d_PUBKEY(key, &der);

    if (len <= 0) {
        return nullptr;
    }

    const unsigned char *at = der;
    EVP_PKEY *pub           = d2i_PUBKEY(nullptr, &at, len);

    OPENSSL_free(der);

    return pub;
}

/* Whether OpenSSL's key is one of |algorithm| (of |curve| for the curves of NIST) */
bool KeyIsOf(EVP_PKEY *key,
             const std::string &algorithm,
             const std::string &curve)
{
    if (algorithm == "Ed25519") {
        return EVP_PKEY_get_base_id(key) == EVP_PKEY_ED25519;
    }

    if (algorithm == "X25519") {
        return EVP_PKEY_get_base_id(key) == EVP_PKEY_X25519;
    }

    if (algorithm == "ECDSA" || algorithm == "ECDH") {
        size_t size;
        const char *name = EVP_PKEY_get_base_id(key) == EVP_PKEY_EC
                               ? CurveOf(key, &size)
                               : nullptr;

        return name && curve == name;
    }

    /* RSA : rsaEncryption, as browsers take (not RSASSA-PSS of RFC 4055) */
    return EVP_PKEY_get_base_id(key) == EVP_PKEY_RSA;
}

bool IsAsymmetric(const std::string &algorithm)
{
    return algorithm == "Ed25519" || algorithm == "X25519"
           || algorithm == "ECDSA" || algorithm == "ECDH"
           || algorithm == "RSASSA-PKCS1-v1_5" || algorithm == "RSA-PSS"
           || algorithm == "RSA-OAEP";
}

/* A big integer of OpenSSL's key, big-endian, without the zeros before (|size| : with them, to that size) */
bool BignumOf(EVP_PKEY *key,
              const char *param,
              size_t size,
              std::vector<unsigned char> *out)
{
    BIGNUM *raw = nullptr;

    if (EVP_PKEY_get_bn_param(key, param, &raw) != 1) {
        return false;
    }

    Bignum bn(raw);

    out->assign(size ? size : static_cast<size_t>(BN_num_bytes(bn.get())), 0);

    return size ? BN_bn2binpad(bn.get(), out->data(), static_cast<int>(size))
                      == static_cast<int>(size)
                : BN_bn2bin(bn.get(), out->data())
                      == static_cast<int>(out->size());
}

/* The encoded point of the public key of an EC key (uncompressed : 04, x, y) */
bool PointOf(EVP_PKEY *key, std::vector<unsigned char> *out)
{
    size_t len = 0;

    if (EVP_PKEY_get_octet_string_param(key, OSSL_PKEY_PARAM_ENCODED_PUBLIC_KEY,
                                        nullptr, 0, &len)
        != 1) {
        return false;
    }

    out->resize(len);

    return EVP_PKEY_get_octet_string_param(
               key, OSSL_PKEY_PARAM_ENCODED_PUBLIC_KEY, out->data(), len, &len)
               == 1
           && len == out->size() && len > 0 && (*out)[0] == 0x04;
}

/* Sets |name| of |obj| to a Uint8Array of |bytes| */
bool SetBytes(v8::Isolate *cx,
              v8::Local<v8::Object> obj,
              const char *name,
              const std::vector<unsigned char> &bytes)
{
    v8::Local<v8::ArrayBuffer> buffer
        = BufferOf(cx, bytes.data(), bytes.size());

    if (buffer.IsEmpty()) {
        return false;
    }

    return obj
        ->Set(cx->GetCurrentContext(), JSUtils::Name(cx, name),
              v8::Uint8Array::New(buffer, 0, bytes.size()))
        .FromMaybe(false);
}

/* The Uint8Array |name| of the object |fields| (a JWK the script decoded), empty when it isn't there */
bool FieldOf(v8::Isolate *cx,
             v8::Local<v8::Object> fields,
             const char *name,
             std::vector<unsigned char> *out)
{
    v8::Local<v8::Value> value;

    out->clear();

    if (!fields->Get(cx->GetCurrentContext(), JSUtils::Name(cx, name))
             .ToLocal(&value)) {
        return false;
    }

    if (value->IsUndefined()) {
        return true;
    }

    const unsigned char *data;
    size_t len;

    if (!value->IsUint8Array() || !BytesOf(value, &data, &len)) {
        return false;
    }

    out->assign(data, data + len);

    return true;
}
// }}}

// {{{ Hashes, random
/* random(view) : its bytes, random */
bool Crypto_random(v8::Isolate *cx, JSCallArgs &args)
{
    uint8_t *data = nullptr;
    size_t len    = 0;

    if (!args.get(0)->IsArrayBufferView()
        || !JSUtils::GetBufferData(args.get(0), &data, &len)) {
        return Fail(cx, "crypto.random : not a view");
    }

    for (size_t done = 0; done < len; done += kPart) {
        const size_t part = len - done < kPart ? len - done : kPart;

        if (RAND_bytes(data + done, static_cast<int>(part)) != 1) {
            return Fail(cx,
                        "crypto.random : the generator of random bytes failed");
        }
    }

    return true;
}

/* digest(kind, data) : its hash */
bool Crypto_digest(v8::Isolate *cx, JSCallArgs &args)
{
    int kind;
    const unsigned char *data;
    size_t len;

    if (!HashKindOf(args.get(0), &kind) || !BytesOf(args.get(1), &data, &len)) {
        return Fail(cx, "crypto.digest : invalid arguments");
    }

    unsigned char out[EVP_MAX_MD_SIZE];
    unsigned int written = 0;

    if (EVP_Digest(data, len, out, &written, HashOf(kind), nullptr) != 1) {
        return Fail(cx, "crypto.digest : failed");
    }

    return Returns(cx, args, out, written);
}
// }}}

// {{{ Keys
/* importSecret(algorithm, hash, bytes, extractable, usages) : a secret key of these bytes */
bool Crypto_importSecret(v8::Isolate *cx, JSCallArgs &args)
{
    const std::string algorithm = StringOf(cx, args.get(0));
    const int hash
        = args.get(1)->IsInt32() ? args.get(1).As<v8::Int32>()->Value() : -1;
    const unsigned char *data;
    size_t len;
    uint32_t usages;

    if (algorithm.empty() || IsAsymmetric(algorithm)
        || !BytesOf(args.get(2), &data, &len)
        || !UsagesOf(cx, args.get(4), &usages)) {
        return Fail(cx, "crypto.importSecret : invalid arguments");
    }

    JSCryptoKey *key = new JSCryptoKey(JSCryptoKey::kType_Secret, algorithm,
                                       hash, args.get(3)->IsTrue(), usages);

    key->m_Secret.assign(data, data + len);

    return ReturnsKey(cx, args, key);
}

/* generateSecret(algorithm, hash, bits, extractable, usages) : a random secret key of |bits| */
bool Crypto_generateSecret(v8::Isolate *cx, JSCallArgs &args)
{
    const std::string algorithm = StringOf(cx, args.get(0));
    const int hash
        = args.get(1)->IsInt32() ? args.get(1).As<v8::Int32>()->Value() : -1;
    uint32_t usages;

    if (algorithm.empty() || IsAsymmetric(algorithm) || !args.get(2)->IsUint32()
        || args.get(2).As<v8::Uint32>()->Value() == 0
        || !UsagesOf(cx, args.get(4), &usages)) {
        return Fail(cx, "crypto.generateSecret : invalid arguments");
    }

    const uint32_t bits = args.get(2).As<v8::Uint32>()->Value();
    JSCryptoKey *key    = new JSCryptoKey(JSCryptoKey::kType_Secret, algorithm,
                                          hash, args.get(3)->IsTrue(), usages);

    key->m_Secret.resize((bits + 7) / 8);

    if (RAND_bytes(key->m_Secret.data(), static_cast<int>(key->m_Secret.size()))
        != 1) {
        delete key;
        return Fail(
            cx, "crypto.generateSecret : the generator of random bytes failed");
    }

    /* The bits that aren't the key's are zeros */
    if (bits % 8) {
        key->m_Secret.back()
            &= static_cast<unsigned char>(0xFF << (8 - bits % 8));
    }

    return ReturnsKey(cx, args, key);
}

/* OpenSSL's key of a JWK the script decoded (each member a Uint8Array) : RSA, EC or OKP */
EVP_PKEY *KeyOfJwk(v8::Isolate *cx,
                   const std::string &algorithm,
                   const std::string &curve,
                   v8::Local<v8::Object> fields,
                   bool *isPrivate)
{
    std::vector<unsigned char> d;

    if (!FieldOf(cx, fields, "d", &d)) {
        return nullptr;
    }

    *isPrivate = !d.empty();

    if (algorithm == "Ed25519" || algorithm == "X25519") {
        std::vector<unsigned char> x;
        const int type
            = algorithm == "Ed25519" ? EVP_PKEY_ED25519 : EVP_PKEY_X25519;

        if (!FieldOf(cx, fields, "x", &x) || x.size() != 32) {
            return nullptr;
        }

        Pkey key(*isPrivate ? EVP_PKEY_new_raw_private_key(type, nullptr,
                                                           d.data(), d.size())
                            : EVP_PKEY_new_raw_public_key(type, nullptr,
                                                          x.data(), x.size()));
        unsigned char pub[32];
        size_t pubLen = sizeof(pub);

        OPENSSL_cleanse(d.data(), d.size());

        /* x is the public key of d */
        if (!key
            || (*isPrivate
                && (EVP_PKEY_get_raw_public_key(key.get(), pub, &pubLen) != 1
                    || pubLen != 32
                    || CRYPTO_memcmp(pub, x.data(), 32) != 0))) {
            return nullptr;
        }

        return key.release();
    }

    ParamBld bld(OSSL_PARAM_BLD_new());
    /* What the builder refers to, until it makes the parameters : the numbers, the point */
    std::vector<Bignum> numbers;
    std::vector<unsigned char> point(1, 0x04);
    const char *type = nullptr;
    int selection    = *isPrivate ? EVP_PKEY_KEYPAIR : EVP_PKEY_PUBLIC_KEY;

    if (!bld) {
        return nullptr;
    }

    auto number = [&](const char *param,
                      const std::vector<unsigned char> &bytes) {
        Bignum bn(
            BN_bin2bn(bytes.data(), static_cast<int>(bytes.size()), nullptr));

        if (!bn || OSSL_PARAM_BLD_push_BN(bld.get(), param, bn.get()) != 1) {
            return false;
        }

        numbers.push_back(std::move(bn));

        return true;
    };

    if (algorithm == "ECDSA" || algorithm == "ECDH") {
        std::vector<unsigned char> x, y;
        const char *group = GroupOf(curve);
        size_t size       = 0;

        for (const auto &one : kCurves) {
            if (curve == one.name) {
                size = one.size;
            }
        }

        if (!group || !FieldOf(cx, fields, "x", &x)
            || !FieldOf(cx, fields, "y", &y) || x.size() != size
            || y.size() != size || (*isPrivate && d.size() != size)) {
            return nullptr;
        }

        point.insert(point.end(), x.begin(), x.end());
        point.insert(point.end(), y.begin(), y.end());

        if (OSSL_PARAM_BLD_push_utf8_string(
                bld.get(), OSSL_PKEY_PARAM_GROUP_NAME, group, 0)
                != 1
            || OSSL_PARAM_BLD_push_octet_string(bld.get(),
                                                OSSL_PKEY_PARAM_PUB_KEY,
                                                point.data(), point.size())
                   != 1
            || (*isPrivate && !number(OSSL_PKEY_PARAM_PRIV_KEY, d))) {
            return nullptr;
        }

        type = "EC";
    } else {
        /* RSA : n and e, and d with the factors and the exponents of the CRT */
        static const struct
        {
            const char *member;
            const char *param;
        } kMembers[] = { { "n", OSSL_PKEY_PARAM_RSA_N },
                         { "e", OSSL_PKEY_PARAM_RSA_E },
                         { "d", OSSL_PKEY_PARAM_RSA_D },
                         { "p", OSSL_PKEY_PARAM_RSA_FACTOR1 },
                         { "q", OSSL_PKEY_PARAM_RSA_FACTOR2 },
                         { "dp", OSSL_PKEY_PARAM_RSA_EXPONENT1 },
                         { "dq", OSSL_PKEY_PARAM_RSA_EXPONENT2 },
                         { "qi", OSSL_PKEY_PARAM_RSA_COEFFICIENT1 } };

        for (const auto &one : kMembers) {
            std::vector<unsigned char> bytes;

            if (!FieldOf(cx, fields, one.member, &bytes)) {
                return nullptr;
            }

            const bool needed = one.param == OSSL_PKEY_PARAM_RSA_N
                                || one.param == OSSL_PKEY_PARAM_RSA_E
                                || *isPrivate;

            if (bytes.empty() != !needed
                || (!bytes.empty() && !number(one.param, bytes))) {
                OPENSSL_cleanse(bytes.data(), bytes.size());
                return nullptr;
            }

            OPENSSL_cleanse(bytes.data(), bytes.size());
        }

        type = "RSA";
    }

    OPENSSL_cleanse(d.data(), d.size());

    Params params(OSSL_PARAM_BLD_to_param(bld.get()));
    PkeyCtx ctx(EVP_PKEY_CTX_new_from_name(nullptr, type, nullptr));
    EVP_PKEY *key = nullptr;

    if (!params || !ctx || EVP_PKEY_fromdata_init(ctx.get()) != 1
        || EVP_PKEY_fromdata(ctx.get(), &key, selection, params.get()) != 1) {
        return nullptr;
    }

    return key;
}

/*
    importKey(algorithm, hash, format, data, curve, extractable, usages) : a public or private key ("raw" and "spki"
    : public, "pkcs8" : private, "jwk" : the members the script decoded, private when it has d). Checked : of the
    algorithm (and the curve), and valid (a point on its curve, an RSA key whose parts agree).
*/
bool Crypto_importKey(v8::Isolate *cx, JSCallArgs &args)
{
    const std::string algorithm = StringOf(cx, args.get(0));
    const int hash
        = args.get(1)->IsInt32() ? args.get(1).As<v8::Int32>()->Value() : -1;
    const std::string format = StringOf(cx, args.get(2));
    const std::string curve  = StringOf(cx, args.get(4));
    uint32_t usages;

    if (!IsAsymmetric(algorithm) || !UsagesOf(cx, args.get(6), &usages)) {
        return Fail(cx, "crypto.importKey : invalid arguments");
    }

    Pkey key;
    bool isPrivate = false;

    if (format == "jwk") {
        if (!args.get(3)->IsObject()) {
            return Fail(cx, "crypto.importKey : invalid arguments");
        }

        key.reset(KeyOfJwk(cx, algorithm, curve, args.get(3).As<v8::Object>(),
                           &isPrivate));
    } else {
        const unsigned char *data;
        size_t len;

        if (!BytesOf(args.get(3), &data, &len) || len > INT_MAX) {
            return Fail(cx, "crypto.importKey : invalid arguments");
        }

        const unsigned char *at = data;

        if (format == "spki") {
            key.reset(d2i_PUBKEY(nullptr, &at, static_cast<long>(len)));
        } else if (format == "pkcs8") {
            P8Info info(
                d2i_PKCS8_PRIV_KEY_INFO(nullptr, &at, static_cast<long>(len)));

            key.reset(info ? EVP_PKCS82PKEY(info.get()) : nullptr);
            isPrivate = true;
        } else if (format == "raw"
                   && (algorithm == "Ed25519" || algorithm == "X25519")) {
            key.reset(EVP_PKEY_new_raw_public_key(
                algorithm == "Ed25519" ? EVP_PKEY_ED25519 : EVP_PKEY_X25519,
                nullptr, data, len));
            at = data + len;
        } else if (format == "raw"
                   && (algorithm == "ECDSA" || algorithm == "ECDH")
                   && GroupOf(curve)) {
            /* A point, uncompressed or compressed */
            ParamBld bld(OSSL_PARAM_BLD_new());
            Params params;
            PkeyCtx ctx(EVP_PKEY_CTX_new_from_name(nullptr, "EC", nullptr));
            EVP_PKEY *made = nullptr;

            if (bld && ctx
                && OSSL_PARAM_BLD_push_utf8_string(
                       bld.get(), OSSL_PKEY_PARAM_GROUP_NAME, GroupOf(curve), 0)
                       == 1
                && OSSL_PARAM_BLD_push_octet_string(
                       bld.get(), OSSL_PKEY_PARAM_PUB_KEY, data, len)
                       == 1) {
                params.reset(OSSL_PARAM_BLD_to_param(bld.get()));
            }

            if (params && EVP_PKEY_fromdata_init(ctx.get()) == 1
                && EVP_PKEY_fromdata(ctx.get(), &made, EVP_PKEY_PUBLIC_KEY,
                                     params.get())
                       == 1) {
                key.reset(made);
            }

            at = data + len;
        }

        /* Nothing after what was read */
        if (key && at != data + len) {
            key.reset();
        }
    }

    if (!key || !KeyIsOf(key.get(), algorithm, curve)) {
        return Fail(cx, "crypto.importKey : not a key of this algorithm");
    }

    /* A point on its curve, an RSA key whose parts agree */
    PkeyCtx check(EVP_PKEY_CTX_new_from_pkey(nullptr, key.get(), nullptr));
    const bool okp = algorithm == "Ed25519" || algorithm == "X25519";

    if (!okp
        && (!check
            || (isPrivate ? EVP_PKEY_check(check.get())
                          : EVP_PKEY_public_check(check.get()))
                   != 1)) {
        return Fail(cx, "crypto.importKey : the key isn't valid");
    }

    JSCryptoKey *made = new JSCryptoKey(
        isPrivate ? JSCryptoKey::kType_Private : JSCryptoKey::kType_Public,
        algorithm, hash, args.get(5)->IsTrue(), usages);

    made->m_Key = key.release();

    return ReturnsKey(cx, args, made);
}

/*
    generatePair(algorithm, hash, curve, bits, exponent, extractable, publicUsages, privateUsages) : [public,
    private], a new pair of keys of RSA (|bits|, |exponent|), of a curve of NIST, of Ed25519 or X25519
*/
bool Crypto_generatePair(v8::Isolate *cx, JSCallArgs &args)
{
    const std::string algorithm = StringOf(cx, args.get(0));
    const int hash
        = args.get(1)->IsInt32() ? args.get(1).As<v8::Int32>()->Value() : -1;
    const std::string curve = StringOf(cx, args.get(2));
    uint32_t publicUsages, privateUsages;

    if (!IsAsymmetric(algorithm) || !UsagesOf(cx, args.get(6), &publicUsages)
        || !UsagesOf(cx, args.get(7), &privateUsages)) {
        return Fail(cx, "crypto.generatePair : invalid arguments");
    }

    const bool rsa = algorithm.compare(0, 3, "RSA") == 0;
    const bool ec  = algorithm == "ECDSA" || algorithm == "ECDH";
    PkeyCtx ctx(EVP_PKEY_CTX_new_from_name(nullptr,
                                           rsa                      ? "RSA"
                                           : ec                     ? "EC"
                                           : algorithm == "Ed25519" ? "ED25519"
                                                                    : "X25519",
                                           nullptr));

    if (!ctx || EVP_PKEY_keygen_init(ctx.get()) != 1) {
        return Fail(cx, "crypto.generatePair : failed");
    }

    if (rsa) {
        const unsigned char *exponent;
        size_t exponentLen;

        if (!args.get(3)->IsUint32()
            || !BytesOf(args.get(4), &exponent, &exponentLen)
            || exponentLen > 8) {
            return Fail(cx, "crypto.generatePair : invalid arguments");
        }

        Bignum e(BN_bin2bn(exponent, static_cast<int>(exponentLen), nullptr));

        if (!e
            || EVP_PKEY_CTX_set_rsa_keygen_bits(
                   ctx.get(),
                   static_cast<int>(args.get(3).As<v8::Uint32>()->Value()))
                   != 1
            || EVP_PKEY_CTX_set1_rsa_keygen_pubexp(ctx.get(), e.get()) != 1) {
            return Fail(cx,
                        "crypto.generatePair : invalid modulus or exponent");
        }
    } else if (ec) {
        if (!GroupOf(curve)
            || EVP_PKEY_CTX_set_group_name(ctx.get(), GroupOf(curve)) != 1) {
            return Fail(cx, "crypto.generatePair : unknown curve");
        }
    }

    EVP_PKEY *raw = nullptr;

    if (EVP_PKEY_generate(ctx.get(), &raw) != 1) {
        return Fail(cx, "crypto.generatePair : failed");
    }

    Pkey privateKey(raw);
    Pkey publicKey(PublicPart(privateKey.get()));

    if (!publicKey) {
        return Fail(cx, "crypto.generatePair : failed");
    }

    /* The public key is always extractable */
    JSCryptoKey *pub = new JSCryptoKey(JSCryptoKey::kType_Public, algorithm,
                                       hash, true, publicUsages);
    JSCryptoKey *priv
        = new JSCryptoKey(JSCryptoKey::kType_Private, algorithm, hash,
                          args.get(5)->IsTrue(), privateUsages);

    pub->m_Key  = publicKey.release();
    priv->m_Key = privateKey.release();

    v8::Local<v8::Value> keys[2] = { JSCryptoKey::CreateObject(cx, pub),
                                     JSCryptoKey::CreateObject(cx, priv) };

    if (keys[0].IsEmpty() || keys[1].IsEmpty()) {
        return false;
    }

    v8::Local<v8::Object> pair = JSUtils::NewArray(cx, keys);

    if (pair.IsEmpty()) {
        return false;
    }

    args.rval().setObject(pair);

    return true;
}

/* info(key) : what the algorithm of a key says of it { modulusLength, publicExponent } or { namedCurve } */
bool Crypto_info(v8::Isolate *cx, JSCallArgs &args)
{
    JSCryptoKey *key = JSCryptoKey::GetInstance(args.get(0), cx);

    if (!key) {
        return Fail(cx, "crypto.info : not a key");
    }

    v8::Local<v8::Object> info     = JSUtils::NewObject(cx);
    v8::Local<v8::Context> context = cx->GetCurrentContext();

    if (info.IsEmpty()) {
        return false;
    }

    if (key->m_Key && EVP_PKEY_get_base_id(key->m_Key) == EVP_PKEY_RSA) {
        std::vector<unsigned char> exponent;

        if (!BignumOf(key->m_Key, OSSL_PKEY_PARAM_RSA_E, 0, &exponent)
            || !SetBytes(cx, info, "publicExponent", exponent)
            || !info->Set(context, JSUtils::Name(cx, "modulusLength"),
                          v8::Number::New(cx, EVP_PKEY_get_bits(key->m_Key)))
                    .FromMaybe(false)) {
            return Fail(cx, "crypto.info : failed");
        }
    } else if (key->m_Key && EVP_PKEY_get_base_id(key->m_Key) == EVP_PKEY_EC) {
        size_t size;
        const char *curve = CurveOf(key->m_Key, &size);

        if (!curve
            || !info->Set(context, JSUtils::Name(cx, "namedCurve"),
                          JSUtils::NewString(cx, curve))
                    .FromMaybe(false)) {
            return Fail(cx, "crypto.info : failed");
        }
    }

    args.rval().setObject(info);

    return true;
}

/*
    exportKey(key, format) : "raw", "spki", "pkcs8" give the bytes ; "jwk" the members of its JWK that are bytes
    (k ; n, e, d, p, q, dp, dq, qi ; x, y, d), Uint8Arrays the script encodes. Only an extractable key, and only in
    the formats of its type.
*/
bool Crypto_exportKey(v8::Isolate *cx, JSCallArgs &args)
{
    JSCryptoKey *key         = JSCryptoKey::GetInstance(args.get(0), cx);
    const std::string format = StringOf(cx, args.get(1));

    if (!key || !key->m_Extractable) {
        return Fail(cx, "crypto.exportKey : the key isn't extractable");
    }

    if (key->m_Type == JSCryptoKey::kType_Secret) {
        if (format == "raw") {
            return Returns(cx, args, key->m_Secret.data(),
                           key->m_Secret.size());
        }

        v8::Local<v8::Object> jwk = JSUtils::NewObject(cx);

        if (format != "jwk" || jwk.IsEmpty()
            || !SetBytes(cx, jwk, "k", key->m_Secret)) {
            return Fail(cx, "crypto.exportKey : failed");
        }

        args.rval().setObject(jwk);

        return true;
    }

    EVP_PKEY *pkey       = key->m_Key;
    const bool isPrivate = key->m_Type == JSCryptoKey::kType_Private;
    const int base       = EVP_PKEY_get_base_id(pkey);

    if (format == "spki" || format == "pkcs8") {
        if ((format == "spki") == isPrivate) {
            return Fail(cx, "crypto.exportKey : not a format of this key");
        }

        unsigned char *der = nullptr;
        int len            = -1;

        if (format == "spki") {
            len = i2d_PUBKEY(pkey, &der);
        } else {
            P8Info info(EVP_PKEY2PKCS8(pkey));

            len = info ? i2d_PKCS8_PRIV_KEY_INFO(info.get(), &der) : -1;
        }

        if (len <= 0) {
            return Fail(cx, "crypto.exportKey : failed");
        }

        const bool ok = Returns(cx, args, der, static_cast<size_t>(len));

        OPENSSL_clear_free(der, static_cast<size_t>(len));

        return ok;
    }

    if (format == "raw") {
        std::vector<unsigned char> bytes(32);
        size_t len = bytes.size();

        if (isPrivate) {
            return Fail(cx, "crypto.exportKey : not a format of this key");
        }

        if (base == EVP_PKEY_EC) {
            if (!PointOf(pkey, &bytes)) {
                return Fail(cx, "crypto.exportKey : failed");
            }
        } else if (base != EVP_PKEY_ED25519 && base != EVP_PKEY_X25519) {
            return Fail(cx, "crypto.exportKey : not a format of this key");
        } else if (EVP_PKEY_get_raw_public_key(pkey, bytes.data(), &len) != 1) {
            return Fail(cx, "crypto.exportKey : failed");
        }

        return Returns(cx, args, bytes.data(), bytes.size());
    }

    v8::Local<v8::Object> jwk = JSUtils::NewObject(cx);

    if (format != "jwk" || jwk.IsEmpty()) {
        return Fail(cx, "crypto.exportKey : failed");
    }

    std::vector<unsigned char> bytes;

    if (base == EVP_PKEY_ED25519 || base == EVP_PKEY_X25519) {
        size_t len = 32;

        bytes.resize(32);

        if (EVP_PKEY_get_raw_public_key(pkey, bytes.data(), &len) != 1
            || !SetBytes(cx, jwk, "x", bytes)) {
            return Fail(cx, "crypto.exportKey : failed");
        }

        if (isPrivate
            && (EVP_PKEY_get_raw_private_key(pkey, bytes.data(), &len) != 1
                || !SetBytes(cx, jwk, "d", bytes))) {
            OPENSSL_cleanse(bytes.data(), bytes.size());
            return Fail(cx, "crypto.exportKey : failed");
        }
    } else if (base == EVP_PKEY_EC) {
        size_t size;

        if (!CurveOf(pkey, &size) || !PointOf(pkey, &bytes)
            || bytes.size() != 1 + 2 * size
            || !SetBytes(cx, jwk, "x",
                         std::vector<unsigned char>(bytes.begin() + 1,
                                                    bytes.begin() + 1 + size))
            || !SetBytes(cx, jwk, "y",
                         std::vector<unsigned char>(bytes.begin() + 1 + size,
                                                    bytes.end()))) {
            return Fail(cx, "crypto.exportKey : failed");
        }

        if (isPrivate
            && (!BignumOf(pkey, OSSL_PKEY_PARAM_PRIV_KEY, size, &bytes)
                || !SetBytes(cx, jwk, "d", bytes))) {
            OPENSSL_cleanse(bytes.data(), bytes.size());
            return Fail(cx, "crypto.exportKey : failed");
        }
    } else {
        static const struct
        {
            const char *member;
            const char *param;
            bool isPrivate;
        } kMembers[] = { { "n", OSSL_PKEY_PARAM_RSA_N, false },
                         { "e", OSSL_PKEY_PARAM_RSA_E, false },
                         { "d", OSSL_PKEY_PARAM_RSA_D, true },
                         { "p", OSSL_PKEY_PARAM_RSA_FACTOR1, true },
                         { "q", OSSL_PKEY_PARAM_RSA_FACTOR2, true },
                         { "dp", OSSL_PKEY_PARAM_RSA_EXPONENT1, true },
                         { "dq", OSSL_PKEY_PARAM_RSA_EXPONENT2, true },
                         { "qi", OSSL_PKEY_PARAM_RSA_COEFFICIENT1, true } };

        for (const auto &one : kMembers) {
            if (one.isPrivate && !isPrivate) {
                continue;
            }

            if (!BignumOf(pkey, one.param, 0, &bytes)
                || !SetBytes(cx, jwk, one.member, bytes)) {
                OPENSSL_cleanse(bytes.data(), bytes.size());
                return Fail(cx, "crypto.exportKey : failed");
            }
        }
    }

    OPENSSL_cleanse(bytes.data(), bytes.size());
    args.rval().setObject(jwk);

    return true;
}
// }}}

// {{{ AES
const EVP_CIPHER *AesOf(const std::string &mode, size_t keyLen)
{
    const int size = keyLen == 16   ? 0
                     : keyLen == 24 ? 1
                     : keyLen == 32 ? 2
                                    : -1;

    if (size < 0) {
        return nullptr;
    }

    if (mode == "GCM") {
        return size == 0   ? EVP_aes_128_gcm()
               : size == 1 ? EVP_aes_192_gcm()
                           : EVP_aes_256_gcm();
    }

    if (mode == "CBC") {
        return size == 0   ? EVP_aes_128_cbc()
               : size == 1 ? EVP_aes_192_cbc()
                           : EVP_aes_256_cbc();
    }

    if (mode == "CTR") {
        return size == 0   ? EVP_aes_128_ctr()
               : size == 1 ? EVP_aes_192_ctr()
                           : EVP_aes_256_ctr();
    }

    return size == 0   ? EVP_aes_128_wrap()
           : size == 1 ? EVP_aes_192_wrap()
                       : EVP_aes_256_wrap();
}

/* Gives |len| bytes of |in| to the cipher, in parts : what it gives is appended to |out| at |total| */
bool CipherUpdate(EVP_CIPHER_CTX *ctx,
                  const unsigned char *in,
                  size_t len,
                  unsigned char *out,
                  size_t *total)
{
    for (size_t done = 0; done < len; done += kPart) {
        const size_t part = len - done < kPart ? len - done : kPart;
        int written       = 0;

        if (EVP_CipherUpdate(ctx, out ? out + *total : nullptr, &written,
                             in + done, static_cast<int>(part))
            != 1) {
            return false;
        }

        if (out) {
            *total += static_cast<size_t>(written);
        }
    }

    return true;
}

/* The key and the direction of an operation of AES : encrypt and wrapKey encrypt, decrypt and unwrapKey decrypt */
JSCryptoKey *AesKey(v8::Isolate *cx,
                    JSCallArgs &args,
                    const char *algorithm,
                    bool *encrypt)
{
    const std::string usage = StringOf(cx, args.get(1));
    JSCryptoKey *key        = KeyFor(cx, args.get(0), algorithm,
                                     JSCryptoKey::kType_Secret, args.get(1));

    *encrypt = usage == "encrypt" || usage == "wrapKey";

    if (key && args.get(2)->IsTrue() != *encrypt) {
        Fail(cx, "crypto : the key can't be used for that");
        return nullptr;
    }

    return key;
}

/*
    aesGcm(key, usage, encrypt, iv, data, additional, tagBytes) : AES-GCM, an IV of any length but 0, a tag of 4 to
    16 bytes after the text. Null when what is decrypted isn't authentic.
*/
bool Crypto_aesGcm(v8::Isolate *cx, JSCallArgs &args)
{
    bool encrypt;
    JSCryptoKey *key = AesKey(cx, args, "AES-GCM", &encrypt);
    const unsigned char *iv, *data, *additional;
    size_t ivLen, len, additionalLen;

    if (!key) {
        return false;
    }

    if (!BytesOf(args.get(3), &iv, &ivLen) || !BytesOf(args.get(4), &data, &len)
        || !BytesOf(args.get(5), &additional, &additionalLen)
        || !args.get(6)->IsInt32()) {
        return Fail(cx, "crypto.aesGcm : invalid arguments");
    }

    const int tagBytes     = args.get(6).As<v8::Int32>()->Value();
    const EVP_CIPHER *type = AesOf("GCM", key->m_Secret.size());

    if (!type || ivLen == 0 || ivLen > INT_MAX || tagBytes < 4
        || tagBytes > 16) {
        return Fail(cx, "crypto.aesGcm : invalid key, IV or tag");
    }

    if (!encrypt && len < static_cast<size_t>(tagBytes)) {
        args.rval().setNull();
        return true;
    }

    const size_t textLen = encrypt ? len : len - tagBytes;
    CipherCtx ctx(EVP_CIPHER_CTX_new());
    Secret out(textLen + 16);
    size_t total = 0;
    int written  = 0;

    if (!ctx
        || EVP_CipherInit_ex(ctx.get(), type, nullptr, nullptr, nullptr,
                             encrypt ? 1 : 0)
               != 1
        || EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN,
                               static_cast<int>(ivLen), nullptr)
               != 1
        || EVP_CipherInit_ex(ctx.get(), nullptr, nullptr, key->m_Secret.data(),
                             iv, -1)
               != 1
        || !CipherUpdate(ctx.get(), additional, additionalLen, nullptr, &total)
        || !CipherUpdate(ctx.get(), data, textLen, out.data(), &total)) {
        return Fail(cx, "crypto.aesGcm : failed");
    }

    if (!encrypt
        && EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_TAG, tagBytes,
                               const_cast<unsigned char *>(data + textLen))
               != 1) {
        return Fail(cx, "crypto.aesGcm : failed");
    }

    if (EVP_CipherFinal_ex(ctx.get(), out.data() + total, &written) != 1) {
        if (encrypt) {
            return Fail(cx, "crypto.aesGcm : failed");
        }

        /* Not authentic : what was decrypted is wiped with |out| */
        args.rval().setNull();
        return true;
    }

    total += static_cast<size_t>(written);

    if (encrypt) {
        if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, tagBytes,
                                out.data() + total)
            != 1) {
            return Fail(cx, "crypto.aesGcm : failed");
        }

        total += static_cast<size_t>(tagBytes);
    }

    return Returns(cx, args, out.data(), total);
}

/* aesCbc(key, usage, encrypt, iv, data) : AES-CBC with the padding of PKCS #7. Null when the padding is wrong */
bool Crypto_aesCbc(v8::Isolate *cx, JSCallArgs &args)
{
    bool encrypt;
    JSCryptoKey *key = AesKey(cx, args, "AES-CBC", &encrypt);
    const unsigned char *iv, *data;
    size_t ivLen, len;

    if (!key) {
        return false;
    }

    const EVP_CIPHER *type = AesOf("CBC", key->m_Secret.size());

    if (!BytesOf(args.get(3), &iv, &ivLen) || !BytesOf(args.get(4), &data, &len)
        || !type || ivLen != 16) {
        return Fail(cx, "crypto.aesCbc : invalid arguments");
    }

    CipherCtx ctx(EVP_CIPHER_CTX_new());
    Secret out(len + 16);
    size_t total = 0;
    int written  = 0;

    if (!ctx
        || EVP_CipherInit_ex(ctx.get(), type, nullptr, key->m_Secret.data(), iv,
                             encrypt ? 1 : 0)
               != 1
        || !CipherUpdate(ctx.get(), data, len, out.data(), &total)) {
        return Fail(cx, "crypto.aesCbc : failed");
    }

    if (EVP_CipherFinal_ex(ctx.get(), out.data() + total, &written) != 1) {
        if (encrypt) {
            return Fail(cx, "crypto.aesCbc : failed");
        }

        args.rval().setNull();
        return true;
    }

    return Returns(cx, args, out.data(), total + static_cast<size_t>(written));
}

/*
    aesCtr(key, usage, encrypt, counter, length, data) : AES-CTR, the |length| bits on the right of the counter
    counting the blocks (modulo 2^length : the bits on their left don't change, where OpenSSL would carry into them),
    2^length blocks at most
*/
bool Crypto_aesCtr(v8::Isolate *cx, JSCallArgs &args)
{
    bool encrypt;
    JSCryptoKey *key = AesKey(cx, args, "AES-CTR", &encrypt);
    const unsigned char *counter, *data;
    size_t counterLen, len;

    if (!key) {
        return false;
    }

    const EVP_CIPHER *type = AesOf("CTR", key->m_Secret.size());
    const int length
        = args.get(4)->IsInt32() ? args.get(4).As<v8::Int32>()->Value() : 0;

    if (!BytesOf(args.get(3), &counter, &counterLen)
        || !BytesOf(args.get(5), &data, &len) || !type || counterLen != 16
        || length < 1 || length > 128) {
        return Fail(cx, "crypto.aesCtr : invalid arguments");
    }

    unsigned __int128 value = 0;

    for (int i = 0; i < 16; i++) {
        value = (value << 8) | counter[i];
    }

    const unsigned __int128 mask
        = length == 128 ? ~static_cast<unsigned __int128>(0)
                        : ((static_cast<unsigned __int128>(1) << length) - 1);
    const unsigned __int128 blocks
        = (static_cast<unsigned __int128>(len) + 15) / 16;
    /* The blocks before the bits of the counter go back to zero */
    const unsigned __int128 before
        = length == 128 ? blocks : (mask - (value & mask)) + 1;

    if (length < 128
        && blocks > (static_cast<unsigned __int128>(1) << length)) {
        return Fail(cx,
                    "crypto.aesCtr : too long for the length of the counter");
    }

    Secret out(len);
    size_t total = 0;

    for (int part = 0; part < 2 && total < len; part++) {
        unsigned char start[16];
        const unsigned __int128 at = part == 0 ? value : (value & ~mask);
        const size_t take          = part == 0 && blocks > before
                                         ? static_cast<size_t>(before * 16)
                                         : len - total;

        for (int i = 0; i < 16; i++) {
            start[i] = static_cast<unsigned char>(at >> (8 * (15 - i)));
        }

        CipherCtx ctx(EVP_CIPHER_CTX_new());
        int written = 0;
        size_t done = total;

        if (!ctx
            || EVP_CipherInit_ex(ctx.get(), type, nullptr, key->m_Secret.data(),
                                 start, encrypt ? 1 : 0)
                   != 1
            || !CipherUpdate(ctx.get(), data + done, take, out.data(), &total)
            || EVP_CipherFinal_ex(ctx.get(), out.data() + total, &written)
                   != 1) {
            return Fail(cx, "crypto.aesCtr : failed");
        }

        total += static_cast<size_t>(written);
    }

    return Returns(cx, args, out.data(), total);
}

/* aesKw(key, usage, wrap, data) : AES-KW (RFC 3394), of 16 bytes or more by 8. Null when it isn't authentic */
bool Crypto_aesKw(v8::Isolate *cx, JSCallArgs &args)
{
    bool wrap;
    JSCryptoKey *key = AesKey(cx, args, "AES-KW", &wrap);
    const unsigned char *data;
    size_t len;

    if (!key) {
        return false;
    }

    const EVP_CIPHER *type = AesOf("KW", key->m_Secret.size());

    if (!BytesOf(args.get(3), &data, &len) || !type || len % 8 != 0
        || len < (wrap ? 16 : 24) || len > INT_MAX) {
        return Fail(cx, "crypto.aesKw : invalid arguments");
    }

    CipherCtx ctx(EVP_CIPHER_CTX_new());
    Secret out(len + 16);
    int written = 0, last = 0;

    if (!ctx) {
        return Fail(cx, "crypto.aesKw : failed");
    }

    EVP_CIPHER_CTX_set_flags(ctx.get(), EVP_CIPHER_CTX_FLAG_WRAP_ALLOW);

    if (EVP_CipherInit_ex(ctx.get(), type, nullptr, key->m_Secret.data(),
                          nullptr, wrap ? 1 : 0)
            != 1
        || EVP_CipherUpdate(ctx.get(), out.data(), &written, data,
                            static_cast<int>(len))
               != 1
        || EVP_CipherFinal_ex(ctx.get(), out.data() + written, &last) != 1) {
        if (wrap) {
            return Fail(cx, "crypto.aesKw : failed");
        }

        args.rval().setNull();
        return true;
    }

    return Returns(cx, args, out.data(), static_cast<size_t>(written + last));
}
// }}}

// {{{ RSA-OAEP, signatures
/* rsaOaep(key, usage, encrypt, label, data) : RSA-OAEP with the hash of the key for OAEP and MGF1 */
bool Crypto_rsaOaep(v8::Isolate *cx, JSCallArgs &args)
{
    const std::string usage = StringOf(cx, args.get(1));
    const bool encrypt      = usage == "encrypt" || usage == "wrapKey";
    JSCryptoKey *key        = KeyFor(cx, args.get(0), "RSA-OAEP",
                              encrypt ? JSCryptoKey::kType_Public
                                             : JSCryptoKey::kType_Private,
                                     args.get(1));
    const unsigned char *label, *data;
    size_t labelLen, len;

    if (!key) {
        return false;
    }

    if (args.get(2)->IsTrue() != encrypt
        || !BytesOf(args.get(3), &label, &labelLen)
        || !BytesOf(args.get(4), &data, &len) || !HashOf(key->m_Hash)) {
        return Fail(cx, "crypto.rsaOaep : invalid arguments");
    }

    PkeyCtx ctx(EVP_PKEY_CTX_new_from_pkey(nullptr, key->m_Key, nullptr));

    if (!ctx
        || (encrypt ? EVP_PKEY_encrypt_init(ctx.get())
                    : EVP_PKEY_decrypt_init(ctx.get()))
               != 1
        || EVP_PKEY_CTX_set_rsa_padding(ctx.get(), RSA_PKCS1_OAEP_PADDING) != 1
        || EVP_PKEY_CTX_set_rsa_oaep_md(ctx.get(), HashOf(key->m_Hash)) != 1
        || EVP_PKEY_CTX_set_rsa_mgf1_md(ctx.get(), HashOf(key->m_Hash)) != 1) {
        return Fail(cx, "crypto.rsaOaep : failed");
    }

    if (labelLen > 0) {
        void *copy = OPENSSL_memdup(label, labelLen);

        /* OpenSSL owns the copy once it took it */
        if (!copy
            || EVP_PKEY_CTX_set0_rsa_oaep_label(ctx.get(), copy,
                                                static_cast<int>(labelLen))
                   != 1) {
            OPENSSL_free(copy);
            return Fail(cx, "crypto.rsaOaep : failed");
        }
    }

    size_t outLen = 0;

    if ((encrypt ? EVP_PKEY_encrypt(ctx.get(), nullptr, &outLen, data, len)
                 : EVP_PKEY_decrypt(ctx.get(), nullptr, &outLen, data, len))
        != 1) {
        return Fail(cx, "crypto.rsaOaep : failed");
    }

    Secret out(outLen);

    if ((encrypt ? EVP_PKEY_encrypt(ctx.get(), out.data(), &outLen, data, len)
                 : EVP_PKEY_decrypt(ctx.get(), out.data(), &outLen, data, len))
        != 1) {
        return Fail(cx, "crypto.rsaOaep : failed");
    }

    return Returns(cx, args, out.data(), outLen);
}

/* The context of a signature or of its verification : its hash, its padding (RSA), started */
bool SignStart(JSCryptoKey *key,
               int hashKind,
               int saltLength,
               bool sign,
               EVP_MD_CTX *md)
{
    const std::string &algorithm = key->m_Algorithm;
    const EVP_MD *hash           = nullptr;
    EVP_PKEY_CTX *pctx           = nullptr;

    if (algorithm == "ECDSA") {
        hash = HashOf(hashKind);
    } else if (algorithm != "Ed25519") {
        hash = HashOf(key->m_Hash);
    }

    if (algorithm != "Ed25519" && !hash) {
        return false;
    }

    if ((sign ? EVP_DigestSignInit(md, &pctx, hash, nullptr, key->m_Key)
              : EVP_DigestVerifyInit(md, &pctx, hash, nullptr, key->m_Key))
        != 1) {
        return false;
    }

    if (algorithm == "RSA-PSS") {
        return saltLength >= 0
               && EVP_PKEY_CTX_set_rsa_padding(pctx, RSA_PKCS1_PSS_PADDING) == 1
               && EVP_PKEY_CTX_set_rsa_pss_saltlen(pctx, saltLength) == 1
               && EVP_PKEY_CTX_set_rsa_mgf1_md(pctx, hash) == 1;
    }

    if (algorithm == "RSASSA-PKCS1-v1_5") {
        return EVP_PKEY_CTX_set_rsa_padding(pctx, RSA_PKCS1_PADDING) == 1;
    }

    return true;
}

/* The bytes of a coordinate of the curve of an ECDSA key */
size_t CoordinateSize(JSCryptoKey *key)
{
    size_t size = 0;

    CurveOf(key->m_Key, &size);

    return size;
}

/*
    sign(key, hash, saltLength, data) : the signature of |data|. HMAC and RSA with the hash of their key, ECDSA with
    |hash| (r and s, as IEEE P1363 : the DER of OpenSSL rewritten), RSA-PSS with |saltLength|
*/
bool Crypto_sign(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Value> usage = JSUtils::NewString(cx, "sign");
    JSCryptoKey *key
        = KeyFor(cx, args.get(0),
                 "HMAC,Ed25519,RSASSA-PKCS1-v1_5,RSA-PSS,ECDSA", -1, usage);
    const unsigned char *data;
    size_t len;

    if (!key) {
        return false;
    }

    if (!BytesOf(args.get(3), &data, &len)) {
        return Fail(cx, "crypto.sign : invalid arguments");
    }

    if (key->m_Algorithm == "HMAC") {
        unsigned char out[EVP_MAX_MD_SIZE];
        size_t written = 0;

        if (!HashName(key->m_Hash)
            || !EVP_Q_mac(nullptr, "HMAC", nullptr, HashName(key->m_Hash),
                          nullptr, key->m_Secret.data(), key->m_Secret.size(),
                          data, len, out, sizeof(out), &written)) {
            return Fail(cx, "crypto.sign : failed");
        }

        return Returns(cx, args, out, written);
    }

    if (key->m_Type != JSCryptoKey::kType_Private) {
        return Fail(cx, "crypto.sign : not a private key");
    }

    const int hashKind
        = args.get(1)->IsInt32() ? args.get(1).As<v8::Int32>()->Value() : -1;
    const int saltLength
        = args.get(2)->IsInt32() ? args.get(2).As<v8::Int32>()->Value() : -1;
    MdCtx md(EVP_MD_CTX_new());
    size_t sigLen = 0;

    if (!md || !SignStart(key, hashKind, saltLength, true, md.get())
        || EVP_DigestSign(md.get(), nullptr, &sigLen, data, len) != 1) {
        return Fail(cx, "crypto.sign : failed");
    }

    std::vector<unsigned char> signature(sigLen);

    if (EVP_DigestSign(md.get(), signature.data(), &sigLen, data, len) != 1) {
        return Fail(cx, "crypto.sign : failed");
    }

    signature.resize(sigLen);

    if (key->m_Algorithm == "ECDSA") {
        /* DER -> r || s, each of the size of a coordinate */
        const size_t size       = CoordinateSize(key);
        const unsigned char *at = signature.data();
        EcdsaSig sig(
            d2i_ECDSA_SIG(nullptr, &at, static_cast<long>(signature.size())));
        const BIGNUM *r, *s;
        std::vector<unsigned char> raw(2 * size);

        if (!sig || size == 0) {
            return Fail(cx, "crypto.sign : failed");
        }

        ECDSA_SIG_get0(sig.get(), &r, &s);

        if (BN_bn2binpad(r, raw.data(), static_cast<int>(size))
                != static_cast<int>(size)
            || BN_bn2binpad(s, raw.data() + size, static_cast<int>(size))
                   != static_cast<int>(size)) {
            return Fail(cx, "crypto.sign : failed");
        }

        return Returns(cx, args, raw.data(), raw.size());
    }

    return Returns(cx, args, signature.data(), signature.size());
}

/* verify(key, hash, saltLength, data, signature) : whether |signature| is the one of |data| */
bool Crypto_verify(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Value> usage = JSUtils::NewString(cx, "verify");
    JSCryptoKey *key
        = KeyFor(cx, args.get(0),
                 "HMAC,Ed25519,RSASSA-PKCS1-v1_5,RSA-PSS,ECDSA", -1, usage);
    const unsigned char *data, *signature;
    size_t len, sigLen;

    if (!key) {
        return false;
    }

    if (!BytesOf(args.get(3), &data, &len)
        || !BytesOf(args.get(4), &signature, &sigLen)) {
        return Fail(cx, "crypto.verify : invalid arguments");
    }

    if (key->m_Algorithm == "HMAC") {
        unsigned char out[EVP_MAX_MD_SIZE];
        size_t written = 0;

        if (!HashName(key->m_Hash)
            || !EVP_Q_mac(nullptr, "HMAC", nullptr, HashName(key->m_Hash),
                          nullptr, key->m_Secret.data(), key->m_Secret.size(),
                          data, len, out, sizeof(out), &written)) {
            return Fail(cx, "crypto.verify : failed");
        }

        /* In a time that doesn't depend on what is compared */
        args.rval().setBoolean(sigLen == written
                               && CRYPTO_memcmp(out, signature, written) == 0);

        return true;
    }

    if (key->m_Type != JSCryptoKey::kType_Public) {
        return Fail(cx, "crypto.verify : not a public key");
    }

    std::vector<unsigned char> der;

    if (key->m_Algorithm == "ECDSA") {
        /* r || s -> DER : a signature of another size is false */
        const size_t size = CoordinateSize(key);

        if (size == 0 || sigLen != 2 * size) {
            args.rval().setBoolean(false);
            return true;
        }

        EcdsaSig sig(ECDSA_SIG_new());
        BIGNUM *r = BN_bin2bn(signature, static_cast<int>(size), nullptr);
        BIGNUM *s
            = BN_bin2bn(signature + size, static_cast<int>(size), nullptr);

        if (!sig || !r || !s || ECDSA_SIG_set0(sig.get(), r, s) != 1) {
            BN_free(r);
            BN_free(s);
            return Fail(cx, "crypto.verify : failed");
        }

        unsigned char *encoded = nullptr;
        const int encodedLen   = i2d_ECDSA_SIG(sig.get(), &encoded);

        if (encodedLen <= 0) {
            return Fail(cx, "crypto.verify : failed");
        }

        der.assign(encoded, encoded + encodedLen);
        OPENSSL_free(encoded);
        signature = der.data();
        sigLen    = der.size();
    }

    const int hashKind
        = args.get(1)->IsInt32() ? args.get(1).As<v8::Int32>()->Value() : -1;
    const int saltLength
        = args.get(2)->IsInt32() ? args.get(2).As<v8::Int32>()->Value() : -1;
    MdCtx md(EVP_MD_CTX_new());

    if (!md || !SignStart(key, hashKind, saltLength, false, md.get())) {
        return Fail(cx, "crypto.verify : failed");
    }

    args.rval().setBoolean(
        EVP_DigestVerify(md.get(), signature, sigLen, data, len) == 1);

    return true;
}
// }}}

// {{{ Derivations
/* pbkdf2(key, usage, hash, salt, iterations, bytes) : PBKDF2 with HMAC */
bool Crypto_pbkdf2(v8::Isolate *cx, JSCallArgs &args)
{
    JSCryptoKey *key = KeyFor(cx, args.get(0), "PBKDF2",
                              JSCryptoKey::kType_Secret, args.get(1));
    const unsigned char *salt;
    size_t saltLen;
    int kind;

    if (!key) {
        return false;
    }

    if (!HashKindOf(args.get(2), &kind)
        || !BytesOf(args.get(3), &salt, &saltLen) || !args.get(4)->IsUint32()
        || !args.get(5)->IsUint32()) {
        return Fail(cx, "crypto.pbkdf2 : invalid arguments");
    }

    const uint32_t iterations = args.get(4).As<v8::Uint32>()->Value();
    const uint32_t bytes      = args.get(5).As<v8::Uint32>()->Value();

    if (iterations == 0 || iterations > INT_MAX
        || key->m_Secret.size() > INT_MAX || saltLen > INT_MAX
        || bytes > INT_MAX) {
        return Fail(cx, "crypto.pbkdf2 : out of range");
    }

    Secret out(bytes);

    if (bytes > 0
        && PKCS5_PBKDF2_HMAC(
               reinterpret_cast<const char *>(key->m_Secret.data()),
               static_cast<int>(key->m_Secret.size()), salt,
               static_cast<int>(saltLen), static_cast<int>(iterations),
               HashOf(kind), static_cast<int>(bytes), out.data())
               != 1) {
        return Fail(cx, "crypto.pbkdf2 : failed");
    }

    return Returns(cx, args, out.data(), bytes);
}

/* hkdf(key, usage, hash, salt, info, bytes) : HKDF (RFC 5869), extract then expand */
bool Crypto_hkdf(v8::Isolate *cx, JSCallArgs &args)
{
    JSCryptoKey *key = KeyFor(cx, args.get(0), "HKDF",
                              JSCryptoKey::kType_Secret, args.get(1));
    const unsigned char *salt, *info;
    size_t saltLen, infoLen;
    int kind;

    if (!key) {
        return false;
    }

    if (!HashKindOf(args.get(2), &kind)
        || !BytesOf(args.get(3), &salt, &saltLen)
        || !BytesOf(args.get(4), &info, &infoLen) || !args.get(5)->IsUint32()) {
        return Fail(cx, "crypto.hkdf : invalid arguments");
    }

    const size_t bytes = args.get(5).As<v8::Uint32>()->Value();
    EVP_KDF *kdf       = EVP_KDF_fetch(nullptr, "HKDF", nullptr);
    KdfCtx ctx(kdf ? EVP_KDF_CTX_new(kdf) : nullptr);

    EVP_KDF_free(kdf);

    if (!ctx) {
        return Fail(cx, "crypto.hkdf : no HKDF");
    }

    char *digest        = const_cast<char *>(HashName(kind));
    OSSL_PARAM params[] = {
        OSSL_PARAM_construct_utf8_string(OSSL_KDF_PARAM_DIGEST, digest, 0),
        OSSL_PARAM_construct_octet_string(
            OSSL_KDF_PARAM_KEY, key->m_Secret.data(), key->m_Secret.size()),
        OSSL_PARAM_construct_octet_string(
            OSSL_KDF_PARAM_SALT, const_cast<unsigned char *>(salt), saltLen),
        OSSL_PARAM_construct_octet_string(
            OSSL_KDF_PARAM_INFO, const_cast<unsigned char *>(info), infoLen),
        OSSL_PARAM_construct_end()
    };
    Secret out(bytes);

    if (bytes > 0
        && EVP_KDF_derive(ctx.get(), out.data(), bytes, params) != 1) {
        return Fail(cx, "crypto.hkdf : failed");
    }

    return Returns(cx, args, out.data(), bytes);
}

/*
    agree(key, usage, public) : the secret of a private key of X25519 or ECDH and a public one of the same
    algorithm (and curve). Null when there is none : a secret of zeros (X25519, a public key of a small order)
*/
bool Crypto_agree(v8::Isolate *cx, JSCallArgs &args)
{
    JSCryptoKey *key = KeyFor(cx, args.get(0), "X25519,ECDH",
                              JSCryptoKey::kType_Private, args.get(1));

    if (!key) {
        return false;
    }

    JSCryptoKey *other = JSCryptoKey::GetInstance(args.get(2), cx);

    if (!other || other->m_Type != JSCryptoKey::kType_Public
        || other->m_Algorithm != key->m_Algorithm) {
        return Fail(cx,
                    "crypto.agree : not a public key of the same algorithm");
    }

    PkeyCtx ctx(EVP_PKEY_CTX_new_from_pkey(nullptr, key->m_Key, nullptr));
    size_t len = 0;

    if (!ctx || EVP_PKEY_derive_init(ctx.get()) != 1
        || EVP_PKEY_derive_set_peer(ctx.get(), other->m_Key) != 1
        || EVP_PKEY_derive(ctx.get(), nullptr, &len) != 1) {
        return Fail(cx, "crypto.agree : failed");
    }

    Secret shared(len);
    Secret zeros(len);

    if (EVP_PKEY_derive(ctx.get(), shared.data(), &len) != 1
        || len != shared.bytes.size()
        || CRYPTO_memcmp(shared.data(), zeros.data(), len) == 0) {
        args.rval().setNull();
        return true;
    }

    return Returns(cx, args, shared.data(), len);
}
// }}}

} // namespace

bool JSCrypto::RegisterObject(v8::Isolate *cx, v8::Local<v8::Object> global)
{
    static const JSFunctionSpec natives[]
        = { JS_FN("random", JSNativeCall<Crypto_random>, 1, 0),
            JS_FN("digest", JSNativeCall<Crypto_digest>, 2, 0),
            JS_FN("importSecret", JSNativeCall<Crypto_importSecret>, 5, 0),
            JS_FN("generateSecret", JSNativeCall<Crypto_generateSecret>, 5, 0),
            JS_FN("importKey", JSNativeCall<Crypto_importKey>, 7, 0),
            JS_FN("generatePair", JSNativeCall<Crypto_generatePair>, 8, 0),
            JS_FN("info", JSNativeCall<Crypto_info>, 1, 0),
            JS_FN("exportKey", JSNativeCall<Crypto_exportKey>, 2, 0),
            JS_FN("aesGcm", JSNativeCall<Crypto_aesGcm>, 7, 0),
            JS_FN("aesCbc", JSNativeCall<Crypto_aesCbc>, 5, 0),
            JS_FN("aesCtr", JSNativeCall<Crypto_aesCtr>, 6, 0),
            JS_FN("aesKw", JSNativeCall<Crypto_aesKw>, 4, 0),
            JS_FN("rsaOaep", JSNativeCall<Crypto_rsaOaep>, 5, 0),
            JS_FN("sign", JSNativeCall<Crypto_sign>, 4, 0),
            JS_FN("verify", JSNativeCall<Crypto_verify>, 5, 0),
            JS_FN("pbkdf2", JSNativeCall<Crypto_pbkdf2>, 6, 0),
            JS_FN("hkdf", JSNativeCall<Crypto_hkdf>, 6, 0),
            JS_FN("agree", JSNativeCall<Crypto_agree>, 3, 0),
            JS_FS_END };

    v8::Local<v8::Object> native = JSUtils::NewObject(cx);

    if (native.IsEmpty() || !JSUtils::DefineFunctions(cx, native, natives)) {
        return false;
    }

    /* The class of the keys, on the object of the natives : not on the global, nothing makes one but them */
    if (JSCryptoKey::ExposeClass(cx, "Key", 0, JSCryptoKey::kEmpty_ExposeFlag,
                                 native)
            .IsEmpty()) {
        return false;
    }

    /* A function that returns the one to call with the natives */
    v8::Local<v8::Function> factory = JSUtils::CompileFunction(
        cx, "nidium:crypto", g_CryptoScript, strlen(g_CryptoScript));

    if (factory.IsEmpty()) {
        return false;
    }

    v8::Local<v8::Value> setup;

    if (!JSUtils::CallFunctionValue(cx, global, factory, JSCallValues(), &setup)
        || !setup->IsObject()) {
        return false;
    }

    v8::Local<v8::Value> params[1];
    v8::Local<v8::Value> rval;

    params[0] = native;

    return JSUtils::CallFunctionValue(cx, global, setup, params, &rval);
}

} // namespace Binding
} // namespace Nidium
