/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSDisplay.h"

#include <js/StableStringChars.h>

#include "Binding/JSBoxStyle.h"
#include "Binding/JSCanvas.h"
#include "Binding/JSOptions.h"
#include "Binding/JSParagraph.h"
#include "Frontend/Context.h"
#include "Graphics/CanvasHandler.h"

using Nidium::Graphics::DisplayNode;
using Nidium::Graphics::DisplayStyle;
using Nidium::Graphics::DisplayTree;
using namespace skia::textlayout;

namespace Nidium {
namespace Binding {

/* The text of a value as UTF-8 */
static bool ToUtf8(JSContext *cx, JS::HandleValue value, std::string *out)
{
    JS::RootedString string(cx, JS::ToString(cx, value));

    if (!string) {
        return false;
    }

    JSAutoByteString bytes(cx, string);

    if (!bytes.ptr()) {
        return false;
    }

    out->assign(bytes.ptr(), bytes.length());

    return true;
}

// {{{ DisplayStyle
/* A layout as setLayout() reads it, kept on a node of Yoga that isn't in a tree */
static bool ReadLayoutOption(JSContext *cx, JS::HandleObject options, const char *name,
                             Graphics::DisplayLayouts *layouts, int item)
{
    JS::RootedValue value(cx);

    if (!GetOption(cx, options, name, &value) || !value.isObject()) {
        return true;
    }

    JS::RootedObject layout(cx, &value.toObject());
    YGNodeRef node = YGNodeNewWithConfig(Graphics::CanvasHandler::StandardLayoutConfig());
    bool fixed = false, clips = false;
    const bool read = JSCanvas::ReadLayout(cx, layout, node, &fixed, &clips);

    layouts->set(item, node, clips);

    return read;
}

JSDisplayStyle *JSDisplayStyle::Constructor(JSContext *cx, JS::CallArgs &args, JS::HandleObject obj)
{
    auto style = std::make_shared<DisplayStyle>();

    if (args.length() > 0 && args[0].isObject()) {
        JS::RootedObject options(cx, &args[0].toObject());
        JS::RootedValue value(cx);

        if (auto display = StringOption(cx, options, "display")) {
            style->display = *display == "flex" ? DisplayStyle::kFlex
                             : *display == "inline" ? DisplayStyle::kInline
                             : *display == "inline-block" ? DisplayStyle::kInlineBlock
                             : *display == "inline-flex" ? DisplayStyle::kInlineFlex
                             : *display == "contents" ? DisplayStyle::kContents : DisplayStyle::kBlock;
        }

        style->outOfFlow = BoolOption(cx, options, "outOfFlow", false);
        /* An inline box is a span unless it says it has something of a box */
        style->plain    = BoolOption(cx, options, "plain", true);
        style->ownsText = BoolOption(cx, options, "ownsText", true);
        style->row      = BoolOption(cx, options, "row", false);
        style->scrollX  = BoolOption(cx, options, "scrollX", false);
        style->scrollY  = BoolOption(cx, options, "scrollY", false);
        style->opacity  = static_cast<float>(NumberOption(cx, options, "opacity").value_or(1));

        /* "layout" is the one of the box wherever it is, the others what it is in a block, in a flex container, in a text */
        static const struct { const char *name; int item; } layouts[] = {
            { "layout", DisplayStyle::kInBlock }, { "block", DisplayStyle::kInBlock },
            { "flex", DisplayStyle::kInFlex }, { "atom", DisplayStyle::kAtom }
        };

        auto made = std::make_shared<Graphics::DisplayLayouts>();

        for (const auto &layout : layouts) {
            if (!ReadLayoutOption(cx, options, layout.name, made.get(), layout.item)) {
                return nullptr;
            }
        }

        style->layouts = std::move(made);

        if (GetOption(cx, options, "box", &value) && value.isObject()) {
            if (JSBoxStyle *box = JSBoxStyle::GetInstance(&value.toObject())) {
                style->box = box->style();
            }
        }

        if (GetOption(cx, options, "text", &value) && value.isObject()) {
            if (JSTextStyle *text = JSTextStyle::GetInstance(&value.toObject())) {
                style->text = text->style();
            }
        }

        style->hidden = BoolOption(cx, options, "hidden", false);

        /* The names TextStyle has for them */
        style->lines.lines = static_cast<uint8_t>(NumberOption(cx, options, "decoration").value_or(0)) & 7;
        style->lines.color = ColorOption(cx, options, "decorationColor").value_or(style->text.getColor());

        if (auto kind = StringOption(cx, options, "decorationStyle")) {
            style->lines.kind = *kind == "double" ? TextDecorationStyle::kDouble
                                : *kind == "dotted" ? TextDecorationStyle::kDotted
                                : *kind == "dashed" ? TextDecorationStyle::kDashed
                                : *kind == "wavy" ? TextDecorationStyle::kWavy : TextDecorationStyle::kSolid;
        }

        style->background = ColorOption(cx, options, "background").value_or(0);
        style->shift      = static_cast<float>(NumberOption(cx, options, "baselineShift").value_or(0));

        /* What Paragraph.begin() takes */
        if (auto align = StringOption(cx, options, "align")) {
            style->align = *align == "right" ? TextAlign::kRight
                           : *align == "center" ? TextAlign::kCenter
                           : *align == "justify" ? TextAlign::kJustify
                           : *align == "end" ? TextAlign::kEnd
                           : *align == "start" ? TextAlign::kStart : TextAlign::kLeft;
        }

        style->rtl  = BoolOption(cx, options, "rtl", false);
        style->wrap = BoolOption(cx, options, "wrap", true);

        if (auto lines = NumberOption(cx, options, "maxLines"); lines && *lines >= 1) {
            style->maxLines = static_cast<uint32_t>(*lines);
        }

        style->collapse = BoolOption(cx, options, "collapse", true);
        style->newlines = BoolOption(cx, options, "newlines", false);
        style->nowrap   = BoolOption(cx, options, "nowrap", false);

        if (auto transform = StringOption(cx, options, "transform")) {
            style->transform = *transform == "uppercase" ? DisplayStyle::kUppercase
                               : *transform == "lowercase" ? DisplayStyle::kLowercase
                               : *transform == "capitalize" ? DisplayStyle::kCapitalize : DisplayStyle::kNoTransform;
        }

        style->atomTop    = static_cast<float>(NumberOption(cx, options, "atomTop").value_or(0));
        style->atomWidth  = static_cast<float>(NumberOption(cx, options, "atomWidth").value_or(0));
        style->atomHeight = static_cast<float>(NumberOption(cx, options, "atomHeight").value_or(0));

        switch (static_cast<int>(NumberOption(cx, options, "atomAlign").value_or(0))) {
            case 1: style->atomAlign = Graphics::Paragraph::Align::kMiddle; break;
            case 2: style->atomAlign = Graphics::Paragraph::Align::kTop; break;
            case 3: style->atomAlign = Graphics::Paragraph::Align::kBottom; break;
            default: break;
        }

        /* A getter that threw is a member that isn't given */
        JS_ClearPendingException(cx);
    }

    JSDisplayStyle *self = new JSDisplayStyle();

    self->m_Style = std::move(style);

    return self;
}
// }}}

// {{{ DisplayNode
JSDisplayNode *JSDisplayNode::Constructor(JSContext *cx, JS::CallArgs &args, JS::HandleObject obj)
{
    /* (text, data) : a string makes a text, nothing an element */
    JSDisplayNode *node = nullptr;

    if (args.get(0).isString()) {
        JS::RootedString str(cx, args[0].toString());
        JS::AutoStableStringChars chars(cx);

        if (!chars.initTwoByte(cx, str)) {
            return nullptr;
        }

        node = new JSDisplayNode(DisplayNode::kText);
        node->m_Node.setText(std::u16string(chars.twoByteChars(), chars.length()));
    } else {
        node = new JSDisplayNode(DisplayNode::kElement);
    }

    node->m_Data = args.get(1);

    return node;
}

JSObject *JSDisplayNode::ObjectOf(const DisplayNode *node)
{
    JSDisplayNode *native = node ? static_cast<JSDisplayNode *>(node->m_UserData) : nullptr;

    return native ? native->getJSObject() : nullptr;
}

void JSDisplayNode::jsTrace(class JSTracer *trc)
{
    auto trace = [trc](DisplayNode *node) {
        JSDisplayNode *native = node ? static_cast<JSDisplayNode *>(node->m_UserData) : nullptr;

        if (native && native->m_Instance) {
            JS::TraceEdge(trc, &native->m_Instance.heap(), "DisplayNode");
        }
    };

    JS::TraceEdge(trc, &m_Data, "DisplayNode data");

    if (m_Tree) {
        JS::TraceEdge(trc, &m_Tree, "DisplayNode tree");
    }

    if (m_Canvas) {
        JS::TraceEdge(trc, &m_Canvas, "DisplayNode canvas");
    }

    /* What it's in, and what it has : the tree is one thing for the GC */
    trace(m_Node.parent());

    for (DisplayNode *child = m_Node.first(); child; child = child->next()) {
        trace(child);
    }
}

bool JSDisplayNode::JS_insertBefore(JSContext *cx, JS::CallArgs &args)
{
    JSDisplayNode *child = args.get(0).isObject() ? JSDisplayNode::GetInstance(&args[0].toObject()) : nullptr;
    JSDisplayNode *ref   = args.get(1).isObject() ? JSDisplayNode::GetInstance(&args[1].toObject()) : nullptr;

    if (!child || (!ref && !args.get(1).isNullOrUndefined())) {
        JS_ReportErrorUTF8(cx, "DisplayNode: a DisplayNode is expected");
        return false;
    }

    if (!m_Node.insertBefore(&child->m_Node, ref ? &ref->m_Node : nullptr)) {
        JS_ReportErrorUTF8(cx, "DisplayNode: the node can't be put there");
        return false;
    }

    args.rval().set(args[0]);

    return true;
}

bool JSDisplayNode::JS_appendChild(JSContext *cx, JS::CallArgs &args)
{
    JSDisplayNode *child = args.get(0).isObject() ? JSDisplayNode::GetInstance(&args[0].toObject()) : nullptr;

    if (!child) {
        JS_ReportErrorUTF8(cx, "DisplayNode: a DisplayNode is expected");
        return false;
    }

    if (!m_Node.insertBefore(&child->m_Node, nullptr)) {
        JS_ReportErrorUTF8(cx, "DisplayNode: the node can't be put there");
        return false;
    }

    args.rval().set(args[0]);

    return true;
}

bool JSDisplayNode::JS_remove(JSContext *cx, JS::CallArgs &args)
{
    m_Node.remove();

    return true;
}

/* setStyle(style) : null for an element that isn't displayed, nor what it has */
bool JSDisplayNode::JS_setStyle(JSContext *cx, JS::CallArgs &args)
{
    JSDisplayStyle *style = args.get(0).isObject() ? JSDisplayStyle::GetInstance(&args[0].toObject()) : nullptr;

    if (!style && !args.get(0).isNullOrUndefined()) {
        JS_ReportErrorUTF8(cx, "DisplayNode: a DisplayStyle is expected");
        return false;
    }

    m_Node.setStyle(style ? style->style() : nullptr);

    return true;
}

/* { left, top, width, height } in the window, from the last frame : null for what isn't displayed */
bool JSDisplayNode::JS_getBounds(JSContext *cx, JS::CallArgs &args)
{
    float left, top, width, height;

    if (!m_Node.bounds(&left, &top, &width, &height)) {
        args.rval().setNull();
        return true;
    }

    JS::RootedObject out(cx, JS_NewPlainObject(cx));

    if (!out) {
        return false;
    }

    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "left", left);
    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "top", top);
    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "width", width);
    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "height", height);

    args.rval().setObject(*out);

    return true;
}

