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

/* A length for Yoga : pixels, a percentage, both, "auto", or nothing it can take (a keyword). A min()... is added to |kept|, for who has the node */
using Length = YogaLength;

Length ToLength(const std::string &value,
                std::shared_ptr<const MathLengths> *kept)
{
    if (EndsWith(value, "px")) {
        char *end          = nullptr;
        const float number = strtof(value.c_str(), &end);

        return end == value.c_str() || std::isnan(number) ? Length() : Length{ Length::kPoints, number };
    }

    if (EndsWith(value, "%")) {
        return { Length::kPercent, Number(value) };
    }

    if (!value.empty() && value.back() == ')') {
        std::optional<BoxLength> sum;
        std::shared_ptr<const MathLength> math = MathLength::Parse(value, &sum);

        if (math) {
            auto all = *kept ? std::make_shared<MathLengths>(**kept)
                             : std::make_shared<MathLengths>();

            all->push_back(math);
            *kept = std::move(all);

            return { Length::kCalc, static_cast<float>(math->id()),
                     YGCalcExpression };
        }

        return sum ? Length{ Length::kCalc, sum->px, sum->percent } : Length();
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
    size_t start = 0;
    int depth    = 0;

    for (size_t i = 0; i <= value.size(); i++) {
        const char c = i < value.size() ? value[i] : 0;

        if (c == '(') {
            depth++;
        } else if (c == ')') {
            depth--;
        }

        if (i == value.size() ? i > start : c == separator && depth == 0) {
            if (i > start || separator == ',') {
                parts.emplace_back(value, start, i - start);
            }

            start = i + 1;
        }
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
    flex container
*/
YGNodeRef Layout(const Computed &style,
                 int itemOf,
                 bool replaced,
                 std::shared_ptr<const MathLengths> *kept)
{
    static const YGEdge edges[4] = { YGEdgeTop, YGEdgeRight, YGEdgeBottom, YGEdgeLeft };

    YGNodeRef node            = YGNodeNewWithConfig(CanvasHandler::LayoutConfig());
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

        const Length rows = ToLength(style[ComputedValues::kRowGap], kept),
                     columns
                     = ToLength(style[ComputedValues::kColumnGap], kept);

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
        const Length height = ToLength(style[ComputedValues::kHeight], kept);

        width = ToLength(style[ComputedValues::kWidth], kept);

        const Length minWidth
            = ToLength(style[ComputedValues::kMinWidth], kept),
            minHeight = ToLength(style[ComputedValues::kMinHeight], kept);
        const Length maxWidth
            = ToLength(style[ComputedValues::kMaxWidth], kept),
            maxHeight = ToLength(style[ComputedValues::kMaxHeight], kept);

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
        const Length margin  = ToLength(style.margin[side], kept),
                     padding = ToLength(style.padding[side], kept);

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
            const Length place
                = ToLength(style[ComputedValues::kTop + side], kept);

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
        const Length basis = ToLength(style[ComputedValues::kFlexBasis], kept);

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

/* (the other styles are drawn solid) */
BoxLine Line(const std::string &style)
{
    return style == "dashed"   ? kDashed_BoxLine
           : style == "dotted" ? kDotted_BoxLine
                               : kSolid_BoxLine;
}

BoxCorners Corners(const Computed &style)
{
    BoxCorners corners;

    for (int i = 0; i < 4; i++) {
        corners.set(i, style[ComputedValues::kBorderTopLeftRadius + i]);
    }

    return corners;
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
            box->borderLines[side]
                = Line(style[ComputedValues::kBorderTopStyle + side]);
        }
    }

    box->corners = Corners(style);

    const std::string outline = style[ComputedValues::kOutlineStyle];

    if (outline != "none" && outline != "hidden") {
        const std::string color = style[ComputedValues::kOutlineColor];

        box->outlineWidth  = Number(style[ComputedValues::kOutlineWidth]);
        box->outlineColor  = Color(color == "auto" || color == "invert" ? style.color : color, style.color);
        box->outlineLine   = Line(outline);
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
#elif defined(_WIN32)
        { "serif", "Times New Roman" }, { "ui-serif", "Times New Roman" }, { "cursive", "Comic Sans MS" },
        { "sans-serif", "Segoe UI" }, { "ui-sans-serif", "Segoe UI" }, { "ui-rounded", "Segoe UI" },
        { "monospace", "Consolas" }, { "ui-monospace", "Consolas" }, { "system-ui", "Segoe UI" },
        { "-apple-system", "Segoe UI" }, { "blinkmacsystemfont", "Segoe UI" }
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
                name = generic.family;
                break;
            }
        }

        families.emplace_back(name.c_str());
    }

    return families;
}

