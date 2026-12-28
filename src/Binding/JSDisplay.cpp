/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSDisplay.h"

#include <algorithm>

#include "Binding/JSBoxStyle.h"
#include "Binding/JSCanvas.h"
#include "Binding/JSCanvas2DContext.h"
#include "Binding/JSImage.h"
#include "Binding/JSOptions.h"
#include "Binding/JSParagraph.h"
#include "Binding/StyloLibrary.h"
#include "Frontend/Context.h"
#include "Graphics/CanvasHandler.h"
#include "Graphics/Capture.h"
#include "Graphics/FontFaces.h"
#include "Graphics/Image.h"
#include "Graphics/NodeMemory.h"
#include "Interface/SystemInterface.h"

using Nidium::Graphics::DisplayNode;
using Nidium::Graphics::DisplayStyle;
using Nidium::Graphics::DisplayTree;
using namespace skia::textlayout;

namespace Nidium {
namespace Binding {

/* The text of a value as UTF-8 */
static bool ToUtf8(v8::Isolate *cx, v8::Local<v8::Value> value, std::string *out)
{
    v8::Local<v8::String> string = JSUtils::ToString(cx, value);

    if (string.IsEmpty()) {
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
static bool ReadLayoutOption(v8::Isolate *cx, v8::Local<v8::Object> options, const char *name,
                             Graphics::DisplayLayouts *layouts, int item)
{
    v8::Local<v8::Value> value;

    if (!GetOption(cx, options, name, &value) || !value->IsObject()) {
        return true;
    }

    v8::Local<v8::Object> layout = value.As<v8::Object>();
    YGNodeRef node = YGNodeNewWithConfig(Graphics::CanvasHandler::LayoutConfig());
    bool fixed = false;
    const bool read = JSCanvas::ReadLayout(cx, layout, node, &fixed);

    layouts->set(item, node);

    return read;
}

JSDisplayStyle *JSDisplayStyle::Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj)
{
    auto style = std::make_shared<DisplayStyle>();

    if (args.length() > 0 && args[0]->IsObject()) {
        v8::Local<v8::Object> options = args[0].As<v8::Object>();
        v8::Local<v8::Value> value;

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
        style->whole    = BoolOption(cx, options, "whole", false);
        style->noAnchor = !BoolOption(cx, options, "scrollAnchor", true);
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

        if (GetOption(cx, options, "box", &value) && value->IsObject()) {
            if (JSBoxStyle *box = JSBoxStyle::GetInstance(value.As<v8::Object>())) {
                style->box = box->style();
            }
        }

        if (GetOption(cx, options, "text", &value) && value->IsObject()) {
            if (JSTextStyle *text = JSTextStyle::GetInstance(value.As<v8::Object>())) {
                style->text = text->style();
            }
        }

        style->hidden = BoolOption(cx, options, "hidden", false);

        if (auto pointer = StringOption(cx, options, "pointerEvents")) {
            style->pointer = *pointer == "none" ? 0 : *pointer == "auto" ? 1 : -1;
        }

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

    }

    JSDisplayStyle *self = new JSDisplayStyle();

    self->m_Style = std::move(style);

    return self;
}
// }}}

// {{{ DisplayNode
JSDisplayNode *JSDisplayNode::Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj)
{
    /* (text, data) : a string makes a text, nothing an element */
    JSDisplayNode *node = nullptr;

    if (args.get(0)->IsString()) {
        v8::Local<v8::String> str = args[0].As<v8::String>();
        JSAutoStableChars chars(cx);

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

v8::Local<v8::Object> JSDisplayNode::ObjectOf(const DisplayNode *node)
{
    JSDisplayNode *native = node ? static_cast<JSDisplayNode *>(node->m_UserData) : nullptr;

    return native ? native->getJSObject() : v8::Local<v8::Object>();
}

void JSDisplayNode::jsTrace(JSTracer *trc)
{
    auto trace = [trc](DisplayNode *node) {
        JSDisplayNode *native = node ? static_cast<JSDisplayNode *>(node->m_UserData) : nullptr;

        if (native) {
            native->traceInstance(trc);
        }
    };

    m_Data.trace(trc);
    m_Image.trace(trc);

    if (m_Tree) {
        m_Tree.trace(trc);
    }

    if (m_Canvas) {
        m_Canvas.trace(trc);
    }

    /* What it's in, and what it has : the tree is one thing for the GC */
    trace(m_Node.parent());

    for (DisplayNode *child = m_Node.first(); child; child = child->next()) {
        trace(child);
    }
}

bool JSDisplayNode::JS_insertBefore(v8::Isolate *cx, JSCallArgs &args)
{
    JSDisplayNode *child = args.get(0)->IsObject() ? JSDisplayNode::GetInstance(args[0].As<v8::Object>()) : nullptr;
    JSDisplayNode *ref   = args.get(1)->IsObject() ? JSDisplayNode::GetInstance(args[1].As<v8::Object>()) : nullptr;

    if (!child || (!ref && !args.get(1)->IsNullOrUndefined())) {
        JSUtils::ReportError(cx, "DisplayNode: a DisplayNode is expected");
        return false;
    }

    if (!m_Node.insertBefore(&child->m_Node, ref ? &ref->m_Node : nullptr)) {
        JSUtils::ReportError(cx, "DisplayNode: the node can't be put there");
        return false;
    }

    /* Each one traces the other (jsTrace()) */
    this->nativeLinked();
    child->nativeLinked();

    args.rval().set(args[0]);

    return true;
}

bool JSDisplayNode::JS_appendChild(v8::Isolate *cx, JSCallArgs &args)
{
    JSDisplayNode *child = args.get(0)->IsObject() ? JSDisplayNode::GetInstance(args[0].As<v8::Object>()) : nullptr;

    if (!child) {
        JSUtils::ReportError(cx, "DisplayNode: a DisplayNode is expected");
        return false;
    }

    if (!m_Node.insertBefore(&child->m_Node, nullptr)) {
        JSUtils::ReportError(cx, "DisplayNode: the node can't be put there");
        return false;
    }

    /* Each one traces the other (jsTrace()) */
    this->nativeLinked();
    child->nativeLinked();

    args.rval().set(args[0]);

    return true;
}

bool JSDisplayNode::JS_remove(v8::Isolate *cx, JSCallArgs &args)
{
    m_Node.remove();

    return true;
}

/* setStyle(style) : null for an element that isn't displayed, nor what it has */
bool JSDisplayNode::JS_setStyle(v8::Isolate *cx, JSCallArgs &args)
{
    JSDisplayStyle *style = args.get(0)->IsObject() ? JSDisplayStyle::GetInstance(args[0].As<v8::Object>()) : nullptr;

    if (!style && !args.get(0)->IsNullOrUndefined()) {
        JSUtils::ReportError(cx, "DisplayNode: a DisplayStyle is expected");
        return false;
    }

    m_Node.setStyle(style ? style->style() : nullptr);

    return true;
}

/* (the macros of the properties take |m_Cx|) */
static bool ReturnRect(v8::Isolate *m_Cx, JSCallArgs &args, const SkRect &rect)
{
    v8::Local<v8::Object> out = JSUtils::NewObject(m_Cx);

    if (out.IsEmpty()) {
        return false;
    }

    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "left", rect.left());
    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "top", rect.top());
    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "width", rect.width());
    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "height", rect.height());

    args.rval().setObject(out);

    return true;
}

/*
    { left, top, width, height } in the window : null for what isn't displayed. From the last frame, or with what
    changed since : getBounds(true).
*/
bool JSDisplayNode::JS_getBounds(v8::Isolate *cx, JSCallArgs &args)
{
    float left, top, width, height;

    if (JSUtils::ToBoolean(cx, args.get(0))) {
        m_Node.placeNow();
    } else {
        m_Node.makeNow();
    }

    if (!m_Node.bounds(&left, &top, &width, &height)) {
        args.rval().setNull();
        return true;
    }

    SkRect rect = SkRect::MakeXYWH(left, top, width, height);

    m_Node.shownIn()->layoutTo(nullptr, &rect);

    return ReturnRect(cx, args, rect);
}