/* The texts of a box as they were laid out : see DisplayNode::runs() */
bool JSDisplayNode::JS_getRuns(JSContext *cx, JS::CallArgs &args)
{
    const std::vector<Graphics::DisplayNode::RunInfo> runs = m_Node.runs();
    JS::RootedObject list(cx, JS::NewArrayObject(cx, runs.size()));

    if (!list) {
        return false;
    }

    for (size_t i = 0; i < runs.size(); i++) {
        const Graphics::DisplayNode::RunInfo &run = runs[i];
        JS::RootedObject out(cx, JS_NewPlainObject(cx));
        JS::RootedObject places(cx, JS::NewArrayObject(cx, run.placeholders.size()));

        if (!out || !places) {
            return false;
        }

        for (size_t j = 0; j < run.placeholders.size(); j++) {
            if (!JS_DefineElement(cx, places, j, static_cast<double>(run.placeholders[j]), JSPROP_ENUMERATE)) {
                return false;
            }
        }

        NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "left", run.left);
        NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "top", run.top);
        NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "width", run.width);
        NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "height", run.height);
        NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "textLeft", run.textLeft);
        NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "textTop", run.textTop);
        NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "textHeight", run.textHeight);
        NIDIUM_JSOBJ_SET_PROP_INT(out, "lineCount", static_cast<int32_t>(run.lines));

        if (!JS_DefineProperty(cx, out, "truncated", run.truncated ? JS::TrueHandleValue : JS::FalseHandleValue,
                               JSPROP_ENUMERATE)) {
            return false;
        }

        if (!JS_DefineProperty(cx, out, "placeholders", places, JSPROP_ENUMERATE)
            || !JS_DefineElement(cx, list, i, out, JSPROP_ENUMERATE)) {
            return false;
        }
    }

    args.rval().setObject(*list);

    return true;
}