/* What HarfBuzz is asked of the font : font-variant-ligatures, then font-feature-settings, which has the last word */
void Features(const Computed &style, TextStyle *text)
{
    const std::string &ligatures = style[ComputedValues::kFontVariantLigatures],
                      &settings  = style[ComputedValues::kFontFeatureSettings];
    /* One value for each : given two, the fonts of Apple (AAT) keep the first one */
    std::vector<std::pair<std::string, int>> features;
    auto ask = [&features](const std::string &tag, int value) {
        for (auto &known : features) {
            if (known.first == tag) {
                known.second = value;
                return;
            }
        }

        features.emplace_back(tag, value);
    };

    if (!ligatures.empty() && ligatures != "normal") {
        static const struct
        {
            const char *name;
            std::vector<const char *> features;
        } kinds[] = { { "common-ligatures", { "liga", "clig" } },
                      { "discretionary-ligatures", { "dlig" } },
                      { "historical-ligatures", { "hlig" } },
                      { "contextual", { "calt" } } };
        const std::vector<std::string> words = Split(ligatures, ' ');

        for (const auto &kind : kinds) {
            const bool on  = std::find(words.begin(), words.end(), kind.name) != words.end();
            const bool off = ligatures == "none" || std::find(words.begin(), words.end(), std::string("no-") + kind.name) != words.end();

            for (const char *feature : kind.features) {
                if (on || off) {
                    ask(feature, on ? 1 : 0);
                }
            }
        }
    }

    /* "liga" 0, "ss01" : a tag of four characters, and 1 when nothing follows ("normal" has none) */
    for (const std::string &item : Split(settings, ',')) {
        const std::string one = Trim(item);

        if (one.size() >= 6 && one[0] == '"' && one[5] == '"') {
            const std::string value = Trim(one.substr(6));

            ask(one.substr(1, 4), value.empty() ? 1 : atoi(value.c_str()));
        }
    }

    for (const auto &feature : features) {
        text->addFontFeature(SkString(feature.first.c_str()), feature.second);
    }
}