/*
    getOffset(from) : { left, top, width, height } where it was laid out, with what changed since the last frame,
    from the inside of the borders of the node |from| (the window for null). Without transforms nor scrolls.
*/
bool JSDisplayNode::JS_getOffset(v8::Isolate *cx, JSCallArgs &args)
{
    JSDisplayNode *from = args.get(0)->IsObject() ? JSDisplayNode::GetInstance(args[0].As<v8::Object>()) : nullptr;
    SkRect rect;

    m_Node.placeNow();

    if (!m_Node.offset(from ? &from->m_Node : nullptr, &rect)) {
        args.rval().setNull();
        return true;
    }

    return ReturnRect(cx, args, rect);
}

/* A point of the window in the box of the node, or the other way : null for what isn't displayed */
static bool MovePoint(v8::Isolate *m_Cx, JSCallArgs &args, DisplayNode &node, bool window)
{
    double x, y;
    float left, top, width, height;

    if (!JSUtils::ToNumber(m_Cx, args[0], &x) || !JSUtils::ToNumber(m_Cx, args[1], &y)) {
        return false;
    }

    node.makeNow();
    args.rval().setNull();

    if (!node.bounds(&left, &top, &width, &height)) {
        return true;
    }

    float toX = static_cast<float>(x), toY = static_cast<float>(y);

    if (window) {
        SkRect point = SkRect::MakeXYWH(left + toX, top + toY, 0, 0);

        node.shownIn()->layoutTo(nullptr, &point);
        toX = point.left();
        toY = point.top();
    } else {
        if (!node.shownIn()->windowToLayout(&toX, &toY)) {
            return true;
        }

        toX -= left;
        toY -= top;
    }

    v8::Local<v8::Object> out = JSUtils::NewObject(m_Cx);

    if (out.IsEmpty()) {
        return false;
    }

    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "x", toX);
    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "y", toY);
    args.rval().setObject(out);

    return true;
}

bool JSDisplayNode::JS_fromWindow(v8::Isolate *cx, JSCallArgs &args)
{
    return MovePoint(cx, args, m_Node, false);
}

bool JSDisplayNode::JS_toWindow(v8::Isolate *cx, JSCallArgs &args)
{
    return MovePoint(cx, args, m_Node, true);
}

/*
    toImage({ scale, type, quality, background }) : { width, height, type, data }, the box and all it has as an encoded
    image (Graphics::Capture), with what changed since the last frame. Null for what has no box.
*/
bool JSDisplayNode::JS_toImage(v8::Isolate *cx, JSCallArgs &args)
{
    Graphics::Capture capture;
    const char *type = "image/png", *error = nullptr;

    capture.scale = Interface::SystemInterface::GetInstance()->backingStorePixelRatio();

    if (args.get(0)->IsObject()) {
        v8::Local<v8::Object> options = args[0].As<v8::Object>();

        if (std::optional<double> scale = NumberOption(cx, options, "scale")) {
            if (*scale <= 0) {
                JSUtils::ReportError(cx, "toImage(): scale has to be more than 0");
                return false;
            }

            capture.scale = static_cast<float>(*scale);
        }

        if (std::optional<std::string> asked = StringOption(cx, options, "type")) {
            if (*asked == "image/jpeg") {
                capture.type       = Graphics::Capture::kJPEG;
                capture.background = 0xFFFFFFFF;
                type               = "image/jpeg";
            } else if (*asked != "image/png") {
                JSUtils::ReportError(cx, "toImage(): \"image/png\" or \"image/jpeg\" is expected");
                return false;
            }
        }

        if (std::optional<double> quality = NumberOption(cx, options, "quality")) {
            capture.quality = static_cast<float>(std::clamp(*quality, 0., 1.));
        }

        if (std::optional<uint32_t> background = ColorOption(cx, options, "background")) {
            capture.background = *background;
        }
    }

    args.rval().setNull();

    if (Frontend::Context *context = Frontend::Context::GetObject<Frontend::Context>(cx); context->isWalking()) {
        JSUtils::ReportError(cx, "toImage(): can't be called while a frame is drawn (a \"paint\" event)");
        return false;
    }

    m_Node.placeNow();
    m_Node.makeRows();

    Graphics::CanvasHandler *canvas = m_Node.canvas();
    float width, height;

    if (!canvas || !canvas->getDimensions(&width, &height) || width <= 0 || height <= 0) {
        return true;
    }

    sk_sp<SkData> data = capture.make(canvas, &error);

    if (!data) {
        JSUtils::ReportError(cx, "toImage(): %s", error);
        return false;
    }

    v8::Local<v8::Object> out         = JSUtils::NewObject(cx);
    v8::Local<v8::ArrayBuffer> buffer = v8::ArrayBuffer::New(cx, data->size());

    memcpy(buffer->Data(), data->data(), data->size());

    v8::Local<v8::Value> bytes = buffer;

    NIDIUM_JSOBJ_SET_PROP_INT(out, "width", capture.width);
    NIDIUM_JSOBJ_SET_PROP_INT(out, "height", capture.height);
    NIDIUM_JSOBJ_SET_PROP_CSTR(out, "type", type);
    NIDIUM_JSOBJ_SET_PROP(out, "data", bytes);
    args.rval().setObject(out);

    return true;
}