// {{{ An element its tree styles
/* setAttribute(name, value) : null for an attribute the element doesn't have anymore */
bool JSDisplayNode::JS_setAttribute(JSContext *cx, JS::CallArgs &args)
{
    std::string name, value;

    if (!ToUtf8(cx, args.get(0), &name)) {
        return false;
    }

    if (args.get(1).isNullOrUndefined()) {
        m_Node.setAttribute(name, nullptr);
    } else if (ToUtf8(cx, args[1], &value)) {
        m_Node.setAttribute(name, &value);
    } else {
        return false;
    }

    return true;
}

/* setState(name, on) : a state a pseudo-class asks for ("hover", "focus", "checked", "disabled"...) */
bool JSDisplayNode::JS_setState(JSContext *cx, JS::CallArgs &args)
{
    std::string name;

    if (!ToUtf8(cx, args.get(0), &name)) {
        return false;
    }

    m_Node.setState(name, JS::ToBoolean(args.get(1)));

    return true;
}

/*
    computed(property, pseudo, displayed) : its computed value as CSS writes it, "" when the element isn't
    styled. |pseudo| : the one of a pseudo-element of the element ("before"). |displayed| : with its colors
    as sRGB ones ("rgb()", "rgba()"), whatever the space they were written in : what paints reads.
*/
bool JSDisplayNode::JS_computed(JSContext *cx, JS::CallArgs &args)
{
    std::string name, pseudo;

    if (!ToUtf8(cx, args.get(0), &name) || (!args.get(1).isNullOrUndefined() && !ToUtf8(cx, args[1], &pseudo))) {
        return false;
    }

    const std::string value = m_Node.computed(name, pseudo, JS::ToBoolean(args.get(2)));
    JSString *str           = JSUtils::NewStringWithEncoding(cx, value.data(), value.length(), "utf8");

    if (!str) {
        return false;
    }

    args.rval().setString(str);

    return true;
}

