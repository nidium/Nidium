/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSParagraph.h"

#include <cmath>
#include <string>
#include <vector>

#include <js/StableStringChars.h>

#include "Binding/JSUtils.h"
#include "Graphics/SkiaContext.h"

using namespace skia::textlayout;
using Nidium::Graphics::SkiaContext;

namespace Nidium {
namespace Binding {

// {{{ Options
/* The property |name| of |obj|, false when it isn't given */
static bool GetOption(JSContext *cx, JS::HandleObject obj, const char *name, JS::MutableHandleValue out)
{
    if (!JS_GetProperty(cx, obj, name, out)) {
        JS_ClearPendingException(cx);
        return false;
    }

    return !out.isNullOrUndefined();
}

static std::optional<double> NumberOption(JSContext *cx, JS::HandleObject obj, const char *name)
{
    JS::RootedValue value(cx);
    double number;

    if (!GetOption(cx, obj, name, &value) || !value.isNumber()) {
        return std::nullopt;
    }

    number = value.toNumber();

    return std::isfinite(number) ? std::optional<double>(number) : std::nullopt;
}

static bool BoolOption(JSContext *cx, JS::HandleObject obj, const char *name, bool fallback)
{
    JS::RootedValue value(cx);

    return GetOption(cx, obj, name, &value) ? JS::ToBoolean(value) : fallback;
}

static std::optional<std::string> StringOption(JSContext *cx, JS::HandleObject obj, const char *name)
{
    JS::RootedValue value(cx);

    if (!GetOption(cx, obj, name, &value) || !value.isString()) {
        return std::nullopt;
    }

    JS::RootedString str(cx, value.toString());
    JSAutoByteString text;

    text.encodeUtf8(cx, str);

    return text.ptr() ? std::optional<std::string>(text.ptr()) : std::nullopt;
}

/* A color : a 0xAARRGGBB number, or what the 2D context takes */
static std::optional<SkColor> ColorValue(JSContext *cx, JS::HandleValue value)
{
    if (value.isNumber()) {
        return static_cast<SkColor>(static_cast<uint32_t>(value.toNumber()));
    }

    if (value.isString()) {
        JS::RootedString str(cx, value.toString());
        JSAutoByteString text;

        text.encodeUtf8(cx, str);

        if (text.ptr()) {
            return SkiaContext::ParseColor(text.ptr());
        }
    }

    return std::nullopt;
}

static std::optional<SkColor> ColorOption(JSContext *cx, JS::HandleObject obj, const char *name)
{
    JS::RootedValue value(cx);

    return GetOption(cx, obj, name, &value) ? ColorValue(cx, value) : std::nullopt;
}

static void AddFamily(JSContext *cx, JS::HandleValue value, std::vector<SkString> *families)
{
    if (!value.isString()) {
        return;
    }

    JS::RootedString str(cx, value.toString());
    JSAutoByteString text;

    text.encodeUtf8(cx, str);

    if (!text.ptr() || *text.ptr() == '\0') {
        return;
    }

    /* The fonts the application loaded are named in lower case */
    std::string lower(text.ptr());

    for (char &c : lower) {
        c = tolower(c);
    }

    families->emplace_back(Graphics::Paragraph::HasTypeface(lower) ? lower.c_str() : text.ptr());
}
// }}}

// {{{ TextStyle
JSTextStyle *JSTextStyle::Constructor(JSContext *cx, JS::CallArgs &args, JS::HandleObject obj)
{
    JSTextStyle *self = new JSTextStyle();

    if (args.length() == 0 || !args[0].isObject()) {
        return self;
    }

    JS::RootedObject options(cx, &args[0].toObject());
    JS::RootedValue value(cx);
    TextStyle &style = self->m_Style;

    /* A name, or the list of the fonts to look for, in order */
    if (GetOption(cx, options, "family", &value)) {
        std::vector<SkString> families;
        bool isArray = false;

        if (value.isObject() && JS::IsArrayObject(cx, value, &isArray) && isArray) {
            JS::RootedObject list(cx, &value.toObject());
            JS::RootedValue item(cx);
            uint32_t length = 0;

            JS::GetArrayLength(cx, list, &length);

            for (uint32_t i = 0; i < length; i++) {
                if (JS_GetElement(cx, list, i, &item)) {
                    AddFamily(cx, item, &families);
                }
            }
        } else {
            AddFamily(cx, value, &families);
        }

        if (!families.empty()) {
            style.setFontFamilies(std::move(families));
        }
    }

    const double size = NumberOption(cx, options, "size").value_or(16);

    style.setFontSize(size);

    const int weight = static_cast<int>(NumberOption(cx, options, "weight").value_or(SkFontStyle::kNormal_Weight));

    style.setFontStyle(SkFontStyle(std::min(std::max(weight, 1), 1000), SkFontStyle::kNormal_Width,
                                   BoolOption(cx, options, "italic", false) ? SkFontStyle::kItalic_Slant
                                                                            : SkFontStyle::kUpright_Slant));

    if (auto color = ColorOption(cx, options, "color")) {
        style.setColor(*color);
    }

    /* The height of a line, in pixels : what is over the one of the font goes above and under the text */
    if (auto lineHeight = NumberOption(cx, options, "lineHeight"); lineHeight && size > 0) {
        style.setHeight(*lineHeight / size);
        style.setHeightOverride(true);
        style.setHalfLeading(true);
    }

    if (auto spacing = NumberOption(cx, options, "letterSpacing")) {
        style.setLetterSpacing(*spacing);
    }

    if (auto spacing = NumberOption(cx, options, "wordSpacing")) {
        style.setWordSpacing(*spacing);
    }

    if (auto shift = NumberOption(cx, options, "baselineShift")) {
        style.setBaselineShift(*shift);
    }

    /* 1 : a line under the text, 2 : over it, 4 : through it */
    if (auto decoration = NumberOption(cx, options, "decoration")) {
        style.setDecoration(static_cast<TextDecoration>(static_cast<int>(*decoration) & 7));
        style.setDecorationColor(ColorOption(cx, options, "decorationColor").value_or(style.getColor()));
        style.setDecorationMode(TextDecorationMode::kThrough);

        if (auto kind = StringOption(cx, options, "decorationStyle")) {
            style.setDecorationStyle(*kind == "double" ? TextDecorationStyle::kDouble
                                     : *kind == "dotted" ? TextDecorationStyle::kDotted
                                     : *kind == "dashed" ? TextDecorationStyle::kDashed
                                     : *kind == "wavy" ? TextDecorationStyle::kWavy
                                     : TextDecorationStyle::kSolid);
        }

        if (auto thickness = NumberOption(cx, options, "decorationThickness")) {
            style.setDecorationThicknessMultiplier(*thickness);
        }
    }

    if (auto background = ColorOption(cx, options, "background")) {
        SkPaint paint;

        paint.setColor(*background);
        style.setBackgroundPaint(paint);
    }

    /* [x, y, blur, color, ...] */
    if (GetOption(cx, options, "shadows", &value) && value.isObject()) {
        JS::RootedObject list(cx, &value.toObject());
        JS::RootedValue item(cx);
        uint32_t length = 0;

        JS::GetArrayLength(cx, list, &length);

        for (uint32_t i = 0; i + 3 < length; i += 4) {
            double numbers[3] = { 0, 0, 0 };

            for (uint32_t j = 0; j < 3; j++) {
                if (JS_GetElement(cx, list, i + j, &item) && item.isNumber()) {
                    numbers[j] = item.toNumber();
                }
            }

            if (JS_GetElement(cx, list, i + 3, &item)) {
                if (auto color = ColorValue(cx, item)) {
                    /* The radius of the blur of CSS is twice the standard deviation */
                    style.addShadow(TextShadow(*color, SkPoint::Make(numbers[0], numbers[1]), numbers[2] / 2));
                }
            }
        }
    }

    JS_ClearPendingException(cx);

    return self;
}

void JSTextStyle::RegisterObject(JSContext *cx)
{
    JSTextStyle::ExposeClass(cx, "TextStyle");
}
// }}}

// {{{ Paragraph
JSParagraph *JSParagraph::Constructor(JSContext *cx, JS::CallArgs &args, JS::HandleObject obj)
{
    return new JSParagraph();
}

/* begin(style, { align, rtl, maxLines, ellipsis, wrap }) */
bool JSParagraph::JS_begin(JSContext *cx, JS::CallArgs &args)
{
    JSTextStyle *base = args[0].isObject() ? JSTextStyle::GetInstance(&args[0].toObject()) : nullptr;

    if (!base) {
        JS_ReportErrorUTF8(cx, "begin() expects a TextStyle");
        return false;
    }

    ParagraphStyle style;
    bool wrap = true;

    /* The style of what has no run, which gives its height to an empty text */
    style.setTextStyle(base->style());
    style.setApplyRoundingHack(false);
    style.setReplaceTabCharacters(true);

    if (args.length() > 1 && args[1].isObject()) {
        JS::RootedObject options(cx, &args[1].toObject());

        if (auto align = StringOption(cx, options, "align")) {
            style.setTextAlign(*align == "right" ? TextAlign::kRight
                               : *align == "center" ? TextAlign::kCenter
                               : *align == "justify" ? TextAlign::kJustify
                               : *align == "end" ? TextAlign::kEnd
                               : *align == "start" ? TextAlign::kStart
                               : TextAlign::kLeft);
        }

        if (BoolOption(cx, options, "rtl", false)) {
            style.setTextDirection(TextDirection::kRtl);
        }

        if (auto lines = NumberOption(cx, options, "maxLines"); lines && *lines >= 1) {
            style.setMaxLines(static_cast<size_t>(*lines));
        }

        if (auto ellipsis = StringOption(cx, options, "ellipsis"); ellipsis && !ellipsis->empty()) {
            style.setEllipsis(SkString(ellipsis->c_str()));
        }

        wrap = BoolOption(cx, options, "wrap", true);
    }

    m_Paragraph->begin(style, wrap);
    m_Paragraph->pushStyle(base->style());

    return true;
}

void JSParagraph::JS_push(JSTextStyle &style)
{
    m_Paragraph->pushStyle(style.style());
}

void JSParagraph::JS_pop()
{
    m_Paragraph->pop();
}

bool JSParagraph::JS_text(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedString str(cx, JS::ToString(cx, args[0]));

    if (!str) {
        return false;
    }

    JS::AutoStableStringChars chars(cx);

    if (!chars.initTwoByte(cx, str)) {
        return false;
    }

    m_Paragraph->addText(chars.twoByteChars(), chars.length());

    return true;
}

/*
    placeholder(width, height, baseline, align) : a box in the text.
    |align| : 0 puts what is |baseline| under its top on the baseline of the
    text (its bottom by default), 1 its middle on the one of the text, 2 its
    top on the top of the line, 3 its bottom on the bottom of the line.
*/
void JSParagraph::JS_placeholder(double width, double height, std::optional<double> baseline,
                                 std::optional<int32_t> align)
{
    using Align = Graphics::Paragraph::Align;

    const int32_t how = align.value_or(0);

    m_Paragraph->addPlaceholder(width, height, baseline.value_or(height),
                                how == 1 ? Align::kMiddle : how == 2 ? Align::kTop
                                : how == 3 ? Align::kBottom : Align::kBaseline);
}

double JSParagraph::JS_layout(double width)
{
    m_Paragraph->layout(width);

    skia::textlayout::Paragraph *paragraph = m_Paragraph->get();

    return paragraph ? paragraph->getHeight() : 0;
}

static JSObject *NumberArray(JSContext *cx, const std::vector<double> &numbers)
{
    JS::RootedValueVector values(cx);

    if (!values.reserve(numbers.size())) {
        return nullptr;
    }

    for (double number : numbers) {
        values.infallibleAppend(JS::NumberValue(number));
    }

    return JS::NewArrayObject(cx, values);
}

static JSObject *BoxArray(JSContext *cx, const std::vector<TextBox> &boxes)
{
    std::vector<double> numbers;

    numbers.reserve(boxes.size() * 4);

    for (const TextBox &box : boxes) {
        numbers.push_back(box.rect.left());
        numbers.push_back(box.rect.top());
        numbers.push_back(box.rect.width());
        numbers.push_back(box.rect.height());
    }

    return NumberArray(cx, numbers);
}

/* [x, y, width, height, ...] : what the characters from |start| to |end| cover, a box per line and per run */
JSObject *JSParagraph::JS_rects(JSContext *cx, uint32_t start, uint32_t end)
{
    skia::textlayout::Paragraph *paragraph = m_Paragraph->get();
    std::vector<TextBox> boxes;

    if (paragraph && start < end) {
        boxes = paragraph->getRectsForRange(start, end, RectHeightStyle::kMax, RectWidthStyle::kTight);
    }

    return BoxArray(cx, boxes);
}

/* [x, y, width, height, ...] : where each placeholder is */
JSObject *JSParagraph::JS_placeholders(JSContext *cx)
{
    skia::textlayout::Paragraph *paragraph = m_Paragraph->get();
    std::vector<TextBox> boxes;

    if (paragraph) {
        boxes = paragraph->getRectsForPlaceholders();
    }

    return BoxArray(cx, boxes);
}

/* [start, end, left, top, width, height, baseline, ...] : each line, |end| without the line break */
JSObject *JSParagraph::JS_lines(JSContext *cx)
{
    std::vector<LineMetrics> lines;
    std::vector<double> numbers;

    m_Paragraph->lines(lines);

    for (const LineMetrics &line : lines) {
        numbers.push_back(line.fStartIndex);
        numbers.push_back(line.fEndIndex);
        numbers.push_back(line.fLeft);
        numbers.push_back(line.fBaseline - line.fAscent);
        numbers.push_back(line.fWidth);
        numbers.push_back(line.fAscent + line.fDescent);
        numbers.push_back(line.fBaseline);
    }

    return NumberArray(cx, numbers);
}

/* [x, top, height] : where the caret is before the character at |offset| */
JSObject *JSParagraph::JS_caret(JSContext *cx, uint32_t offset)
{
    float x = 0, top = 0, height = 0;

    m_Paragraph->caret(offset, &x, &top, &height);

    return NumberArray(cx, { x, top, height });
}

/*
    [start, end, x, y, width, height] : the character that has the code unit
    at |offset| (a letter with its accents, an emoji made of several : what a
    caret doesn't go into), null when there is none (the end of the text).
    A line feed has no width.
*/
JSObject *JSParagraph::JS_cluster(JSContext *cx, uint32_t offset)
{
    size_t start = 0, end = 0;
    SkRect bounds;
    bool rtl = false;

    if (!m_Paragraph->cluster(offset, &start, &end, &bounds, &rtl)) {
        return nullptr;
    }

    return NumberArray(cx, { static_cast<double>(start), static_cast<double>(end), bounds.left(), bounds.top(),
                             bounds.width(), bounds.height() });
}

/* The offset of the caret the closest to a point */
double JSParagraph::JS_offsetAt(double x, double y)
{
    skia::textlayout::Paragraph *paragraph = m_Paragraph->get();

    if (!paragraph) {
        return 0;
    }

    size_t offset = paragraph->getGlyphPositionAtCoordinate(x, y).position;
    size_t start = 0, end = 0;
    SkRect bounds;
    bool rtl = false;

    /*
        Skia gives code units : a caret isn't inside a character made of
        several (an emoji and its variation selector), it's on the side of
        it the point is the closest to
    */
    if (m_Paragraph->cluster(offset, &start, &end, &bounds, &rtl) && offset > start && offset < end) {
        offset = (x < bounds.centerX()) != rtl ? start : end;
    }

    return static_cast<double>(offset);
}

#define PARAGRAPH_GETTER(name, expression)                                     \
    bool JSParagraph::JSGetter_##name(JSContext *cx, JS::MutableHandleValue vp) \
    {                                                                          \
        skia::textlayout::Paragraph *paragraph = m_Paragraph->get();           \
                                                                               \
        vp.setNumber(paragraph ? static_cast<double>(expression) : 0.0);      \
                                                                               \
        return true;                                                           \
    }

PARAGRAPH_GETTER(height, paragraph->getHeight())
PARAGRAPH_GETTER(longestLine, paragraph->getLongestLine())
PARAGRAPH_GETTER(minWidth, paragraph->getMinIntrinsicWidth())
PARAGRAPH_GETTER(maxWidth, paragraph->getMaxIntrinsicWidth())
PARAGRAPH_GETTER(baseline, paragraph->getAlphabeticBaseline())
PARAGRAPH_GETTER(lineCount, paragraph->lineNumber())
#undef PARAGRAPH_GETTER

bool JSParagraph::JSGetter_length(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setNumber(static_cast<double>(m_Paragraph->length()));

    return true;
}

/* The text has more lines than the maxLines it was given */
bool JSParagraph::JSGetter_truncated(JSContext *cx, JS::MutableHandleValue vp)
{
    skia::textlayout::Paragraph *paragraph = m_Paragraph->get();

    vp.setBoolean(paragraph && paragraph->didExceedMaxLines());

    return true;
}

/* Changes when the lines were computed again (another width, another text) */
bool JSParagraph::JSGetter_revision(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setNumber(m_Paragraph->revision());

    return true;
}

JSFunctionSpec *JSParagraph::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSParagraph, begin, 1),
        CLASSMAPPER_FN_TYPED(JSParagraph, push),
        CLASSMAPPER_FN_TYPED(JSParagraph, pop),
        CLASSMAPPER_FN(JSParagraph, text, 1),
        CLASSMAPPER_FN_TYPED(JSParagraph, placeholder),
        CLASSMAPPER_FN_TYPED(JSParagraph, layout),
        CLASSMAPPER_FN_TYPED(JSParagraph, rects),
        CLASSMAPPER_FN_TYPED(JSParagraph, placeholders),
        CLASSMAPPER_FN_TYPED(JSParagraph, lines),
        CLASSMAPPER_FN_TYPED(JSParagraph, caret),
        CLASSMAPPER_FN_TYPED(JSParagraph, cluster),
        CLASSMAPPER_FN_TYPED(JSParagraph, offsetAt),
        JS_FS_END
    };

    return funcs;
}

JSPropertySpec *JSParagraph::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_G(JSParagraph, height),
        CLASSMAPPER_PROP_G(JSParagraph, longestLine),
        CLASSMAPPER_PROP_G(JSParagraph, minWidth),
        CLASSMAPPER_PROP_G(JSParagraph, maxWidth),
        CLASSMAPPER_PROP_G(JSParagraph, baseline),
        CLASSMAPPER_PROP_G(JSParagraph, lineCount),
        CLASSMAPPER_PROP_G(JSParagraph, length),
        CLASSMAPPER_PROP_G(JSParagraph, truncated),
        CLASSMAPPER_PROP_G(JSParagraph, revision),
        JS_PS_END
    };

    return props;
}

void JSParagraph::RegisterObject(JSContext *cx)
{
    JSParagraph::ExposeClass(cx, "Paragraph");
}
// }}}

} // namespace Binding
} // namespace Nidium
