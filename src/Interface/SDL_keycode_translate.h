/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_sdlkeycodetranslate_h__
#define interface_sdlkeycodetranslate_h__

#include <stdint.h>

#include <SDL3/SDL_keycode.h>

/*
    Store a "magic bit" that define the key location (e.g. left alt or right
   alt) : the values of KeyboardEvent.location
*/
#define L1(X) (X | (1 << 24))
#define L2(X) (X | (2 << 24))
/* The numeric keypad */
#define L3(X) (X | (3 << 24))


namespace Nidium {
namespace Interface {

/*
    The keyCode of the DOM for a key of SDL, 0 when it has none.

    A keycode of SDL is either a character (what the key types without a
    modifier) or the number of a key that types nothing, with
    SDLK_SCANCODE_MASK : the two overlap once the mask is removed (Home is
    'J', '9' is Caps Lock), hence they aren't looked up in the same table.
*/
static inline int32_t SDLKeycodeToDOMCode(uint32_t keycode)
{
    if (keycode >= 'a' && keycode <= 'z') {
        return keycode - 32;
    }

    if (keycode >= '0' && keycode <= '9') {
        return keycode;
    }

    if (keycode >= SDLK_F1 && keycode <= SDLK_F12) {
        return 112 + (keycode - SDLK_F1);
    }

    if (keycode >= SDLK_F13 && keycode <= SDLK_F24) {
        return 124 + (keycode - SDLK_F13);
    }

    if (keycode >= SDLK_KP_1 && keycode <= SDLK_KP_9) {
        return L3(97 + (keycode - SDLK_KP_1));
    }

    switch (keycode) {
        case SDLK_BACKSPACE:    return 8;
        case SDLK_TAB:          return 9;
        case SDLK_RETURN:       return 13;
        case SDLK_PAUSE:        return 19;
        case SDLK_CAPSLOCK:     return 20;
        case SDLK_ESCAPE:       return 27;
        case SDLK_SPACE:        return 32;
        case SDLK_PAGEUP:       return 33;
        case SDLK_PAGEDOWN:     return 34;
        case SDLK_END:          return 35;
        case SDLK_HOME:         return 36;
        case SDLK_LEFT:         return 37;
        case SDLK_UP:           return 38;
        case SDLK_RIGHT:        return 39;
        case SDLK_DOWN:         return 40;
        case SDLK_PRINTSCREEN:  return 44;
        case SDLK_INSERT:       return 45;
        case SDLK_DELETE:       return 46;
        case SDLK_APPLICATION:  return 93;
        case SDLK_NUMLOCKCLEAR: return 144;
        case SDLK_SCROLLLOCK:   return 145;

        case SDLK_SEMICOLON:    return 186;
        case SDLK_EQUALS:       return 187;
        case SDLK_COMMA:        return 188;
        case SDLK_MINUS:        return 189;
        case SDLK_PERIOD:       return 190;
        case SDLK_SLASH:        return 191;
        case SDLK_GRAVE:        return 192;
        case SDLK_LEFTBRACKET:  return 219;
        case SDLK_BACKSLASH:    return 220;
        case SDLK_RIGHTBRACKET: return 221;
        case SDLK_APOSTROPHE:   return 222;

        case SDLK_KP_0:         return L3(96);
        case SDLK_KP_MULTIPLY:  return L3(106);
        case SDLK_KP_PLUS:      return L3(107);
        case SDLK_KP_MINUS:     return L3(109);
        case SDLK_KP_PERIOD:    return L3(110);
        case SDLK_KP_DIVIDE:    return L3(111);
        case SDLK_KP_ENTER:     return L3(13);

        case SDLK_LCTRL:        return L1(17);
        case SDLK_LSHIFT:       return L1(16);
        case SDLK_LALT:         return L1(18);
        case SDLK_LGUI:         return L1(91);
        case SDLK_RCTRL:        return L2(17);
        case SDLK_RSHIFT:       return L2(16);
        case SDLK_RALT:         return L2(18);
        case SDLK_RGUI:         return L2(91);
    }

    /*
        The other keys that type nothing have no code, nor has the rest of
        the ASCII punctuation : '$' is the code of Home, '!' of Page Up...
    */
    if ((keycode & (SDLK_SCANCODE_MASK | SDLK_EXTENDED_MASK)) || keycode < 128) {
        return 0;
    }

    /* A character outside of ASCII is its own code */
    return keycode & 0x00FFFFFF;
}

/* Get the location bit value */
#define SDL_KEYCODE_GET_LOCATION(X) (X >> 24)

/* Strip the location bit */
#define SDL_KEYCODE_GET_CODE(X) (X & 0x00FFFFFF)

#undef L1
#undef L2
#undef L3

} // namespace Interface
} // namespace Nidium

#endif