/* A selector that isn't one */
static bool NotASelector(JSContext *cx, const std::string &selector)
{
    JS_ReportErrorUTF8(cx, "DisplayNode: '%s' is not a valid selector", selector.c_str());

    return false;
}

/* matches(selector) : for an element its tree styles, false otherwise */
bool JSDisplayNode::JS_matches(JSContext *cx, JS::CallArgs &args)
{
    std::string selector;

    if (!ToUtf8(cx, args.get(0), &selector)) {
        return false;
    }

    const int result = m_Node.matches(selector);

    if (result < 0) {
        return NotASelector(cx, selector);
    }

    args.rval().setBoolean(result == 1);

    return true;
}

/* closest(selector) : the element itself or the closest of its parents that matches, null for none */
bool JSDisplayNode::JS_closest(JSContext *cx, JS::CallArgs &args)
{
    std::string selector;
    DisplayNode *found = nullptr;

    if (!ToUtf8(cx, args.get(0), &selector)) {
        return false;
    }

    if (m_Node.closest(selector, &found) < 0) {
        return NotASelector(cx, selector);
    }

    args.rval().setObjectOrNull(ObjectOf(found));

    return true;
}

/* querySelector(selector) : the first element under this one that matches, in the order of the tree */
bool JSDisplayNode::JS_querySelector(JSContext *cx, JS::CallArgs &args)
{
    std::string selector;
    std::vector<DisplayNode *> found;

    if (!ToUtf8(cx, args.get(0), &selector)) {
        return false;
    }

    if (m_Node.query(selector, false, &found) < 0) {
        return NotASelector(cx, selector);
    }

    args.rval().setObjectOrNull(found.empty() ? nullptr : ObjectOf(found[0]));

    return true;
}

/* querySelectorAll(selector) : all of them, an array */
bool JSDisplayNode::JS_querySelectorAll(JSContext *cx, JS::CallArgs &args)
{
    std::string selector;
    std::vector<DisplayNode *> found;

    if (!ToUtf8(cx, args.get(0), &selector)) {
        return false;
    }

    if (m_Node.query(selector, true, &found) < 0) {
        return NotASelector(cx, selector);
    }

    JS::RootedValueVector list(cx);

    for (DisplayNode *node : found) {
        if (JSObject *object = ObjectOf(node)) {
            if (!list.append(JS::ObjectValue(*object))) {
                return false;
            }
        }
    }

    JSObject *array = JS::NewArrayObject(cx, list);

    if (!array) {
        return false;
    }

    args.rval().setObject(*array);

    return true;
}

/* What is given to the style engine isn't kept here : these are only set */
#define DISPLAYNODE_TOLD(name, call)                                            \
    bool JSDisplayNode::JSGetter_##name(JSContext *cx, JS::MutableHandleValue vp) \
    {                                                                           \
        vp.setUndefined();                                                      \
                                                                                \
        return true;                                                            \
    }                                                                           \
                                                                                \
    bool JSDisplayNode::JSSetter_##name(JSContext *cx, JS::MutableHandleValue vp) \
    {                                                                           \
        std::string value;                                                      \
                                                                                \
        if (!vp.isNullOrUndefined() && !ToUtf8(cx, vp, &value)) {               \
            return false;                                                       \
        }                                                                       \
                                                                                \
        call;                                                                   \
                                                                                \
        return true;                                                            \
    }

DISPLAYNODE_TOLD(id, m_Node.setId(value))
DISPLAYNODE_TOLD(className, m_Node.setClasses(value))
DISPLAYNODE_TOLD(namespace, m_Node.setNamespace(value))
/* What the element declares itself : its "style" attribute */
DISPLAYNODE_TOLD(styleText, m_Node.setAttribute("style", vp.isNullOrUndefined() ? nullptr : &value))
#undef DISPLAYNODE_TOLD

bool JSDisplayNode::JSGetter_leaf(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setUndefined();

    return true;
}

/* An element that isn't made of what it has : its children aren't displayed */
bool JSDisplayNode::JSSetter_leaf(JSContext *cx, JS::MutableHandleValue vp)
{
    m_Node.setLeaf(JS::ToBoolean(vp));

    return true;
}

bool JSDisplayNode::JSGetter_noBackground(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setUndefined();

    return true;
}

/* Its background isn't painted : the window has it */
bool JSDisplayNode::JSSetter_noBackground(JSContext *cx, JS::MutableHandleValue vp)
{
    m_Node.setNoBackground(JS::ToBoolean(vp));

    return true;
}

/*
    setCanvas(canvas) : this canvas is the box of the element, in place of the one the tree makes and
    paints : what the element shows is drawn by a script (the layers of a background, an image, a field,
    any context). null : the tree makes its box again.
*/
bool JSDisplayNode::JS_setCanvas(JSContext *cx, JS::CallArgs &args)
{
    JSCanvas *canvas = args.get(0).isObject() ? JSCanvas::GetInstance(&args[0].toObject()) : nullptr;

    if (!canvas && !args.get(0).isNullOrUndefined()) {
        JS_ReportErrorUTF8(cx, "DisplayNode: a Canvas is expected");
        return false;
    }

    m_Canvas = canvas ? &args[0].toObject() : nullptr;
    m_Node.setCanvas(canvas ? canvas->getHandler() : nullptr);

    return true;
}