/* The texts of a box as they were laid out : see DisplayNode::runs() */
bool JSDisplayNode::JS_getRuns(v8::Isolate *cx, JSCallArgs &args)
{
    m_Node.makeNow();

    const std::vector<Graphics::DisplayNode::RunInfo> runs = m_Node.runs();
    v8::Local<v8::Object> list = JSUtils::NewArray(cx, runs.size());

    if (list.IsEmpty()) {
        return false;
    }

    for (size_t i = 0; i < runs.size(); i++) {
        const Graphics::DisplayNode::RunInfo &run = runs[i];
        v8::Local<v8::Object> out = JSUtils::NewObject(cx);
        v8::Local<v8::Object> places = JSUtils::NewArray(cx, run.placeholders.size());

        if (out.IsEmpty() || places.IsEmpty()) {
            return false;
        }

        for (size_t j = 0; j < run.placeholders.size(); j++) {
            if (!JSUtils::DefineElement(cx, places, j, v8::Number::New(cx, static_cast<double>(run.placeholders[j])))) {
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

        if (!JSUtils::DefineProperty(cx, out, "truncated", run.truncated ? v8::True(cx) : v8::False(cx),
                               JSPROP_ENUMERATE)) {
            return false;
        }

        if (!JSUtils::DefineProperty(cx, out, "placeholders", places, JSPROP_ENUMERATE)
            || !JSUtils::DefineElement(cx, list, i, out)) {
            return false;
        }
    }

    args.rval().setObject(list);

    return true;
}

// {{{ An element its tree styles
/* setAttribute(name, value) : null for an attribute the element doesn't have anymore */
bool JSDisplayNode::JS_setAttribute(v8::Isolate *cx, JSCallArgs &args)
{
    std::string name, value;

    if (!ToUtf8(cx, args.get(0), &name)) {
        return false;
    }

    if (args.get(1)->IsNullOrUndefined()) {
        m_Node.setAttribute(name, nullptr);
    } else if (ToUtf8(cx, args[1], &value)) {
        m_Node.setAttribute(name, &value);
    } else {
        return false;
    }

    return true;
}

/* setState(name, on) : a state a pseudo-class asks for ("hover", "focus", "checked", "disabled"...) */
bool JSDisplayNode::JS_setState(v8::Isolate *cx, JSCallArgs &args)
{
    std::string name;

    if (!ToUtf8(cx, args.get(0), &name)) {
        return false;
    }

    m_Node.setState(name, JSUtils::ToBoolean(cx, args.get(1)));

    return true;
}

/*
    computed(property, pseudo, displayed) : its computed value as CSS writes it, "" when the element isn't
    styled. |pseudo| : the one of a pseudo-element of the element ("before"). |displayed| : with its colors
    as sRGB ones ("rgb()", "rgba()"), whatever the space they were written in : what paints reads.
*/
bool JSDisplayNode::JS_computed(v8::Isolate *cx, JSCallArgs &args)
{
    std::string name, pseudo;

    if (!ToUtf8(cx, args.get(0), &name) || (!args.get(1)->IsNullOrUndefined() && !ToUtf8(cx, args[1], &pseudo))) {
        return false;
    }

    const std::string value = m_Node.computed(name, pseudo, JSUtils::ToBoolean(cx, args.get(2)));
    v8::Local<v8::String> str           = JSUtils::NewStringWithEncoding(cx, value.data(), value.length(), "utf8");

    if (str.IsEmpty()) {
        return false;
    }

    args.rval().setString(str);

    return true;
}

/* From args[first] : when its delay is over and how long an iteration lasts (seconds), how many there are, the ones it's
   paused at (NaN when it isn't), its direction, its fill : 0 (none), 1 (forwards), 2 (backwards), 3 (both) */
static bool ToTiming(v8::Isolate *cx, JSCallArgs &args, int first, NstyloTiming *timing)
{
    return JSUtils::ToNumber(cx, args.get(first), &timing->startedAt) && JSUtils::ToNumber(cx, args.get(first + 1), &timing->duration)
           && JSUtils::ToNumber(cx, args.get(first + 2), &timing->iterations)
           && JSUtils::ToNumber(cx, args.get(first + 3), &timing->paused)
           && JSUtils::ToUint32(cx, args.get(first + 4), &timing->direction)
           && JSUtils::ToUint32(cx, args.get(first + 5), &timing->fill);
}

/*
    animate(id, keyframes, easing, startedAt, duration, iterations, paused, direction, fill) : for Element.animate(). |keyframes| is
    what an @keyframes has. False when nothing of it can be animated, or when the node isn't in the tree.
*/
bool JSDisplayNode::JS_animate(v8::Isolate *cx, JSCallArgs &args)
{
    std::string css, easing;
    uint32_t id;
    NstyloTiming timing;

    if (!JSUtils::ToUint32(cx, args.get(0), &id) || !ToUtf8(cx, args.get(1), &css) || !ToUtf8(cx, args.get(2), &easing)
        || !ToTiming(cx, args, 3, &timing)) {
        return false;
    }

    args.rval().setBoolean(m_Node.animate(id, css, easing, timing));

    return true;
}

/* timeAnimation(id, startedAt, duration, iterations, paused, direction, fill) : false when the node doesn't have it */
bool JSDisplayNode::JS_timeAnimation(v8::Isolate *cx, JSCallArgs &args)
{
    uint32_t id;
    NstyloTiming timing;

    if (!JSUtils::ToUint32(cx, args.get(0), &id) || !ToTiming(cx, args, 1, &timing)) {
        return false;
    }

    args.rval().setBoolean(m_Node.timeAnimation(id, &timing));

    return true;
}

bool JSDisplayNode::JS_stopAnimation(v8::Isolate *cx, JSCallArgs &args)
{
    uint32_t id;

    if (!JSUtils::ToUint32(cx, args.get(0), &id)) {
        return false;
    }

    m_Node.timeAnimation(id, nullptr);

    return true;
}

/* A selector that isn't one */
static bool NotASelector(v8::Isolate *cx, const std::string &selector)
{
    JSUtils::ReportError(cx, "DisplayNode: '%s' is not a valid selector", selector.c_str());

    return false;
}

/* matches(selector) : for an element its tree styles, false otherwise */
bool JSDisplayNode::JS_matches(v8::Isolate *cx, JSCallArgs &args)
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
bool JSDisplayNode::JS_closest(v8::Isolate *cx, JSCallArgs &args)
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
bool JSDisplayNode::JS_querySelector(v8::Isolate *cx, JSCallArgs &args)
{
    std::string selector;
    std::vector<DisplayNode *> found;

    if (!ToUtf8(cx, args.get(0), &selector)) {
        return false;
    }

    if (m_Node.query(selector, false, &found) < 0) {
        return NotASelector(cx, selector);
    }

    args.rval().setObjectOrNull(found.empty() ? v8::Local<v8::Object>() : ObjectOf(found[0]));

    return true;
}

/* querySelectorAll(selector) : all of them, an array */
bool JSDisplayNode::JS_querySelectorAll(v8::Isolate *cx, JSCallArgs &args)
{
    std::string selector;
    std::vector<DisplayNode *> found;

    if (!ToUtf8(cx, args.get(0), &selector)) {
        return false;
    }

    if (m_Node.query(selector, true, &found) < 0) {
        return NotASelector(cx, selector);
    }

    std::vector<v8::Local<v8::Value>> list;

    for (DisplayNode *node : found) {
        v8::Local<v8::Object> object = ObjectOf(node);

        if (!object.IsEmpty()) {
            list.push_back(object);
        }
    }

    v8::Local<v8::Object> array = JSUtils::NewArray(cx, list);

    if (array.IsEmpty()) {
        return false;
    }

    args.rval().setObject(array);

    return true;
}

/* What is given to the style engine isn't kept here : these are only set */
#define DISPLAYNODE_TOLD(name, call)                                            \
    bool JSDisplayNode::JSGetter_##name(v8::Isolate *cx, JSRval vp) \
    {                                                                           \
        vp.setUndefined();                                                      \
                                                                                \
        return true;                                                            \
    }                                                                           \
                                                                                \
    bool JSDisplayNode::JSSetter_##name(v8::Isolate *cx, v8::Local<v8::Value> vp) \
    {                                                                           \
        std::string value;                                                      \
                                                                                \
        if (!vp->IsNullOrUndefined() && !ToUtf8(cx, vp, &value)) {              \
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
DISPLAYNODE_TOLD(styleText, m_Node.setAttribute("style", vp->IsNullOrUndefined() ? nullptr : &value))
#undef DISPLAYNODE_TOLD

bool JSDisplayNode::JSGetter_leaf(v8::Isolate *cx, JSRval vp)
{
    vp.setUndefined();

    return true;
}

/* An element that isn't made of what it has : its children aren't displayed */
bool JSDisplayNode::JSSetter_leaf(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    m_Node.setLeaf(JSUtils::ToBoolean(cx, vp));

    return true;
}

bool JSDisplayNode::JSGetter_noBackground(v8::Isolate *cx, JSRval vp)
{
    vp.setUndefined();

    return true;
}

/* Its background isn't painted : the window has it */
bool JSDisplayNode::JSSetter_noBackground(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    m_Node.setNoBackground(JSUtils::ToBoolean(cx, vp));

    return true;
}

bool JSDisplayNode::JSGetter_image(v8::Isolate *cx, JSRval vp)
{
    if (m_Image.get().IsEmpty()) {
        vp.setNull();
    } else {
        vp.set(m_Image.get());
    }

    return true;
}

/* What a loaded Image has to draw. Null, and an exception, for anything else. */
static std::shared_ptr<Graphics::BoxImage> ToBoxImage(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    Graphics::Image *image = JSImage::GetInstance(value) ? JSImage::JSObjectToImage(value.As<v8::Object>()) : nullptr;

    if (!image || !image->m_Image) {
        JSUtils::ReportError(cx, "DisplayNode: a loaded Image is expected");
        return nullptr;
    }

    auto shown = std::make_shared<Graphics::BoxImage>();

    shown->image   = image->m_Image;
    shown->picture = image->m_Picture;

    return shown;
}

/*
    image = anImage : a loaded Image, shown in the box of the element where object-fit and object-position
    put it. null : none anymore.
*/
bool JSDisplayNode::JSSetter_image(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (vp->IsNullOrUndefined()) {
        m_Image.reset();
        m_Node.setImage(nullptr);

        return true;
    }

    std::shared_ptr<Graphics::BoxImage> shown = ToBoxImage(cx, vp);

    if (!shown) {
        return false;
    }

    m_Image.set(cx, vp.As<v8::Object>());
    m_Node.setImage(std::move(shown));

    return true;
}

/*
    setCanvas(canvas) : this canvas is the box of the element, in place of the one the tree makes and
    paints : what the element shows is drawn by a script (a field, a video,
    any context). null : the tree makes its box again.
*/
bool JSDisplayNode::JS_setCanvas(v8::Isolate *cx, JSCallArgs &args)
{
    JSCanvas *canvas = args.get(0)->IsObject() ? JSCanvas::GetInstance(args[0].As<v8::Object>()) : nullptr;

    if (!canvas && !args.get(0)->IsNullOrUndefined()) {
        JSUtils::ReportError(cx, "DisplayNode: a Canvas is expected");
        return false;
    }

    if (canvas) {
        m_Canvas.set(cx, args[0].As<v8::Object>());
    } else {
        m_Canvas.reset();
    }
    m_Node.setCanvas(canvas ? canvas->getHandler() : nullptr);

    return true;
}

/*
    addSurface(canvas) : this canvas, which was added to the one of the element, fills the inside of its box, whose
    rounded corners cut it (what a <canvas> shows)
*/
bool JSDisplayNode::JS_addSurface(v8::Isolate *cx, JSCallArgs &args)
{
    JSCanvas *canvas = args.get(0)->IsObject() ? JSCanvas::GetInstance(args[0].As<v8::Object>()) : nullptr;

    if (!canvas) {
        JSUtils::ReportError(cx, "DisplayNode: a Canvas is expected");
        return false;
    }

    canvas->getHandler()->setInBox(true);

    return true;
}

/* The 2D context a script paints the canvas of a node with */
static Graphics::SkiaContext *ToSkia(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    Canvas2DContext *context = value->IsObject() ? Canvas2DContext::GetInstance(value.As<v8::Object>()) : nullptr;

    if (!context) {
        JSUtils::ReportError(cx, "DisplayNode: a 2D context is expected");
    }

    return context ? context->getSkiaContext() : nullptr;
}

/*
    getText() : how the text of the element looks, for who draws it (a field) : { style, size, lineHeight, align, rtl,
    wrap, hidden }, with a TextStyle. Null for what isn't displayed.
*/
bool JSDisplayNode::JS_getText(v8::Isolate *cx, JSCallArgs &args)
{
    const std::shared_ptr<const Graphics::DisplayStyle> &style = m_Node.style();

    if (!style) {
        args.rval().setNull();
        return true;
    }

    using skia::textlayout::TextAlign;

    const double size = style->text.getFontSize();
    /* The one of the font isn't asked : about what it is */
    const double line = std::round(style->text.getHeightOverride() ? style->text.getHeight() * size : size * 1.2);
    const char *align = style->align == TextAlign::kRight ? "right" : style->align == TextAlign::kCenter ? "center"
                        : style->align == TextAlign::kJustify ? "justify" : style->align == TextAlign::kEnd ? "end"
                        : style->align == TextAlign::kStart ? "start" : "left";
    v8::Local<v8::Object> out  = JSUtils::NewObject(cx);
    v8::Local<v8::Object> text = JSTextStyle::ObjectOf(cx, *style->textStyle(Graphics::DisplayStyle::Lines(), false));

    if (out.IsEmpty() || text.IsEmpty() || !JSUtils::DefineProperty(cx, out, "style", text, JSPROP_ENUMERATE)
        || !JSUtils::DefineProperty(cx, out, "size", v8::Number::New(cx, size), JSPROP_ENUMERATE)
        || !JSUtils::DefineProperty(cx, out, "lineHeight", v8::Number::New(cx, line), JSPROP_ENUMERATE)
        || !JSUtils::DefineProperty(cx, out, "align", JSUtils::Name(cx, align), JSPROP_ENUMERATE)
        || !JSUtils::DefineProperty(cx, out, "rtl", v8::Boolean::New(cx, style->rtl), JSPROP_ENUMERATE)
        || !JSUtils::DefineProperty(cx, out, "wrap", v8::Boolean::New(cx, !style->nowrap), JSPROP_ENUMERATE)
        || !JSUtils::DefineProperty(cx, out, "hidden", v8::Boolean::New(cx, style->hidden), JSPROP_ENUMERATE)) {
        return false;
    }

    args.rval().setObject(out);

    return true;
}

/* paintBox(context) : what its style paints of its box (its background, its borders, its shadows...), in the canvas it was given */
bool JSDisplayNode::JS_paintBox(v8::Isolate *cx, JSCallArgs &args)
{
    Graphics::SkiaContext *skia = ToSkia(cx, args.get(0));

    if (!skia) {
        return false;
    }

    m_Node.paintBox(skia);

    return true;
}

/* paintContent(context, image) : an Image, or what a Canvas shows, where object-fit and object-position put it */
bool JSDisplayNode::JS_paintContent(v8::Isolate *cx, JSCallArgs &args)
{
    Graphics::SkiaContext *skia = ToSkia(cx, args.get(0));

    if (!skia) {
        return false;
    }

    if (!args.get(1)->IsObject() || !JSCanvas::InstanceOf(args[1].As<v8::Object>())) {
        std::shared_ptr<Graphics::BoxImage> image = ToBoxImage(cx, args.get(1));

        if (!image) {
            return false;
        }

        m_Node.paintContent(skia, std::move(image));

        return true;
    }

    Graphics::CanvasContext *drawn = JSCanvas::GetInstanceUnsafe(args[1].As<v8::Object>())->getHandler()->getContext();
    std::unique_ptr<Graphics::Image> snapshot(drawn ? JSCanvas::Snapshot(drawn) : nullptr);

    /* Nothing was drawn in it : nothing to show */
    if (snapshot) {
        auto image = std::make_shared<Graphics::BoxImage>();

        image->image = snapshot->m_Image;
        image->ratio = drawn->getPixelRatio();
        m_Node.paintContent(skia, std::move(image));
    }

    return true;
}

/* paintBackground(context, width, height) : its background alone, at the origin, in a rectangle of this size */
bool JSDisplayNode::JS_paintBackground(v8::Isolate *cx, JSCallArgs &args)
{
    Graphics::SkiaContext *skia = ToSkia(cx, args.get(0));
    double width = 0, height = 0;

    if (!skia || !JSUtils::ToNumber(cx, args.get(1), &width) || !JSUtils::ToNumber(cx, args.get(2), &height)) {
        return false;
    }

    m_Node.paintBackground(skia, width, height);

    return true;
}

bool JSDisplayNode::JSGetter_hasBackground(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_Node.hasBackground());

    return true;
}

/* [top, right, bottom, left] : how far inside its canvas its content is, by its borders and its paddings, from the last layout */
bool JSDisplayNode::JSGetter_insets(v8::Isolate *cx, JSRval vp)
{
    const Graphics::CanvasHandler *canvas = m_Node.canvas();
    const auto insets = canvas ? canvas->getInsets() : Graphics::CanvasHandler::Insets{};
    std::vector<v8::Local<v8::Value>> sides;

    for (float side : { insets.top, insets.right, insets.bottom, insets.left }) {
        sides.push_back(v8::Number::New(cx, std::isfinite(side) ? side : 0));
    }

    vp.set(JSUtils::NewArray(cx, sides));

    return true;
}

bool JSDisplayNode::JSGetter_told(v8::Isolate *cx, JSRval vp)
{
    vp.setUndefined();

    return true;
}

/* takeChanged() gives it when it has another style, as a node that was given a canvas */
bool JSDisplayNode::JSSetter_told(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    m_Node.setTold(JSUtils::ToBoolean(cx, vp));

    return true;
}

/*
    setIntrinsicSize(width, height, keepsRatio) : the size of what a replaced element shows (an image, a
    control), for the sides its style doesn't size. Without arguments : it has none anymore.
*/
bool JSDisplayNode::JS_setIntrinsicSize(v8::Isolate *cx, JSCallArgs &args)
{
    double width = 0, height = 0;

    if (args.length() < 2) {
        m_Node.clearIntrinsicSize();
        return true;
    }

    if (!JSUtils::ToNumber(cx, args[0], &width) || !JSUtils::ToNumber(cx, args[1], &height)) {
        return false;
    }

    m_Node.setIntrinsicSize(std::isfinite(width) ? width : 0, std::isfinite(height) ? height : 0,
                            JSUtils::ToBoolean(cx, args.get(2)));

    return true;
}

/* A number that changes each time the element is given another style */
bool JSDisplayNode::JSGetter_styleSerial(v8::Isolate *cx, JSRval vp)
{
    vp.setNumber(m_Node.styleSerial());

    return true;
}

bool JSDisplayNode::JSGetter_isStyled(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_Node.isStyled());

    return true;
}
// }}}

bool JSDisplayNode::JSGetter_text(v8::Isolate *cx, JSRval vp)
{
    if (m_Node.kind() != DisplayNode::kText) {
        vp.setNull();
        return true;
    }

    v8::Local<v8::String> str = JSUtils::NewStringUTF16(cx, m_Node.text().data(), m_Node.text().size());

    if (str.IsEmpty()) {
        return false;
    }

    vp.setString(str);

    return true;
}

bool JSDisplayNode::JSSetter_text(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    v8::Local<v8::String> str = JSUtils::ToString(cx, vp);
    JSAutoStableChars chars(cx);

    if (str.IsEmpty() || !chars.initTwoByte(cx, str)) {
        return false;
    }

    m_Node.setText(std::u16string(chars.twoByteChars(), chars.length()));

    return true;
}

bool JSDisplayNode::JSGetter_data(v8::Isolate *cx, JSRval vp)
{
    vp.set(m_Data);

    return true;
}

bool JSDisplayNode::JSSetter_data(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    m_Data = vp;

    return true;
}

bool JSDisplayNode::JSGetter_lineBreak(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_Node.isLineBreak());

    return true;
}

bool JSDisplayNode::JSSetter_lineBreak(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    m_Node.setLineBreak(JSUtils::ToBoolean(cx, vp));

    return true;
}

#define DISPLAYNODE_LINK(name, expression)                                      \
    bool JSDisplayNode::JSGetter_##name(v8::Isolate *cx, JSRval vp) \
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

bool JSDisplayNode::JSGetter_isText(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_Node.kind() == DisplayNode::kText);

    return true;
}

