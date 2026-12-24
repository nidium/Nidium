/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_paragraph_h__
#define graphics_paragraph_h__

#include <memory>
#include <string>
#include <vector>

#include "include/core/SkRefCnt.h"
#include "include/core/SkSize.h"
#include "include/core/SkTypeface.h"
#include "modules/skparagraph/include/FontCollection.h"
#include "modules/skparagraph/include/Paragraph.h"
#include "modules/skparagraph/include/ParagraphBuilder.h"
#include "modules/skparagraph/include/ParagraphStyle.h"
#include "modules/skparagraph/include/TextStyle.h"

class SkCanvas;

namespace Nidium {
namespace Graphics {

/*
    A text laid out by the paragraph module of Skia : shaped by HarfBuzz
    (ligatures, kerning, scripts that join their letters), with the fonts of
    the system for what the asked ones don't have (emoji...), right-to-left
    runs, and lines broken where Unicode allows it.

    The text is a list of runs that each have a style, given between begin()
    and the first use of what is laid out. Every offset is a number of
    UTF-16 code units, as in a string of JavaScript.
*/
class Paragraph
{
public:
    /* How a canvas measured by a paragraph is given its width */
    enum class Fit
    {
        /* The width is the one given */
        kExactly,
        /* As wide as the text, at most the width given */
        kAtMost,
        /* As wide as the text */
        kUnbounded
    };

    /* The fonts of the system, then the ones loaded by the application */
    static sk_sp<skia::textlayout::FontCollection> Fonts();
    /* A font loaded by the application, found by its family name before the ones of the system */
    static void RegisterTypeface(sk_sp<SkTypeface> typeface, const char *family);
    /* The application that loaded them ended */
    static void ForgetTypefaces();
    /* A font was loaded with this name (in lower case, as loaded fonts are named) */
    static bool HasTypeface(const std::string &family);
    /* A style that renders glyphs as the 2D context does */
    static skia::textlayout::TextStyle DefaultStyle();

    /*
        Starts a new text, in place of the current one.
        |wrap| : false keeps each paragraph of the text on one line. The
        words longer than a line are broken as |style| says.
    */
    void begin(const skia::textlayout::ParagraphStyle &style, bool wrap);
    void pushStyle(const skia::textlayout::TextStyle &style);
    void pop();
    void addText(const char16_t *text, size_t length);
    /* How a box is placed in its line */
    enum class Align
    {
        /* |baseline| under its top is on the baseline of the text */
        kBaseline,
        kMiddle,
        kTop,
        kBottom
    };

    /* A box in the text */
    void addPlaceholder(float width, float height, float baseline, Align align = Align::kBaseline);

    /* False until begin() was called */
    bool hasText() const
    {
        return m_Builder || m_Paragraph;
    }

    /* The number of UTF-16 code units of the text (1 for each placeholder) */
    size_t length() const
    {
        return m_Length;
    }

    /*
        For a text that is drawn out of its box where it's larger, as in CSS. |around| : how far out of its
        lines it draws (Around()). |keepsWords| : measure() never says less than minContent().
        After begin(), which forgets it.
    */
    void setSpills(float around, bool keepsWords)
    {
        m_Around     = around;
        m_KeepsWords = keepsWords;
    }

    /* How far a text of this style draws out of its line : letters higher than it, shadows */
    static float Around(const skia::textlayout::TextStyle &style);

    /* The narrowest it gets : its longest word, or its longest line when it isn't broken. 0 unless it keepsWords */
    float minContent();

    /* How far the text goes out of a box of this size, on each side */
    struct Spill
    {
        float left = 0, right = 0, bottom = 0;
        float around = 0;
    };

    Spill spill(float width, float height);

    /* Breaks the text in lines for this width. Does nothing when it's already done for it. */
    void layout(float width);
    /* The size a box of this width needs, and the layout for it */
    SkSize measure(float width, Fit fit);
    void paint(SkCanvas *canvas, float x, float y);

    /* What is laid out (layout() is called with the last width if needed), null without text */
    skia::textlayout::Paragraph *get();

    /* Changes each time the lines are computed again : what was read from them has to be read again */
    uint32_t revision() const
    {
        return m_Revision;
    }

    /*
        The lines, with the ranges of text they have (without their line
        break) : the one that is empty after a last line break included
    */
    void lines(std::vector<skia::textlayout::LineMetrics> &lines);

    /* Where the caret is drawn before the character at |offset| */
    bool caret(size_t offset, float *x, float *top, float *height);

    /*
        The character (what a caret doesn't go into : a letter with its
        accents, an emoji made of several) that has the code unit at
        |offset| : its code units and its box. False when there is none.
    */
    bool cluster(size_t offset, size_t *start, size_t *end, SkRect *bounds, bool *rtl);

    /* The place between two characters that is the closest to |x|, |y| : its offset (0 before a layout) */
    size_t offsetAt(float x, float y);

private:
    std::unique_ptr<skia::textlayout::ParagraphBuilder> m_Builder;
    std::unique_ptr<skia::textlayout::Paragraph> m_Paragraph;
    size_t m_Length = 0;
    /* The text ends with a line feed : its last line is empty */
    bool m_EndsWithBreak = false;
    /* The width asked, and the one the text was laid out for (negative : not yet) */
    float m_Width    = 0;
    float m_LaidOut  = -1;
    bool m_Wrap      = true;
    bool m_Rtl          = false;
    float m_Around      = 0;
    bool m_KeepsWords   = false;
    uint32_t m_Revision = 0;
};

} // namespace Graphics
} // namespace Nidium

#endif