/*
    setIntrinsicSize(width, height, keepsRatio) : the size of what a replaced element shows (an image, a
    control), for the sides its style doesn't size. Without arguments : it has none anymore.
*/
bool JSDisplayNode::JS_setIntrinsicSize(JSContext *cx, JS::CallArgs &args)
{
    double width = 0, height = 0;

    if (args.length() < 2) {
        m_Node.clearIntrinsicSize();
        return true;
    }

    if (!JS::ToNumber(cx, args[0], &width) || !JS::ToNumber(cx, args[1], &height)) {
        return false;
    }

    m_Node.setIntrinsicSize(std::isfinite(width) ? width : 0, std::isfinite(height) ? height : 0,
                            JS::ToBoolean(args.get(2)));

    return true;
}

/* placeAtom() : an element in a text whose canvas was given another layout gets back the place its text has for it */
bool JSDisplayNode::JS_placeAtom(JSContext *cx, JS::CallArgs &args)
{
    m_Node.placeAtom();

    return true;
}

/* A number that changes each time the element is given another style */
bool JSDisplayNode::JSGetter_styleSerial(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setNumber(m_Node.styleSerial());

    return true;
}

/* What its box is in its parent : 0 a child of a block, 1 a box in a text, 2 an item of a flex container, -1 nothing */
bool JSDisplayNode::JSGetter_itemOf(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setInt32(m_Node.itemOf());

    return true;
}

/* True when the style of the element has something the tree doesn't do : the layers of a background, scrolling */
bool JSDisplayNode::JSGetter_needsScript(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_Node.style() && m_Node.style()->script);

    return true;
}

bool JSDisplayNode::JSGetter_isStyled(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_Node.isStyled());

    return true;
}
// }}}

bool JSDisplayNode::JSGetter_text(JSContext *cx, JS::MutableHandleValue vp)
{
    if (m_Node.kind() != DisplayNode::kText) {
        vp.setNull();
        return true;
    }

    JSString *str = JS_NewUCStringCopyN(cx, m_Node.text().data(), m_Node.text().size());

    if (!str) {
        return false;
    }

    vp.setString(str);

    return true;
}

bool JSDisplayNode::JSSetter_text(JSContext *cx, JS::MutableHandleValue vp)
{
    JS::RootedString str(cx, JS::ToString(cx, vp));
    JS::AutoStableStringChars chars(cx);

    if (!str || !chars.initTwoByte(cx, str)) {
        return false;
    }

    m_Node.setText(std::u16string(chars.twoByteChars(), chars.length()));

    return true;
}

bool JSDisplayNode::JSGetter_data(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.set(m_Data);

    return true;
}

bool JSDisplayNode::JSSetter_data(JSContext *cx, JS::MutableHandleValue vp)
{
    m_Data = vp;

    return true;
}

bool JSDisplayNode::JSGetter_lineBreak(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_Node.isLineBreak());

    return true;
}

bool JSDisplayNode::JSSetter_lineBreak(JSContext *cx, JS::MutableHandleValue vp)
{
    m_Node.setLineBreak(JS::ToBoolean(vp));

    return true;
}

#define DISPLAYNODE_LINK(name, expression)                                      \
    bool JSDisplayNode::JSGetter_##name(JSContext *cx, JS::MutableHandleValue vp) \
    {                                                                           \
        vp.setObjectOrNull(ObjectOf(expression));                               \
                                                                                \
        return true;                                                            \
    }

DISPLAYNODE_LINK(parent, m_Node.parent())
DISPLAYNODE_LINK(firstChild, m_Node.first())
DISPLAYNODE_LINK(lastChild, m_Node.last())
DISPLAYNODE_LINK(previousSibling, m_Node.previous())
DISPLAYNODE_LINK(nextSibling, m_Node.next())
#undef DISPLAYNODE_LINK

bool JSDisplayNode::JSGetter_isText(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_Node.kind() == DisplayNode::kText);

    return true;
}

/* A part of the text of the box it's in : it has no canvas */
bool JSDisplayNode::JSGetter_isSpan(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_Node.isSpan());

    return true;
}

bool JSDisplayNode::JSGetter_hasCanvas(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_Node.canvas() != nullptr);

    return true;
}

JSFunctionSpec *JSDisplayNode::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSDisplayNode, appendChild, 1),
        CLASSMAPPER_FN(JSDisplayNode, insertBefore, 1),
        CLASSMAPPER_FN(JSDisplayNode, remove, 0),
        CLASSMAPPER_FN(JSDisplayNode, setStyle, 1),
        CLASSMAPPER_FN(JSDisplayNode, getBounds, 0),
        CLASSMAPPER_FN(JSDisplayNode, getRuns, 0),
        CLASSMAPPER_FN(JSDisplayNode, setAttribute, 2),
        CLASSMAPPER_FN(JSDisplayNode, setState, 2),
        CLASSMAPPER_FN(JSDisplayNode, computed, 1),
        CLASSMAPPER_FN(JSDisplayNode, matches, 1),
        CLASSMAPPER_FN(JSDisplayNode, closest, 1),
        CLASSMAPPER_FN(JSDisplayNode, querySelector, 1),
        CLASSMAPPER_FN(JSDisplayNode, querySelectorAll, 1),
        CLASSMAPPER_FN(JSDisplayNode, setCanvas, 1),
        CLASSMAPPER_FN(JSDisplayNode, setIntrinsicSize, 0),
        CLASSMAPPER_FN(JSDisplayNode, placeAtom, 0),
        JS_FS_END
    };

    return funcs;
}

