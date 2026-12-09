/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_yogaenums_h__
#define graphics_yogaenums_h__

#include <string.h>

#include <yoga/Yoga.h>

namespace Nidium {
namespace Graphics {

/*
    Yoga converts its enums to the names used by CSS ("flex-start", "space-evenly"...)
    but not the other way around. These functions use its own names, so that the
    values added by Yoga are accepted without any change here.
*/
template <typename T>
static inline T
YogaEnumFromString(const char *value, const char *(*toString)(T), T fallback)
{
    for (int i = 0; i < 32; i++) {
        const char *name = toString(static_cast<T>(i));

        if (strcmp(name, "unknown") == 0) {
            break;
        }

        if (strcmp(name, value) == 0) {
            return static_cast<T>(i);
        }
    }

    return fallback;
}

static inline YGFlexDirection YogaFlexDirectionFromString(const char *value)
{
    return YogaEnumFromString<YGFlexDirection>(value, YGFlexDirectionToString,
                                               YGFlexDirectionColumn);
}

static inline YGJustify YogaJustifyFromString(const char *value)
{
    return YogaEnumFromString<YGJustify>(value, YGJustifyToString,
                                         YGJustifyFlexStart);
}

static inline YGWrap YogaWrapFromString(const char *value)
{
    /* Yoga calls it "no-wrap", CSS "nowrap" */
    if (strcmp(value, "nowrap") == 0) {
        return YGWrapNoWrap;
    }

    return YogaEnumFromString<YGWrap>(value, YGWrapToString, YGWrapNoWrap);
}

static inline YGAlign YogaAlignFromString(const char *value)
{
    return YogaEnumFromString<YGAlign>(value, YGAlignToString,
                                       YGAlignFlexStart);
}

} // namespace Graphics
} // namespace Nidium

#endif
