/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_hash_h__
#define graphics_hash_h__

#include <stdint.h>
#include <string.h>

namespace Nidium {
namespace Graphics {

/* Numbers that are compared from a frame to the next : the same one means the same */
inline uint64_t Mix(uint64_t hash, uint64_t value)
{
    /* The finalizer of splitmix64 */
    hash += value + 0x9e3779b97f4a7c15;
    hash = (hash ^ (hash >> 30)) * 0xbf58476d1ce4e5b9;
    hash = (hash ^ (hash >> 27)) * 0x94d049bb133111eb;

    return hash ^ (hash >> 31);
}

inline uint64_t MixFloat(uint64_t hash, float value)
{
    uint32_t bits;

    memcpy(&bits, &value, sizeof(bits));

    return Mix(hash, bits);
}

} // namespace Graphics
} // namespace Nidium

#endif
