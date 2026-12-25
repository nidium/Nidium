/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_utils_h__
#define core_utils_h__

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <array>

#include "Core/Port.h"

#if defined(DEBUG) && defined(NDEBUG)
   #error "NDEBUG and DEBUG"
#endif

namespace Nidium {
namespace Core {

// {{{ NonCopyable
class NonCopyable
{
public:
    NonCopyable()
    {
    }

private:
    NonCopyable(const NonCopyable &);
    NonCopyable &operator=(const NonCopyable &);
};
// }}}

// {{{ UserAgentUtils
class UserAgentUtils
{
public:
    enum OS
    {
        kOS_Windows,
        kOS_Mac,
        kOS_Unix,
        kOS_Other
    };

    /* Fast OS detection */
    static OS GetOS(const char *ua)
    {
        const char *paddr = strchr(ua, '(');

        if (!paddr || !paddr[1] || !paddr[2]) {
            return UserAgentUtils::kOS_Other;
        }

        switch (paddr[1]) {
            case 'W': /* Windows */
            case 'w': /* windows */
            case 'c': /* compatible */
            case 'C': /* Compatible */
                return UserAgentUtils::kOS_Windows;
            case 'X': /* X11 */
                return UserAgentUtils::kOS_Unix;
            case 'M': {
                if (paddr[2] == 'S') { /* MSIE */
                    return UserAgentUtils::kOS_Windows;
                } else if (paddr[2] == 'a') { /* Macintosh */
                    return UserAgentUtils::kOS_Mac;
                }
            }
        }
        return UserAgentUtils::kOS_Other;
    }
};
// }}}

// {{{ Utils
class Utils
{
public:
    static uint64_t GetTick(bool ms = false);
    /* The memory of the device, in bytes (0 when it can't be known) */
    static uint64_t PhysicalMemory();
    /*
        Ends the process now. Not exit() : it runs the destructors of the
        globals while the other threads work (the helper threads of the JS
        engine, the audio...), and one of them is then used after it was
        destroyed. With glibc it fails every time : the helper threads wait
        on a mutex of the engine, which refuses to be destroyed. Nothing of
        nidium is registered to run at exit : what was written is flushed,
        and the system takes the rest back.
    */
    [[noreturn]] static void Exit(int code);
    static void SHA1hmac(const unsigned char *key,
                         uint32_t keylen,
                         const unsigned char *buf,
                         uint32_t buflen,
                         unsigned char out[20]);
    static void
    SHA1(const unsigned char *buf, uint32_t buflen, unsigned char out[20]);
    static char *B64Encode(const unsigned char *buf, size_t len);
    static int B16Decode(unsigned char *out, const char *in, int out_length);

    /* From the generator of OpenSSL, that the system seeds */
    static void RandomBytes(void *out, size_t size);

    template <size_t size>
    static std::array<unsigned char, size> RandBytes()
    {
        std::array<unsigned char, size> data;

        RandomBytes(data.data(), size);

        return data;
    }

    static void HTTPTime(char *buf);
    static int FFT(int dir, int nn, double *x, double *y);
};
// }}}

// {{{ PtrAutoDelete
template <typename T = void *>
class PtrAutoDelete
{
public:
    PtrAutoDelete(T ptr = NULL, void (*func)(void *) = NULL)
        : m_Ptr(ptr), m_Free(func)
    {
    }

    void set(T ptr)
    {
        m_Ptr = ptr;
    }

    T ptr() const
    {
        return m_Ptr;
    }

    operator T()
    {
        return m_Ptr;
    }

    void disable()
    {
        m_Ptr = NULL;
    }

    ~PtrAutoDelete()
    {
        if (!m_Ptr) return;

        if (!m_Free) {
            delete static_cast<T>(m_Ptr);
        } else {
            m_Free(m_Ptr);
        }
    }

private:
    T m_Ptr;
    void (*m_Free)(void *);
};
// }}}



// {{{ Macros
#define nidium_min(val1, val2) ((val1 > val2) ? (val2) : (val1))
#define nidium_max(val1, val2) ((val1 < val2) ? (val2) : (val1))
#define nidium_clamp(val, min, max) nidium_max(nidium_min(val, max), min)

#define CONST_STR_LEN(x) x, x ? sizeof(x) - 1 : 0

#define APE_CTX(CX) ((ape_global *)Nidium::Binding::NidiumJS::GetContextPrivate(CX))
// }}}

} // namespace Core
} // namespace Nidium

#endif
