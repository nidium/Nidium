/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/ComputedDisplayStyle.h"
#include "Graphics/YogaEnums.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <unordered_map>
#include <vector>

#include "Graphics/BoxContext.h"
#include "Graphics/CanvasHandler.h"
#include "Graphics/SkiaContext.h"

using namespace skia::textlayout;

namespace Nidium {
namespace Graphics {

namespace {

// {{{ Values
bool EndsWith(const std::string &value, const char *suffix)
{
    const size_t length = strlen(suffix);

    return value.size() >= length && value.compare(value.size() - length, length, suffix) == 0;
}

bool Has(const std::string &value, const char *part)
{
    return value.find(part) != std::string::npos;
}

/* The number a value starts with, 0 without one */
float Number(const std::string &value)
{
    char *end          = nullptr;
    const float number = strtof(value.c_str(), &end);

    return end == value.c_str() || std::isnan(number) ? 0 : number;
}

/* A length for Yoga : pixels, a percentage, "auto", or nothing it can take (calc(), a keyword) */
using Length = YogaLength;

Length ToLength(const std::string &value)
{
    if (EndsWith(value, "px")) {
        char *end          = nullptr;
        const float number = strtof(value.c_str(), &end);

        return end == value.c_str() || std::isnan(number) ? Length() : Length{ Length::kPoints, number };
    }

    if (EndsWith(value, "%")) {
        return { Length::kPercent, Number(value) };
    }

    return value == "auto" ? Length{ Length::kAuto, 0 } : Length();
}

/* A color that is drawn : 0 for one that is transparent */
uint32_t Color(const std::string &value, const std::string &current)
{
    const std::string &text = value == "currentcolor" || value == "currentColor" ? current : value;

    if (text.empty()) {
        return 0;
    }

    const uint32_t color = SkiaContext::ParseColor(text.c_str());

    return SkColorGetA(color) == 0 ? 0 : color;
}

/* The parts of a value, split where |separator| is out of any parentheses */
std::vector<std::string> Split(const std::string &value, char separator)
{
    std::vector<std::string> parts;
    std::string part;
    int depth = 0;

    for (char c : value) {
        if (c == '(') {
            depth++;
        } else if (c == ')') {
            depth--;
        }

        if (c == separator && depth == 0) {
            if (!part.empty() || separator == ',') {
                parts.push_back(part);
            }

            part.clear();
        } else {
            part.push_back(c);
        }
    }

    if (!part.empty()) {
        parts.push_back(part);
    }

    return parts;
}

std::string Trim(const std::string &value)
{
    const size_t start = value.find_first_not_of(" \t\n");
    const size_t end   = value.find_last_not_of(" \t\n");

    return start == std::string::npos ? std::string() : value.substr(start, end - start + 1);
}

bool StartsNumber(const std::string &part)
{
    return !part.empty() && (isdigit(static_cast<unsigned char>(part[0])) || part[0] == '-' || part[0] == '+' || part[0] == '.');
}
// }}}

// {{{ What is read of a style
struct Computed
{
    explicit Computed(const ComputedValues &values) : values(values)
    {
        display  = values.value[ComputedValues::kDisplay];
        position = values.value[ComputedValues::kPosition];
        color    = values.value[ComputedValues::kColor];

        for (int side = 0; side < 4; side++) {
            const std::string &kind = values.value[ComputedValues::kBorderTopStyle + side];

            borders[side] = kind == "none" || kind == "hidden" ? 0 : Number(values.value[ComputedValues::kBorderTopWidth + side]);
            padding[side] = values.value[ComputedValues::kPaddingTop + side];
            margin[side]  = values.value[ComputedValues::kMarginTop + side];
        }

        hasBorders = borders[0] + borders[1] + borders[2] + borders[3] > 0;
        overflowX  = values.value[ComputedValues::kOverflowX];
        overflowY  = values.value[ComputedValues::kOverflowY];
        scrollX    = overflowX == "auto" || overflowX == "scroll";
        scrollY    = overflowY == "auto" || overflowY == "scroll";
        flex       = display == "flex" || display == "inline-flex";
    }

    const std::string &operator[](int property) const
    {
        return values.value[property];
    }

    /* Where align-content puts what a block has, when it's higher than it : 0 at its top, 1 in its middle, 2 at its end */
    int blockAlign() const
    {
        if (flex || display == "contents" || display == "table-row") {
            return 0;
        }

        std::string value = values.value[ComputedValues::kAlignContent];

        for (const char *prefix : { "unsafe ", "safe " }) {
            if (value.rfind(prefix, 0) == 0) {
                value = Trim(value.substr(strlen(prefix)));
            }
        }

        return value == "center" ? 1 : (value == "end" || value == "flex-end" ? 2 : 0);
    }