/* A part of the text of the box it's in : it has no canvas */
bool JSDisplayNode::JSGetter_isSpan(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_Node.isSpan());

    return true;
}

bool JSDisplayNode::JSGetter_hasCanvas(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_Node.canvas() != nullptr);

    return true;
}

// {{{ What it scrolls
#define DISPLAYNODE_POSITION(name, index)                                        \
    bool JSDisplayNode::JSGetter_##name(v8::Isolate *cx, JSRval vp)              \
    {                                                                           \
        double at[2];                                                           \
                                                                                \
        m_Node.layOutNow(true);                                                 \
        m_Node.scrollPosition(&at[0], &at[1]);                                  \
        vp.setNumber(at[index]);                                                \
                                                                                \
        return true;                                                            \
    }                                                                           \
                                                                                \
    bool JSDisplayNode::JSSetter_##name(v8::Isolate *cx, v8::Local<v8::Value> vp) \
    {                                                                           \
        double value;                                                           \
                                                                                \
        if (!JSUtils::ToNumber(cx, vp, &value)) {                               \
            return false;                                                       \
        }                                                                       \
                                                                                \
        m_Node.makeNow();                                                       \
        m_Node.scrollTo(index == 0 ? &value : nullptr, index == 1 ? &value : nullptr); \
                                                                                \
        return true;                                                            \
    }

