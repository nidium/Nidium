/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSParagraph.h"

#include <cmath>
#include <string>
#include <vector>


#include "Binding/JSOptions.h"
#include "Binding/JSUtils.h"
#include "Graphics/SkiaContext.h"

using namespace skia::textlayout;
using Nidium::Graphics::SkiaContext;

namespace Nidium {
namespace Binding {

// {{{ TextStyle
static void AddFamily(v8::Isolate *cx, v8::Local<v8::Value> value, std::vector<SkString> *families)
{
    if (!value->IsString()) {
        return;
    }

    v8::Local<v8::String> str = value.As<v8::String>();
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

JSTextStyle *JSTextStyle::Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj)
{
    JSTextStyle *self = new JSTextStyle();
    /* A getter that threw is a member that isn't given */
    JSAutoCatch quiet(cx);

    if (args.length() == 0 || !args[0]->IsObject()) {
        return self;
    }

    v8::Local<v8::Object> options = args[0].As<v8::Object>();
    v8::Local<v8::Value> value;
    TextStyle &style = self->m_Style;

    /* What isn't given is the one of another style */
    if (GetOption(cx, options, "base", &value) && value->IsObject()) {
        if (JSTextStyle *base = JSTextStyle::GetInstance(value.As<v8::Object>())) {
            style = base->m_Style;
        }
    }

    /* A name, or the list of the fonts to look for, in order */
    if (GetOption(cx, options, "family", &value)) {
        std::vector<SkString> families;
        bool isArray = false;

        if (value->IsObject() && JSUtils::IsArrayObject(cx, value, &isArray) && isArray) {
            v8::Local<v8::Object> list = value.As<v8::Object>();
            v8::Local<v8::Value> item;
            uint32_t length = 0;

            JSUtils::GetArrayLength(cx, list, &length);

            for (uint32_t i = 0; i < length; i++) {
                if (JSUtils::GetElement(cx, list, i, &item)) {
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

    const double before = style.getFontSize(), size = NumberOption(cx, options, "size").value_or(before);

    style.setFontSize(size);

    if (style.getHeightOverride() && size > 0) {
        /* Kept in pixels */
        style.setHeight(style.getHeight() * before / size);
    }

    const SkFontStyle font = style.getFontStyle();
    const int weight       = static_cast<int>(NumberOption(cx, options, "weight").value_or(font.weight()));

    style.setFontStyle(SkFontStyle(std::min(std::max(weight, 1), 1000), SkFontStyle::kNormal_Width,
                                   BoolOption(cx, options, "italic", font.slant() != SkFontStyle::kUpright_Slant)
                                       ? SkFontStyle::kItalic_Slant : SkFontStyle::kUpright_Slant));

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
    if (GetOption(cx, options, "shadows", &value) && value->IsObject()) {
        v8::Local<v8::Object> list = value.As<v8::Object>();
        v8::Local<v8::Value> item;
        uint32_t length = 0;

        JSUtils::GetArrayLength(cx, list, &length);

        for (uint32_t i = 0; i + 3 < length; i += 4) {
            double numbers[3] = { 0, 0, 0 };

            for (uint32_t j = 0; j < 3; j++) {
                if (JSUtils::GetElement(cx, list, i + j, &item) && item->IsNumber()) {
                    numbers[j] = item.As<v8::Number>()->Value();
                }
            }

            if (JSUtils::GetElement(cx, list, i + 3, &item)) {
                if (auto color = ColorValue(cx, item)) {
                    /* The radius of the blur of CSS is twice the standard deviation */
                    style.addShadow(TextShadow(*color, SkPoint::Make(numbers[0], numbers[1]), numbers[2] / 2));
                }
            }
        }
    }

    return self;
}

v8::Local<v8::Object> JSTextStyle::ObjectOf(v8::Isolate *cx, const TextStyle &style)
{
    JSTextStyle *self = new JSTextStyle();

    self->m_Style = style;

    return JSTextStyle::CreateObject(cx, self);
}

void JSTextStyle::RegisterObject(v8::Isolate *cx)
{
    JSTextStyle::ExposeClass(cx, "TextStyle");
}
// }}}

// {{{ Paragraph
JSParagraph *JSParagraph::Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj)
{
    return new JSParagraph();
}

/* begin(style, { align, rtl, maxLines, ellipsis, wrap }) */
bool JSParagraph::JS_begin(v8::Isolate *cx, JSCallArgs &args)
{
    JSTextStyle *base = args[0]->IsObject() ? JSTextStyle::GetInstance(args[0].As<v8::Object>()) : nullptr;

    if (!base) {
        JSUtils::ReportError(cx, "begin() expects a TextStyle");
        return false;
    }

    ParagraphStyle style;
    bool wrap = true;

    /* The style of what has no run, which gives its height to an empty text */
    style.setTextStyle(base->style());
    style.setApplyRoundingHack(false);
    style.setReplaceTabCharacters(true);

    if (args.length() > 1 && args[1]->IsObject()) {
        v8::Local<v8::Object> options = args[1].As<v8::Object>();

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

    /* A word that is longer than its line is broken, on the next line */
    style.setWordBreaking(WordBreaking::kBreakWord);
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

bool JSParagraph::JS_text(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> str = JSUtils::ToString(cx, args[0]);

    if (str.IsEmpty()) {
        return false;
    }

    JSAutoStableChars chars(cx);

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

static v8::Local<v8::Object> NumberArray(v8::Isolate *cx, const std::vector<double> &numbers)
{
    std::vector<v8::Local<v8::Value>> values;

    values.reserve(numbers.size());

    for (double number : numbers) {
        values.push_back(v8::Number::New(cx, number));
    }

    return JSUtils::NewArray(cx, values);
}

static v8::Local<v8::Object> BoxArray(v8::Isolate *cx, const std::vector<TextBox> &boxes)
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
v8::Local<v8::Object> JSParagraph::JS_rects(v8::Isolate *cx, uint32_t start, uint32_t end)
{
    skia::textlayout::Paragraph *paragraph = m_Paragraph->get();
    std::vector<TextBox> boxes;

    if (paragraph && start < end) {
        boxes = paragraph->getRectsForRange(start, end, RectHeightStyle::kMax, RectWidthStyle::kTight);
    }

    return BoxArray(cx, boxes);
}

/* [x, y, width, height, ...] : where each placeholder is */
v8::Local<v8::Object> JSParagraph::JS_placeholders(v8::Isolate *cx)
{
    skia::textlayout::Paragraph *paragraph = m_Paragraph->get();
    std::vector<TextBox> boxes;

    if (paragraph) {
        boxes = paragraph->getRectsForPlaceholders();
    }

    return BoxArray(cx, boxes);
}

/* [start, end, left, top, width, height, baseline, ...] : each line, |end| without the line break */
v8::Local<v8::Object> JSParagraph::JS_lines(v8::Isolate *cx)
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
v8::Local<v8::Object> JSParagraph::JS_caret(v8::Isolate *cx, uint32_t offset)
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
v8::Local<v8::Object> JSParagraph::JS_cluster(v8::Isolate *cx, uint32_t offset)
{
    size_t start = 0, end = 0;
    SkRect bounds;
    bool rtl = false;

    if (!m_Paragraph->cluster(offset, &start, &end, &bounds, &rtl)) {
        return {};
    }

    return NumberArray(cx, { static_cast<double>(start), static_cast<double>(end), bounds.left(), bounds.top(),
                             bounds.width(), bounds.height() });
}

/* The offset of the caret the closest to a point */
double JSParagraph::JS_offsetAt(double x, double y)
{
    return static_cast<double>(
        m_Paragraph->offsetAt(static_cast<float>(x), static_cast<float>(y)));
}

#define PARAGRAPH_GETTER(name, expression)                                     \
    bool JSParagraph::JSGetter_##name(v8::Isolate *cx, JSRval vp) \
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

bool JSParagraph::JSGetter_length(v8::Isolate *cx, JSRval vp)
{
    vp.setNumber(static_cast<double>(m_Paragraph->length()));

    return true;
}

/* The text has more lines than the maxLines it was given */
bool JSParagraph::JSGetter_truncated(v8::Isolate *cx, JSRval vp)
{
    skia::textlayout::Paragraph *paragraph = m_Paragraph->get();

    vp.setBoolean(paragraph && paragraph->didExceedMaxLines());

    return true;
}

/* Changes when the lines were computed again (another width, another text) */
bool JSParagraph::JSGetter_revision(v8::Isolate *cx, JSRval vp)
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

void JSParagraph::RegisterObject(v8::Isolate *cx)
{
    JSParagraph::ExposeClass(cx, "Paragraph");
}
// }}}

} // namespace Binding
} // namespace Nidium