    const ComputedValues &values;
    std::string display, position, color, overflowX, overflowY;
    /* Top, right, bottom, left : the widths of the borders that are drawn */
    float borders[4];
    std::string padding[4], margin[4];
    bool hasBorders, scrollX, scrollY, flex;
};

/* "normal" and "auto" are what a flex container does by default */
std::string Keyword(const std::string &value, const char *fallback)
{
    return value == "normal" || value == "auto" ? fallback : value;
}

YGAlign Align(const std::string &value, YGAlign fallback)
{
    return YogaAlignFromString(value.c_str(), fallback);
}
// }}}

// {{{ Layout
/*
    The style of the Yoga node of a box that is a child of a block, an atom of a text or an item of a
    flex container : layoutOf() of display.js, as canvas.setLayout() gives it to Yoga
*/
YGNodeRef Layout(const Computed &style, int itemOf, bool replaced)
{
    static const YGEdge edges[4] = { YGEdgeTop, YGEdgeRight, YGEdgeBottom, YGEdgeLeft };

    YGNodeRef node            = YGNodeNewWithConfig(CanvasHandler::StandardLayoutConfig());
    const std::string &display = style.display;
    const bool atom           = itemOf == DisplayStyle::kAtom;
    /* An atom is put where its text has its place */
    const bool absolute       = style.position == "absolute" || style.position == "fixed" || atom;
    bool positioned           = absolute || style.position == "relative" || style.position == "sticky";

    /* What setLayout() gives a box that says nothing */
    YGNodeStyleSetBoxSizing(node, style[ComputedValues::kBoxSizing] == "content-box" ? YGBoxSizingContentBox : YGBoxSizingBorderBox);
    YGNodeStyleSetFlexShrink(node, 1);
    YGNodeStyleSetFlexBasisAuto(node);
    YGNodeStyleSetWidthAuto(node);
    YGNodeStyleSetHeightAuto(node);

    for (int side = 0; side < 4; side++) {
        YGNodeStyleSetPositionAuto(node, edges[side]);
        YGNodeStyleSetMargin(node, edges[side], 0);
        YGNodeStyleSetPadding(node, edges[side], 0);
        YGNodeStyleSetBorder(node, edges[side], 0);
    }

    YGNodeStyleSetGap(node, YGGutterRow, 0);
    YGNodeStyleSetGap(node, YGGutterColumn, 0);

    if (display == "contents") {
        YGNodeStyleSetPositionType(node, absolute ? YGPositionTypeAbsolute
                                         : positioned ? YGPositionTypeRelative : YGPositionTypeStatic);
        YGNodeStyleSetDisplay(node, YGDisplayContents);

        return node;
    }

    /* Its children */
    if (style.flex) {
        YGNodeStyleSetFlexDirection(node, YogaFlexDirectionFromString(style[ComputedValues::kFlexDirection].c_str()));
        YGNodeStyleSetFlexWrap(node, YogaWrapFromString(style[ComputedValues::kFlexWrap].c_str()));
        YGNodeStyleSetJustifyContent(node, YogaJustifyFromString(style[ComputedValues::kJustifyContent].c_str()));
        YGNodeStyleSetAlignItems(node, Align(Keyword(style[ComputedValues::kAlignItems], "stretch"), YGAlignStretch));
        YGNodeStyleSetAlignContent(node, Align(Keyword(style[ComputedValues::kAlignContent], "stretch"), YGAlignFlexStart));

        const Length rows = ToLength(style[ComputedValues::kRowGap]), columns = ToLength(style[ComputedValues::kColumnGap]);

        NIDIUM_YOGA_LENGTH(node, Gap, rows, 0, YGGutterRow);
        NIDIUM_YOGA_LENGTH(node, Gap, columns, 0, YGGutterColumn);
    } else if (display == "table-row") {
        YGNodeStyleSetFlexDirection(node, YGFlexDirectionRow);
    } else {
        const int align = style.blockAlign();

        if (align != 0) {
            YGNodeStyleSetJustifyContent(node, align == 1 ? YGJustifyCenter : YGJustifyFlexEnd);
        }
    }

    /* Its size, which an inline box only has when it's a picture or a control (a replaced element of CSS) */
    Length width;

    if (display != "inline" || replaced) {
        const Length height = ToLength(style[ComputedValues::kHeight]);

        width = ToLength(style[ComputedValues::kWidth]);

        const Length minWidth = ToLength(style[ComputedValues::kMinWidth]), minHeight = ToLength(style[ComputedValues::kMinHeight]);
        const Length maxWidth = ToLength(style[ComputedValues::kMaxWidth]), maxHeight = ToLength(style[ComputedValues::kMaxHeight]);

        NIDIUM_YOGA_LENGTH_OR_AUTO(node, Width, width);
        NIDIUM_YOGA_LENGTH_OR_AUTO(node, Height, height);
        NIDIUM_YOGA_LENGTH(node, MinWidth, minWidth, YGUndefined);
        NIDIUM_YOGA_LENGTH(node, MinHeight, minHeight, YGUndefined);
        NIDIUM_YOGA_LENGTH(node, MaxWidth, maxWidth, YGUndefined);
        NIDIUM_YOGA_LENGTH(node, MaxHeight, maxHeight, YGUndefined);

        std::string ratio = style[ComputedValues::kAspectRatio];

        if (ratio != "auto" && !ratio.empty()) {
            const size_t keyword = ratio.find("auto");

            if (keyword != std::string::npos) {
                ratio.erase(keyword, 4);
            }

            const size_t slash = ratio.find('/');
            const float over   = slash == std::string::npos ? 1 : Number(Trim(ratio.substr(slash + 1)));
            const float value  = Number(Trim(ratio.substr(0, slash))) / over;

            if (std::isfinite(value) && value > 0) {
                YGNodeStyleSetAspectRatio(node, value);
            }
        }
    }

    for (int side = 0; side < 4; side++) {
        const Length margin = ToLength(style.margin[side]), padding = ToLength(style.padding[side]);

        if (margin.kind == Length::kAuto) {
            YGNodeStyleSetMarginAuto(node, edges[side]);
        } else {
            NIDIUM_YOGA_LENGTH(node, Margin, margin, 0, edges[side]);
        }

        NIDIUM_YOGA_LENGTH(node, Padding, padding, 0, edges[side]);

        if (style.hasBorders) {
            YGNodeStyleSetBorder(node, edges[side], style.borders[side]);
        }

        if (style.position != "static" && !atom) {
            const Length place = ToLength(style[ComputedValues::kTop + side]);

            NIDIUM_YOGA_LENGTH_OR_AUTO(node, Position, place, edges[side]);
        }
    }

    if (style.overflowX != "visible" || style.overflowY != "visible") {
        /* What scrolls isn't made smaller to fit */
        const bool scrolls = style.scrollX || style.scrollY;

        YGNodeStyleSetOverflow(node, scrolls ? YGOverflowScroll : YGOverflowHidden);

        /*
            The boxes it has that are out of the flow are placed in it : they are scrolled and clipped by
            its canvas anyway
        */
        if (scrolls && !positioned) {
            positioned = true;
        }
    }

    YGNodeStyleSetPositionType(node, absolute ? YGPositionTypeAbsolute
                                     : positioned ? YGPositionTypeRelative : YGPositionTypeStatic);

    /* In its parent */
    if (absolute) {
        return node;
    }

    if (itemOf == DisplayStyle::kInFlex) {
        const std::string shrink = style[ComputedValues::kFlexShrink];
        const Length basis       = ToLength(style[ComputedValues::kFlexBasis]);

        YGNodeStyleSetFlexGrow(node, Number(style[ComputedValues::kFlexGrow]));
        YGNodeStyleSetFlexShrink(node, shrink.empty() ? 1 : Number(shrink));

        NIDIUM_YOGA_LENGTH_OR_AUTO(node, FlexBasis, basis);
        YGNodeStyleSetAlignSelf(node, Align(style[ComputedValues::kAlignSelf], YGAlignAuto));
    } else {
        /* A block is as high as what it contains */
        YGNodeStyleSetFlexShrink(node, 0);

        if (display == "table-cell") {
            YGNodeStyleSetFlexGrow(node, 1);
            YGNodeStyleSetFlexShrink(node, 1);

            if (width.kind == Length::kUndefined || width.kind == Length::kAuto) {
                YGNodeStyleSetFlexBasis(node, 0);
            }
        }
    }

    return node;
}
// }}}

// {{{ Paint
/* A box-shadow as it's computed : "color x y blur spread [inset]", several separated by commas */
void Shadows(const std::string &value, const std::string &current, std::vector<BoxStyle::Shadow> *out)
{
    if (value.empty() || value == "none") {
        return;
    }

    for (const std::string &item : Split(value, ',')) {
        BoxStyle::Shadow shadow;
        std::vector<float> numbers;
        bool colored = false;

        for (const std::string &part : Split(Trim(item), ' ')) {
            if (part == "inset") {
                shadow.inset = true;
            } else if (StartsNumber(part)) {
                numbers.push_back(Number(part));
            } else {
                shadow.color = Color(part, current);
                colored      = true;
            }
        }

        if (numbers.size() < 2) {
            continue;
        }

        if (!colored) {
            shadow.color = Color(current, current);
        }

        shadow.x      = numbers[0];
        shadow.y      = numbers[1];
        shadow.blur   = numbers.size() > 2 ? std::max(numbers[2], 0.f) : 0;
        shadow.spread = numbers.size() > 3 ? numbers[3] : 0;

        if (SkColorGetA(shadow.color) != 0) {
            out->push_back(shadow);
        }
    }
}

/*
    The layers of a background, null for none. |pictures| : some may be pictures. The boxes with the same ones share
    them, with their shaders, whatever else their styles have : what an animation changes is seldom a gradient.
*/
std::shared_ptr<const std::vector<BoxLayer>> Layers(const Computed &style, bool *pictures)
{
    static const int parts[] = { ComputedValues::kBackgroundImage, ComputedValues::kBackgroundSize,
                                 ComputedValues::kBackgroundPositionX, ComputedValues::kBackgroundPositionY,
                                 ComputedValues::kBackgroundRepeat, ComputedValues::kBackgroundOrigin,
                                 ComputedValues::kBackgroundClip };
    static std::unordered_map<std::string, std::shared_ptr<const std::vector<BoxLayer>>> known;

    *pictures = Has(style[ComputedValues::kBackgroundImage], "url(");

    std::string key = style.color;

    for (int part : parts) {
        key += '\n';
        key += style[part];
    }

    /* A picture belongs to the tree that asked for it, and can be long : it isn't kept here */
    auto found = *pictures ? known.end() : known.find(key);

    if (found != known.end()) {
        return found->second;
    }

    auto layers = std::make_shared<std::vector<BoxLayer>>();

    BoxLayer::Parse(style[parts[0]], style.color, style[parts[1]], style[parts[2]], style[parts[3]], style[parts[4]],
                    style[parts[5]], style[parts[6]], layers.get());

    if (*pictures) {
        return layers;
    }

    if (known.size() >= 256) {
        /* A gradient that is animated : the styles keep the ones they have */
        known.clear();
    }

    return known[key] = layers->empty() ? nullptr : std::move(layers);
}

/* What a box paints of itself, null for nothing */
std::shared_ptr<const BoxStyle> Paint(const Computed &style)
{
    auto box = std::make_shared<BoxStyle>();

    const std::string &images = style[ComputedValues::kBackgroundImage];

    if (!images.empty() && images != "none") {
        box->layers = Layers(style, &box->pictures);
    }

    if (style[ComputedValues::kVisibility] != "visible") {
        return nullptr;
    }

    box->background = Color(style[ComputedValues::kBackgroundColor], style.color);

    if (style.hasBorders) {
        for (int side = 0; side < 4; side++) {
            box->borderWidths[side] = style.borders[side];
            box->borderColors[side] = Color(style[ComputedValues::kBorderTopColor + side], style.color);
        }
    }

    const std::string radius = style[ComputedValues::kBorderRadius];

    box->radius        = std::max(Number(radius), 0.f);
    box->radiusPercent = Has(radius, "%");

    const std::string outline = style[ComputedValues::kOutlineStyle];

    if (outline != "none" && outline != "hidden") {
        const std::string color = style[ComputedValues::kOutlineColor];

        box->outlineWidth  = Number(style[ComputedValues::kOutlineWidth]);
        box->outlineColor  = Color(color == "auto" || color == "invert" ? style.color : color, style.color);
        box->outlineOffset = Number(style[ComputedValues::kOutlineOffset]);

        if (box->outlineWidth <= 0 || box->outlineColor == 0) {
            box->outlineWidth = 0;
        }
    }

    Shadows(style[ComputedValues::kBoxShadow], style.color, &box->shadows);

    const std::string &filter = style[ComputedValues::kBackdropFilter];

    if (!filter.empty() && filter != "none") {
        auto effect = std::make_shared<BackgroundEffect>();

        /* Its corners are the ones of the box */
        if (effect->addFilter(filter)) {
            box->effect = std::move(effect);
        }
    }

    if (box->background == 0 && !style.hasBorders && box->outlineWidth <= 0 && box->shadows.empty() && !box->effect
        && !box->layers) {
        return nullptr;
    }

    return box;
}
// }}}

// {{{ Text
/* The fonts of a font-family, as the system (or document.loadFont()) names them */
std::vector<SkString> Families(const std::string &list)
{
    static const struct { const char *generic, *family; } generics[] = {
#ifdef __APPLE__
        { "serif", "Times New Roman" }, { "cursive", "Apple Chancery" }, { "sans-serif", "Helvetica Neue" },
        /* The font of the system (San Francisco) has no family that is listed : CoreText knows it by these names */
        { "monospace", "Menlo" }, { "ui-monospace", ".AppleSystemUIFontMonospaced" },
        { "system-ui", ".AppleSystemUIFont" }, { "ui-sans-serif", ".AppleSystemUIFont" },
        { "-apple-system", ".AppleSystemUIFont" }, { "blinkmacsystemfont", ".AppleSystemUIFont" }
#else
        /*
            fontconfig knows the generic names (its aliases : the fonts the system
            prefers for each), not the fonts of macOS : "Menlo" was its default
            font, a proportional one, until 2026-12-20
        */
        { "ui-monospace", "monospace" }, { "ui-serif", "serif" }, { "ui-rounded", "sans-serif" },
        { "system-ui", "sans-serif" }, { "ui-sans-serif", "sans-serif" },
        { "-apple-system", "sans-serif" }, { "blinkmacsystemfont", "sans-serif" }
#endif
    };
    std::vector<SkString> families;

    for (const std::string &item : Split(list, ',')) {
        std::string name = Trim(item);

        if (name.size() >= 2 && (name.front() == '"' || name.front() == '\'') && name.back() == name.front()) {
            name = name.substr(1, name.size() - 2);
        }

        if (name.empty()) {
            continue;
        }

        std::string lower(name);

        for (char &c : lower) {
            c = tolower(static_cast<unsigned char>(c));
        }

        for (const auto &generic : generics) {
            if (lower == generic.generic) {
                name  = generic.family;
                lower = name;

                for (char &c : lower) {
                    c = tolower(static_cast<unsigned char>(c));
                }

                break;
            }
        }

        /* The fonts the application loaded are named in lower case */
        families.emplace_back(Paragraph::HasTypeface(lower) ? lower.c_str() : name.c_str());
    }

    return families;
}

/* The style of its text, and what its paragraphs and its white space are : textStyleOf(), paragraphOf() of display.js */
void Text(const Computed &style, DisplayStyle *out)
{
    const float size         = Number(style[ComputedValues::kFontSize]);
    const std::string weight = style[ComputedValues::kFontWeight], height = style[ComputedValues::kLineHeight];
    const int number         = weight == "bold" || weight == "bolder" ? 700
                               : weight == "lighter" ? 300 : (atoi(weight.c_str()) > 0 ? atoi(weight.c_str()) : 400);
    const bool italic        = style[ComputedValues::kFontStyle] != "normal";
    TextStyle &text          = out->text;

    out->hidden = style[ComputedValues::kVisibility] != "visible";

    std::vector<SkString> families = Families(style[ComputedValues::kFontFamily]);

    if (!families.empty()) {
        text.setFontFamilies(std::move(families));
    }

    text.setFontSize(size);
    text.setFontStyle(SkFontStyle(std::min(std::max(number, 1), 1000), SkFontStyle::kNormal_Width,
                                  italic ? SkFontStyle::kItalic_Slant : SkFontStyle::kUpright_Slant));
    text.setColor(out->hidden ? 0 : Color(style.color, style.color));

    /* In pixels, 0 for the one of the font */
    float lineHeight = 0;

    if (EndsWith(height, "px")) {
        lineHeight = Number(height);
    } else if (EndsWith(height, "%")) {
        lineHeight = size * Number(height) / 100;
    } else if (height != "normal") {
        lineHeight = size * Number(height);
    }

    if (lineHeight > 0 && size > 0) {
        text.setHeight(lineHeight / size);
        text.setHeightOverride(true);
        text.setHalfLeading(true);
    }

    const float letters = Number(style[ComputedValues::kLetterSpacing]), words = Number(style[ComputedValues::kWordSpacing]);

    if (letters != 0) {
        text.setLetterSpacing(letters);
    }

    if (words != 0) {
        text.setWordSpacing(words);
    }

    const std::string shadow = style[ComputedValues::kTextShadow];

    if (shadow != "none" && !shadow.empty() && !out->hidden) {
        for (const std::string &item : Split(shadow, ',')) {
            std::vector<float> numbers;
            /* Its own, or the one of the text : one that is transparent draws nothing */
            uint32_t color = Color(style.color, style.color);

            for (const std::string &part : Split(Trim(item), ' ')) {
                if (StartsNumber(part)) {
                    numbers.push_back(Number(part));
                } else {
                    color = Color(part, style.color);
                }
            }

            if (numbers.size() >= 2 && color != 0) {
                /* The radius of the blur of CSS is twice the standard deviation */
                text.addShadow(TextShadow(color, SkPoint::Make(numbers[0], numbers[1]),
                                          (numbers.size() > 2 ? numbers[2] : 0) / 2));
            }
        }
    }

    /* The lines it draws on its text */
    const std::string line = style[ComputedValues::kTextDecorationLine];

    out->lines.lines = (Has(line, "underline") ? 1 : 0) | (Has(line, "overline") ? 2 : 0) | (Has(line, "line-through") ? 4 : 0);

    if (out->lines.lines != 0) {
        const std::string kind = style[ComputedValues::kTextDecorationStyle];
        const std::string &own = style[ComputedValues::kTextDecorationColor];

        out->lines.color = Color(own.empty() ? style.color : own, style.color);
        out->lines.kind  = kind == "double" ? TextDecorationStyle::kDouble
                           : kind == "dotted" ? TextDecorationStyle::kDotted
                           : kind == "dashed" ? TextDecorationStyle::kDashed
                           : kind == "wavy" ? TextDecorationStyle::kWavy : TextDecorationStyle::kSolid;

        if (out->lines.color == 0) {
            /* A line that is transparent */
            out->lines.lines = 0;
        }
    }

    /* White space : the two longhands of it, or what it was before them */
    std::string collapse = style[ComputedValues::kWhiteSpaceCollapse], wrap = style[ComputedValues::kTextWrapMode];

    if (collapse.empty()) {
        const std::string space = style[ComputedValues::kWhiteSpace];

        collapse = space == "pre-line" ? "preserve-breaks" : (space == "pre" || space == "pre-wrap" ? "preserve" : "collapse");
        wrap     = space == "nowrap" || space == "pre" ? "nowrap" : "wrap";
    }

    out->collapse = collapse == "collapse" || collapse == "preserve-breaks";
    out->newlines = collapse == "preserve-breaks";
    out->nowrap   = wrap == "nowrap";
    out->wrap     = !out->nowrap;

    const std::string transform = style[ComputedValues::kTextTransform];

    out->transform = transform == "uppercase" ? DisplayStyle::kUppercase
                     : transform == "lowercase" ? DisplayStyle::kLowercase
                     : transform == "capitalize" ? DisplayStyle::kCapitalize : DisplayStyle::kNoTransform;

    /* Its paragraphs */
    const std::string align = style[ComputedValues::kTextAlign];

    out->align = align == "right" ? TextAlign::kRight
                 : align == "center" || align == "-webkit-center" ? TextAlign::kCenter
                 : align == "justify" ? TextAlign::kJustify
                 : align == "end" ? TextAlign::kEnd
                 : align == "start" || align == "match-parent" ? TextAlign::kStart : TextAlign::kLeft;
    out->rtl   = style[ComputedValues::kDirection] == "rtl";

    const int clamp = atoi(style[ComputedValues::kLineClamp].c_str());

    if (clamp > 0) {
        out->maxLines = clamp;
    } else if (out->nowrap && style.overflowX != "visible" && Has(style[ComputedValues::kTextOverflow], "ellipsis")) {
        out->maxLines = 1;
    }

    /* How far under its line it is, and how it's placed in it as an atom : vertical-align, or its two longhands */
    const std::string vertical = style[ComputedValues::kVerticalAlign];
    const std::string shift    = vertical.empty() ? style[ComputedValues::kBaselineShift] : vertical;
    const std::string baseline = vertical.empty() ? style[ComputedValues::kAlignmentBaseline] : vertical;

    out->shift = shift == "super" ? -size * 0.4f : shift == "sub" ? size * 0.2f : (EndsWith(shift, "px") ? -Number(shift) : 0);
    out->atomAlign = baseline == "middle" ? Paragraph::Align::kMiddle
                     : baseline == "top" || baseline == "text-top" || shift == "top" ? Paragraph::Align::kTop
                     : baseline == "bottom" || baseline == "text-bottom" || shift == "bottom" ? Paragraph::Align::kBottom
                     : Paragraph::Align::kBaseline;
}
// }}}

// {{{ Transforms
/* A length, a percentage, or the sum of both : "calc(50% - 10px)" */
void Mixed(const std::string &value, float *points, float *part)
{
    const bool sum = value.rfind("calc(", 0) == 0;
    float sign     = 1;

    *points = *part = 0;

    for (const std::string &one : Split(sum ? value.substr(5, value.size() - 6) : value, ' ')) {
        if (one == "+" || one == "-") {
            sign = one == "+" ? 1 : -1;
        } else {
            (EndsWith(one, "%") ? *part : *points) += sign * Number(one) / (EndsWith(one, "%") ? 100 : 1);
            sign = 1;
        }
    }
}

/* What a list of functions makes : in 3D, of which what is seen from the front, without perspective, is kept */
struct TransformList
{
    double m[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    /* Points, then parts of the width and of the height */
    double moved[3][3] = {};

    void multiply(const double by[3][3])
    {
        double out[3][3];

        for (int row = 0; row < 3; row++) {
            for (int column = 0; column < 3; column++) {
                out[row][column] = m[row][0] * by[0][column] + m[row][1] * by[1][column] + m[row][2] * by[2][column];
            }
        }

        memcpy(m, out, sizeof(m));
    }

    void move(const std::string &x, const std::string &y, const std::string &z)
    {
        const std::string *const values[3] = { &x, &y, &z };

        for (int axis = 0; axis < 3; axis++) {
            float points, part;

            Mixed(*values[axis], &points, &part);

            for (int row = 0; row < 3; row++) {
                moved[0][row] += m[row][axis] * points;

                if (axis < 2) {
                    moved[1 + axis][row] += m[row][axis] * part;
                }
            }
        }
    }

    void scale(double x, double y, double z)
    {
        const double by[3][3] = { { x, 0, 0 }, { 0, y, 0 }, { 0, 0, z } };

        this->multiply(by);
    }

    void rotate(double x, double y, double z, double degrees)
    {
        const double length = std::sqrt(x * x + y * y + z * z);

        if (length == 0) {
            return;
        }

        x /= length;
        y /= length;
        z /= length;

        /* (the sine of half a turn is 0, not nearly) */
        const double angle = std::remainder(degrees, 360), radians = angle * M_PI / 180;
        const double s     = std::fabs(angle) == 180 ? 0 : std::sin(radians), c = std::fabs(angle) == 90 ? 0 : std::cos(radians);
        const double by[3][3] = { { x * x * (1 - c) + c, x * y * (1 - c) - z * s, x * z * (1 - c) + y * s },
                                  { y * x * (1 - c) + z * s, y * y * (1 - c) + c, y * z * (1 - c) - x * s },
                                  { z * x * (1 - c) - y * s, z * y * (1 - c) + x * s, z * z * (1 - c) + c } };

        this->multiply(by);
    }

    void skew(double x, double y)
    {
        const double by[3][3] = { { 1, std::tan(x * M_PI / 180), 0 }, { std::tan(y * M_PI / 180), 1, 0 }, { 0, 0, 1 } };

        this->multiply(by);
    }

    void apply(const std::string &function)
    {
        const size_t open = function.find('(');

        if (open == std::string::npos) {
            return;
        }

        const std::string name = function.substr(0, open);
        std::vector<std::string> args = Split(function.substr(open + 1, function.size() - open - 2), ',');
        double n[16] = {};

        for (size_t i = 0; i < args.size(); i++) {
            args[i] = Trim(args[i]);

            if (i < 16) {
                n[i] = Number(args[i]);
            }
        }

        const size_t count = args.size();

        if (count == 0) {
            return;
        }

        if (name == "translate") {
            this->move(args[0], count > 1 ? args[1] : "0", "0");
        } else if (name == "translateX") {
            this->move(args[0], "0", "0");
        } else if (name == "translateY") {
            this->move("0", args[0], "0");
        } else if (name == "translateZ") {
            this->move("0", "0", args[0]);
        } else if (name == "translate3d" && count == 3) {
            this->move(args[0], args[1], args[2]);
        } else if (name == "scale") {
            this->scale(n[0], count > 1 ? n[1] : n[0], 1);
        } else if (name == "scaleX") {
            this->scale(n[0], 1, 1);
        } else if (name == "scaleY") {
            this->scale(1, n[0], 1);
        } else if (name == "scaleZ") {
            this->scale(1, 1, n[0]);
        } else if (name == "scale3d" && count == 3) {
            this->scale(n[0], n[1], n[2]);
        } else if (name == "rotate" || name == "rotateZ") {
            this->rotate(0, 0, 1, n[0]);
        } else if (name == "rotateX") {
            this->rotate(1, 0, 0, n[0]);
        } else if (name == "rotateY") {
            this->rotate(0, 1, 0, n[0]);
        } else if (name == "rotate3d" && count == 4) {
            this->rotate(n[0], n[1], n[2], n[3]);
        } else if (name == "skew") {
            this->skew(n[0], n[1]);
        } else if (name == "skewX") {
            this->skew(n[0], 0);
        } else if (name == "skewY") {
            this->skew(0, n[0]);
        } else if (name == "matrix" && count == 6) {
            const double by[3][3] = { { n[0], n[2], 0 }, { n[1], n[3], 0 }, { 0, 0, 1 } };

            this->move(args[4], args[5], "0");
            this->multiply(by);
        } else if (name == "matrix3d" && count == 16) {
            const double by[3][3] = { { n[0], n[4], n[8] }, { n[1], n[5], n[9] }, { n[2], n[6], n[10] } };

            this->move(args[12], args[13], args[14]);
            this->multiply(by);
        }
    }
};

StyleTransform Transform(const Computed &style)
{
    auto given = [&style](int property) { return !style[property].empty() && style[property] != "none"; };
    StyleTransform out;

    out.set = given(ComputedValues::kTransform) || given(ComputedValues::kTranslate) || given(ComputedValues::kRotate)
              || given(ComputedValues::kScale);

    if (!out.set) {
        return out;
    }

    TransformList list;

    if (given(ComputedValues::kTranslate)) {
        std::vector<std::string> parts = Split(style[ComputedValues::kTranslate], ' ');

        parts.resize(3, "0");
        list.move(parts[0], parts[1], parts[2]);
    }

    if (given(ComputedValues::kRotate)) {
        /* "45deg", or its axis before it : "x 45deg", "1 0 0 45deg" */
        const std::vector<std::string> parts = Split(style[ComputedValues::kRotate], ' ');
        const double angle = Number(parts.back());

        if (parts.size() == 4) {
            list.rotate(Number(parts[0]), Number(parts[1]), Number(parts[2]), angle);
        } else {
            const std::string axis = parts.size() == 2 ? parts[0] : "z";

            list.rotate(axis == "x", axis == "y", axis == "z", angle);
        }
    }

    if (given(ComputedValues::kScale)) {
        const std::vector<std::string> parts = Split(style[ComputedValues::kScale], ' ');
        const double x = Number(parts[0]);

        list.scale(x, parts.size() > 1 ? Number(parts[1]) : x, parts.size() > 2 ? Number(parts[2]) : 1);
    }

    if (given(ComputedValues::kTransform)) {
        for (const std::string &function : Split(style[ComputedValues::kTransform], ' ')) {
            list.apply(function);
        }
    }

    out.a  = static_cast<float>(list.m[0][0]);
    out.b  = static_cast<float>(list.m[1][0]);
    out.c  = static_cast<float>(list.m[0][1]);
    out.d  = static_cast<float>(list.m[1][1]);
    out.x  = static_cast<float>(list.moved[0][0]);
    out.y  = static_cast<float>(list.moved[0][1]);
    out.xw = static_cast<float>(list.moved[1][0]);
    out.yw = static_cast<float>(list.moved[1][1]);
    out.xh = static_cast<float>(list.moved[2][0]);
    out.yh = static_cast<float>(list.moved[2][1]);

    const std::vector<std::string> origin = Split(style[ComputedValues::kTransformOrigin], ' ');

    if (origin.size() >= 2) {
        Mixed(origin[0], &out.originX, &out.originW);
        Mixed(origin[1], &out.originY, &out.originH);
    }

    return out;
}
// }}}

} // namespace

static const struct
{
    const char *name;
    uint32_t parts;
} kProperties[ComputedValues::kCount] = {
    { "display", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "position", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "color", ComputedValues::kPaintPart | ComputedValues::kTextPart },
    { "box-sizing", ComputedValues::kLayoutPart },
    { "flex-direction", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "flex-wrap", ComputedValues::kLayoutPart },
    { "justify-content", ComputedValues::kLayoutPart },
    { "align-items", ComputedValues::kLayoutPart },
    { "align-content", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "row-gap", ComputedValues::kLayoutPart },
    { "column-gap", ComputedValues::kLayoutPart },
    { "width", ComputedValues::kLayoutPart },
    { "height", ComputedValues::kLayoutPart },
    { "min-width", ComputedValues::kLayoutPart },
    { "min-height", ComputedValues::kLayoutPart },
    { "max-width", ComputedValues::kLayoutPart },
    { "max-height", ComputedValues::kLayoutPart },
    { "aspect-ratio", ComputedValues::kLayoutPart },
    { "margin-top", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "margin-right", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "margin-bottom", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "margin-left", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "padding-top", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "padding-right", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "padding-bottom", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "padding-left", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "border-top-style", ComputedValues::kLayoutPart | ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "border-right-style", ComputedValues::kLayoutPart | ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "border-bottom-style", ComputedValues::kLayoutPart | ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "border-left-style", ComputedValues::kLayoutPart | ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "border-top-width", ComputedValues::kLayoutPart | ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "border-right-width", ComputedValues::kLayoutPart | ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "border-bottom-width", ComputedValues::kLayoutPart | ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "border-left-width", ComputedValues::kLayoutPart | ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "top", ComputedValues::kLayoutPart },
    { "right", ComputedValues::kLayoutPart },
    { "bottom", ComputedValues::kLayoutPart },
    { "left", ComputedValues::kLayoutPart },
    { "overflow-x", ComputedValues::kLayoutPart | ComputedValues::kTextPart | ComputedValues::kOtherPart },
    { "overflow-y", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "flex-grow", ComputedValues::kLayoutPart },
    { "flex-shrink", ComputedValues::kLayoutPart },
    { "flex-basis", ComputedValues::kLayoutPart },
    { "align-self", ComputedValues::kLayoutPart },
    { "visibility", ComputedValues::kPaintPart | ComputedValues::kTextPart },
    { "background-color", ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "background-image", ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "background-size", ComputedValues::kPaintPart },
    { "background-position-x", ComputedValues::kPaintPart },
    { "background-position-y", ComputedValues::kPaintPart },
    { "background-repeat", ComputedValues::kPaintPart },
    { "background-origin", ComputedValues::kPaintPart },
    { "background-clip", ComputedValues::kPaintPart },
    { "border-top-color", ComputedValues::kPaintPart },
    { "border-right-color", ComputedValues::kPaintPart },
    { "border-bottom-color", ComputedValues::kPaintPart },
    { "border-left-color", ComputedValues::kPaintPart },
    { "border-top-left-radius", ComputedValues::kPaintPart },
    { "outline-style", ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "outline-width", ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "outline-color", ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "outline-offset", ComputedValues::kPaintPart },
    { "box-shadow", ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "backdrop-filter", ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "object-fit", ComputedValues::kPaintPart },
    { "object-position", ComputedValues::kPaintPart },
    { "opacity", ComputedValues::kOtherPart },
    { "transform", ComputedValues::kOtherPart },
    { "translate", ComputedValues::kOtherPart },
    { "rotate", ComputedValues::kOtherPart },
    { "scale", ComputedValues::kOtherPart },
    { "transform-origin", ComputedValues::kOtherPart },
    { "font-size", ComputedValues::kTextPart },
    { "font-weight", ComputedValues::kTextPart },
    { "font-style", ComputedValues::kTextPart },
    { "font-family", ComputedValues::kTextPart },
    { "line-height", ComputedValues::kTextPart },
    { "letter-spacing", ComputedValues::kTextPart },
    { "word-spacing", ComputedValues::kTextPart },
    { "text-shadow", ComputedValues::kTextPart },
    { "text-decoration-line", ComputedValues::kTextPart },
    { "text-decoration-style", ComputedValues::kTextPart },
    { "text-decoration-color", ComputedValues::kTextPart },
    { "white-space-collapse", ComputedValues::kTextPart },
    { "text-wrap-mode", ComputedValues::kTextPart },
    { "white-space", ComputedValues::kTextPart },
    { "text-transform", ComputedValues::kTextPart },
    { "text-align", ComputedValues::kTextPart },
    { "direction", ComputedValues::kTextPart },
    { "line-clamp", ComputedValues::kTextPart },
    { "text-overflow", ComputedValues::kTextPart },
    { "vertical-align", ComputedValues::kTextPart },
    { "baseline-shift", ComputedValues::kTextPart },
    { "alignment-baseline", ComputedValues::kTextPart },
    { "--nidium-app-region", ComputedValues::kOtherPart },
    { "--nidium-content-visibility", ComputedValues::kOtherPart },
    { "--nidium-overflow-anchor", ComputedValues::kOtherPart }
};

const char *ComputedValues::Name(int property)
{
    return kProperties[property].name;
}

uint32_t ComputedValues::Parts(int property)
{
    return kProperties[property].parts;
}

std::shared_ptr<const DisplayStyle> DisplayStyleFromComputed(std::shared_ptr<const ComputedValues> values,
                                                             const DisplayStyle *before, uint32_t changed)
{
    const Computed style(*values);
    const std::string &display = style.display;

    if (display == "none" || display.empty()) {
        return nullptr;
    }

    if (!before) {
        changed = ComputedValues::kEveryPart;
    }

    auto out = std::make_shared<DisplayStyle>();
    const bool inlineLevel = display.rfind("inline", 0) == 0;

    out->display = style.flex ? (inlineLevel ? DisplayStyle::kInlineFlex : DisplayStyle::kFlex)
                   : display == "inline" ? DisplayStyle::kInline
                   : display == "contents" ? DisplayStyle::kContents
                   : inlineLevel ? DisplayStyle::kInlineBlock : DisplayStyle::kBlock;
    out->outOfFlow = style.position == "absolute" || style.position == "fixed";
    out->row       = style.flex && style[ComputedValues::kFlexDirection].rfind("column", 0) != 0;
    out->scrollX   = style.scrollX;
    out->scrollY   = style.scrollY;

    /* A press on it moves the window (one without title bar), or doesn't : nothing is what its parent says */
    const std::string &region = style[ComputedValues::kAppRegion];

    out->drag = region == "drag" ? 1 : (region == "no-drag" ? 0 : -1);

    out->whole    = style[ComputedValues::kContentVisibility] == "visible";
    out->noAnchor = style[ComputedValues::kOverflowAnchor] == "none";

    const std::string &opacity = style[ComputedValues::kOpacity];

    out->opacity = opacity.empty() ? 1 : Number(opacity);

    out->matrix = Transform(style);

    /* What it paints */
    if (changed & ComputedValues::kPaintPart) {
        const std::string &radius = style[ComputedValues::kBorderRadius];

        out->box                   = Paint(style);
        out->content.fit           = BoxContent::ParseFit(style[ComputedValues::kObjectFit]);
        out->content.radius        = std::max(Number(radius), 0.f);
        out->content.radiusPercent = Has(radius, "%");
        BoxPosition::Parse(style[ComputedValues::kObjectPosition], &out->content.position);
    } else {
        out->box     = before->box;
        out->content = before->content;
    }

    /* Its text */
    if (changed & ComputedValues::kTextPart) {
        Text(style, out.get());
    } else {
        out->shareText(*before);
    }

    /* As a span, what is behind its text */
    out->background = Color(style[ComputedValues::kBackgroundColor], style.color);

    /* No padding, border nor margin, and nothing painted but a color : what a span can be */
    const std::string &outline = style[ComputedValues::kOutlineStyle];
    const std::string &shadow = style[ComputedValues::kBoxShadow], &image = style[ComputedValues::kBackgroundImage];
    const bool outlined = outline != "none" && outline != "hidden" && !outline.empty()
                          && Number(style[ComputedValues::kOutlineWidth]) > 0
                          && Color(style[ComputedValues::kOutlineColor], style.color) != 0;

    out->plain = !style.hasBorders && !outlined && (shadow == "none" || shadow.empty()) && (image == "none" || image.empty())
                 && (style[ComputedValues::kBackdropFilter] == "none" || style[ComputedValues::kBackdropFilter].empty());

    /* Its canvas can be the one of its text : what is around its text is known without Yoga */
    out->ownsText = display != "contents" && display != "table-row" && style.blockAlign() == 0 && !style.scrollX
                    && !style.scrollY;

    for (int side = 0; side < 4; side++) {
        out->plain    = out->plain && Number(style.padding[side]) == 0 && Number(style.margin[side]) == 0;
        out->ownsText = out->ownsText && !EndsWith(style.padding[side], "%");
    }

    /* As an atom : its margins */
    auto margin = [&style](int side) { return EndsWith(style.margin[side], "px") ? Number(style.margin[side]) : 0; };

    out->atomTop    = margin(0);
    out->atomWidth  = margin(3) + margin(1);
    out->atomHeight = margin(0) + margin(2);

    /* Its layout, made when it's first asked for what the box is in its parent */
    if (changed & ComputedValues::kLayoutPart) {
        auto layouts = std::make_shared<DisplayLayouts>();

        layouts->make = [values](int item, bool replaced) {
            return Layout(Computed(*values), item, replaced);
        };
        out->layouts  = std::move(layouts);
    } else {
        out->layouts = before->layouts;
    }

    return out;
}

} // namespace Graphics
} // namespace Nidium