DISPLAYNODE_POSITION(scrollLeft, 0)
DISPLAYNODE_POSITION(scrollTop, 1)
#undef DISPLAYNODE_POSITION

#define DISPLAYNODE_SIZE(name, content, index)                                   \
    bool JSDisplayNode::JSGetter_##name(v8::Isolate *cx, JSRval vp)              \
    {                                                                           \
        float size[2];                                                          \
                                                                                \
        content ? m_Node.layOutNow(false) : m_Node.makeNow();                   \
        m_Node.innerSize(content, &size[0], &size[1]);                          \
        vp.setNumber(size[index]);                                              \
                                                                                \
        return true;                                                            \
    }

DISPLAYNODE_SIZE(scrollWidth, true, 0)
DISPLAYNODE_SIZE(scrollHeight, true, 1)
DISPLAYNODE_SIZE(clientWidth, false, 0)
DISPLAYNODE_SIZE(clientHeight, false, 1)
#undef DISPLAYNODE_SIZE

/* scrollTo(left, top) : undefined or null leaves one as it is */
bool JSDisplayNode::JS_scrollTo(v8::Isolate *cx, JSCallArgs &args)
{
    double at[2] = { 0, 0 };
    bool given[2] = { false, false };

    for (int i = 0; i < 2; i++) {
        given[i] = !args.get(i)->IsNullOrUndefined();

        if (given[i] && !JSUtils::ToNumber(cx, args[i], &at[i])) {
            return false;
        }
    }

    m_Node.makeNow();
    m_Node.scrollTo(given[0] ? &at[0] : nullptr, given[1] ? &at[1] : nullptr);

    return true;
}

static bool ToAlign(v8::Isolate *cx, v8::Local<v8::Value> value, DisplayNode::Align *out)
{
    std::string name;

    *out = DisplayNode::kNearest;

    if (value->IsUndefined()) {
        return true;
    }

    if (!ToUtf8(cx, value, &name)) {
        return false;
    }

    if (name == "start") {
        *out = DisplayNode::kStart;
    } else if (name == "center") {
        *out = DisplayNode::kCenter;
    } else if (name == "end") {
        *out = DisplayNode::kEnd;
    } else if (name != "nearest") {
        JSUtils::ReportError(cx, "DisplayNode: \"start\", \"center\", \"end\" or \"nearest\" is expected");
        return false;
    }

    return true;
}

/* scrollIntoView(block, inline, margin) : false when the node has no place yet */
bool JSDisplayNode::JS_scrollIntoView(v8::Isolate *cx, JSCallArgs &args)
{
    DisplayNode::Align block, inlines;
    double margin = 0;

    if (!ToAlign(cx, args.get(0), &block) || !ToAlign(cx, args.get(1), &inlines)
        || (!args.get(2)->IsUndefined() && !JSUtils::ToNumber(cx, args[2], &margin))) {
        return false;
    }

    args.rval().setBoolean(m_Node.scrollIntoView(block, inlines, std::isfinite(margin) ? margin : 0));

    return true;
}

bool JSDisplayNode::JSGetter_keepsWheel(v8::Isolate *cx, JSRval vp)
{
    vp.setUndefined();

    return true;
}

/* The wheel over the canvas the node was given (setCanvas()) is for what this canvas shows : nothing around it scrolls */
bool JSDisplayNode::JSSetter_keepsWheel(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    m_Node.setKeepsWheel(JSUtils::ToBoolean(cx, vp));

    return true;
}
// }}}