JSPropertySpec *JSDisplayNode::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_GS(JSDisplayNode, text),
        CLASSMAPPER_PROP_GS(JSDisplayNode, data),
        CLASSMAPPER_PROP_GS(JSDisplayNode, lineBreak),
        CLASSMAPPER_PROP_G(JSDisplayNode, parent),
        CLASSMAPPER_PROP_G(JSDisplayNode, firstChild),
        CLASSMAPPER_PROP_G(JSDisplayNode, lastChild),
        CLASSMAPPER_PROP_G(JSDisplayNode, previousSibling),
        CLASSMAPPER_PROP_G(JSDisplayNode, nextSibling),
        CLASSMAPPER_PROP_G(JSDisplayNode, isText),
        CLASSMAPPER_PROP_G(JSDisplayNode, isSpan),
        CLASSMAPPER_PROP_G(JSDisplayNode, hasCanvas),
        CLASSMAPPER_PROP_G(JSDisplayNode, isStyled),
        CLASSMAPPER_PROP_G(JSDisplayNode, styleSerial),
        CLASSMAPPER_PROP_G(JSDisplayNode, itemOf),
        CLASSMAPPER_PROP_G(JSDisplayNode, needsScript),
        CLASSMAPPER_PROP_GS(JSDisplayNode, id),
        CLASSMAPPER_PROP_GS(JSDisplayNode, className),
        CLASSMAPPER_PROP_GS(JSDisplayNode, namespace),
        CLASSMAPPER_PROP_GS(JSDisplayNode, styleText),
        CLASSMAPPER_PROP_GS(JSDisplayNode, leaf),
        CLASSMAPPER_PROP_GS(JSDisplayNode, noBackground),
        JS_PS_END
    };

    return props;
}
// }}}

// {{{ DisplayTree
JSDisplayTree *JSDisplayTree::Constructor(JSContext *cx, JS::CallArgs &args, JS::HandleObject obj)
{
    JSCanvas *canvas = args.get(0).isObject() ? JSCanvas::GetInstance(&args[0].toObject()) : nullptr;
    Graphics::CanvasHandler *host = canvas ? canvas->getHandler() : nullptr;

    if (!host) {
        JS_ReportErrorUTF8(cx, "DisplayTree: a Canvas is expected");
        return nullptr;
    }

    if (host->getDisplayTree()) {
        JS_ReportErrorUTF8(cx, "DisplayTree: the canvas already has a tree");
        return nullptr;
    }

    JS::RootedObject canvasObj(cx, &args[0].toObject());
    JSDisplayNode *root = new JSDisplayNode(DisplayNode::kElement);
    JS::RootedObject rootObj(cx, JSDisplayNode::CreateObject(cx, root));

    if (!rootObj) {
        return nullptr;
    }

    JSDisplayTree *self = new JSDisplayTree();

    self->m_Root   = rootObj;
    self->m_Canvas = canvasObj;
    self->m_Tree   = std::make_unique<DisplayTree>(host, &root->m_Node, Frontend::Context::GetObject<Frontend::Context>(cx));
    /* The root keeps the tree, and so does the canvas : it shows what the tree makes */
    root->m_Tree = obj;

    JS::RootedValue tree(cx, JS::ObjectValue(*obj));

    if (!JS_DefineProperty(cx, canvasObj, "displayTree", tree, JSPROP_READONLY | JSPROP_PERMANENT)) {
        return nullptr;
    }

    return self;
}

void JSDisplayTree::jsTrace(class JSTracer *trc)
{
    if (m_Root) {
        JS::TraceEdge(trc, &m_Root, "DisplayTree root");
    }

    if (m_Canvas) {
        JS::TraceEdge(trc, &m_Canvas, "DisplayTree canvas");
    }
}

/* flush() : what changed is looked at now, not at the next frame. False when nothing had. */
bool JSDisplayTree::JS_flush(JSContext *cx, JS::CallArgs &args)
{
    args.rval().setBoolean(m_Tree->flush());

    return true;
}

/* nodeAt(x, y) : the node that displays what is at this point of the window, as it was at the last frame */
bool JSDisplayTree::JS_nodeAt(JSContext *cx, JS::CallArgs &args)
{
    double x = 0, y = 0;

    if (!JS::ToNumber(cx, args.get(0), &x) || !JS::ToNumber(cx, args.get(1), &y)) {
        return false;
    }

    args.rval().setObjectOrNull(JSDisplayNode::ObjectOf(m_Tree->nodeAt(x, y)));

    return true;
}

