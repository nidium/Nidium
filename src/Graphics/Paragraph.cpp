/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/Paragraph.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMetrics.h"
#include "include/core/SkFontMgr.h"
#include "modules/skparagraph/include/TypefaceFontProvider.h"
#include "modules/skunicode/include/SkUnicode.h"
#ifdef __APPLE__
#include "modules/skunicode/include/SkUnicode_apple.h"
#else
#include "modules/skunicode/include/SkUnicode_icu.h"
#endif

#include <stdio.h>

#include "Core/Utils.h"
#include "Graphics/SkiaContext.h"

using namespace skia::textlayout;

namespace Nidium {
namespace Graphics {

// {{{ Fonts
static sk_sp<TypefaceFontProvider> &LoadedFonts()
{
    static sk_sp<TypefaceFontProvider> provider = sk_make_sp<TypefaceFontProvider>();

    return provider;
}

sk_sp<FontCollection> Paragraph::Fonts()
{
    static sk_sp<FontCollection> fonts;

    if (!fonts) {
        fonts = sk_make_sp<FontCollection>();
        /* Asked first : a font loaded by the application replaces one of the system with its name */
        fonts->setAssetFontManager(LoadedFonts());
#ifdef __APPLE__
        /*
            CoreText knows no "sans-serif", the family of a style that names
            none : without a default one, each character would get the font
            the system finds for it alone (the spaces another one than the
            letters)
        */
        fonts->setDefaultFontManager(sk_ref_sp(SkiaContext::GetFontMgr()), "Helvetica Neue");
#elif defined(_WIN32)
        /* DirectWrite knows no generic name either */
        fonts->setDefaultFontManager(sk_ref_sp(SkiaContext::GetFontMgr()), "Segoe UI");
#else
        fonts->setDefaultFontManager(sk_ref_sp(SkiaContext::GetFontMgr()));
#endif
    }

    return fonts;
}

static std::unordered_set<std::string> &LoadedFamilies()
{
    static std::unordered_set<std::string> families;

    return families;
}

bool Paragraph::HasTypeface(const std::string &family)
{
    return LoadedFamilies().count(family) != 0;
}

void Paragraph::RegisterTypeface(sk_sp<SkTypeface> typeface, const char *family)
{
    LoadedFonts()->registerTypeface(std::move(typeface), SkString(family));
    LoadedFamilies().insert(family);
    /* What was found (or not) for this name isn't true anymore */
    Fonts()->clearCaches();
}

void Paragraph::ForgetTypefaces()
{
    if (LoadedFamilies().empty()) {
        return;
    }

    LoadedFamilies().clear();
    LoadedFonts() = sk_make_sp<TypefaceFontProvider>();
    Fonts()->setAssetFontManager(LoadedFonts());
    Fonts()->clearCaches();
}

static sk_sp<SkUnicode> Unicode()
{
#ifdef __APPLE__
    static sk_sp<SkUnicode> unicode = SkUnicodes::Apple::Make();
#else
    static sk_sp<SkUnicode> unicode = SkUnicodes::ICU::Make();

    if (!unicode) {
        /*
            The ICU of the system, which is loaded and not linked (any version of it) :
            every desktop has it, a minimal system may not. Skia would abort at the
            first paragraph, without a word about what is missing.
        */
        fprintf(stderr, "nidium needs the ICU library to lay out text (libicuuc.so) : install the "
                        "libicu package of the system.\n");
        Core::Utils::Exit(1);
    }
#endif

    return unicode;
}

TextStyle Paragraph::DefaultStyle()
{
    TextStyle style;

    style.setFontEdging(SkFont::Edging::kAntiAlias);
    style.setSubpixel(true);
#ifdef __APPLE__
    /* CoreText doesn't hint. For Skia anything else than kNone means bolder glyphs */
    style.setFontHinting(SkFontHinting::kNone);
#else
    style.setFontHinting(SkFontHinting::kSlight);
#endif
    style.setColor(SK_ColorBLACK);
    style.setFontSize(16);

    return style;
}
// }}}

// {{{ Content
void Paragraph::begin(const ParagraphStyle &style, bool wrap)
{
    ParagraphStyle own(style);

    if (!wrap) {
        own.setWordBreaking(WordBreaking::kNone);
    }

    m_Paragraph.reset();
    m_Builder       = ParagraphBuilder::make(own, Fonts(), Unicode());
    m_Length   = 0;
    m_EndsWithBreak = false;
    m_LaidOut  = -1;
    m_Wrap     = wrap;
    m_Rtl           = style.getTextDirection() == TextDirection::kRtl;
    m_Around        = 0;
    m_KeepsWords    = false;
    m_Revision++;
}

void Paragraph::pushStyle(const TextStyle &style)
{
    if (m_Builder) {
        m_Builder->pushStyle(style);
    }
}

void Paragraph::pop()
{
    if (m_Builder) {
        m_Builder->pop();
    }
}

void Paragraph::addText(const char16_t *text, size_t length)
{
    if (m_Builder && length > 0) {
        m_Builder->addText(std::u16string(text, length));
        m_Length += length;
        m_EndsWithBreak = text[length - 1] == u'\n';
    }
}

void Paragraph::addPlaceholder(float width, float height, float baseline, Align align)
{
    if (m_Builder) {
        m_Builder->addPlaceholder(PlaceholderStyle(width, height,
            align == Align::kMiddle ? PlaceholderAlignment::kMiddle
            : align == Align::kTop ? PlaceholderAlignment::kTop
            : align == Align::kBottom ? PlaceholderAlignment::kBottom
            : PlaceholderAlignment::kBaseline,
            TextBaseline::kAlphabetic, baseline));
        /* The object replacement character it's laid out as */
        m_Length++;
        m_EndsWithBreak = false;
    }
}
// }}}

// {{{ Layout
skia::textlayout::Paragraph *Paragraph::get()
{
    if (m_Builder) {
        m_Paragraph = m_Builder->Build();
        m_Builder.reset();
        m_LaidOut = -1;
    }

    if (m_Paragraph && m_LaidOut < 0) {
        this->layout(m_Width);
    }

    return m_Paragraph.get();
}

void Paragraph::layout(float width)
{
    if (m_Builder) {
        m_Paragraph = m_Builder->Build();
        m_Builder.reset();
        m_LaidOut = -1;
    }

    if (!m_Paragraph) {
        return;
    }

    if (!(width >= 0)) {
        width = 0;
    }

    m_Width = width;

    if (width != m_LaidOut) {
        m_Paragraph->layout(width);
        m_LaidOut = width;
        m_Revision++;
    }
}

SkSize Paragraph::measure(float width, Fit fit)
{
    if (!this->hasText()) {
        return SkSize::Make(0, 0);
    }

    if (fit == Fit::kUnbounded || !(width >= 0)) {
        /* On one line (but where the text has line breaks) */
        this->layout(std::numeric_limits<float>::infinity());

        const float natural = std::ceil(m_Paragraph->getMaxIntrinsicWidth());

        this->layout(natural);

        return SkSize::Make(natural, m_Paragraph->getHeight());
    }

    this->layout(width);

    if (fit == Fit::kAtMost) {
        const float natural = std::ceil(m_Paragraph->getMaxIntrinsicWidth());

        if (natural < width) {
            /* Its box is the one of its text : what the lines are aligned in */
            width = natural;
            this->layout(width);
        } else if (const float least = this->minContent(); least > width) {
            width = least;
            this->layout(width);
        }
    }

    return SkSize::Make(width, m_Paragraph->getHeight());
}

float Paragraph::minContent()
{
    if (!m_KeepsWords || !this->hasText()) {
        return 0;
    }

    if (m_Builder || m_LaidOut < 0) {
        /* Any width : it's known once the text is shaped */
        this->layout(std::numeric_limits<float>::infinity());
    }

    return std::ceil(m_Wrap ? m_Paragraph->getMinIntrinsicWidth()
                            : m_Paragraph->getMaxIntrinsicWidth());
}

Paragraph::Spill Paragraph::spill(float width, float height)
{
    Spill spill;

    if (!this->hasText()) {
        return spill;
    }

    this->layout(width);

    /* What the layout rounds isn't text that goes out */
    const float across = m_Paragraph->getLongestLine() - width,
                along  = m_Paragraph->getHeight() - height;

    if (across >= 1) {
        (m_Rtl ? spill.left : spill.right) = across;
    }

    if (along >= 1) {
        spill.bottom = along;
    }

    spill.around = m_Around;

    return spill;
}

float Paragraph::Around(const TextStyle &style)
{
    /* Higher than the letters of nearly any font : the ones of the others are cut */
    static constexpr float kHigh = 1.6;
    /* The accents of the capitals and the emoji, which come from other fonts */
    static constexpr float kUp = 1, kDown = 0.3;

    const float size = style.getFontSize();
    float around     = 0;

    if (style.getHeightOverride() && style.getHeight() < kHigh) {
        const std::vector<sk_sp<SkTypeface>> faces = Fonts()->findTypefaces(
            style.getFontFamilies(), style.getFontStyle());

        if (!faces.empty()) {
            SkFontMetrics metrics;

            SkFont(faces[0], size).getMetrics(&metrics);

            /* Half of what the line has more, or less, than the font is over the letters */
            const float half = (style.getHeight() * size
                                - (metrics.fDescent - metrics.fAscent))
                               / 2;
            const float up = std::max(-metrics.fAscent, kUp * size)
                             - (half - metrics.fAscent);
            const float down = std::max(metrics.fDescent, kDown * size)
                               - (half + metrics.fDescent);

            around = std::max({ up, down, 0.f });
        }
    }

    float shadows = 0;

    for (const TextShadow &shadow : style.getShadows()) {
        shadows = std::max(shadows,
                           std::max(std::fabs(shadow.fOffset.x()),
                                    std::fabs(shadow.fOffset.y()))
                               + static_cast<float>(shadow.fBlurSigma) * 3);
    }

    return around + shadows;
}

void Paragraph::paint(SkCanvas *canvas, float x, float y)
{
    if (skia::textlayout::Paragraph *paragraph = this->get()) {
        paragraph->paint(canvas, x, y);
    }
}

void Paragraph::lines(std::vector<LineMetrics> &lines)
{
    skia::textlayout::Paragraph *paragraph = this->get();

    lines.clear();

    if (!paragraph) {
        return;
    }

    paragraph->getLineMetrics(lines);

    size_t count = lines.size();

    if (m_EndsWithBreak && count >= 2) {
        /*
            Skia gives the empty line that follows the last line break the
            range of the line before, which then has its line break
        */
        lines[count - 1].fStartIndex = m_Length;
        lines[count - 1].fEndIndex   = m_Length;
        lines[count - 2].fEndIndex   = m_Length - 1;
    }
}

bool Paragraph::caret(size_t offset, float *x, float *top, float *height)
{
    skia::textlayout::Paragraph *paragraph = this->get();

    if (!paragraph) {
        return false;
    }

    std::vector<LineMetrics> lines;

    this->lines(lines);

    if (lines.empty()) {
        *x      = 0;
        *top    = 0;
        *height = paragraph->getHeight();

        return true;
    }

    offset = std::min(offset, m_Length);

    /* Its line : the last one that starts at or before it */
    size_t index = 0;

    for (size_t i = 1; i < lines.size() && lines[i].fStartIndex <= offset; i++) {
        index = i;
    }

    const LineMetrics &line = lines[index];

    *top    = line.fBaseline - line.fAscent;
    *height = line.fAscent + line.fDescent;
    *x      = line.fLeft;

    size_t start = 0, end = 0;
    SkRect bounds;
    bool rtl = false;

    if (offset < line.fEndIndex && this->cluster(offset, &start, &end, &bounds, &rtl)) {
        /* Before its character (after it, for an offset inside) : its left, or its right in a right-to-left run */
        *x = (offset <= start) != rtl ? bounds.left() : bounds.right();
    } else if (offset > line.fStartIndex && this->cluster(offset - 1, &start, &end, &bounds, &rtl)) {
        /* At the end of the line : after the character before */
        *x = rtl ? bounds.left() : bounds.right();
    }

    return true;
}

size_t Paragraph::offsetAt(float x, float y)
{
    skia::textlayout::Paragraph *paragraph = this->get();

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
    if (this->cluster(offset, &start, &end, &bounds, &rtl) && offset > start
        && offset < end) {
        offset = (x < bounds.centerX()) != rtl ? start : end;
    }

    return offset;
}

bool Paragraph::cluster(size_t offset, size_t *start, size_t *end, SkRect *bounds, bool *rtl)
{
    skia::textlayout::Paragraph *paragraph = this->get();
    skia::textlayout::Paragraph::GlyphInfo info;

    /* Left as it is for what has no box */
    info.fGraphemeClusterTextRange = TextRange(EMPTY_INDEX, EMPTY_INDEX);

    if (!paragraph || offset >= m_Length || !paragraph->getGlyphInfoAtUTF16Offset(offset, &info)
        || info.fGraphemeClusterTextRange.start == EMPTY_INDEX) {
        return false;
    }

    *start  = info.fGraphemeClusterTextRange.start;
    *end    = info.fGraphemeClusterTextRange.end;
    *bounds = info.fGraphemeLayoutBounds;
    *rtl    = info.fDirection == TextDirection::kRtl;

    return true;
}
// }}}

} // namespace Graphics
} // namespace Nidium