JSFunctionSpec *JSDisplayNode::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSDisplayNode, appendChild, 1),
        CLASSMAPPER_FN(JSDisplayNode, insertBefore, 1),
        CLASSMAPPER_FN(JSDisplayNode, remove, 0),
        CLASSMAPPER_FN(JSDisplayNode, setStyle, 1),
        CLASSMAPPER_FN(JSDisplayNode, getBounds, 0),
        CLASSMAPPER_FN(JSDisplayNode, getOffset, 0),
        CLASSMAPPER_FN(JSDisplayNode, fromWindow, 2),
        CLASSMAPPER_FN(JSDisplayNode, toWindow, 2),
        CLASSMAPPER_FN(JSDisplayNode, getRuns, 0),
        CLASSMAPPER_FN(JSDisplayNode, toImage, 0),
        CLASSMAPPER_FN(JSDisplayNode, setAttribute, 2),
        CLASSMAPPER_FN(JSDisplayNode, setState, 2),
        CLASSMAPPER_FN(JSDisplayNode, computed, 1),
        CLASSMAPPER_FN(JSDisplayNode, animate, 9),
        CLASSMAPPER_FN(JSDisplayNode, timeAnimation, 7),
        CLASSMAPPER_FN(JSDisplayNode, stopAnimation, 1),
        CLASSMAPPER_FN(JSDisplayNode, matches, 1),
        CLASSMAPPER_FN(JSDisplayNode, closest, 1),
        CLASSMAPPER_FN(JSDisplayNode, querySelector, 1),
        CLASSMAPPER_FN(JSDisplayNode, querySelectorAll, 1),
        CLASSMAPPER_FN(JSDisplayNode, setCanvas, 1),
        CLASSMAPPER_FN(JSDisplayNode, addSurface, 1),
        CLASSMAPPER_FN(JSDisplayNode, setIntrinsicSize, 0),
        CLASSMAPPER_FN(JSDisplayNode, getText, 0),
        CLASSMAPPER_FN(JSDisplayNode, paintBox, 1),
        CLASSMAPPER_FN(JSDisplayNode, paintContent, 2),
        CLASSMAPPER_FN(JSDisplayNode, paintBackground, 3),
        CLASSMAPPER_FN(JSDisplayNode, scrollTo, 2),
        CLASSMAPPER_FN(JSDisplayNode, scrollIntoView, 0),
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
        CLASSMAPPER_PROP_G(JSDisplayNode, insets),
        CLASSMAPPER_PROP_G(JSDisplayNode, hasBackground),
        CLASSMAPPER_PROP_GS(JSDisplayNode, told),
        CLASSMAPPER_PROP_GS(JSDisplayNode, id),
        CLASSMAPPER_PROP_GS(JSDisplayNode, className),
        CLASSMAPPER_PROP_GS(JSDisplayNode, namespace),
        CLASSMAPPER_PROP_GS(JSDisplayNode, styleText),
        CLASSMAPPER_PROP_GS(JSDisplayNode, leaf),
        CLASSMAPPER_PROP_GS(JSDisplayNode, noBackground),
        CLASSMAPPER_PROP_GS(JSDisplayNode, image),
        CLASSMAPPER_PROP_GS(JSDisplayNode, scrollTop),
        CLASSMAPPER_PROP_GS(JSDisplayNode, scrollLeft),
        CLASSMAPPER_PROP_G(JSDisplayNode, scrollWidth),
        CLASSMAPPER_PROP_G(JSDisplayNode, scrollHeight),
        CLASSMAPPER_PROP_G(JSDisplayNode, clientWidth),
        CLASSMAPPER_PROP_G(JSDisplayNode, clientHeight),
        CLASSMAPPER_PROP_GS(JSDisplayNode, keepsWheel),
        JS_PS_END
    };

    return props;
}
// }}}

// {{{ DisplayTree
JSDisplayTree *JSDisplayTree::Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj)
{
    JSCanvas *canvas = args.get(0)->IsObject() ? JSCanvas::GetInstance(args[0].As<v8::Object>()) : nullptr;
    Graphics::CanvasHandler *host = canvas ? canvas->getHandler() : nullptr;

    if (!host) {
        JSUtils::ReportError(cx, "DisplayTree: a Canvas is expected");
        return nullptr;
    }

    if (host->getDisplayTree()) {
        JSUtils::ReportError(cx, "DisplayTree: the canvas already has a tree");
        return nullptr;
    }

    v8::Local<v8::Object> canvasObj = args[0].As<v8::Object>();
    JSDisplayNode *root = new JSDisplayNode(DisplayNode::kElement);
    v8::Local<v8::Object> rootObj = JSDisplayNode::CreateObject(cx, root);

    if (rootObj.IsEmpty()) {
        return nullptr;
    }

    v8::Local<v8::Value> tree = obj;

    if (!JSUtils::DefineProperty(cx, canvasObj, "displayTree", tree, JSPROP_READONLY | JSPROP_PERMANENT)) {
        return nullptr;
    }

    JSDisplayTree *self = new JSDisplayTree();

    self->m_Tree = std::make_unique<DisplayTree>(host, &root->m_Node, Frontend::Context::GetObject<Frontend::Context>(cx));
    /* The root keeps the tree, and so does the canvas : it shows what the tree makes */
    root->m_Tree = obj;
    /* Last : nothing traces them until |self| has its cell, a collection before that would take them */
    self->m_Root   = rootObj;
    self->m_Canvas = canvasObj;

    return self;
}

void JSDisplayTree::jsTrace(JSTracer *trc)
{
    if (m_Root) {
        m_Root.trace(trc);
    }

    if (m_Canvas) {
        m_Canvas.trace(trc);
    }
}

/* flush() : what changed is looked at now, not at the next frame. False when nothing had. */
bool JSDisplayTree::JS_flush(v8::Isolate *cx, JSCallArgs &args)
{
    args.rval().setBoolean(m_Tree->flush());

    return true;
}

