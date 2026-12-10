/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsparagraph_h__
#define binding_jsparagraph_h__

#include <memory>
#include <optional>

#include "Binding/ClassMapper.h"
#include "Graphics/Paragraph.h"

namespace Nidium {
namespace Binding {

/*
    new TextStyle({ family, size, weight, italic, color, lineHeight,
    letterSpacing, wordSpacing, decoration, decorationColor, decorationStyle,
    decorationThickness, background, shadows, baselineShift }) : the style of
    a run of text. It can't be changed : the same object is given to every
    run that has this style.
*/
class JSTextStyle : public ClassMapper<JSTextStyle>
{
public:
    static JSTextStyle *Constructor(JSContext *cx, JS::CallArgs &args, JS::HandleObject obj);
    static void RegisterObject(JSContext *cx);

    const skia::textlayout::TextStyle &style() const
    {
        return m_Style;
    }

private:
    skia::textlayout::TextStyle m_Style = Graphics::Paragraph::DefaultStyle();
};

/*
    A text made of runs of styled text, laid out in lines :

        const p = new Paragraph();

        p.begin(style, { align: "center" });
        p.text("Some ");
        p.push(bold);
        p.text("text");
        p.pop();

        const height = p.layout(200);

        ctx.drawParagraph(p, 0, 0);

    Offsets are the ones of the text as a string of JavaScript.
*/
class JSParagraph : public ClassMapper<JSParagraph>
{
public:
    static JSParagraph *Constructor(JSContext *cx, JS::CallArgs &args, JS::HandleObject obj);
    static void RegisterObject(JSContext *cx);
    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();

    /* Shared with the canvases that are measured by it */
    const std::shared_ptr<Graphics::Paragraph> &paragraph() const
    {
        return m_Paragraph;
    }

protected:
    NIDIUM_DECL_JSCALL(begin);
    void JS_push(JSTextStyle &style);
    void JS_pop();
    NIDIUM_DECL_JSCALL(text);
    void JS_placeholder(double width, double height, std::optional<double> baseline, std::optional<int32_t> align);
    double JS_layout(double width);
    JSObject *JS_rects(JSContext *cx, uint32_t start, uint32_t end);
    JSObject *JS_placeholders(JSContext *cx);
    JSObject *JS_lines(JSContext *cx);
    JSObject *JS_caret(JSContext *cx, uint32_t offset);
    JSObject *JS_cluster(JSContext *cx, uint32_t offset);
    double JS_offsetAt(double x, double y);

    NIDIUM_DECL_JSGETTER(height);
    NIDIUM_DECL_JSGETTER(longestLine);
    NIDIUM_DECL_JSGETTER(minWidth);
    NIDIUM_DECL_JSGETTER(maxWidth);
    NIDIUM_DECL_JSGETTER(baseline);
    NIDIUM_DECL_JSGETTER(lineCount);
    NIDIUM_DECL_JSGETTER(length);
    NIDIUM_DECL_JSGETTER(truncated);
    NIDIUM_DECL_JSGETTER(revision);

private:
    std::shared_ptr<Graphics::Paragraph> m_Paragraph = std::make_shared<Graphics::Paragraph>();
};

} // namespace Binding
} // namespace Nidium

#endif
