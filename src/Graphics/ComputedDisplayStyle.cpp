/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/ComputedDisplayStyle.h"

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
struct Length
{
    enum Kind { kUndefined, kPoints, kPercent, kAuto } kind = kUndefined;
    float value = 0;
};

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
    if (value == "flex-start" || value == "start") return YGAlignFlexStart;
    if (value == "flex-end" || value == "end") return YGAlignFlexEnd;
    if (value == "center") return YGAlignCenter;
    if (value == "stretch") return YGAlignStretch;
    if (value == "baseline") return YGAlignBaseline;
    if (value == "space-between") return YGAlignSpaceBetween;
    if (value == "space-around") return YGAlignSpaceAround;
    if (value == "space-evenly") return YGAlignSpaceEvenly;
    if (value == "auto") return YGAlignAuto;

    return fallback;
}
// }}}

// {{{ Layout
/*
    The style of the Yoga node of a box that is a child of a block, an atom of a text or an item of a
    flex container : layoutOf() of display.js, as canvas.setLayout() gives it to Yoga
*/
YGNodeRef Layout(const Computed &style, int itemOf, bool replaced, bool *clips)
{
    static const YGEdge edges[4] = { YGEdgeTop, YGEdgeRight, YGEdgeBottom, YGEdgeLeft };

    YGNodeRef node            = YGNodeNewWithConfig(CanvasHandler::StandardLayoutConfig());
    const std::string &display = style.display;
    const bool atom           = itemOf == DisplayStyle::kAtom;
    /* An atom is put where its text has its place */
    const bool absolute       = style.position == "absolute" || style.position == "fixed" || atom;
    bool positioned           = absolute || style.position == "relative" || style.position == "sticky";

    *clips = false;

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
        const std::string direction = style[ComputedValues::kFlexDirection], wrap = style[ComputedValues::kFlexWrap], justify = style[ComputedValues::kJustifyContent];

        YGNodeStyleSetFlexDirection(node, direction == "row" ? YGFlexDirectionRow
                                          : direction == "row-reverse" ? YGFlexDirectionRowReverse
                                          : direction == "column-reverse" ? YGFlexDirectionColumnReverse
                                          : YGFlexDirectionColumn);
        YGNodeStyleSetFlexWrap(node, wrap == "wrap" ? YGWrapWrap : wrap == "wrap-reverse" ? YGWrapWrapReverse : YGWrapNoWrap);
        YGNodeStyleSetJustifyContent(node, justify == "center" ? YGJustifyCenter
                                           : justify == "flex-end" || justify == "end" ? YGJustifyFlexEnd
                                           : justify == "space-between" ? YGJustifySpaceBetween
                                           : justify == "space-around" ? YGJustifySpaceAround
                                           : justify == "space-evenly" ? YGJustifySpaceEvenly : YGJustifyFlexStart);
        YGNodeStyleSetAlignItems(node, Align(Keyword(style[ComputedValues::kAlignItems], "stretch"), YGAlignStretch));
        YGNodeStyleSetAlignContent(node, Align(Keyword(style[ComputedValues::kAlignContent], "stretch"), YGAlignFlexStart));

        const Length rows = ToLength(style[ComputedValues::kRowGap]), columns = ToLength(style[ComputedValues::kColumnGap]);

        if (rows.kind == Length::kPercent) {
            YGNodeStyleSetGapPercent(node, YGGutterRow, rows.value);
        } else if (rows.kind == Length::kPoints) {
            YGNodeStyleSetGap(node, YGGutterRow, rows.value);
        }

        if (columns.kind == Length::kPercent) {
            YGNodeStyleSetGapPercent(node, YGGutterColumn, columns.value);
        } else if (columns.kind == Length::kPoints) {
            YGNodeStyleSetGap(node, YGGutterColumn, columns.value);
        }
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

        if (width.kind == Length::kPoints) {
            YGNodeStyleSetWidth(node, width.value);
        } else if (width.kind == Length::kPercent) {
            YGNodeStyleSetWidthPercent(node, width.value);
        }

        if (height.kind == Length::kPoints) {
            YGNodeStyleSetHeight(node, height.value);
        } else if (height.kind == Length::kPercent) {
            YGNodeStyleSetHeightPercent(node, height.value);
        }

#define LIMIT(property, setter)                                \
    {                                                          \
        const Length limit = ToLength(style[property]);        \
        if (limit.kind == Length::kPercent) {                  \
            setter##Percent(node, limit.value);                \
        } else if (limit.kind == Length::kPoints) {            \
            setter(node, limit.value);                         \
        }                                                      \
    }

        LIMIT(ComputedValues::kMinWidth, YGNodeStyleSetMinWidth)
        LIMIT(ComputedValues::kMinHeight, YGNodeStyleSetMinHeight)
        LIMIT(ComputedValues::kMaxWidth, YGNodeStyleSetMaxWidth)
        LIMIT(ComputedValues::kMaxHeight, YGNodeStyleSetMaxHeight)
#undef LIMIT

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

        if (margin.kind == Length::kPoints) {
            YGNodeStyleSetMargin(node, edges[side], margin.value);
        } else if (margin.kind == Length::kPercent) {
            YGNodeStyleSetMarginPercent(node, edges[side], margin.value);
        } else if (margin.kind == Length::kAuto) {
            YGNodeStyleSetMarginAuto(node, edges[side]);
        }

        if (padding.kind == Length::kPercent) {
            YGNodeStyleSetPaddingPercent(node, edges[side], padding.value);
        } else if (padding.kind == Length::kPoints) {
            YGNodeStyleSetPadding(node, edges[side], padding.value);
        }

        if (style.hasBorders) {
            YGNodeStyleSetBorder(node, edges[side], style.borders[side]);
        }

        if (style.position != "static" && !atom) {
            const Length place = ToLength(style[ComputedValues::kTop + side]);

            if (place.kind == Length::kPoints) {
                YGNodeStyleSetPosition(node, edges[side], place.value);
            } else if (place.kind == Length::kPercent) {
                YGNodeStyleSetPositionPercent(node, edges[side], place.value);
            }
        }
    }

    if (style.overflowX != "visible" || style.overflowY != "visible") {
        /* What scrolls isn't made smaller to fit */
        const bool scrolls = style.scrollX || style.scrollY;

        YGNodeStyleSetOverflow(node, scrolls ? YGOverflowScroll : YGOverflowHidden);
        *clips = true;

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

        if (basis.kind == Length::kPoints) {
            YGNodeStyleSetFlexBasis(node, basis.value);
        } else if (basis.kind == Length::kPercent) {
            YGNodeStyleSetFlexBasisPercent(node, basis.value);
        }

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
    The layers of a background, null for none. |pictures| : some are pictures. The boxes with the same ones share
    them, with their shaders, whatever else their styles have : what an animation changes is seldom a gradient.
*/
std::shared_ptr<const std::vector<BoxLayer>> Layers(const Computed &style, bool *pictures)
{
    static const int parts[] = { ComputedValues::kBackgroundImage, ComputedValues::kBackgroundSize,
                                 ComputedValues::kBackgroundPositionX, ComputedValues::kBackgroundPositionY,
                                 ComputedValues::kBackgroundRepeat, ComputedValues::kBackgroundOrigin,
                                 ComputedValues::kBackgroundClip };
    static std::unordered_map<std::string, std::shared_ptr<const std::vector<BoxLayer>>> known;

    if (Has(style[ComputedValues::kBackgroundImage], "url(")) {
        *pictures = true;

        return nullptr;
    }

    std::string key = style.color;

    for (int part : parts) {
        key += '\n';
        key += style[part];
    }

    auto found = known.find(key);

    if (found != known.end()) {
        return found->second;
    }

    auto layers = std::make_shared<std::vector<BoxLayer>>();

    BoxLayer::Parse(style[parts[0]], style.color, style[parts[1]], style[parts[2]], style[parts[3]], style[parts[4]],
                    style[parts[5]], style[parts[6]], layers.get());

    if (known.size() >= 256) {
        /* A gradient that is animated : the styles keep the ones they have */
        known.clear();
    }

    return known[key] = layers->empty() ? nullptr : std::move(layers);
}

/* What a box paints of itself, null for nothing : paintOf() of display.js. |pictures| : its layers have some, and aren't there */
std::shared_ptr<const BoxStyle> Paint(const Computed &style, bool *outlined, bool *pictures)
{
    auto box = std::make_shared<BoxStyle>();

    *outlined = false;
    *pictures = false;

    const std::string &images = style[ComputedValues::kBackgroundImage];

    if (!images.empty() && images != "none") {
        box->layers = Layers(style, pictures);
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

    *outlined = box->outlineWidth > 0;

    Shadows(style[ComputedValues::kBoxShadow], style.color, &box->shadows);

    const std::string &filter = style[ComputedValues::kBackdropFilter];

    if (!filter.empty() && filter != "none") {
        auto effect = std::make_shared<BackgroundEffect>();

        /* Its corners are the ones of the box */
        if (effect->addFilter(filter)) {
            box->effect = std::move(effect);
        }
    }

    if (box->background == 0 && !style.hasBorders && !*outlined && box->shadows.empty() && !box->effect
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

    /* What it paints */
    if (changed & ComputedValues::kPaintPart) {
        const std::string &radius = style[ComputedValues::kBorderRadius];
        bool outlined = false;

        out->box                   = Paint(style, &outlined, &out->pictures);
        out->content.fit           = BoxContent::ParseFit(style[ComputedValues::kObjectFit]);
        out->content.radius        = std::max(Number(radius), 0.f);
        out->content.radiusPercent = Has(radius, "%");
        BoxPosition::Parse(style[ComputedValues::kObjectPosition], &out->content.position);
    } else {
        out->box      = before->box;
        out->content  = before->content;
        out->pictures = before->pictures;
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
    /* The pictures of a background, and what scrolls, are the business of who made the nodes */
    out->script = out->pictures;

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

        layouts->make = [values](int item, bool replaced, bool *clips) {
            return Layout(Computed(*values), item, replaced, clips);
        };
        out->layouts  = std::move(layouts);
    } else {
        out->layouts = before->layouts;
    }

    return out;
}

} // namespace Graphics
} // namespace Nidium