/*
    addSheet(css, options) : the tree styles the elements it makes with it. Gives the number of the sheet,
    for removeSheet() and |before|. |options| : true for a sheet of the user agent, or
    { userAgent, url, media, before, importer } : where the sheet comes from (its @import and its url() are
    relative to it), the media queries it's for, the sheet it goes before (after the others without), and a
    function that gives the text of what it imports, from its URL (null for what can't be read).
*/
bool JSDisplayTree::JS_addSheet(JSContext *cx, JS::CallArgs &args)
{
    std::string css;
    Graphics::DisplayTree::Sheet sheet;
    JS::RootedValue importer(cx);
    bool failed = false;

    if (!ToUtf8(cx, args.get(0), &css)) {
        return false;
    }

    if (args.get(1).isObject()) {
        JS::RootedObject options(cx, &args[1].toObject());
        JS::RootedValue value(cx);

        if (!JS_GetProperty(cx, options, "userAgent", &value)) {
            return false;
        }

        sheet.userAgent = JS::ToBoolean(value);

        if (!JS_GetProperty(cx, options, "url", &value) || (!value.isNullOrUndefined() && !ToUtf8(cx, value, &sheet.url))) {
            return false;
        }

        if (!JS_GetProperty(cx, options, "media", &value)
            || (!value.isNullOrUndefined() && !ToUtf8(cx, value, &sheet.media))) {
            return false;
        }

        if (!JS_GetProperty(cx, options, "before", &value) || !JS::ToUint32(cx, value, &sheet.before)
            || !JS_GetProperty(cx, options, "importer", &importer)) {
            return false;
        }
    } else {
        sheet.userAgent = JS::ToBoolean(args.get(1));
    }

    if (importer.isObject() && JS::IsCallable(&importer.toObject())) {
        sheet.importer = [&](const std::string &url, std::string *text) {
            JS::RootedValue rval(cx);
            JS::RootedValueArray<1> params(cx);
            JSString *str = failed ? nullptr : JSUtils::NewStringWithEncoding(cx, url.data(), url.length(), "utf8");

            if (!str) {
                failed = true;
                return false;
            }

            params[0].setString(str);

            /*
                An exception is the one of addSheet() : the sheets after it aren't asked. Not
                JSUtils::CallFunctionValue() : this is JS that called a native that calls back, and such
                a call made from a job of a promise would report the exception instead of leaving it.
            */
            if (!JS_CallFunctionValue(cx, nullptr, importer, params, &rval) || (rval.isString() && !ToUtf8(cx, rval, text))) {
                failed = true;
                return false;
            }

            return rval.isString();
        };
    }

    const uint32_t number = m_Tree->addSheet(css, sheet);

    if (failed) {
        return false;
    }

    if (!number) {
        JS_ReportErrorUTF8(cx, "DisplayTree: no style engine");
        return false;
    }

    args.rval().setNumber(number);

    return true;
}

/* removeSheet(number) : a sheet addSheet() gave this number isn't applied anymore */
bool JSDisplayTree::JS_removeSheet(JSContext *cx, JS::CallArgs &args)
{
    uint32_t number;

    if (!JS::ToUint32(cx, args.get(0), &number)) {
        return false;
    }

    m_Tree->removeSheet(number);

    return true;
}

/* matchMedia(queries) : whether media queries are true of the window now */
bool JSDisplayTree::JS_matchMedia(JSContext *cx, JS::CallArgs &args)
{
    std::string query;

    if (!ToUtf8(cx, args.get(0), &query)) {
        return false;
    }

    args.rval().setBoolean(m_Tree->mediaMatches(query));

    return true;
}

/* DisplayTree.supports(condition) : whether a condition of @supports is true ("(display: grid)", "display: grid") */
bool JSDisplayTree::JSStatic_supports(JSContext *cx, JS::CallArgs &args)
{
    std::string condition;

    if (!ToUtf8(cx, args.get(0), &condition)) {
        return false;
    }

    args.rval().setBoolean(Graphics::DisplayTree::Supports(condition));

    return true;
}

/*
    DisplayTree.declared(declarations, property) : the value of a property in declarations, as CSS writes
    it : "margin-top" in "margin: 1px 2px" is "1px". "" when they don't say.
*/
bool JSDisplayTree::JSStatic_declared(JSContext *cx, JS::CallArgs &args)
{
    std::string declarations, property;

    if (!ToUtf8(cx, args.get(0), &declarations) || !ToUtf8(cx, args.get(1), &property)) {
        return false;
    }

    const std::string value = Graphics::DisplayTree::Declared(declarations, property);
    JSString *str           = JSUtils::NewStringWithEncoding(cx, value.data(), value.length(), "utf8");

    if (!str) {
        return false;
    }

    args.rval().setString(str);

    return true;
}

/* DisplayTree.longhands() : the names of the longhands of CSS, sorted */
bool JSDisplayTree::JSStatic_longhands(JSContext *cx, JS::CallArgs &args)
{
    const std::string names = Graphics::DisplayTree::Longhands();
    JS::RootedValueVector list(cx);
    size_t at = 0;

    while (at < names.length()) {
        size_t end = names.find('\n', at);

        if (end == std::string::npos) {
            end = names.length();
        }

        JSString *str = JSUtils::NewStringWithEncoding(cx, names.data() + at, end - at, "utf8");

        if (!str || !list.append(JS::StringValue(str))) {
            return false;
        }

        at = end + 1;
    }

    JSObject *array = JS::NewArrayObject(cx, list);

    if (!array) {
        return false;
    }

    args.rval().setObject(*array);

    return true;
}