/* nodeAt(x, y) : the node that displays what is at this point of the window, as it was at the last frame */
bool JSDisplayTree::JS_nodeAt(v8::Isolate *cx, JSCallArgs &args)
{
    double x = 0, y = 0;

    if (!JSUtils::ToNumber(cx, args.get(0), &x) || !JSUtils::ToNumber(cx, args.get(1), &y)) {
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
bool JSDisplayTree::JS_addSheet(v8::Isolate *cx, JSCallArgs &args)
{
    std::string css;
    Graphics::DisplayTree::Sheet sheet;
    v8::Local<v8::Value> importer = v8::Undefined(cx);
    bool failed = false;

    if (!ToUtf8(cx, args.get(0), &css)) {
        return false;
    }

    if (args.get(1)->IsObject()) {
        v8::Local<v8::Object> options = args[1].As<v8::Object>();
        v8::Local<v8::Value> value;

        if (!JSUtils::GetProperty(cx, options, "userAgent", &value)) {
            return false;
        }

        sheet.userAgent = JSUtils::ToBoolean(cx, value);

        if (!JSUtils::GetProperty(cx, options, "url", &value) || (!value->IsNullOrUndefined() && !ToUtf8(cx, value, &sheet.url))) {
            return false;
        }

        if (!JSUtils::GetProperty(cx, options, "media", &value)
            || (!value->IsNullOrUndefined() && !ToUtf8(cx, value, &sheet.media))) {
            return false;
        }

        if (!JSUtils::GetProperty(cx, options, "before", &value) || !JSUtils::ToUint32(cx, value, &sheet.before)
            || !JSUtils::GetProperty(cx, options, "importer", &importer)) {
            return false;
        }
    } else {
        sheet.userAgent = JSUtils::ToBoolean(cx, args.get(1));
    }

    if (importer->IsObject() && JSUtils::IsCallable(importer.As<v8::Object>())) {
        sheet.importer = [&](const std::string &url, std::string *text) {
            v8::Local<v8::Value> rval;
            v8::Local<v8::Value> params[1];
            v8::Local<v8::String> str;

            if (!failed) {
                str = JSUtils::NewStringWithEncoding(cx, url.data(), url.length(), "utf8");
            }

            if (str.IsEmpty()) {
                failed = true;
                return false;
            }

            params[0] = str;

            /*
                An exception is the one of addSheet() : the sheets after it aren't asked. Not
                JSUtils::CallFunctionValue() : this is JS that called a native that calls back, and
                what it throws goes up to who called addSheet()
            */
            if (!importer.As<v8::Function>()->Call(cx->GetCurrentContext(), v8::Undefined(cx), 1, params).ToLocal(&rval)
                || (rval->IsString() && !ToUtf8(cx, rval, text))) {
                failed = true;
                return false;
            }

            return rval->IsString();
        };
    }

    const uint32_t number = m_Tree->addSheet(css, sheet);

    if (failed) {
        return false;
    }

    args.rval().setNumber(number);

    return true;
}

/* removeSheet(number) : a sheet addSheet() gave this number isn't applied anymore */
bool JSDisplayTree::JS_removeSheet(v8::Isolate *cx, JSCallArgs &args)
{
    uint32_t number;

    if (!JSUtils::ToUint32(cx, args.get(0), &number)) {
        return false;
    }

    m_Tree->removeSheet(number);

    return true;
}

/* matchMedia(queries) : whether media queries are true of the window now */
bool JSDisplayTree::JS_matchMedia(v8::Isolate *cx, JSCallArgs &args)
{
    std::string query;

    if (!ToUtf8(cx, args.get(0), &query)) {
        return false;
    }

    args.rval().setBoolean(m_Tree->mediaMatches(query));

    return true;
}

/* DisplayTree.supports(condition) : whether a condition of @supports is true ("(display: grid)", "display: grid") */
bool JSDisplayTree::JSStatic_supports(v8::Isolate *cx, JSCallArgs &args)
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
bool JSDisplayTree::JSStatic_declared(v8::Isolate *cx, JSCallArgs &args)
{
    std::string declarations, property;

    if (!ToUtf8(cx, args.get(0), &declarations) || !ToUtf8(cx, args.get(1), &property)) {
        return false;
    }

    const std::string value = Graphics::DisplayTree::Declared(declarations, property);
    v8::Local<v8::String> str           = JSUtils::NewStringWithEncoding(cx, value.data(), value.length(), "utf8");

    if (str.IsEmpty()) {
        return false;
    }

    args.rval().setString(str);

    return true;
}

/* DisplayTree.longhands([property]) : the names of the longhands of CSS, sorted, or of the ones |property| sets */
bool JSDisplayTree::JSStatic_longhands(v8::Isolate *cx, JSCallArgs &args)
{
    std::string property;

    if (args.length() > 0 && !ToUtf8(cx, args[0], &property)) {
        return false;
    }

    const std::string names = Graphics::DisplayTree::Longhands(property);
    std::vector<v8::Local<v8::Value>> list;
    size_t at = 0;

    while (at < names.length()) {
        size_t end = names.find('\n', at);

        if (end == std::string::npos) {
            end = names.length();
        }

        v8::Local<v8::String> str = JSUtils::NewStringWithEncoding(cx, names.data() + at, end - at, "utf8");

        if (str.IsEmpty()) {
            return false;
        }

        list.push_back(str);

        at = end + 1;
    }

    v8::Local<v8::Object> array = JSUtils::NewArray(cx, list);

    if (array.IsEmpty()) {
        return false;
    }

    args.rval().setObject(array);

    return true;
}

/* The sheets that aren't the ones of the user agent are forgotten */
bool JSDisplayTree::JS_clearSheets(v8::Isolate *cx, JSCallArgs &args)
{
    m_Tree->clearSheets();

    return true;
}

/* createElement(name, data) : an element the tree styles, from its sheets, its name and what it's told of it */
bool JSDisplayTree::JS_createElement(v8::Isolate *cx, JSCallArgs &args)
{
    Graphics::NodeMemory::ReportMany(cx);

    std::string name;

    if (!ToUtf8(cx, args.get(0), &name)) {
        return false;
    }

    JSDisplayNode *node = new JSDisplayNode(DisplayNode::kElement);
    v8::Local<v8::Object> object = JSDisplayNode::CreateObject(cx, node);

    if (object.IsEmpty()) {
        return false;
    }

    /* Once the node has its object : what it refers to isn't traced before, and making the object can move it */
    node->m_Data = args.get(1);

    m_Tree->adopt(&node->m_Node, name);

    /* Its namespace, when it has one : an element has none otherwise, and its name is the one that was given */
    if (args.get(2)->IsString()) {
        std::string ns;

        if (!ToUtf8(cx, args.get(2), &ns)) {
            return false;
        }

        if (!ns.empty()) {
            node->m_Node.setNamespace(ns);
        }
    }

    args.rval().setObject(object);

    return true;
}

/*
    createHolder(document, data) : a node that isn't an element, for the nodes of another document, or of a fragment :
    they aren't displayed, and answer querySelector()... as the others
*/
bool JSDisplayTree::JS_createHolder(v8::Isolate *cx, JSCallArgs &args)
{
    JSDisplayNode *node = new JSDisplayNode(DisplayNode::kElement);
    v8::Local<v8::Object> object = JSDisplayNode::CreateObject(cx, node);

    if (object.IsEmpty()) {
        return false;
    }

    node->m_Data = args.get(1);
    m_Tree->adoptHolder(&node->m_Node, args.get(0)->BooleanValue(cx));

    args.rval().setObject(object);

    return true;
}

/* createText(text, data) : the same as new DisplayNode(text, data) */
bool JSDisplayTree::JS_createText(v8::Isolate *cx, JSCallArgs &args)
{
    Graphics::NodeMemory::ReportMany(cx);

    v8::Local<v8::String> str = JSUtils::ToString(cx, args.get(0));
    JSAutoStableChars chars(cx);

    if (str.IsEmpty() || !chars.initTwoByte(cx, str)) {
        return false;
    }

    JSDisplayNode *node = new JSDisplayNode(DisplayNode::kText);

    node->m_Node.setText(std::u16string(chars.twoByteChars(), chars.length()));

    v8::Local<v8::Object> object = JSDisplayNode::CreateObject(cx, node);

    if (object.IsEmpty()) {
        return false;
    }

    node->m_Data = args.get(1);

    args.rval().setObject(object);

    return true;
}

static bool NodeList(v8::Isolate *cx, JSCallArgs &args, const std::vector<DisplayNode *> &from)
{
    std::vector<v8::Local<v8::Value>> nodes;

    for (DisplayNode *node : from) {
        v8::Local<v8::Object> object = JSDisplayNode::ObjectOf(node);

        if (!object.IsEmpty()) {
            nodes.push_back(object);
        }
    }

    v8::Local<v8::Object> list = JSUtils::NewArray(cx, nodes);

    if (list.IsEmpty()) {
        return false;
    }

    args.rval().setObject(list);

    return true;
}

/*
    takeChanged() : the elements whose box isn't all the tree's (a canvas of their own, or |told|) and whose style, or what they are in their parent, changed since the last call
*/
bool JSDisplayTree::JS_takeChanged(v8::Isolate *cx, JSCallArgs &args)
{
    return NodeList(cx, args, m_Tree->takeChanged());
}

/* takePictures() : the url() of the backgrounds nothing had before the last call, as they are written */
bool JSDisplayTree::JS_takePictures(v8::Isolate *cx, JSCallArgs &args)
{
    std::vector<v8::Local<v8::Value>> urls;

    for (const std::string &url : m_Tree->takePictures()) {
        v8::Local<v8::String> str = JSUtils::NewStringWithEncoding(cx, url.data(), url.size(), "utf8");

        if (str.IsEmpty()) {
            return false;
        }

        urls.push_back(str);
    }

    args.rval().set(JSUtils::NewArray(cx, urls));

    return true;
}

/*
    takeTransitions() : what happened to the CSS transitions and animations since the last call, four values for each : the element,
    0 (run), 1 (start), 2 (end) or 3 (cancel), or for an animation 4 (start), 5 (iteration), 6 (end) or 7 (cancel), the
    property or the name of the animation, the seconds it ran
*/
bool JSDisplayTree::JS_takeTransitions(v8::Isolate *cx, JSCallArgs &args)
{
    std::vector<v8::Local<v8::Value>> values;

    for (const Graphics::DisplayTree::Transition &one : m_Tree->takeTransitions()) {
        v8::Local<v8::Object> node = JSDisplayNode::ObjectOf(one.node);
        v8::Local<v8::String> name = JSUtils::NewStringWithEncoding(cx, one.property.data(), one.property.size(), "utf8");

        if (name.IsEmpty()) {
            return false;
        }

        if (node.IsEmpty()) {
            continue;
        }

        values.push_back(node);
        values.push_back(v8::Integer::NewFromUnsigned(cx, one.step));
        values.push_back(name);
        values.push_back(v8::Number::New(cx, one.elapsed));
    }

    args.rval().set(JSUtils::NewArray(cx, values));

    return true;
}

/* now() : the time of the transitions and of the animations, in seconds */
bool JSDisplayTree::JS_now(v8::Isolate *, JSCallArgs &args)
{
    args.rval().setNumber(m_Tree->now());

    return true;
}

/* setPicture(url, image) : one of these, loaded. The boxes that have it are painted again. */
bool JSDisplayTree::JS_setPicture(v8::Isolate *cx, JSCallArgs &args)
{
    std::string url;

    if (!ToUtf8(cx, args.get(0), &url)) {
        return false;
    }

    std::shared_ptr<Graphics::BoxImage> image = ToBoxImage(cx, args.get(1));

    if (!image) {
        return false;
    }

    m_Tree->setPicture(url, std::move(image));

    return true;
}

/* takeFonts() : what texts need of the @font-face rules since the last call, two values for each : a number, for fontLoaded(), and an URL */
bool JSDisplayTree::JS_takeFonts(v8::Isolate *cx, JSCallArgs &args)
{
    std::vector<v8::Local<v8::Value>> values;

    for (const Graphics::FontFaces::Wanted &one : Graphics::FontFaces::Get()->takeWanted(m_Tree.get())) {
        v8::Local<v8::String> url = JSUtils::NewStringWithEncoding(cx, one.url.data(), one.url.size(), "utf8");

        if (url.IsEmpty()) {
            return false;
        }

        values.push_back(v8::Number::New(cx, one.face));
        values.push_back(url);
    }

    args.rval().set(JSUtils::NewArray(cx, values));

    return true;
}

/*
    fontLoaded(number, buffer) : what was at an URL of takeFonts(), an ArrayBuffer, or null when it can't be read. The texts are
    made again with it (true) ; when it's not a font, takeFonts() gives the next source of the rule.
*/
bool JSDisplayTree::JS_fontLoaded(v8::Isolate *cx, JSCallArgs &args)
{
    uint32_t number;
    const void *data = nullptr;
    size_t length    = 0;
    std::string family;

    if (!JSUtils::ToUint32(cx, args.get(0), &number)) {
        return false;
    }

    if (args.get(1)->IsArrayBuffer()) {
        v8::Local<v8::ArrayBuffer> buffer = args[1].As<v8::ArrayBuffer>();

        data   = buffer->Data();
        length = buffer->ByteLength();
    }

    const bool changed = Graphics::FontFaces::Get()->loaded(number, data, length, &family);

    if (changed) {
        Frontend::Context::GetObject<Frontend::Context>(cx)->fontsChanged(family);
    }

    args.rval().setBoolean(changed);

    return true;
}

/* takeScrolled() : the nodes that were scrolled since the last call, by the wheel, their bar or a script */
bool JSDisplayTree::JS_takeScrolled(v8::Isolate *cx, JSCallArgs &args)
{
    return NodeList(cx, args, m_Tree->takeScrolled());
}

/*
    scrollBarEvent(type, x, y, button) : what the mouse does, for the bars of the boxes that scroll. |type| is the
    one of the event of a canvas, or "mouseleave". Gives the node whose bar took it, null for none.
*/
bool JSDisplayTree::JS_scrollBarEvent(v8::Isolate *cx, JSCallArgs &args)
{
    std::string type;
    double x = 0, y = 0, button = 0;

    if (!ToUtf8(cx, args.get(0), &type) || (!args.get(1)->IsUndefined() && !JSUtils::ToNumber(cx, args[1], &x))
        || (!args.get(2)->IsUndefined() && !JSUtils::ToNumber(cx, args[2], &y))
        || (!args.get(3)->IsUndefined() && !JSUtils::ToNumber(cx, args[3], &button))) {
        return false;
    }

    const DisplayTree::BarEvent event = type == "mousemove" ? DisplayTree::kMove : type == "mousedown" ? DisplayTree::kPress
                                        : type == "mouseup" ? DisplayTree::kRelease : type == "mousewheel" ? DisplayTree::kWheel
                                        : type == "mouseleave" ? DisplayTree::kLeave : DisplayTree::kOther;

    args.rval().setObjectOrNull(
        JSDisplayNode::ObjectOf(m_Tree->barEvent(event, x, y, button >= 0 && button < 32 ? static_cast<int>(button) : 0)));

    return true;
}

/* scrollBarOf(node) : the bar of a box, for tests : { opacity, wide, top, size, left, width, height }, null without one */
bool JSDisplayTree::JS_scrollBarOf(v8::Isolate *cx, JSCallArgs &args)
{
    JSDisplayNode *node = args.get(0)->IsObject() ? JSDisplayNode::GetInstance(args[0].As<v8::Object>()) : nullptr;
    DisplayTree::BarInfo info;

    if (!node || !DisplayTree::BarInfoOf(&node->m_Node, &info)) {
        args.rval().setNull();
        return true;
    }

    v8::Local<v8::Object> obj = JSUtils::NewObject(cx);
    const std::pair<const char *, double> values[] = {
        { "opacity", info.opacity }, { "top", info.top }, { "size", info.size },
        { "left", info.left }, { "offset", info.offset }, { "width", info.width }, { "height", info.height }
    };

    for (const auto &value : values) {
        if (!JSUtils::SetProperty(cx, obj, value.first, v8::Number::New(cx, value.second))) {
            return false;
        }
    }

    if (!JSUtils::SetProperty(cx, obj, "wide", v8::Boolean::New(cx, info.wide))) {
        return false;
    }

    args.rval().setObject(obj);

    return true;
}

bool JSDisplayTree::JSGetter_root(v8::Isolate *cx, JSRval vp)
{
    vp.setObjectOrNull(m_Root);

    return true;
}

bool JSDisplayTree::JSGetter_paragraphsBuilt(v8::Isolate *cx, JSRval vp)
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
        CLASSMAPPER_FN(JSDisplayTree, takePictures, 0),
        CLASSMAPPER_FN(JSDisplayTree, takeTransitions, 0),
        CLASSMAPPER_FN(JSDisplayTree, now, 0),
        CLASSMAPPER_FN(JSDisplayTree, setPicture, 2),
        CLASSMAPPER_FN(JSDisplayTree, takeFonts, 0),
        CLASSMAPPER_FN(JSDisplayTree, fontLoaded, 2),
        CLASSMAPPER_FN(JSDisplayTree, takeScrolled, 0),
        CLASSMAPPER_FN(JSDisplayTree, scrollBarEvent, 1),
        CLASSMAPPER_FN(JSDisplayTree, scrollBarOf, 1),
        CLASSMAPPER_FN(JSDisplayTree, addSheet, 1),
        CLASSMAPPER_FN(JSDisplayTree, removeSheet, 1),
        CLASSMAPPER_FN(JSDisplayTree, clearSheets, 0),
        CLASSMAPPER_FN(JSDisplayTree, matchMedia, 1),
        CLASSMAPPER_FN(JSDisplayTree, createElement, 1),
        CLASSMAPPER_FN(JSDisplayTree, createText, 1),
        CLASSMAPPER_FN(JSDisplayTree, createHolder, 2),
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

void JSDisplayTree::RegisterAllObjects(v8::Isolate *cx)
{
    JSDisplayStyle::ExposeClass(cx, "DisplayStyle");
    JSDisplayNode::ExposeClass(cx, "DisplayNode", 0, JSDisplayNode::kJSTracer_ExposeFlag);
    JSDisplayTree::ExposeClass(cx, "DisplayTree", 0, kJSTracer_ExposeFlag);
}
// }}}

} // namespace Binding
} // namespace Nidium