/* The style of its text, and what its paragraphs and its white space are */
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

    Features(style, &text);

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

    /* The words that are longer than a line */
    const std::string &longer   = style[ComputedValues::kOverflowWrap],
                      &anywhere = style[ComputedValues::kWordBreak];

    out->words = anywhere == "break-all" ? WordBreaking::kBreakAll
                 : longer == "anywhere" || longer == "break-word"
                         || anywhere == "break-word"
                     ? WordBreaking::kBreakWord
                     : WordBreaking::kOverflow;
    /* Of the ways to break them, the only one that doesn't make a box narrower than its longest word */
    out->keepsWords = out->words == WordBreaking::kOverflow
                      || (longer == "break-word" && anywhere != "break-word"
                          && anywhere != "break-all");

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
    { "flex-direction",
      ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "flex-wrap", ComputedValues::kLayoutPart },
    { "justify-content", ComputedValues::kLayoutPart },
    { "align-items", ComputedValues::kLayoutPart },
    { "align-content",
      ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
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
    { "margin-right",
      ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "margin-bottom",
      ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "margin-left", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "padding-top", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "padding-right",
      ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "padding-bottom",
      ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "padding-left",
      ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "border-top-style", ComputedValues::kLayoutPart
                              | ComputedValues::kPaintPart
                              | ComputedValues::kOtherPart },
    { "border-right-style", ComputedValues::kLayoutPart
                                | ComputedValues::kPaintPart
                                | ComputedValues::kOtherPart },
    { "border-bottom-style", ComputedValues::kLayoutPart
                                 | ComputedValues::kPaintPart
                                 | ComputedValues::kOtherPart },
    { "border-left-style", ComputedValues::kLayoutPart
                               | ComputedValues::kPaintPart
                               | ComputedValues::kOtherPart },
    { "border-top-width", ComputedValues::kLayoutPart
                              | ComputedValues::kPaintPart
                              | ComputedValues::kOtherPart },
    { "border-right-width", ComputedValues::kLayoutPart
                                | ComputedValues::kPaintPart
                                | ComputedValues::kOtherPart },
    { "border-bottom-width", ComputedValues::kLayoutPart
                                 | ComputedValues::kPaintPart
                                 | ComputedValues::kOtherPart },
    { "border-left-width", ComputedValues::kLayoutPart
                               | ComputedValues::kPaintPart
                               | ComputedValues::kOtherPart },
    { "top", ComputedValues::kLayoutPart },
    { "right", ComputedValues::kLayoutPart },
    { "bottom", ComputedValues::kLayoutPart },
    { "left", ComputedValues::kLayoutPart },
    { "overflow-x", ComputedValues::kLayoutPart | ComputedValues::kTextPart
                        | ComputedValues::kOtherPart },
    { "overflow-y", ComputedValues::kLayoutPart | ComputedValues::kOtherPart },
    { "flex-grow", ComputedValues::kLayoutPart },
    { "flex-shrink", ComputedValues::kLayoutPart },
    { "flex-basis", ComputedValues::kLayoutPart },
    { "align-self", ComputedValues::kLayoutPart },
    { "order", ComputedValues::kOtherPart },
    { "visibility", ComputedValues::kPaintPart | ComputedValues::kTextPart },
    { "background-color",
      ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "background-image",
      ComputedValues::kPaintPart | ComputedValues::kOtherPart },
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
    { "border-top-right-radius", ComputedValues::kPaintPart },
    { "border-bottom-right-radius", ComputedValues::kPaintPart },
    { "border-bottom-left-radius", ComputedValues::kPaintPart },
    { "outline-style",
      ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "outline-width",
      ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "outline-color",
      ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "outline-offset", ComputedValues::kPaintPart },
    { "box-shadow", ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "backdrop-filter",
      ComputedValues::kPaintPart | ComputedValues::kOtherPart },
    { "object-fit", ComputedValues::kPaintPart },
    { "object-position", ComputedValues::kPaintPart },
    { "font-size", ComputedValues::kTextPart },
    { "font-weight", ComputedValues::kTextPart },
    { "font-style", ComputedValues::kTextPart },
    { "font-family", ComputedValues::kTextPart },
    { "line-height", ComputedValues::kTextPart },
    { "letter-spacing", ComputedValues::kTextPart },
    { "word-spacing", ComputedValues::kTextPart },
    { "font-variant-ligatures", ComputedValues::kTextPart },
    { "font-feature-settings", ComputedValues::kTextPart },
    { "text-shadow", ComputedValues::kTextPart },
    { "text-decoration-line", ComputedValues::kTextPart },
    { "text-decoration-style", ComputedValues::kTextPart },
    { "text-decoration-color", ComputedValues::kTextPart },
    { "white-space-collapse", ComputedValues::kTextPart },
    { "text-wrap-mode", ComputedValues::kTextPart },
    { "white-space", ComputedValues::kTextPart },
    { "overflow-wrap", ComputedValues::kTextPart },
    { "word-break", ComputedValues::kTextPart },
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
    { "--nidium-overflow-anchor", ComputedValues::kOtherPart },
    { "overscroll-behavior-x", ComputedValues::kOtherPart },
    { "overscroll-behavior-y", ComputedValues::kOtherPart },
    { "pointer-events", ComputedValues::kOtherPart },
    { "will-change", ComputedValues::kOtherPart }
};

const char *ComputedValues::Name(int property)
{
    return kProperties[property].name;
}

uint32_t ComputedValues::Parts(int property)
{
    return kProperties[property].parts;
}