/* The sheets that aren't the ones of the user agent are forgotten */
bool JSDisplayTree::JS_clearSheets(JSContext *cx, JS::CallArgs &args)
{
    m_Tree->clearSheets();

    return true;
}

/* createElement(name, data) : an element the tree styles, from its sheets, its name and what it's told of it */
bool JSDisplayTree::JS_createElement(JSContext *cx, JS::CallArgs &args)
{
    std::string name;

    if (!ToUtf8(cx, args.get(0), &name)) {
        return false;
    }

    JSDisplayNode *node = new JSDisplayNode(DisplayNode::kElement);
    JS::RootedObject object(cx, JSDisplayNode::CreateObject(cx, node));

    if (!object) {
        return false;
    }

    /* Once the node has its object : what it refers to isn't traced before, and making the object can move it */
    node->m_Data = args.get(1);

    if (!m_Tree->adopt(&node->m_Node, name)) {
        JS_ReportErrorUTF8(cx, "DisplayTree: no style engine");
        return false;
    }

    /* Its namespace, when it has one : an element has none otherwise, and its name is the one that was given */
    if (args.get(2).isString()) {
        std::string ns;

        if (!ToUtf8(cx, args.get(2), &ns)) {
            return false;
        }

        if (!ns.empty()) {
            node->m_Node.setNamespace(ns);
        }
    }

    args.rval().setObject(*object);

    return true;
}

/* createText(text, data) : the same as new DisplayNode(text, data) */
bool JSDisplayTree::JS_createText(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedString str(cx, JS::ToString(cx, args.get(0)));
    JS::AutoStableStringChars chars(cx);

    if (!str || !chars.initTwoByte(cx, str)) {
        return false;
    }

    JSDisplayNode *node = new JSDisplayNode(DisplayNode::kText);

    node->m_Node.setText(std::u16string(chars.twoByteChars(), chars.length()));

    JS::RootedObject object(cx, JSDisplayNode::CreateObject(cx, node));

    if (!object) {
        return false;
    }

    node->m_Data = args.get(1);

    args.rval().setObject(*object);

    return true;
}

/*
    takeChanged() : the elements whose box isn't all the tree's (a canvas of their own, or a style that
    asks for one : needsScript) and whose style, or what they are in their parent, changed since the last call
*/
bool JSDisplayTree::JS_takeChanged(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedValueVector nodes(cx);

    for (DisplayNode *node : m_Tree->takeChanged()) {
        if (JSObject *object = JSDisplayNode::ObjectOf(node)) {
            if (!nodes.append(JS::ObjectValue(*object))) {
                return false;
            }
        }
    }

    JSObject *list = JS::NewArrayObject(cx, nodes);

    if (!list) {
        return false;
    }

    args.rval().setObject(*list);

    return true;
}

bool JSDisplayTree::JSGetter_root(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setObjectOrNull(m_Root);

    return true;
}

bool JSDisplayTree::JSGetter_paragraphsBuilt(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setNumber(static_cast<double>(m_Tree->paragraphsBuilt()));

    return true;
}

JSFunctionSpec *JSDisplayTree::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSDisplayTree, flush, 0),
        CLASSMAPPER_FN(JSDisplayTree, nodeAt, 2),
        CLASSMAPPER_FN(JSDisplayTree, takeChanged, 0),
        CLASSMAPPER_FN(JSDisplayTree, addSheet, 1),
        CLASSMAPPER_FN(JSDisplayTree, removeSheet, 1),
        CLASSMAPPER_FN(JSDisplayTree, clearSheets, 0),
        CLASSMAPPER_FN(JSDisplayTree, matchMedia, 1),
        CLASSMAPPER_FN(JSDisplayTree, createElement, 1),
        CLASSMAPPER_FN(JSDisplayTree, createText, 1),
        JS_FS_END
    };

    return funcs;
}

JSFunctionSpec *JSDisplayTree::ListStaticMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN_STATIC(JSDisplayTree, supports, 1),
        CLASSMAPPER_FN_STATIC(JSDisplayTree, declared, 2),
        CLASSMAPPER_FN_STATIC(JSDisplayTree, longhands, 0),
        JS_FS_END
    };

    return funcs;
}

JSPropertySpec *JSDisplayTree::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_G(JSDisplayTree, root),
        CLASSMAPPER_PROP_G(JSDisplayTree, paragraphsBuilt),
        JS_PS_END
    };

    return props;
}

void JSDisplayTree::RegisterAllObjects(JSContext *cx)
{
    JSDisplayStyle::ExposeClass(cx, "DisplayStyle");
    JSDisplayNode::ExposeClass(cx, "DisplayNode", 0, JSDisplayNode::kJSTracer_ExposeFlag);
    JSDisplayTree::ExposeClass(cx, "DisplayTree", 0, kJSTracer_ExposeFlag);
}
// }}}

} // namespace Binding
} // namespace Nidium
