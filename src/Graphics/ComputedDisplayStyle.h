/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_computeddisplaystyle_h__
#define graphics_computeddisplaystyle_h__

#include <functional>
#include <memory>
#include <string>

#include "Graphics/DisplayTree.h"

namespace Nidium {
namespace Graphics {

/*
    The computed values a DisplayStyle is made of, as CSS writes them ("12px", "rgb(0, 0, 0)", "auto") :
    longhands only, the ones a style engine computes (written for Stylo). An empty value is one the
    engine doesn't have.
*/
struct ComputedValues
{
    enum Property {
        kDisplay,
        kPosition,
        kColor,
        kBoxSizing,
        kFlexDirection,
        kFlexWrap,
        kJustifyContent,
        kAlignItems,
        kAlignContent,
        kRowGap,
        kColumnGap,
        kWidth,
        kHeight,
        kMinWidth,
        kMinHeight,
        kMaxWidth,
        kMaxHeight,
        kAspectRatio,
        kMarginTop,
        kMarginRight,
        kMarginBottom,
        kMarginLeft,
        kPaddingTop,
        kPaddingRight,
        kPaddingBottom,
        kPaddingLeft,
        kBorderTopStyle,
        kBorderRightStyle,
        kBorderBottomStyle,
        kBorderLeftStyle,
        kBorderTopWidth,
        kBorderRightWidth,
        kBorderBottomWidth,
        kBorderLeftWidth,
        kTop,
        kRight,
        kBottom,
        kLeft,
        kOverflowX,
        kOverflowY,
        kFlexGrow,
        kFlexShrink,
        kFlexBasis,
        kAlignSelf,
        kOrder,
        kVisibility,
        kBackgroundColor,
        kBackgroundImage,
        kBackgroundSize,
        kBackgroundPositionX,
        kBackgroundPositionY,
        kBackgroundRepeat,
        kBackgroundOrigin,
        kBackgroundClip,
        kBorderTopColor,
        kBorderRightColor,
        kBorderBottomColor,
        kBorderLeftColor,
        kBorderTopLeftRadius,
        kBorderTopRightRadius,
        kBorderBottomRightRadius,
        kBorderBottomLeftRadius,
        kOutlineStyle,
        kOutlineWidth,
        kOutlineColor,
        kOutlineOffset,
        kBoxShadow,
        kBackdropFilter,
        kObjectFit,
        kObjectPosition,
        kFontSize,
        kFontWeight,
        kFontStyle,
        kFontFamily,
        kLineHeight,
        kLetterSpacing,
        kWordSpacing,
        kFontVariantLigatures,
        kFontFeatureSettings,
        kTextShadow,
        kTextDecorationLine,
        kTextDecorationStyle,
        kTextDecorationColor,
        kWhiteSpaceCollapse,
        kTextWrapMode,
        kWhiteSpace,
        kOverflowWrap,
        kWordBreak,
        kTextTransform,
        kTextAlign,
        kDirection,
        kLineClamp,
        kTextOverflow,
        kVerticalAlign,
        kBaselineShift,
        kAlignmentBaseline,
        /* "app-region", which Stylo keeps as a custom property (see its host) */
        kAppRegion,
        /* The same for "content-visibility" */
        kContentVisibility,
        kOverflowAnchor,
        kOverscrollX,
        kOverscrollY,
        kPointerEvents,
        kWillChange,
        kCount
    };

    /* What a property is read for : a style that only differs by some of them keeps the rest of the one before */
    enum Part : uint32_t
    {
        /* The style of its Yoga node */
        kLayoutPart = 1,
        /* What the box paints */
        kPaintPart = 2,
        /* Its text and its paragraphs */
        kTextPart = 4,
        /* What is cheap to work out again each time : the kind of box, what it scrolls... */
        kOtherPart = 8,
        /* How the box that is laid out is drawn : its opacity, its transform. Nothing else is made of it. */
        kDrawPart  = 16,
        kEveryPart = 31
    };

    static const char *Name(int property);
    static uint32_t Parts(int property);

    std::string value[kCount];
    /* The ones of kDrawPart are numbers (Doc::drawn() in the host) */
    StyleTransform matrix;
    float opacity = 1;
};

/*
    The DisplayStyle of the computed style of an element : what its box is, its layout for Yoga, what it
    paints, its text. Null for "display: none".

    |before| is the style of values that are these but for properties of the parts of |changed| : what it
    has of the other parts is kept as it is (the same objects), so that who is given the new style only
    does again what changed. What a style that moves or fades at each frame costs.
*/
std::shared_ptr<const DisplayStyle> DisplayStyleFromComputed(std::shared_ptr<const ComputedValues> values,
                                                             const DisplayStyle *before = nullptr,
                                                             uint32_t changed = ComputedValues::kEveryPart);

} // namespace Graphics
} // namespace Nidium

#endif
