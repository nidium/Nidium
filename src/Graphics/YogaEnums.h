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
    return YogaEnumFromString<YGFlexDirection>(value, YGFlexDirectionToString, YGFlexDirectionColumn);
}

/* "start" and "end" are the names CSS has now : the same as "flex-start" and "flex-end" here */
static inline const char *YogaFlexName(const char *value)
{
    return strcmp(value, "start") == 0 ? "flex-start" : strcmp(value, "end") == 0 ? "flex-end" : value;
}

static inline YGJustify YogaJustifyFromString(const char *value)
{
    return YogaEnumFromString<YGJustify>(YogaFlexName(value), YGJustifyToString, YGJustifyFlexStart);
}

static inline YGWrap YogaWrapFromString(const char *value)
{
    return YogaEnumFromString<YGWrap>(value, YGWrapToString, YGWrapNoWrap);
}

static inline YGAlign YogaAlignFromString(const char *value, YGAlign fallback = YGAlignFlexStart)
{
    return YogaEnumFromString<YGAlign>(YogaFlexName(value), YGAlignToString, fallback);
}

/* A length of CSS : a number of pixels, a percentage, both (calc()), "auto", or nothing */
struct YogaLength
{
    enum Kind { kUndefined, kPoints, kPercent, kCalc, kAuto } kind = kUndefined;
    float value = 0;
    /* The percentage of a calc(), whose pixels are |value|. Or YGCalcExpression, |value| is then the number of a MathLength */
    float percent = 0;
};

/* Gives a length to a node, with the functions of Yoga. |other| is for what isn't a number of pixels nor a percentage */
static inline void SetYogaLength(YGNodeRef node,
                                 const YogaLength &length,
                                 float other,
                                 void (*points)(YGNodeRef, float),
                                 void (*percent)(YGNodeRef, float),
                                 void (*calc)(YGNodeRef, float, float))
{
    if (length.kind == YogaLength::kPercent) {
        percent(node, length.value);
    } else if (length.kind == YogaLength::kCalc) {
        calc(node, length.value, length.percent);
    } else {
        points(node, length.kind == YogaLength::kPoints ? length.value : other);
    }
}

/* The same for one of the edges (YGEdge), or of the gutters (YGGutter) */
template<typename T>
static inline void SetYogaLength(YGNodeRef node,
                                 const YogaLength &length,
                                 float other,
                                 void (*points)(YGNodeRef, T, float),
                                 void (*percent)(YGNodeRef, T, float),
                                 void (*calc)(YGNodeRef, T, float, float),
                                 T which)
{
    if (length.kind == YogaLength::kPercent) {
        percent(node, which, length.value);
    } else if (length.kind == YogaLength::kCalc) {
        calc(node, which, length.value, length.percent);
    } else {
        points(node, which, length.kind == YogaLength::kPoints ? length.value : other);
    }
}

static inline bool IsYogaNumber(const YogaLength &length)
{
    return length.kind == YogaLength::kPoints
           || length.kind == YogaLength::kPercent
           || length.kind == YogaLength::kCalc;
}

/* |name| : the end of the names of the functions (Width, Margin...), then the edge or the gutter, if any */
#define NIDIUM_YOGA_LENGTH(node, name, length, other, ...)             \
    Graphics::SetYogaLength(node, length, other, YGNodeStyleSet##name, \
                            YGNodeStyleSet##name##Percent,             \
                            YGNodeStyleSet##name##Calc __VA_OPT__(, )  \
                                __VA_ARGS__)

/* For what can be "auto", which nothing is too */
#define NIDIUM_YOGA_LENGTH_OR_AUTO(node, name, length, ...)                                   \
    (Graphics::IsYogaNumber(length)                                                           \
         ? NIDIUM_YOGA_LENGTH(node, name, length, 0 __VA_OPT__(, ) __VA_ARGS__)               \
         : YGNodeStyleSet##name##Auto(node __VA_OPT__(, ) __VA_ARGS__))

} // namespace Graphics
} // namespace Nidium

#endif
