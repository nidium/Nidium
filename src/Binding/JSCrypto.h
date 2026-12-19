/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jscrypto_h__
#define binding_jscrypto_h__

#include <string>
#include <vector>

#include "Binding/ClassMapper.h"

/* OpenSSL's key (openssl/types.h) */
struct evp_pkey_st;

namespace Nidium {
namespace Binding {

/*
    Web Crypto, on OpenSSL : crypto.getRandomValues(), crypto.randomUUID(),
    crypto.subtle and CryptoKey, in every context (frontend, server, Thread).
    What is native is the cryptography and the keys (JSCrypto.cpp) ; the
    classes, the names of the algorithms, the usages and the formats of the
    keys are the JS of JSCryptoScript.h, evaluated when the global object is
    created.
*/
class JSCrypto
{
public:
    static bool RegisterObject(v8::Isolate *cx, v8::Local<v8::Object> global);
};

/*
    The material of a CryptoKey : its bytes (a secret key) or OpenSSL's key (a
    public or a private one), what it is, and what it may be used for. The
    script holds the object and gives it to the natives, which check its
    algorithm, its type, its usages and whether it's extractable themselves :
    nothing of JavaScript can read a key that isn't extractable, nor use one for
    what it doesn't allow. Not a class of the global : the natives' own.
*/
class JSCryptoKey : public ClassMapper<JSCryptoKey>
{
public:
    enum Type { kType_Secret, kType_Public, kType_Private };

    enum Usage {
        kUsage_Encrypt    = 1 << 0,
        kUsage_Decrypt    = 1 << 1,
        kUsage_Sign       = 1 << 2,
        kUsage_Verify     = 1 << 3,
        kUsage_DeriveKey  = 1 << 4,
        kUsage_DeriveBits = 1 << 5,
        kUsage_WrapKey    = 1 << 6,
        kUsage_UnwrapKey  = 1 << 7
    };

    JSCryptoKey(Type type,
                const std::string &algorithm,
                int hash,
                bool extractable,
                uint32_t usages)
        : m_Type(type), m_Algorithm(algorithm), m_Hash(hash),
          m_Extractable(extractable), m_Usages(usages)
    {
    }

    ~JSCryptoKey();

    const Type m_Type;
    /* Its name in the specification ("AES-GCM", "ECDSA"...) */
    const std::string m_Algorithm;
    /* The hash of HMAC and RSA (the kinds of JSCrypto.cpp), -1 for the others */
    const int m_Hash;
    const bool m_Extractable;
    const uint32_t m_Usages;

    /* A secret key */
    std::vector<unsigned char> m_Secret;
    /* A public or private key, owned */
    struct evp_pkey_st *m_Key = nullptr;
};

} // namespace Binding
} // namespace Nidium

#endif
