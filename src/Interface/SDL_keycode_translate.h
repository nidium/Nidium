/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_sdlkeycodetranslate_h__
#define interface_sdlkeycodetranslate_h__

#include <stdint.h>

#define SDL_KEYCODE_TO_SCANCODE(X) (X & ~(1 << 30))

/*
    Store a "magic bit" that define the key location (e.g. left alt or right
   alt)
*/
#define L1(X) (X | (1 << 24))
#define L2(X) (X | (2 << 24))


namespace Nidium {
namespace Interface {

static const int32_t SDL_TO_DOM_KEYCODES[512] = {
    /*  1  2  3  4  5  6  7  8  9  10 11 12 13 14 15 16 17 18 19 20 21 22 23 24
       25 26 27 28 29
       30 31 32 */
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      188,
    189,    0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      20,     0,      0,      0,  187, 0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      39,     37,     40,     38, 0,   0, 0,      0,      0,      13,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0,

    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, L1(17), L1(16), L1(18), L1(91),
    L2(17), L2(16), L2(18), L2(91), 0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0,

    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0,

    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0, 0,      0,      0,      0,
    0,      0,      0,      0,      0,  0,   0
};

/*
    The keys of the table are scancodes (keycodes having SDLK_SCANCODE_MASK) and
    ASCII characters. Anything else is returned as is : unicode characters, and
    the keycodes having SDLK_EXTENDED_MASK (1 << 29).
*/
static inline int32_t SDLKeycodeToDOMCode(uint32_t keycode)
{
    uint32_t idx = SDL_KEYCODE_TO_SCANCODE(keycode) - 1;

    if (idx >= sizeof(SDL_TO_DOM_KEYCODES) / sizeof(SDL_TO_DOM_KEYCODES[0])) {
        return keycode & 0x00FFFFFF;
    }

    return SDL_TO_DOM_KEYCODES[idx] ? SDL_TO_DOM_KEYCODES[idx]
                                    : static_cast<int32_t>(idx + 1);
}

/* Get the location bit value */
#define SDL_KEYCODE_GET_LOCATION(X) (X >> 24)

/* Strip the location bit */
#define SDL_KEYCODE_GET_CODE(X) (X & 0x00FFFFFF)

#undef L1
#undef L2

} // namespace Interface
} // namespace Nidium

#endif
