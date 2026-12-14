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

// {{{ DisplayStyle
/* A layout as setLayout() reads it, kept on a node of Yoga that isn't in a tree */
static bool ReadLayoutOption(JSContext *cx, JS::HandleObject options, const char *name, DisplayStyle *style,
                             int item)
{
    JS::RootedValue value(cx);

    if (!GetOption(cx, options, name, &value) || !value.isObject()) {
        return true;
    }

    JS::RootedObject layout(cx, &value.toObject());
    YGNodeRef node = YGNodeNewWithConfig(Graphics::CanvasHandler::StandardLayoutConfig());
    bool fixed     = false;

    if (style->layouts[item]) {
        YGNodeFree(style->layouts[item]);
    }

    style->layouts[item] = node;

    return JSCanvas::ReadLayout(cx, layout, node, &fixed, &style->clips[item]);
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

        for (const auto &layout : layouts) {
            if (!ReadLayoutOption(cx, options, layout.name, style.get(), layout.item)) {
                return nullptr;
            }
        }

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