/* |name| is one of the words of |value|, "a, b" */
static bool Lists(const std::string &value, const std::string &name)
{
    for (size_t from = 0; from < value.size();) {
        const size_t end   = std::min(value.find(',', from), value.size());
        const size_t first = value.find_first_not_of(' ', from);

        if (first < end && value.compare(first, end - first, name) == 0) {
            return true;
        }

        from = end + 1;
    }

    return false;
}

/* The layout of a box, made when it's first asked for what the box is in its parent */
static std::shared_ptr<const DisplayLayouts> Layouts(std::shared_ptr<const ComputedValues> values)
{
    auto layouts = std::make_shared<DisplayLayouts>();

    layouts->make =
        [values = std::move(values)](int item, bool replaced,
                                     std::shared_ptr<const MathLengths> *kept) {
            return Layout(Computed(*values), item, replaced, kept);
        };

    return layouts;
}

std::shared_ptr<const DisplayStyle> DisplayStyleFromComputed(std::shared_ptr<const ComputedValues> values,
                                                             const DisplayStyle *before, uint32_t changed)
{
    if (before && !(changed & ~(ComputedValues::kLayoutPart | ComputedValues::kDrawPart))) {
        /* What an animation changes : the rest is the same, and isn't read */
        auto out = std::make_shared<DisplayStyle>(*before);

        if (changed & ComputedValues::kLayoutPart) {
            out->layouts = Layouts(values);
        }

        if (changed & ComputedValues::kDrawPart) {
            out->opacity = values->opacity;
            out->matrix  = values->matrix;
        }

        return out;
    }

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
    out->order     = static_cast<int>(strtol(style[ComputedValues::kOrder].c_str(), nullptr, 10));
    out->scrollX   = style.scrollX;
    out->scrollY   = style.scrollY;

    /* A press on it moves the window (one without title bar), or doesn't : nothing is what its parent says */
    const std::string &region = style[ComputedValues::kAppRegion];

    out->drag = region == "drag" ? 1 : (region == "no-drag" ? 0 : -1);

    /* (inherited by Stylo : what is computed says it for the element) */
    out->pointer = style[ComputedValues::kPointerEvents] != "none";

    /* (not a word of another property : "transform-style") */
    out->kept = Lists(style[ComputedValues::kWillChange], "transform");

    out->whole    = style[ComputedValues::kContentVisibility] == "visible";
    out->noAnchor = style[ComputedValues::kOverflowAnchor] == "none";

    auto overscroll = [](const std::string &value) {
        return value == "none" ? CanvasHandler::kOverscroll_None
               : value == "contain" ? CanvasHandler::kOverscroll_Contain : CanvasHandler::kOverscroll_Auto;
    };

    out->overscrollX = overscroll(style[ComputedValues::kOverscrollX]);
    out->overscrollY = overscroll(style[ComputedValues::kOverscrollY]);

    out->opacity = values->opacity;
    out->matrix  = values->matrix;

    /* What it paints */
    if (changed & ComputedValues::kPaintPart) {
        out->box                   = Paint(style);
        out->content.fit           = BoxContent::ParseFit(style[ComputedValues::kObjectFit]);
        out->content.corners = Corners(style);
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
        /* (a calc() is something) */
        out->plain    = out->plain && Number(style.padding[side]) == 0
                        && Number(style.margin[side]) == 0
                        && !Has(style.padding[side], "(")
                        && !Has(style.margin[side], "(");
        out->ownsText = out->ownsText && !Has(style.padding[side], "%");
    }

    /* As an atom : its margins */
    auto margin = [&style](int side) { return EndsWith(style.margin[side], "px") ? Number(style.margin[side]) : 0; };

    out->atomTop    = margin(0);
    out->atomWidth  = margin(3) + margin(1);
    out->atomHeight = margin(0) + margin(2);

    if (changed & ComputedValues::kLayoutPart) {
        out->layouts = Layouts(values);
    } else {
        out->layouts = before->layouts;
    }

    return out;
}

} // namespace Graphics
} // namespace Nidium
