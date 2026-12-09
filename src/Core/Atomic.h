/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_atomic_h__
#define core_atomic_h__

#include <stdint.h>

namespace Nidium {
namespace Core {
class Atomic
{
public:
    // {{{ *NIX Implementation

    static inline __attribute__((always_inline)) int32_t Inc(int32_t *addr)
    {
        return __sync_fetch_and_add(addr, 1);
    };

    static inline __attribute__((always_inline)) int32_t Add(int32_t *addr,
                                                             int32_t inc)
    {
        return __sync_fetch_and_add(addr, inc);
    };

    static inline __attribute__((always_inline)) int32_t Dec(int32_t *addr)
    {
        return __sync_fetch_and_add(addr, -1);
    };

    static inline __attribute__((always_inline)) void
    Membar_acquire__after_atomic_dec(){};

    static inline __attribute__((always_inline)) bool
    Cas(int32_t *addr, int32_t before, int32_t after)
    {
        return __sync_bool_compare_and_swap(addr, before, after);
    };

    static inline __attribute__((always_inline)) void *
    Cas(void **addr, void *before, void *after)
    {
        return __sync_val_compare_and_swap(addr, before, after);
    };

    static inline __attribute__((always_inline)) void
    Membar_acquire__after_atomic_conditional_inc(){};
// }}}
};

} // namespace Core
} // namespace Nidium

#endif
