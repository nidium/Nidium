/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <cmath>
#include "Binding/JSCanvas.h"

#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <strings.h>

#include <yoga/node/Node.h>

#include "Graphics/SkiaContext.h"
#include "Graphics/Canvas3DContext.h"
#include "Graphics/CanvasHandler.h"
#include "Graphics/Image.h"
#include "Graphics/YogaEnums.h"
#include "Interface/SystemInterface.h"
#include "Binding/JSCanvas2DContext.h"
#include "Binding/JSBackgroundEffect.h"
#include "Binding/JSBoxStyle.h"
#include "Binding/JSParagraph.h"
#ifdef NIDIUM_WEBGL_ENABLED
#include "Binding/JSWebGL.h"
#endif
#ifdef NIDIUM_WEBGPU
#include "Binding/JSWebGPUCanvas.h"
#endif
#include "Binding/JSEvents.h"
#include "Binding/JSUtils.h"
#include "Binding/JSWindow.h"
#include "Core/Utils.h"

#include "Binding/JSApi.h"

using Nidium::Core::SharedMessages;
using Nidium::Interface::UIInterface;
using Nidium::Graphics::CanvasContext;
using Nidium::Graphics::Canvas3DContext;
using Nidium::Graphics::CanvasHandler;
using Nidium::Graphics::Rect;
using Nidium::Frontend::Context;
using Nidium::Frontend::InputEvent;
using Nidium::Core::Events;

namespace Nidium {
namespace Binding {

static struct nidium_cursors
{
    const char *str;
    UIInterface::CURSOR_TYPE type;
} nidium_cursors_list[] = {
    { "default", UIInterface::ARROW },
    { "arrow", UIInterface::ARROW },
    /* The names of CSS first : they are what the cursor is read as */
    { "text", UIInterface::BEAM },
    { "beam", UIInterface::BEAM },
    { "pointer", UIInterface::POINTING },
    /* A name is found by its beginning : "grabbing" before "grab" */
    { "grabbing", UIInterface::CLOSEDHAND },
    { "grab", UIInterface::OPENHAND },
    { "drag", UIInterface::CLOSEDHAND },
    { "none", UIInterface::HIDDEN },
    { "hidden", UIInterface::HIDDEN },
    { "crosshair", UIInterface::CROSS },
    { "col-resize", UIInterface::RESIZELEFTRIGHT },
    { "ew-resize", UIInterface::RESIZELEFTRIGHT },
    { "row-resize", UIInterface::RESIZEUPDOWN },
    { "ns-resize", UIInterface::RESIZEUPDOWN },
    { "w-resize", UIInterface::RESIZELEFT },
    { "e-resize", UIInterface::RESIZERIGHT },
    { "n-resize", UIInterface::RESIZEUP },
    { "s-resize", UIInterface::RESIZEDOWN },
    { NULL, UIInterface::ARROW },
};


// }}}

// {{{ Implementation


void JSCanvas::JS_show()
{
    m_CanvasHandler->setHidden(false);
}

void JSCanvas::JS_hide()
{
    m_CanvasHandler->setHidden(true);
}

void JSCanvas::JS_clear()
{
    if (m_CanvasHandler->m_Context) {
        m_CanvasHandler->m_Context->clear(0x00000000);
    }
}

void JSCanvas::JS_setZoom(double zoom)
{
    m_CanvasHandler->setZoom(zoom);
}

void JSCanvas::JS_setScale(double x, double y)
{
    m_CanvasHandler->setScale(x, y);
}

// {{{ setLayout()
namespace {

/* A length of CSS : a number of pixels, "50%", "auto", or nothing */
struct LayoutLength
{
    enum Kind { kUndefined, kPoints, kPercent, kAuto } kind = kUndefined;
    float value = 0;
};

bool ToLayoutLength(v8::Isolate *cx, v8::Local<v8::Value> val, LayoutLength *out);

bool ReadLayoutLength(v8::Isolate *cx, v8::Local<v8::Object> style, const char *name, LayoutLength *out)
{
    v8::Local<v8::Value> val;

    *out = LayoutLength();

    if (!JSUtils::GetProperty(cx, style, name, &val)) {
        return false;
    }

    return ToLayoutLength(cx, val, out);
}

bool ToLayoutLength(v8::Isolate *cx, v8::Local<v8::Value> val, LayoutLength *out)
{
    *out = LayoutLength();

    if (val->IsNumber()) {
        if (!std::isnan(val.As<v8::Number>()->Value())) {
            out->kind  = LayoutLength::kPoints;
            out->value = static_cast<float>(val.As<v8::Number>()->Value());
        }
    } else if (val->IsString()) {
        v8::Local<v8::String> str = val.As<v8::String>();
        JSAutoByteString text(cx, str);

        if (!text.ptr()) {
            return false;
        }

        if (strcmp(text.ptr(), "auto") == 0) {
            out->kind = LayoutLength::kAuto;
        } else {
            char *end   = nullptr;
            double number = strtod(text.ptr(), &end);

            if (end != text.ptr() && !std::isnan(number)) {
                out->kind  = *end == '%' ? LayoutLength::kPercent : LayoutLength::kPoints;
                out->value = static_cast<float>(number);
            }
        }
    }

    return true;
}

/* A keyword : an empty string when the property isn't one */
bool ReadLayoutKeyword(v8::Isolate *cx, v8::Local<v8::Object> style, const char *name, std::string *out)
{
    v8::Local<v8::Value> val;

    out->clear();

    if (!JSUtils::GetProperty(cx, style, name, &val)) {
        return false;
    }

    if (val->IsString()) {
        v8::Local<v8::String> str = val.As<v8::String>();
        JSAutoByteString text(cx, str);

        if (!text.ptr()) {
            return false;
        }

        *out = text.ptr();
    }

    return true;
}

bool ReadLayoutNumber(v8::Isolate *cx, v8::Local<v8::Object> style, const char *name, float fallback, float *out)
{
    v8::Local<v8::Value> val;

    if (!JSUtils::GetProperty(cx, style, name, &val)) {
        return false;
    }

    *out = val->IsNumber() && !std::isnan(val.As<v8::Number>()->Value()) ? static_cast<float>(val.As<v8::Number>()->Value()) : fallback;

    return true;
}

YGAlign LayoutAlign(const std::string &value, YGAlign fallback)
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

} // namespace

/*
    The style of the box of the canvas for Yoga, with the names, the values
    and the meanings of CSS : what the DOM gives its boxes. Every property is
    set : one that isn't in |style| goes back to its initial value. Unlike
    the properties of the canvas ("position", "left"...), nothing here is
    kept by the canvas nor changed by what it knows of positions.
*/
/*
    setMeasure(paragraph) : the canvas gets the size of this text, for the
    width its parent gives it. Called again when the text changed. null :
    the canvas is sized by its style again.
*/
void JSCanvas::JS_setMeasure(JSParagraph *paragraph)
{
    m_CanvasHandler->setMeasure(paragraph ? paragraph->paragraph() : nullptr);
}

/*
    setBox(style, paragraph) : the canvas is a box of CSS, which paints what
    the BoxStyle says and the text inside its paddings and its borders (the
    ones of its layout), without a "paint" event. Either can be null, with
    both the canvas isn't a box anymore. requestPaint() when the text
    changed. A canvas that has a context can't be a box.
*/
bool JSCanvas::JS_setBox(v8::Isolate *cx, JSCallArgs &args)
{
    JSBoxStyle *style      = nullptr;
    JSParagraph *paragraph = nullptr;
    v8::Local<v8::Value> first = args.get(0), second = args.get(1);

    if (first->IsObject()) {
        style = JSBoxStyle::GetInstance(first.As<v8::Object>());
    }

    if (second->IsObject()) {
        paragraph = JSParagraph::GetInstance(second.As<v8::Object>());
    }

    if ((!style && !first->IsNullOrUndefined()) || (!paragraph && !second->IsNullOrUndefined())) {
        JSUtils::ReportError(cx, "setBox() expects a BoxStyle and a Paragraph, or null");
        return false;
    }

    if (!m_CanvasHandler->setBox(style ? style->style() : nullptr, paragraph ? paragraph->paragraph() : nullptr)) {
        JSUtils::ReportError(cx, "setBox() : the canvas already has a context, or a surface with its own size");
        return false;
    }

    return true;
}

/*
    setLayoutPosition(left, top) : the "left" and "top" of the style given by
    setLayout(), alone (setLayout() replaces the whole style)
*/
void JSCanvas::JS_setLayoutPosition(double left, double top)
{
    YGNodeStyleSetPosition(m_CanvasHandler->m_YogaRef, YGEdgeLeft, left);
    YGNodeStyleSetPosition(m_CanvasHandler->m_YogaRef, YGEdgeTop, top);
}

/*
    setSurfaceSize(width, height) : the surface of the canvas has this many
    pixels, whatever its layout is, and is stretched to the canvas when
    it's displayed : the bitmap of a <canvas> of HTML. A unit of its
    contexts is then a pixel of the surface, not a point of the display.
    False (and nothing changes) for a canvas that got a context before.
*/
bool JSCanvas::JS_setSurfaceSize(int32_t width, int32_t height)
{
    return m_CanvasHandler->setSurfaceSize(width, height);
}

Graphics::Image *JSCanvas::Snapshot(Graphics::CanvasContext *context)
{
    if (context == nullptr) {
        return nullptr;
    }

    switch (context->getContextType()) {
        case CanvasContext::CONTEXT_2D: {
            sk_sp<SkSurface> surface = static_cast<Canvas2DContext *>(context)->getSkiaContext()->getSurface();

            return surface ? Graphics::Image::CreateFromSurface(surface) : nullptr;
        }
        case CanvasContext::CONTEXT_WEBGL: {
            /*
                The drawing buffer, as readPixels() gives it : the rows from
                the bottom, and colors that are what the application wrote
                (multiplied by their alpha unless it said otherwise)
            */
            Canvas3DContext *webgl = static_cast<Canvas3DContext *>(context);
            int width = 0, height = 0;

            webgl->getSize(&width, &height);

            const uint8_t *pixels = width > 0 && height > 0 ? webgl->getPixels() : nullptr;

            if (pixels == nullptr) {
                return nullptr;
            }

            const Canvas3DContext::Attributes &attributes = webgl->getAttributes();
            size_t rowBytes  = static_cast<size_t>(width) * 4;
            sk_sp<SkData> data = SkData::MakeUninitialized(rowBytes * height);
            uint8_t *rows    = static_cast<uint8_t *>(data->writable_data());

            for (int row = 0; row < height; row++) {
                memcpy(rows + row * rowBytes, pixels + (height - 1 - row) * rowBytes, rowBytes);
            }

            SkImageInfo info = SkImageInfo::Make(width, height, kRGBA_8888_SkColorType,
                                                 !attributes.alpha ? kOpaque_SkAlphaType
                                                 : attributes.premultipliedAlpha ? kPremul_SkAlphaType
                                                                                 : kUnpremul_SkAlphaType);

            return Graphics::Image::CreateFromSkImage(SkImages::RasterFromData(info, data, rowBytes));
        }
        default:
            return nullptr;
    }
}

/*
    toDataURL() : what the canvas has, as a PNG in a data: URL (the one type
    HTML asks for). "data:," when it has nothing to read.
*/
v8::Local<v8::String> JSCanvas::JS_toDataURL(v8::Isolate *cx)
{
    static const char kEmpty[]  = "data:,";
    static const char kPrefix[] = "data:image/png;base64,";
    Graphics::Image *image = Snapshot(m_CanvasHandler->getContext());
    sk_sp<SkData> png      = image ? image->getPNG() : nullptr;

    delete image;

    if (!png || png->size() == 0) {
        return JSUtils::NewString(cx, kEmpty);
    }

    char *encoded = Core::Utils::B64Encode(png->bytes(), png->size());

    if (encoded == nullptr) {
        JSUtils::ReportOutOfMemory(cx);
        return {};
    }

    std::string url(kPrefix);

    url += encoded;
    free(encoded);

    return JSUtils::NewStringLatin1(cx, url.data(), url.size());
}

/*
    setLayoutLength(which, value) : one length of the style given by
    setLayout(), alone, with the same values (a number of pixels, "50%",
    "auto", undefined). |which| : 0 to 3 for "top", "right", "bottom" and
    "left", 4 "width", 5 "height", 6 "minWidth", 7 "minHeight", 8 "maxWidth",
    9 "maxHeight". What an animation changes at each frame : setLayout()
    reads some forty properties.
*/
void JSCanvas::JS_setLayoutLength(v8::Isolate *cx, int32_t which, v8::Local<v8::Value> value)
{
    static const YGEdge edges[] = { YGEdgeTop, YGEdgeRight, YGEdgeBottom, YGEdgeLeft };
    YGNodeRef node = m_CanvasHandler->m_YogaRef;
    LayoutLength length;

    if (!NIDIUM_JS_QUIET(cx, ToLayoutLength(cx, value, &length))) {
        return;
    }

    const bool points = length.kind == LayoutLength::kPoints, percent = length.kind == LayoutLength::kPercent;

    switch (which) {
        case 0: case 1: case 2: case 3:
            if (points) {
                YGNodeStyleSetPosition(node, edges[which], length.value);
            } else if (percent) {
                YGNodeStyleSetPositionPercent(node, edges[which], length.value);
            } else {
                YGNodeStyleSetPositionAuto(node, edges[which]);
            }
            break;
        case 4:
            if (points) {
                YGNodeStyleSetWidth(node, length.value);
            } else if (percent) {
                YGNodeStyleSetWidthPercent(node, length.value);
            } else {
                YGNodeStyleSetWidthAuto(node);
            }
            break;
        case 5:
            if (points) {
                YGNodeStyleSetHeight(node, length.value);
            } else if (percent) {
                YGNodeStyleSetHeightPercent(node, length.value);
            } else {
                YGNodeStyleSetHeightAuto(node);
            }
            break;
#define LAYOUT_LIMIT(index, setter) \
        case index: \
            if (percent) { \
                setter##Percent(node, length.value); \
            } else { \
                setter(node, points ? length.value : YGUndefined); \
            } \
            break;
        LAYOUT_LIMIT(6, YGNodeStyleSetMinWidth)
        LAYOUT_LIMIT(7, YGNodeStyleSetMinHeight)
        LAYOUT_LIMIT(8, YGNodeStyleSetMaxWidth)
        LAYOUT_LIMIT(9, YGNodeStyleSetMaxHeight)
#undef LAYOUT_LIMIT
        default:
            break;
    }
}

/*
    layoutWidth, layoutHeight, layoutLeft, layoutTop : what the last layout
    gave the canvas, in its parent (getDimensions() without an object). NaN
    before the first layout.
*/
#define LAYOUT_GETTER(name, function)                                        \
    bool JSCanvas::JSGetter_##name(v8::Isolate *cx, JSRval vp) \
    {                                                                        \
        vp.setNumber(static_cast<double>(function(m_CanvasHandler->m_YogaRef))); \
                                                                             \
        return true;                                                         \
    }

LAYOUT_GETTER(layoutWidth, YGNodeLayoutGetWidth)
LAYOUT_GETTER(layoutHeight, YGNodeLayoutGetHeight)
LAYOUT_GETTER(layoutLeft, YGNodeLayoutGetLeft)
LAYOUT_GETTER(layoutTop, YGNodeLayoutGetTop)
#undef LAYOUT_GETTER

bool JSCanvas::JS_setLayout(v8::Isolate *cx, JSCallArgs &args)
{
    if (!args[0]->IsObject()) {
        JSUtils::ReportError(cx, "setLayout() expects an object");
        return false;
    }

    return ApplyLayout(cx, m_CanvasHandler, args[0].As<v8::Object>());
}

bool JSCanvas::ApplyLayout(v8::Isolate *cx,
                           Graphics::CanvasHandler *handler,
                           v8::Local<v8::Object> style)
{
    /*
        Another canvas : its style is copied. Many boxes have the same
        style, which is then read once, on a canvas kept for that.
    */
    if (JSCanvas::InstanceOf(style)) {
        Graphics::CanvasHandler *from = JSCanvas::GetInstanceUnsafe(style)->getHandler();

        if (from != nullptr && from != handler) {
            handler->setLayoutFrom(from->m_YogaRef, !from->canOverflow());
        }

        return true;
    }

    /*
        The boxes of CSS are laid out as the specification says : without
        what the configuration of the other canvases keeps of the old Yoga
    */
    YGNodeRef node = handler->m_YogaRef;
    bool fixed = false, clips = false;

    if (YGNodeGetConfig(node) != Graphics::CanvasHandler::StandardLayoutConfig()) {
        YGNodeSetConfig(node, Graphics::CanvasHandler::StandardLayoutConfig());
    }

    if (!ReadLayout(cx, style, node, &fixed, &clips)) {
        return false;
    }

    /* Fixed : not scrolled with what its parent has. What is out of the box is drawn unless the canvas clips its content */
    handler->setFixedInParent(fixed);
    handler->setClipsContent(clips);

    if (!handler->m_ContentHasEdges) {
        handler->m_ContentHasEdges = true;
        handler->spilled();
    }

    return true;
}

bool JSCanvas::ReadLayout(v8::Isolate *cx, v8::Local<v8::Object> style, YGNodeRef node, bool *fixed, bool *clips)
{
    static const struct { const char *suffix; YGEdge edge; } edges[] = {
        { "Top", YGEdgeTop }, { "Right", YGEdgeRight }, { "Bottom", YGEdgeBottom }, { "Left", YGEdgeLeft }
    };

    LayoutLength length;
    std::string keyword;
    float number;
    char name[32];

    if (!ReadLayoutKeyword(cx, style, "position", &keyword)) {
        return false;
    }

    YGNodeStyleSetPositionType(node, keyword == "absolute" || keyword == "fixed" ? YGPositionTypeAbsolute
                                     : keyword == "relative" || keyword == "sticky" ? YGPositionTypeRelative
                                     : YGPositionTypeStatic);
    *fixed = keyword == "fixed";

    if (!ReadLayoutKeyword(cx, style, "display", &keyword)) {
        return false;
    }

    YGNodeStyleSetDisplay(node, keyword == "none" ? YGDisplayNone
                                : keyword == "contents" ? YGDisplayContents : YGDisplayFlex);

    if (!ReadLayoutKeyword(cx, style, "boxSizing", &keyword)) {
        return false;
    }

    YGNodeStyleSetBoxSizing(node, keyword == "content-box" ? YGBoxSizingContentBox : YGBoxSizingBorderBox);

    if (!ReadLayoutKeyword(cx, style, "overflow", &keyword)) {
        return false;
    }

    *clips = keyword == "hidden" || keyword == "scroll";
    YGNodeStyleSetOverflow(node, keyword == "hidden" ? YGOverflowHidden
                                 : keyword == "scroll" ? YGOverflowScroll : YGOverflowVisible);

    if (!ReadLayoutKeyword(cx, style, "flexDirection", &keyword)) {
        return false;
    }

    YGNodeStyleSetFlexDirection(node, keyword == "row" ? YGFlexDirectionRow
                                      : keyword == "row-reverse" ? YGFlexDirectionRowReverse
                                      : keyword == "column-reverse" ? YGFlexDirectionColumnReverse
                                      : YGFlexDirectionColumn);

    if (!ReadLayoutKeyword(cx, style, "flexWrap", &keyword)) {
        return false;
    }

    YGNodeStyleSetFlexWrap(node, keyword == "wrap" ? YGWrapWrap
                                 : keyword == "wrap-reverse" ? YGWrapWrapReverse : YGWrapNoWrap);

    if (!ReadLayoutKeyword(cx, style, "justifyContent", &keyword)) {
        return false;
    }

    YGNodeStyleSetJustifyContent(node, keyword == "center" ? YGJustifyCenter
                                       : keyword == "flex-end" || keyword == "end" ? YGJustifyFlexEnd
                                       : keyword == "space-between" ? YGJustifySpaceBetween
                                       : keyword == "space-around" ? YGJustifySpaceAround
                                       : keyword == "space-evenly" ? YGJustifySpaceEvenly : YGJustifyFlexStart);

    if (!ReadLayoutKeyword(cx, style, "alignItems", &keyword)) {
        return false;
    }

    YGNodeStyleSetAlignItems(node, LayoutAlign(keyword, YGAlignStretch));

    if (!ReadLayoutKeyword(cx, style, "alignSelf", &keyword)) {
        return false;
    }

    YGNodeStyleSetAlignSelf(node, LayoutAlign(keyword, YGAlignAuto));

    if (!ReadLayoutKeyword(cx, style, "alignContent", &keyword)) {
        return false;
    }

    YGNodeStyleSetAlignContent(node, LayoutAlign(keyword, YGAlignFlexStart));

    if (!ReadLayoutNumber(cx, style, "flexGrow", 0, &number)) {
        return false;
    }

    YGNodeStyleSetFlexGrow(node, number);

    if (!ReadLayoutNumber(cx, style, "flexShrink", 1, &number)) {
        return false;
    }

    YGNodeStyleSetFlexShrink(node, number);

    if (!ReadLayoutNumber(cx, style, "aspectRatio", YGUndefined, &number)) {
        return false;
    }

    YGNodeStyleSetAspectRatio(node, number);

    if (!ReadLayoutLength(cx, style, "flexBasis", &length)) {
        return false;
    }

    switch (length.kind) {
        case LayoutLength::kPoints: YGNodeStyleSetFlexBasis(node, length.value); break;
        case LayoutLength::kPercent: YGNodeStyleSetFlexBasisPercent(node, length.value); break;
        default: YGNodeStyleSetFlexBasisAuto(node); break;
    }

    if (!ReadLayoutLength(cx, style, "width", &length)) {
        return false;
    }

    switch (length.kind) {
        case LayoutLength::kPoints: YGNodeStyleSetWidth(node, length.value); break;
        case LayoutLength::kPercent: YGNodeStyleSetWidthPercent(node, length.value); break;
        default: YGNodeStyleSetWidthAuto(node); break;
    }

    if (!ReadLayoutLength(cx, style, "height", &length)) {
        return false;
    }

    switch (length.kind) {
        case LayoutLength::kPoints: YGNodeStyleSetHeight(node, length.value); break;
        case LayoutLength::kPercent: YGNodeStyleSetHeightPercent(node, length.value); break;
        default: YGNodeStyleSetHeightAuto(node); break;
    }

#define LAYOUT_LIMIT(property, setter) \
    if (!ReadLayoutLength(cx, style, property, &length)) { \
        return false; \
    } \
    if (length.kind == LayoutLength::kPercent) { \
        setter##Percent(node, length.value); \
    } else { \
        setter(node, length.kind == LayoutLength::kPoints ? length.value : YGUndefined); \
    }

    LAYOUT_LIMIT("minWidth", YGNodeStyleSetMinWidth)
    LAYOUT_LIMIT("minHeight", YGNodeStyleSetMinHeight)
    LAYOUT_LIMIT("maxWidth", YGNodeStyleSetMaxWidth)
    LAYOUT_LIMIT("maxHeight", YGNodeStyleSetMaxHeight)
#undef LAYOUT_LIMIT

    if (!ReadLayoutLength(cx, style, "rowGap", &length)) {
        return false;
    }

    if (length.kind == LayoutLength::kPercent) {
        YGNodeStyleSetGapPercent(node, YGGutterRow, length.value);
    } else {
        YGNodeStyleSetGap(node, YGGutterRow, length.kind == LayoutLength::kPoints ? length.value : 0);
    }

    if (!ReadLayoutLength(cx, style, "columnGap", &length)) {
        return false;
    }

    if (length.kind == LayoutLength::kPercent) {
        YGNodeStyleSetGapPercent(node, YGGutterColumn, length.value);
    } else {
        YGNodeStyleSetGap(node, YGGutterColumn, length.kind == LayoutLength::kPoints ? length.value : 0);
    }

    for (const auto &edge : edges) {
        /* "top", "right"... : where the box is, or how far it's moved */
        snprintf(name, sizeof(name), "%c%s", tolower(edge.suffix[0]), edge.suffix + 1);

        if (!ReadLayoutLength(cx, style, name, &length)) {
            return false;
        }

        switch (length.kind) {
            case LayoutLength::kPoints: YGNodeStyleSetPosition(node, edge.edge, length.value); break;
            case LayoutLength::kPercent: YGNodeStyleSetPositionPercent(node, edge.edge, length.value); break;
            default: YGNodeStyleSetPositionAuto(node, edge.edge); break;
        }

        snprintf(name, sizeof(name), "margin%s", edge.suffix);

        if (!ReadLayoutLength(cx, style, name, &length)) {
            return false;
        }

        switch (length.kind) {
            case LayoutLength::kPoints: YGNodeStyleSetMargin(node, edge.edge, length.value); break;
            case LayoutLength::kPercent: YGNodeStyleSetMarginPercent(node, edge.edge, length.value); break;
            case LayoutLength::kAuto: YGNodeStyleSetMarginAuto(node, edge.edge); break;
            default: YGNodeStyleSetMargin(node, edge.edge, 0); break;
        }

        snprintf(name, sizeof(name), "padding%s", edge.suffix);

        if (!ReadLayoutLength(cx, style, name, &length)) {
            return false;
        }

        if (length.kind == LayoutLength::kPercent) {
            YGNodeStyleSetPaddingPercent(node, edge.edge, length.value);
        } else {
            YGNodeStyleSetPadding(node, edge.edge, length.kind == LayoutLength::kPoints ? length.value : 0);
        }

        snprintf(name, sizeof(name), "border%sWidth", edge.suffix);

        if (!ReadLayoutLength(cx, style, name, &length)) {
            return false;
        }

        YGNodeStyleSetBorder(node, edge.edge, length.kind == LayoutLength::kPoints ? length.value : 0);
    }

    return true;
}
// }}}

bool JSCanvas::JS_getDimensions(v8::Isolate *cx, JSCallArgs &args)
{
    float width = NAN, height = NAN, left = NAN, top = NAN, aleft = NAN, atop = NAN;
    bool nocheck = false;

    if (args.length() >= 1 && args[0]->IsBoolean()) {
        nocheck = args[0]->IsTrue();
    }

    if (!m_CanvasHandler->getDimensions(&width, &height, &left,
        &top, &aleft, &atop)) {

        if (!nocheck) {
            width = height = left = top = aleft = atop = top = NAN;
        }
    }

    v8::Local<v8::Object> out = JSUtils::NewObject(cx);

    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "width", width);
    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "height", height);
    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "left", left);
    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "top", top);

    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "aleft", aleft);
    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "atop", atop);

    args.rval().setObject(out);

    return true;
}

void JSCanvas::JS_setSize(double width, double height)
{
    m_CanvasHandler->setSize(width, height);
}

void JSCanvas::JS_removeFromParent()
{
    m_CanvasHandler->removeFromParent();
}

bool JSCanvas::JS_bringToFront()
{
    return m_CanvasHandler->bringToFront();
}

bool JSCanvas::JS_sendToBack()
{
    return m_CanvasHandler->sendToBack();
}

bool JSCanvas::JS_getParent(v8::Isolate *cx, JSCallArgs &args)
{
    /* A canvas nothing refers to anymore can be dead and not deleted yet */
    args.rval().setObjectOrNull(LiveObject(m_CanvasHandler->getParent()));

    return true;
}

bool JSCanvas::JS_getFirstChild(v8::Isolate *cx, JSCallArgs &args)
{
    /* A canvas nothing refers to anymore can be dead and not deleted yet */
    args.rval().setObjectOrNull(LiveObject(m_CanvasHandler->getFirstChild()));

    return true;
}

bool JSCanvas::JS_getLastChild(v8::Isolate *cx, JSCallArgs &args)
{
    /* A canvas nothing refers to anymore can be dead and not deleted yet */
    args.rval().setObjectOrNull(LiveObject(m_CanvasHandler->getLastChild()));

    return true;
}

bool JSCanvas::JS_getNextSibling(v8::Isolate *cx, JSCallArgs &args)
{
    /* A canvas nothing refers to anymore can be dead and not deleted yet */
    args.rval().setObjectOrNull(LiveObject(m_CanvasHandler->getNextSibling()));

    return true;
}

bool JSCanvas::JS_getPrevSibling(v8::Isolate *cx, JSCallArgs &args)
{
    /* A canvas nothing refers to anymore can be dead and not deleted yet */
    args.rval().setObjectOrNull(LiveObject(m_CanvasHandler->getPrevSibling()));

    return true;
}

bool JSCanvas::JS_getChildren(v8::Isolate *cx, JSCallArgs &args)
{
    uint32_t i;
    int32_t count = m_CanvasHandler->countChildren();

    if (!count) {
        v8::Local<v8::Object> retObj = JSUtils::NewArray(cx, 0);
        args.rval().setObjectOrNull(retObj);
        return true;
    }

    CanvasHandler *list[count];

    m_CanvasHandler->getChildren(list);
    v8::Local<v8::Object> jlist = JSUtils::NewArray(cx, count);
    for (i = 0; i < count; i++) {
        v8::Local<v8::Value> objVal
            = JSUtils::ObjectOrNullValue(cx, LiveObject(list[i]));
        JSUtils::SetElement(cx, jlist, i, objVal);
    }
    v8::Local<v8::Value> val = jlist;

    args.rval().set(val);

    return true;
}

bool JSCanvas::JS_getVisibleRect(v8::Isolate *cx, JSCallArgs &args)
{
    Rect rect = m_CanvasHandler->getVisibleRect();
    v8::Local<v8::Object> ret = JSUtils::NewObject(cx);

#define SET_PROP(where, name, val)                        \
    JSUtils::DefineProperty(cx, where, (const char *)name, val, \
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE)

    SET_PROP(ret, "left", rect.m_fLeft);
    SET_PROP(ret, "top", rect.m_fTop);
    SET_PROP(ret, "width", nidium_max(0, rect.m_fRight - rect.m_fLeft));
    SET_PROP(ret, "height", nidium_max(0, rect.m_fBottom - rect.m_fTop));
#undef SET_PROP

    args.rval().setObjectOrNull(ret);

    return true;
}

void JSCanvas::JS_setCoordinates(double left, double top)
{
    m_CanvasHandler->p_Left = left;
    m_CanvasHandler->p_Top  = top;
}

bool JSCanvas::JS_addSubCanvas(v8::Isolate *cx, JSCallArgs &args)
{
    CanvasHandler *handler = NULL;
    JSCanvas *csub;

    v8::Local<v8::Object> sub;
    if (!ConvertArgs(cx, args, 1, &sub)) {
        return false;
    }

    if ((csub = JSCanvas::GetInstance(sub)) == NULL) {
        JSUtils::ReportError(cx, "add() First parameter is not a Canvas Object");
        return false;
    }

    if ((handler = csub->getHandler()) == NULL) {
        return true;
    }

    if (m_CanvasHandler == handler) {
        JSUtils::ReportError(cx, "Canvas: Can't add to itself");
        return false;
    }

    m_CanvasHandler->addChild(handler);
    /* Its children are traced by it (jsTrace()) */
    this->nativeLinked();

    return true;
}

bool JSCanvas::JS_insertBefore(v8::Isolate *cx, JSCallArgs &args)
{
    CanvasHandler *handler_insert = NULL, *handler_ref = NULL;

    v8::Local<v8::Object> ref;
    v8::Local<v8::Object> insert;

    if (!ConvertArgs(cx, args, 2, &insert, &ref)) {
        return false;
    }

    if (insert.IsEmpty() || !JSCanvas::InstanceOf(insert)) {
        JSUtils::ReportError(cx, "add() First parameter is not a Canvas Object");
        return false;
    }

    if ((handler_insert = JSCanvas::GetInstanceUnsafe(insert)->getHandler())
        == NULL) {

        return true;
    }

    if (!ref.IsEmpty() && JSCanvas::InstanceOf(ref)) {
        handler_ref = JSCanvas::GetInstanceUnsafe(ref)->getHandler();
    }

    if (m_CanvasHandler == handler_insert) {
        JSUtils::ReportError(cx, "Canvas: Can't add to itself");
        return false;
    }

    m_CanvasHandler->insertBefore(handler_insert, handler_ref);
    /* Its children are traced by it (jsTrace()) */
    this->nativeLinked();

    return true;
}

bool JSCanvas::JS_insertAfter(v8::Isolate *cx, JSCallArgs &args)
{
    CanvasHandler *handler_insert = NULL, *handler_ref = NULL;

    v8::Local<v8::Object> insert;
    v8::Local<v8::Object> ref;

    if (!ConvertArgs(cx, args, 2, &insert, &ref)) {
        return false;
    }

    if (insert.IsEmpty() || !JSCanvas::InstanceOf(insert)) {
        JSUtils::ReportError(cx, "add() First parameter is not a Canvas Object");
        return false;
    }

    if ((handler_insert = JSCanvas::GetInstanceUnsafe(insert)->getHandler())
        == NULL) {

        return true;
    }

    if (!ref.IsEmpty() && JSCanvas::InstanceOf(ref)) {
        handler_ref = JSCanvas::GetInstanceUnsafe(ref)->getHandler();
    }

    if (m_CanvasHandler == handler_insert) {
        JSUtils::ReportError(cx, "Canvas: Can't add to itself");
        return false;
    }

    m_CanvasHandler->insertAfter(handler_insert, handler_ref);
    /* Its children are traced by it (jsTrace()) */
    this->nativeLinked();

    return true;
}

bool JSCanvas::JS_requestPaint()
{
    m_CanvasHandler->invalidate();

    return true;
}

bool JSCanvas::JS_getContext(v8::Isolate *cx, JSCallArgs &args)
{

    Context *nctx   = Context::GetObject<Frontend::Context>(cx);
    UIInterface *ui = nctx->getUI();

    v8::Local<v8::String> mode = args[0].As<v8::String>();
    JSAutoByteString cmode(cx, mode);
    CanvasContext::mode ctxmode = CanvasContext::CONTEXT_2D;
    /* Of WebGL : 1, or 2 for "webgl2" */
    int version = 1;
    if (strncmp(cmode.ptr(), "2d", 2) == 0) {
        ctxmode = CanvasContext::CONTEXT_2D;
#ifdef NIDIUM_WEBGL_ENABLED
    } else if (strcmp(cmode.ptr(), "webgl") == 0 || strcmp(cmode.ptr(), "experimental-webgl") == 0) {
        ctxmode = CanvasContext::CONTEXT_WEBGL;
#endif
#ifdef NIDIUM_WEBGL_ANGLE
    } else if (strcmp(cmode.ptr(), "webgl2") == 0) {
        /* Only with ANGLE : on the OpenGL of the system it's null, who gets a context believes it has WebGL 2 */
        ctxmode = CanvasContext::CONTEXT_WEBGL;
        version = 2;
#endif
#ifdef NIDIUM_WEBGPU
    } else if (strcmp(cmode.ptr(), "webgpu") == 0) {
        ctxmode = CanvasContext::CONTEXT_WEBGPU;
#endif
    } else {
        args.rval().setNull();
        return true;
    }

    CanvasContext *canvasctx = m_CanvasHandler->getContext();
    v8::Local<v8::Object> JSCanvasCtx;

    /* The context is lazy-created */
    if (canvasctx == NULL) {
        /*
            getContext(type, { surfaceSize: { width, height }, record: true }) :
            what the context is made with, which a canvas that has one
            doesn't read. Without them, what the canvas was told before
            (setSurfaceSize(), ownSurface).
        */
        bool record = !m_CanvasHandler->m_OwnSurface;

        if (args.length() > 1 && args[1]->IsObject()) {
            v8::Local<v8::Object> options = args[1].As<v8::Object>();
            v8::Local<v8::Value> value;

            if (!JSUtils::GetProperty(cx, options, "surfaceSize", &value)) {
                return false;
            }

            if (!value->IsNullOrUndefined()) {
                v8::Local<v8::Value> side;
                double size[2] = { NAN, NAN };

                if (!value->IsObject()) {
                    JSUtils::ReportError(
                        cx, "surfaceSize is an object : { width, height }");
                    return false;
                }

                if (!JSUtils::GetProperty(cx, value.As<v8::Object>(), "width",
                                          &side)
                    || !JSUtils::ToNumber(cx, side, &size[0])
                    || !JSUtils::GetProperty(cx, value.As<v8::Object>(),
                                             "height", &side)
                    || !JSUtils::ToNumber(cx, side, &size[1])) {
                    return false;
                }

                if (!std::isfinite(size[0]) || !std::isfinite(size[1])) {
                    JSUtils::ReportError(
                        cx, "surfaceSize needs a width and a height");
                    return false;
                }

                /* As setSurfaceSize() : at least a pixel, what is too much is the matter of the surface */
                m_CanvasHandler->setSurfaceSize(
                    static_cast<int>(nidium_clamp(size[0], 1., 1e9)),
                    static_cast<int>(nidium_clamp(size[1], 1., 1e9)));
            }

            if (ctxmode == CanvasContext::CONTEXT_2D) {
                if (!JSUtils::GetProperty(cx, options, "record", &value)) {
                    return false;
                }

                if (!value->IsUndefined()) {
                    record = JSUtils::ToBoolean(cx, value);
                }
            }
        }

        /* The getters above are JS, which can have given the canvas a context */
        if (m_CanvasHandler->getContext() != NULL) {
            JSUtils::ReportError(
                cx, "The canvas got a context while its options were read");
            return false;
        }

        /*
            A surface with its own size is pixels that the frame stretches
            to the canvas : a record has none, and would be drawn as it is
        */
        if (m_CanvasHandler->hasSurfaceSize()) {
            record = false;
        }

        if (ctxmode == CanvasContext::CONTEXT_2D) {
            m_CanvasHandler->m_OwnSurface = !record;
        }

        if (isnan(m_CanvasHandler->p_Width.getCachedValue())) {
            m_CanvasHandler->p_Width.setCachedValue(1.f);
        }
        if (isnan(m_CanvasHandler->p_Height.getCachedValue())) {
            m_CanvasHandler->p_Height.setCachedValue(1.f);
        }

        int width = m_CanvasHandler->p_Width.getCachedValue()
                        + (m_CanvasHandler->p_Coating * 2);
        int height = m_CanvasHandler->p_Height.getCachedValue()
                        + (m_CanvasHandler->p_Coating * 2);

        if (m_CanvasHandler->hasSurfaceSize()) {
            /* Its own size, in pixels : the contexts have a ratio of 1 */
            width  = m_CanvasHandler->m_SurfaceWidth;
            height = m_CanvasHandler->m_SurfaceHeight;
        }

        switch (ctxmode) {
            case CanvasContext::CONTEXT_2D: {
                Canvas2DContext *ctx2d = new Canvas2DContext(
                    m_CanvasHandler, cx, width, height, ui, !record);

                if (ctx2d->getSkiaContext() == NULL) {
                    delete ctx2d;
                    JSUtils::ReportError(
                        cx, "Could not create 2D context for this canvas");
                    return false;
                }
                m_CanvasHandler->setContext(ctx2d);

                /* Inherit from the Context glstate */
                ctx2d->setGLState(nctx->getGLState());

                JSCanvasCtx = Canvas2DContext::CreateObject(cx, ctx2d);

                break;
            }
            case CanvasContext::CONTEXT_WEBGL: {
#ifdef NIDIUM_WEBGL_ENABLED
                /* getContext("webgl", { alpha: false, ... }) */
                Canvas3DContext::Attributes attributes;

                if (args.length() > 1 && args[1]->IsObject()) {
                    v8::Local<v8::Object> asked = args[1].As<v8::Object>();
                    v8::Local<v8::Value> value;
                    /* In the order Web IDL reads the members of a dictionary */
                    const struct {
                        const char *name;
                        bool *member;
                    } members[] = {
                        {"alpha", &attributes.alpha}, {"antialias", &attributes.antialias},
                        {"depth", &attributes.depth}, {"premultipliedAlpha", &attributes.premultipliedAlpha},
                        {"preserveDrawingBuffer", &attributes.preserveDrawingBuffer},
                        {"stencil", &attributes.stencil},
                    };

                    for (const auto &member : members) {
                        if (!JSUtils::GetProperty(cx, asked, member.name, &value)) {
                            return false;
                        }

                        if (!value->IsUndefined()) {
                            *member.member = JSUtils::ToBoolean(cx, value);
                        }
                    }
                }

#ifdef NIDIUM_WEBGL_ANGLE
                if (version == 2) {
                    JSWebGL2RenderingContext *ctxWebGL2
                        = new JSWebGL2RenderingContext(m_CanvasHandler, cx, width, height, ui, attributes);

                    /* No GPU that can : null, as the web says, not a context that draws nothing */
                    if (!ctxWebGL2->useANGLE()) {
                        delete ctxWebGL2;
                        args.rval().setNull();
                        return true;
                    }

                    m_CanvasHandler->setContext(static_cast<Canvas3DContext *>(ctxWebGL2));

                    JSCanvasCtx = JSWebGL2RenderingContext::CreateObject(cx, ctxWebGL2);

                    break;
                }
#endif

                JSWebGLRenderingContext *ctxWebGL = new JSWebGLRenderingContext(
                    m_CanvasHandler, cx,
                    width,
                    height,
                    ui, attributes);

#ifdef NIDIUM_WEBGL_ANGLE
                if (!ctxWebGL->useANGLE()) {
                    delete ctxWebGL;
                    args.rval().setNull();
                    return true;
                }
#endif

                m_CanvasHandler->setContext(static_cast<Canvas3DContext *>(ctxWebGL));

                JSCanvasCtx = JSWebGLRenderingContext::CreateObject(cx, ctxWebGL);
#endif
                break;
            }
            case CanvasContext::CONTEXT_WEBGPU: {
#ifdef NIDIUM_WEBGPU
                JSGPUCanvasContext *ctxGPU = new JSGPUCanvasContext(m_CanvasHandler, width, height);

                m_CanvasHandler->setContext(ctxGPU);

                JSCanvasCtx = JSGPUCanvasContext::CreateObject(cx, ctxGPU);
#endif
                break;
            }
            case CanvasContext::CONTEXT_BOX:
                /* Not asked by a name : see setBox() */
                break;
        }

        canvasctx = m_CanvasHandler->getContext();

        assert(!JSCanvasCtx.IsEmpty());

        /*  Protect against GC
            Canvas.slot[0] = context
        */
        JSUtils::SetSlot(m_Instance, 0, JSCanvasCtx);

    } else if (canvasctx->m_Mode != ctxmode
               || (ctxmode == CanvasContext::CONTEXT_WEBGL
                   && static_cast<Canvas3DContext *>(canvasctx)->getAttributes().version != version)) {
        JSUtils::ReportWarning(cx, "Bad context requested");
        /* A mode is requested but another one was already created */
        args.rval().setNull();
        return true;
    } else {
        JSCanvasCtx = canvasctx->getJSInstance();
    }

    args.rval().setObjectOrNull(JSCanvasCtx);

    return true;
}

bool JSCanvas::JS_setContext(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Object> obj = JSUtils::ToObjectOrNull(args[0]);
    if (obj.IsEmpty()) {
        return true;
    }

    CanvasContext *context = Canvas2DContext::GetInstance(obj);

    if (!context) {
        JSUtils::ReportError(
            cx, "setContext() argument must a CanvasRenderingContext2D object");
        return false;
    }

    m_CanvasHandler->setContext(context);

    /*
        If a context was already attached, it's going to be GC'd
        since it's not longer reachable from slot 0.
    */
    v8::Local<v8::Value> slot = obj;
    JSUtils::SetSlot(m_CanvasHandler->m_JsObj, 0, slot);

    return true;
}

bool JSCanvas::JSSetter_scrollLeft(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    double dval;

    /* A pixel of the display isn't always a whole point */
    if (!NIDIUM_JS_QUIET(cx, JSUtils::ToNumber(cx, vp, &dval)) || !std::isfinite(dval)) {
        return true;
    }

    m_CanvasHandler->setScrollLeft(dval);

    return true;
}

bool JSCanvas::JSSetter_scrollTop(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    double dval;

    /* A pixel of the display isn't always a whole point */
    if (!NIDIUM_JS_QUIET(cx, JSUtils::ToNumber(cx, vp, &dval)) || !std::isfinite(dval)) {
        return true;
    }

    m_CanvasHandler->setScrollTop(dval);

    return true;
}

bool JSCanvas::JSSetter_allowNegativeScroll(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (!vp->IsBoolean()) {

        return true;
    }

    m_CanvasHandler->setAllowNegativeScroll(vp->IsTrue());

    return true;
}





bool JSCanvas::JSSetter_visible(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (!vp->IsBoolean()) {

        return true;
    }

    m_CanvasHandler->setHidden(!vp->IsTrue());

    return true;
}

bool JSCanvas::JSSetter_coating(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    int32_t dval;

    if (!JSUtils::ToInt32(cx, vp, &dval)) {
        return true;
    }

    m_CanvasHandler->setPropCoating(dval);

    return true;
}


bool JSCanvas::JSSetter_position(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (!vp->IsString()) {

        return true;
    }
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString mode(cx, vpStr);

    if (strcasecmp(mode.ptr(), "absolute") == 0) {
        m_CanvasHandler->setPositioning(CanvasHandler::COORD_ABSOLUTE);
    } else if (strcasecmp(mode.ptr(), "fixed") == 0) {
        m_CanvasHandler->setPositioning(CanvasHandler::COORD_FIXED);
    }  else if (strcasecmp(mode.ptr(), "relative") == 0) {
        m_CanvasHandler->setPositioning(CanvasHandler::COORD_RELATIVE);
    } else {
        m_CanvasHandler->setPositioning(CanvasHandler::COORD_DEFAULT);
    }

    return true;
}

bool JSCanvas::JSSetter_display(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    v8::Local<v8::String> sdisplay = JSUtils::ToString(cx, vp);

    if (sdisplay.IsEmpty()) {
        return true;
    }
    JSAutoByteString cdisplay(cx, sdisplay);

    if (strcmp("none", cdisplay.ptr()) == 0) {
        m_CanvasHandler->setPropDisplay(false);

        return true;
    }

    m_CanvasHandler->setPropDisplay(true);

    return true;
}


bool JSCanvas::JSSetter_id(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    v8::Local<v8::String> sid = JSUtils::ToString(cx, vp);

    if (sid.IsEmpty()) {
        return true;
    }

    JSAutoByteString cid(cx, sid);

    m_CanvasHandler->setId(cid.ptr());

    return true;
}

bool JSCanvas::JSSetter_cursor(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (!vp->IsString()) {

        return true;
    }

    v8::Local<v8::String> vpStr = vp.As<v8::String>();
    JSAutoByteString type(cx, vpStr);
    for (int i = 0; nidium_cursors_list[i].str; i++) {
        if (strncasecmp(nidium_cursors_list[i].str, type.ptr(),
                        strlen(nidium_cursors_list[i].str)) == 0) {

            m_CanvasHandler->setCursor(nidium_cursors_list[i].type);
            break;
        }
    }

    return true;
}


bool JSCanvas::JSGetter_cursor(v8::Isolate *cx, JSRval vp)
{
    int cursor = m_CanvasHandler->getCursor();

    for (int i = 0; nidium_cursors_list[i].str; i++) {
        if (nidium_cursors_list[i].type == cursor) {
            vp.setString(
                JSUtils::NewString(cx, nidium_cursors_list[i].str));

            break;
        }
    }
    return true;
}

/*
    Whether a press on the canvas drags the window, for a window without title bar : true, false
    (a button in a bar that drags), or null for what its parent says
*/
bool JSCanvas::JSSetter_windowDrag(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    m_CanvasHandler->setWindowDrag(vp->IsNullOrUndefined() ? CanvasHandler::kWindowDrag_Inherit
                                   : JSUtils::ToBoolean(cx, vp) ? CanvasHandler::kWindowDrag_Yes
                                   : CanvasHandler::kWindowDrag_No);

    return true;
}

bool JSCanvas::JSGetter_windowDrag(v8::Isolate *cx, JSRval vp)
{
    CanvasHandler::WindowDrag drag = m_CanvasHandler->getWindowDrag();

    if (drag == CanvasHandler::kWindowDrag_Inherit) {
        vp.setNull();
    } else {
        vp.setBoolean(drag == CanvasHandler::kWindowDrag_Yes);
    }

    return true;
}

bool JSCanvas::JSGetter_clientWidth(v8::Isolate *cx, JSRval vp)
{
    vp.setInt32(m_CanvasHandler->p_Width.getCachedValue() +
        (m_CanvasHandler->p_Coating * 2));

    return true;
}

bool JSCanvas::JSGetter_clientHeight(v8::Isolate *cx, JSRval vp)
{
    vp.setInt32(m_CanvasHandler->p_Height.getCachedValue() +
        (m_CanvasHandler->p_Coating * 2));

    return true;
}

bool JSCanvas::JSGetter_clientTop(v8::Isolate *cx, JSRval vp)
{
    vp.setInt32(m_CanvasHandler->getPropTop() - m_CanvasHandler->p_Coating);

    return true;
}

bool JSCanvas::JSGetter_clientLeft(v8::Isolate *cx, JSRval vp)
{
    vp.setInt32(m_CanvasHandler->getPropLeft() - m_CanvasHandler->p_Coating);

    return true;
}


bool JSCanvas::JSGetter_innerWidth(v8::Isolate *cx, JSRval vp)
{
    vp.setInt32(m_CanvasHandler->getContentWidth());

    return true;
}

bool JSCanvas::JSGetter_innerHeight(v8::Isolate *cx, JSRval vp)
{
    vp.setInt32(m_CanvasHandler->getContentHeight());

    return true;
}

bool JSCanvas::JSGetter___visible(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_CanvasHandler->isDisplayed());

    return true;
}

bool JSCanvas::JSGetter___top(v8::Isolate *cx, JSRval vp)
{
    /* From the properties, not from the layout : what was just worked out, as it is */
    m_CanvasHandler->computeAbsolutePosition();
    vp.setDouble(m_CanvasHandler->p_Top.getCachedValue());

    return true;
}

bool JSCanvas::JSGetter___left(v8::Isolate *cx, JSRval vp)
{
    m_CanvasHandler->computeAbsolutePosition();
    vp.setDouble(m_CanvasHandler->p_Left.getCachedValue());

    return true;
}

bool JSCanvas::JSGetter___fixed(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_CanvasHandler->hasAFixedAncestor());

    return true;
}

bool JSCanvas::JSGetter___outofbound(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_CanvasHandler->isOutOfBound());

    return true;
}

bool JSCanvas::JSGetter_ctx(v8::Isolate *cx, JSRval vp)
{
    if (m_CanvasHandler->m_Context == NULL) {
        vp.setNull();

        return true;
    }
    v8::Local<v8::Object> retObj = m_CanvasHandler->m_Context->getJSInstance();
    vp.setObjectOrNull(retObj);

    return true;
}

/*
    What is drawn behind the canvas, in its rectangle, whatever draws in it (a context, a box, nothing) : a
    BackgroundEffect, or null
*/
bool JSCanvas::JSGetter_backgroundEffect(v8::Isolate *cx, JSRval vp)
{
    vp.setObjectOrNull(m_BackgroundEffect.get(cx));

    return true;
}

bool JSCanvas::JSSetter_backgroundEffect(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    JSBackgroundEffect *effect = vp->IsObject() ? JSBackgroundEffect::GetInstance(vp.As<v8::Object>()) : nullptr;

    if (!effect && !vp->IsNullOrUndefined()) {
        JSUtils::ReportError(cx, "backgroundEffect is a BackgroundEffect, or null");
        return false;
    }

    if (effect) {
        m_BackgroundEffect = vp.As<v8::Object>();
    } else {
        m_BackgroundEffect = nullptr;
    }
    m_CanvasHandler->setBackgroundEffect(effect ? effect->effect() : nullptr);

    return true;
}

bool JSCanvas::JSGetter_opacity(v8::Isolate *cx, JSRval vp)
{
    vp.setDouble(m_CanvasHandler->getPropOpacity());

    return true;
}

bool JSCanvas::JSSetter_opacity(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    double dval;

    if (!JSUtils::ToNumber(cx, vp, &dval)) {

        return true;
    }

    m_CanvasHandler->setPropOpacity(dval);

    return true;
}

/*
    false : the 2D context of the canvas has no surface, it records what is
    drawn. Read, it tells if the canvas has (or will have) a surface : a
    context that records gets one when it needs its pixels.
*/
bool JSCanvas::JSGetter_ownSurface(v8::Isolate *cx, JSRval vp)
{
    CanvasContext *context = m_CanvasHandler->getContext();

    if (context && context->getContextType() == CanvasContext::CONTEXT_2D) {
        Graphics::SkiaContext *skia = static_cast<Canvas2DContext *>(context)->getSkiaContext();

        vp.setBoolean(!skia || !skia->isRecording());
    } else if (context && context->getContextType() == CanvasContext::CONTEXT_BOX) {
        vp.setBoolean(false);
    } else {
        vp.setBoolean(context != nullptr || m_CanvasHandler->m_OwnSurface);
    }

    return true;
}

bool JSCanvas::JSSetter_ownSurface(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    bool ownSurface = JSUtils::ToBoolean(cx, vp);
    CanvasContext *context = m_CanvasHandler->getContext();

    m_CanvasHandler->m_OwnSurface = ownSurface;

    /* A surface is never taken back */
    if (ownSurface && context && context->getContextType() == CanvasContext::CONTEXT_2D) {
        Graphics::SkiaContext *skia = static_cast<Canvas2DContext *>(context)->getSkiaContext();

        if (skia) {
            skia->useSurface();
        }
    }

    return true;
}

bool JSCanvas::JSGetter_overflow(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_CanvasHandler->canOverflow());

    return true;
}

bool JSCanvas::JSSetter_overflow(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (!vp->IsBoolean()) {

        return true;
    }

    m_CanvasHandler->setOverflow(vp->IsTrue());

    return true;
}

bool JSCanvas::JSGetter_scrollable(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_CanvasHandler->m_ScrollableX && m_CanvasHandler->m_ScrollableY);

    return true;
}

bool JSCanvas::JSSetter_scrollable(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (!vp->IsBoolean()) {
        return true;
    }

    m_CanvasHandler->m_ScrollableX = vp->IsTrue();
    m_CanvasHandler->m_ScrollableY = vp->IsTrue();

    return true;
}

bool JSCanvas::JSGetter_scrollableX(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_CanvasHandler->m_ScrollableX);

    return true;
}

bool JSCanvas::JSSetter_scrollableX(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (!vp->IsBoolean()) {
        return true;
    }

    m_CanvasHandler->m_ScrollableX = vp->IsTrue();

    return true;
}

bool JSCanvas::JSGetter_scrollableY(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_CanvasHandler->m_ScrollableY);

    return true;
}

bool JSCanvas::JSSetter_scrollableY(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (!vp->IsBoolean()) {
        return true;
    }

    m_CanvasHandler->m_ScrollableY = vp->IsTrue();

    return true;
}

bool JSCanvas::JSGetter_scrollLeft(v8::Isolate *cx, JSRval vp)
{
    vp.setNumber(m_CanvasHandler->m_Content.scrollLeft);

    return true;
}

bool JSCanvas::JSGetter_scrollTop(v8::Isolate *cx, JSRval vp)
{
    vp.setNumber(m_CanvasHandler->m_Content.scrollTop);

    return true;
}

bool JSCanvas::JSGetter_allowNegativeScroll(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_CanvasHandler->getAllowNegativeScroll());

    return true;
}

bool JSCanvas::JSGetter_display(v8::Isolate *cx, JSRval vp)
{
    if (m_CanvasHandler->getPropDisplay()) {
        vp.setString(JSUtils::NewString(cx, "flex"));

        return true;
    }

    vp.setString(JSUtils::NewString(cx, "none"));

    return true;
}

bool JSCanvas::JSGetter_position(v8::Isolate *cx, JSRval vp)
{
    v8::Local<v8::String> jstr;

    switch (m_CanvasHandler->getPositioning()) {
        case CanvasHandler::COORD_RELATIVE:
            jstr = JSUtils::NewString(cx, "relative");
            vp.setString(jstr);
            break;
        case CanvasHandler::COORD_ABSOLUTE:
            jstr = JSUtils::NewString(cx, "absolute");
            vp.setString(jstr);
            break;
        case CanvasHandler::COORD_FIXED:
            jstr = JSUtils::NewString(cx, "fixed");
            vp.setString(jstr);
            break;
        case CanvasHandler::COORD_DEFAULT:
            jstr = JSUtils::NewString(cx, "default");
            vp.setString(jstr);
            break;
    }

    return true;
}

bool JSCanvas::JSGetter_visible(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(!m_CanvasHandler->isHidden());

    return true;
}

bool JSCanvas::JSGetter_coating(v8::Isolate *cx, JSRval vp)
{
    vp.setInt32(m_CanvasHandler->p_Coating);

    return true;
}

bool JSCanvas::JSGetter_id(v8::Isolate *cx, JSRval vp)
{
    char *cid;
    m_CanvasHandler->getIdentifier(&cid);

    if (cid == nullptr) {
        vp.setNull();

        return true;
    }

    v8::Local<v8::String> jstr = JSUtils::NewString(cx, cid);
    vp.setString(jstr);

    return true;
}

bool JSCanvas::JSGetter_idx(v8::Isolate *cx, JSRval vp)
{
    uint64_t idx = m_CanvasHandler->getIdentifier();

    vp.setNumber((double)idx);

    return true;
}

/* Flexbox container getter */
bool JSCanvas::JSGetter_flexDirection(v8::Isolate *cx, JSRval vp)
{
    vp.setString(JSUtils::NewString(cx,
        YGFlexDirectionToString(
            YGNodeStyleGetFlexDirection(m_CanvasHandler->m_YogaRef))));

    return true;
}

bool JSCanvas::JSGetter_flexWrap(v8::Isolate *cx, JSRval vp)
{
    vp.setString(JSUtils::NewString(cx,
        YGWrapToString(
            YGNodeStyleGetFlexWrap(m_CanvasHandler->m_YogaRef))));

    return true;
}

bool JSCanvas::JSGetter_justifyContent(v8::Isolate *cx, JSRval vp)
{
    vp.setString(JSUtils::NewString(cx,
        YGJustifyToString(
            YGNodeStyleGetJustifyContent(m_CanvasHandler->m_YogaRef))));

    return true;
}

bool JSCanvas::JSGetter_alignItems(v8::Isolate *cx, JSRval vp)
{
    vp.setString(JSUtils::NewString(cx,
        YGAlignToString(
            YGNodeStyleGetAlignItems(m_CanvasHandler->m_YogaRef))));

    return true;
}

bool JSCanvas::JSGetter_alignContent(v8::Isolate *cx, JSRval vp)
{
    vp.setString(JSUtils::NewString(cx,
        YGAlignToString(
            YGNodeStyleGetAlignContent(m_CanvasHandler->m_YogaRef))));

    return true;
}

/* Flexbox items getter */
bool JSCanvas::JSGetter_flexGrow(v8::Isolate *cx, JSRval vp)
{
    float val = YGNodeStyleGetFlexGrow(m_CanvasHandler->m_YogaRef);

    if (isnan(val)) {
        vp.setUndefined();

        return true;
    }

    vp.setNumber(val);

    return true;
}

bool JSCanvas::JSGetter_flexShrink(v8::Isolate *cx, JSRval vp)
{
    float val = YGNodeStyleGetFlexShrink(m_CanvasHandler->m_YogaRef);

    if (isnan(val)) {
        vp.setUndefined();

        return true;
    }

    vp.setNumber(val);

    return true;
}

bool JSCanvas::JSGetter_flexBasis(v8::Isolate *cx, JSRval vp)
{
    YGValue val = YGNodeStyleGetFlexBasis(m_CanvasHandler->m_YogaRef);
    if (isnan(val.value)) {
        vp.setUndefined();

        return true;
    }

    vp.setNumber(val.value);

    return true;
}

bool JSCanvas::JSGetter_alignSelf(v8::Isolate *cx, JSRval vp)
{
    vp.setString(JSUtils::NewString(cx,
        YGAlignToString(
            YGNodeStyleGetAlignSelf(m_CanvasHandler->m_YogaRef))));

    return true;
}

bool JSCanvas::JSGetter_aspectRatio(v8::Isolate *cx, JSRval vp)
{
    float val = YGNodeStyleGetAspectRatio(m_CanvasHandler->m_YogaRef);

    if (isnan(val)) {
        vp.setUndefined();

        return true;
    }

    vp.setNumber(val);

    return true;
}


/* Flexbox container setter */
bool JSCanvas::JSSetter_flexDirection(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (!vp->IsString()) {
        return true;
    }
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString setstr(cx, vpStr);

    YGNodeStyleSetFlexDirection(m_CanvasHandler->m_YogaRef,
        Graphics::YogaFlexDirectionFromString(setstr.ptr()));

    return true;
}

bool JSCanvas::JSSetter_flexWrap(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (!vp->IsString()) {
        return true;
    }
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString setstr(cx, vpStr);

    YGNodeStyleSetFlexWrap(m_CanvasHandler->m_YogaRef,
        Graphics::YogaWrapFromString(setstr.ptr()));

    return true;
}

bool JSCanvas::JSSetter_justifyContent(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (!vp->IsString()) {
        return true;
    }
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString setstr(cx, vpStr);

    YGNodeStyleSetJustifyContent(m_CanvasHandler->m_YogaRef,
        Graphics::YogaJustifyFromString(setstr.ptr()));

    return true;
}

bool JSCanvas::JSSetter_alignItems(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (!vp->IsString()) {
        return true;
    }
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString setstr(cx, vpStr);

    YGNodeStyleSetAlignItems(m_CanvasHandler->m_YogaRef,
        Graphics::YogaAlignFromString(setstr.ptr()));

    return true;
}

bool JSCanvas::JSSetter_alignContent(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (!vp->IsString()) {
        return true;
    }
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString setstr(cx, vpStr);

    YGNodeStyleSetAlignContent(m_CanvasHandler->m_YogaRef,
        Graphics::YogaAlignFromString(setstr.ptr()));

    return true;
}

/*
    Space between the children of a flexbox container : a number, or a
    percentage ("5%") of the size of the container
*/
static bool GetYogaGap(YGNodeRef node, YGGutter gutter, JSRval vp)
{
    /* Not YGNodeStyleGetGap() : it gives the number without its unit */
    const YGValue val = static_cast<YGValue>(
        facebook::yoga::resolveRef(node)->style().gap(facebook::yoga::scopedEnum(gutter)));

    if (val.unit == YGUnitPercent) {
        char str[32];

        snprintf(str, sizeof(str), "%g%%", val.value);
        vp.setString(JSUtils::NewString(v8::Isolate::GetCurrent(), str));
    } else if (val.unit != YGUnitPoint || isnan(val.value)) {
        vp.setUndefined();
    } else {
        vp.setNumber(val.value);
    }

    return true;
}

static bool SetYogaGap(v8::Isolate *cx, YGNodeRef node, YGGutter gutter,
                       v8::Local<v8::Value> vp)
{
    double dval;

    if (vp->IsNullOrUndefined()) {
        YGNodeStyleSetGap(node, gutter, YGUndefined);
        return true;
    }

    if (vp->IsString()) {
        v8::Local<v8::String> vpStr = vp.As<v8::String>();
        JSAutoByteString setstr(cx, vpStr);
        char *end;

        dval = strtod(setstr.ptr(), &end);

        if (end != setstr.ptr() && *end == '%') {
            YGNodeStyleSetGapPercent(node, gutter, nidium_max(0, dval));
            return true;
        }
    }

    if (!JSUtils::ToNumber(cx, vp, &dval)) {
        return true;
    }

    YGNodeStyleSetGap(node, gutter, isnan(dval) ? YGUndefined
                                                : nidium_max(0, dval));

    return true;
}

bool JSCanvas::JSGetter_gap(v8::Isolate *cx, JSRval vp)
{
    return GetYogaGap(m_CanvasHandler->m_YogaRef, YGGutterAll, vp);
}

bool JSCanvas::JSGetter_rowGap(v8::Isolate *cx, JSRval vp)
{
    return GetYogaGap(m_CanvasHandler->m_YogaRef, YGGutterRow, vp);
}

bool JSCanvas::JSGetter_columnGap(v8::Isolate *cx, JSRval vp)
{
    return GetYogaGap(m_CanvasHandler->m_YogaRef, YGGutterColumn, vp);
}

bool JSCanvas::JSSetter_gap(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    return SetYogaGap(cx, m_CanvasHandler->m_YogaRef, YGGutterAll, vp);
}

bool JSCanvas::JSSetter_rowGap(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    return SetYogaGap(cx, m_CanvasHandler->m_YogaRef, YGGutterRow, vp);
}

bool JSCanvas::JSSetter_columnGap(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    return SetYogaGap(cx, m_CanvasHandler->m_YogaRef, YGGutterColumn, vp);
}

/* Flexbox items setter */
bool JSCanvas::JSSetter_flexGrow(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    double dval;

    if (!JSUtils::ToNumber(cx, vp, &dval)) {
        return true;
    }

    dval = nidium_max(0, dval);

    YGNodeStyleSetFlexGrow(m_CanvasHandler->m_YogaRef, dval);

    return true;
}

bool JSCanvas::JSSetter_flexShrink(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    double dval;

    if (!JSUtils::ToNumber(cx, vp, &dval)) {
        return true;
    }

    dval = nidium_max(0, dval);

    YGNodeStyleSetFlexShrink(m_CanvasHandler->m_YogaRef, dval);

    return true;
}

bool JSCanvas::JSSetter_flexBasis(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString setstr(cx, vpStr);

    if (strcmp("auto", setstr.ptr()) == 0) {

        YGNodeStyleSetFlexBasisAuto(m_CanvasHandler->m_YogaRef);

        return true;
    }

    double dval;

    if (!JSUtils::ToNumber(cx, vp, &dval)) {
        return true;
    }

    dval = nidium_max(0, dval);

    YGNodeStyleSetFlexBasis(m_CanvasHandler->m_YogaRef, dval);

    return true;
}

bool JSCanvas::JSSetter_alignSelf(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (!vp->IsString()) {
        return true;
    }

    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString setstr(cx, vpStr);

    YGNodeStyleSetAlignSelf(m_CanvasHandler->m_YogaRef,
        Graphics::YogaAlignFromString(setstr.ptr()));

    return true;
}

bool JSCanvas::JSSetter_aspectRatio(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    double dval;

    if (vp->IsNullOrUndefined()) {
        YGNodeStyleSetAspectRatio(m_CanvasHandler->m_YogaRef, YGUndefined);
        return true;
    }

    if (!JSUtils::ToNumber(cx, vp, &dval)) {
        return true;
    }

    dval = nidium_max(0.1, dval);

    YGNodeStyleSetAspectRatio(m_CanvasHandler->m_YogaRef, dval);

    return true;
}

/* Generic getter/setter for CanvasHandler properties */
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(Width, width);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(Height, height);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(Left, left);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(Top, top);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(Bottom, bottom);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(Right, right);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(MaxWidth, maxWidth);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(MaxHeight, maxHeight);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(MinWidth, minWidth);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(MinHeight, minHeight);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(MarginTop, marginTop);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(MarginRight, marginRight);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(MarginBottom, marginBottom);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(MarginLeft, marginLeft);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(PaddingTop, paddingTop);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(PaddingRight, paddingRight);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(PaddingBottom, paddingBottom);
JSCANVAS_GENERIC_PERCENT_PROP_SETTER(PaddingLeft, paddingLeft);

JSCANVAS_GENERIC_PERCENT_PROP_GETTER(Width, width);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(Height, height);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(Left, left);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(Top, top);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(Bottom, bottom);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(Right, right);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(MaxWidth, maxWidth);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(MaxHeight, maxHeight);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(MinWidth, minWidth);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(MinHeight, minHeight);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(MarginTop, marginTop);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(MarginRight, marginRight);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(MarginBottom, marginBottom);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(MarginLeft, marginLeft);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(PaddingTop, paddingTop);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(PaddingRight, paddingRight);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(PaddingBottom, paddingBottom);
JSCANVAS_GENERIC_PERCENT_PROP_GETTER(PaddingLeft, paddingLeft);

/*
    new Canvas(width, height), or new Canvas({ width, height, layout }) :
    |layout| is what setLayout() takes, given once the canvas has its size
    (so it replaces it, as setLayout() does).
*/
JSCanvas *JSCanvas::Constructor(v8::Isolate *cx, JSCallArgs &args,
    v8::Local<v8::Object> obj)
{
    double width = NAN, height = NAN;
    v8::Local<v8::Value> layout = v8::Undefined(cx);
    CanvasHandler *handler;

    if (args.length() >= 1 && args[0]->IsObject()) {
        v8::Local<v8::Object> options = args[0].As<v8::Object>();
        v8::Local<v8::Value> value;

        if (!JSUtils::GetProperty(cx, options, "width", &value)
            || (!value->IsNullOrUndefined()
                && !JSUtils::ToNumber(cx, value, &width))) {
            return nullptr;
        }

        if (!JSUtils::GetProperty(cx, options, "height", &value)
            || (!value->IsNullOrUndefined()
                && !JSUtils::ToNumber(cx, value, &height))) {
            return nullptr;
        }

        if (!JSUtils::GetProperty(cx, options, "layout", &layout)) {
            return nullptr;
        }

        if (!layout->IsNullOrUndefined() && !layout->IsObject()) {
            JSUtils::ReportError(cx, "The layout of a canvas is an object");
            return nullptr;
        }
    } else {
        if (args.length() >= 1 && !args[0]->IsNullOrUndefined()
            && !JSUtils::ToNumber(cx, args[0], &width)) {
            width = NAN;
        }

        if (args.length() >= 2 && !args[1]->IsNullOrUndefined()
            && !JSUtils::ToNumber(cx, args[1], &height)) {
            height = NAN;
        }
    }

    handler = new CanvasHandler(width, height,
        Context::GetObject<Frontend::Context>(cx), true);

    handler->m_Context = NULL;
    handler->m_JsCx    = cx;

    /* Its getters are JS : the canvas has no object yet, nothing can reach it */
    if (layout->IsObject()
        && !ApplyLayout(cx, handler, layout.As<v8::Object>())) {
        delete handler;
        return nullptr;
    }

    handler->m_JsObj.set(cx, obj);

    return new JSCanvas(handler);
}

JSFunctionSpec *JSCanvas::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN_TYPED(JSCanvas, requestPaint),
        CLASSMAPPER_FN(JSCanvas, getContext, 1),
        CLASSMAPPER_FN(JSCanvas, setContext, 1),
        CLASSMAPPER_FN(JSCanvas, addSubCanvas, 1),
        CLASSMAPPER_FN_ALIAS(JSCanvas, add, 1, addSubCanvas),
        CLASSMAPPER_FN(JSCanvas, insertBefore, 2),
        CLASSMAPPER_FN(JSCanvas, insertAfter, 2),
        CLASSMAPPER_FN_TYPED(JSCanvas, removeFromParent),
        CLASSMAPPER_FN_TYPED(JSCanvas, show),
        CLASSMAPPER_FN_TYPED(JSCanvas, hide),
        CLASSMAPPER_FN_TYPED(JSCanvas, bringToFront),
        CLASSMAPPER_FN_TYPED(JSCanvas, sendToBack),
        CLASSMAPPER_FN(JSCanvas, getParent, 0),
        CLASSMAPPER_FN(JSCanvas, getFirstChild, 0),
        CLASSMAPPER_FN(JSCanvas, getLastChild, 0),
        CLASSMAPPER_FN(JSCanvas, getNextSibling, 0),
        CLASSMAPPER_FN(JSCanvas, getPrevSibling, 0),
        CLASSMAPPER_FN(JSCanvas, getChildren, 0),
        CLASSMAPPER_FN_TYPED(JSCanvas, setCoordinates),
        CLASSMAPPER_FN(JSCanvas, getVisibleRect, 0),
        CLASSMAPPER_FN_TYPED(JSCanvas, setSize),
        CLASSMAPPER_FN_TYPED(JSCanvas, clear),
        CLASSMAPPER_FN_TYPED(JSCanvas, setZoom),
        CLASSMAPPER_FN_TYPED(JSCanvas, setScale),
        CLASSMAPPER_FN(JSCanvas, getDimensions, 0),
        CLASSMAPPER_FN(JSCanvas, setLayout, 1),
        CLASSMAPPER_FN_TYPED(JSCanvas, setMeasure),
        CLASSMAPPER_FN(JSCanvas, setBox, 1),
        CLASSMAPPER_FN_TYPED(JSCanvas, setLayoutPosition),
        CLASSMAPPER_FN_TYPED(JSCanvas, setLayoutLength),
        CLASSMAPPER_FN_TYPED(JSCanvas, setSurfaceSize),
        CLASSMAPPER_FN_TYPED(JSCanvas, toDataURL),
        JS_FS_END
    };

    return funcs;
}

JSPropertySpec *JSCanvas::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_GS(JSCanvas, opacity),
        CLASSMAPPER_PROP_GS(JSCanvas, overflow),
        CLASSMAPPER_PROP_GS(JSCanvas, ownSurface),
        CLASSMAPPER_PROP_GS(JSCanvas, scrollable),
        CLASSMAPPER_PROP_GS(JSCanvas, scrollableX),
        CLASSMAPPER_PROP_GS(JSCanvas, scrollableY),
        CLASSMAPPER_PROP_GS(JSCanvas, scrollLeft),
        CLASSMAPPER_PROP_GS(JSCanvas, scrollTop),
        CLASSMAPPER_PROP_GS(JSCanvas, allowNegativeScroll),
        CLASSMAPPER_PROP_GS(JSCanvas, width),
        CLASSMAPPER_PROP_GS(JSCanvas, coating),
        CLASSMAPPER_PROP_GS(JSCanvas, backgroundEffect),
        CLASSMAPPER_PROP_GS(JSCanvas, height),
        CLASSMAPPER_PROP_GS(JSCanvas, maxWidth),
        CLASSMAPPER_PROP_GS(JSCanvas, maxHeight),
        CLASSMAPPER_PROP_GS(JSCanvas, minWidth),
        CLASSMAPPER_PROP_GS(JSCanvas, minHeight),
        CLASSMAPPER_PROP_GS(JSCanvas, position),
        CLASSMAPPER_PROP_GS(JSCanvas, display),
        CLASSMAPPER_PROP_GS(JSCanvas, top),
        CLASSMAPPER_PROP_GS(JSCanvas, left),
        CLASSMAPPER_PROP_GS(JSCanvas, right),
        CLASSMAPPER_PROP_GS(JSCanvas, bottom),
        CLASSMAPPER_PROP_GS(JSCanvas, visible),
        CLASSMAPPER_PROP_GS(JSCanvas, id),
        CLASSMAPPER_PROP_GS(JSCanvas, marginLeft),
        CLASSMAPPER_PROP_GS(JSCanvas, marginRight),
        CLASSMAPPER_PROP_GS(JSCanvas, marginTop),
        CLASSMAPPER_PROP_GS(JSCanvas, marginBottom),
        CLASSMAPPER_PROP_GS(JSCanvas, paddingLeft),
        CLASSMAPPER_PROP_GS(JSCanvas, paddingRight),
        CLASSMAPPER_PROP_GS(JSCanvas, paddingTop),
        CLASSMAPPER_PROP_GS(JSCanvas, paddingBottom),
        CLASSMAPPER_PROP_GS(JSCanvas, cursor),
        CLASSMAPPER_PROP_GS(JSCanvas, windowDrag),

        /* Flexbox container */
        CLASSMAPPER_PROP_GS(JSCanvas, flexDirection),
        CLASSMAPPER_PROP_GS(JSCanvas, flexWrap),
        CLASSMAPPER_PROP_GS(JSCanvas, justifyContent),
        CLASSMAPPER_PROP_GS(JSCanvas, alignItems),
        CLASSMAPPER_PROP_GS(JSCanvas, alignContent),
        CLASSMAPPER_PROP_GS(JSCanvas, gap),
        CLASSMAPPER_PROP_GS(JSCanvas, rowGap),
        CLASSMAPPER_PROP_GS(JSCanvas, columnGap),

        /* Flexbox items */
        CLASSMAPPER_PROP_GS(JSCanvas, flexGrow),
        CLASSMAPPER_PROP_GS(JSCanvas, flexShrink),
        CLASSMAPPER_PROP_GS(JSCanvas, flexBasis),
        CLASSMAPPER_PROP_GS(JSCanvas, alignSelf),
        CLASSMAPPER_PROP_GS(JSCanvas, aspectRatio),

        CLASSMAPPER_PROP_G(JSCanvas, idx),
        CLASSMAPPER_PROP_G(JSCanvas, layoutWidth),
        CLASSMAPPER_PROP_G(JSCanvas, layoutHeight),
        CLASSMAPPER_PROP_G(JSCanvas, layoutLeft),
        CLASSMAPPER_PROP_G(JSCanvas, layoutTop),
        CLASSMAPPER_PROP_G(JSCanvas, clientWidth),
        CLASSMAPPER_PROP_G(JSCanvas, clientHeight),
        CLASSMAPPER_PROP_G(JSCanvas, clientTop),
        CLASSMAPPER_PROP_G(JSCanvas, clientLeft),
        CLASSMAPPER_PROP_G(JSCanvas, innerWidth),
        CLASSMAPPER_PROP_G(JSCanvas, innerHeight),
        CLASSMAPPER_PROP_G(JSCanvas, __visible),
        CLASSMAPPER_PROP_G(JSCanvas, __top),
        CLASSMAPPER_PROP_G(JSCanvas, __left),
        CLASSMAPPER_PROP_G(JSCanvas, __fixed),
        CLASSMAPPER_PROP_G(JSCanvas, __outofbound),
        CLASSMAPPER_PROP_G(JSCanvas, ctx),

        JS_PS_END
    };

    return props;
}

void JSCanvas::jsTrace(JSTracer *trc)
{
    if (m_BackgroundEffect) {
        m_BackgroundEffect.trace(trc);
    }

    CanvasHandler *handler = this->getHandler();

    if (handler != NULL) {
        CanvasHandler *cur;

        handler->m_JsObj.trace(trc);

        for (cur = handler->getFirstChild(); cur != NULL; cur = cur->m_Next) {
            cur->m_JsObj.trace(trc);
        }
    }
}

static v8::Local<v8::Value> TouchToJSVal(v8::Isolate *cx, Frontend::InputTouch *touch)
{
    JSObjectBuilder obj(cx);

    v8::Local<v8::Object> targetObj = JSCanvas::LiveObject(touch->getTarget());

    obj.set("screenX", touch->x);
    obj.set("screenY", touch->y);
    obj.set("clientX", touch->x);
    obj.set("clientY", touch->y);
    obj.set("pageX", touch->x);
    obj.set("pageY", touch->y);

    obj.set("target", (v8::Local<v8::Object>)targetObj);
    obj.set("identifier", touch->getIdentifier());

    return obj;
}

void JSCanvas::onMessage(const SharedMessages::Message &msg)
{
    /*
        Don't process any Javascript when shutting down
    */
    if (NidiumLocalContext::Get()->isShuttingDown()) {
        return;
    }

    v8::Isolate *cx = m_Cx;
    v8::Local<v8::Object> ro = m_Instance;

    /* The canvas is dead, its JS object waits for its finalizer */
    if (ro.IsEmpty()) {
        return;
    }

    switch (msg.event()) {
        case NIDIUM_EVENT(CanvasHandler, RESIZE_EVENT): {
            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);
            v8::Local<v8::Value> eventValue;

            eventValue = JSUtils::ObjectOrNullValue(cx, eventObj);
            this->fireJSEvent("resize", eventValue);
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, PAINT_EVENT): {
            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);
            v8::Local<v8::Value> eventValue;

            eventValue = JSUtils::ObjectOrNullValue(cx, eventObj);
            /* Painted by a listener, it can be painted again : its surface can go to another canvas */
            m_CanvasHandler->setPaintListened(
                this->hasJSEventListener("paint"));
            this->fireJSEvent("paint", eventValue);
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, CONTEXTLOST_EVENT): {
            /* No longer retain a reference to the context */
            JSUtils::SetSlot(m_Instance, 0, v8::Undefined(cx));

            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);
            v8::Local<v8::Value> eventValue;

            eventValue = JSUtils::ObjectOrNullValue(cx, eventObj);
            this->fireJSEvent("contextlost", eventValue);
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, WEBGLCONTEXTLOST_EVENT): {
            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);
            v8::Local<v8::Value> eventValue;
            v8::Local<v8::Value> prevented;

            eventValue = JSUtils::ObjectOrNullValue(cx, eventObj);
            this->fireJSEvent("webglcontextlost", eventValue);

            /* A listener that calls preventDefault() says that it can handle a context that is restored */
            if (!eventObj.IsEmpty()) {
                (void)NIDIUM_JS_QUIET(m_Cx, JSUtils::GetProperty(m_Cx, eventObj, "defaultPrevented", &prevented));
            }

            CanvasContext *context = m_CanvasHandler ? m_CanvasHandler->getContext() : nullptr;

            if (context && context->m_Mode == CanvasContext::CONTEXT_WEBGL) {
                static_cast<Canvas3DContext *>(context)->contextLostEventFired(prevented->IsTrue());
            }
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, WEBGLCONTEXTRESTORED_EVENT): {
            CanvasContext *context = m_CanvasHandler ? m_CanvasHandler->getContext() : nullptr;

            if (!context || context->m_Mode != CanvasContext::CONTEXT_WEBGL
                || !static_cast<Canvas3DContext *>(context)->restoreLostContext()) {
                break;
            }

            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);
            v8::Local<v8::Value> eventValue;

            eventValue = JSUtils::ObjectOrNullValue(cx, eventObj);
            this->fireJSEvent("webglcontextrestored", eventValue);
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, LOADED_EVENT): {
            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);
            v8::Local<v8::Value> eventValue;

            eventValue = JSUtils::ObjectOrNullValue(cx, eventObj);
            this->fireJSEvent("load", eventValue);
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, MOUNT_EVENT): {
            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);
            v8::Local<v8::Value> eventValue;

            eventValue = JSUtils::ObjectOrNullValue(cx, eventObj);
            this->fireJSEvent("mount", eventValue);
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, UNMOUNT_EVENT): {
            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);
            v8::Local<v8::Value> eventValue;

            eventValue = JSUtils::ObjectOrNullValue(cx, eventObj);
            this->fireJSEvent("unmount", eventValue);
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, CHANGE_EVENT): {
            const char *name = NULL;
            v8::Local<v8::Value> value;

            switch (msg.m_Args[1].toInt()) {
                case CanvasHandler::kContentWidth_Changed:
                    name = "contentWidth";
                    value = v8::Integer::New(cx, msg.m_Args[2].toInt());
                    break;
                case CanvasHandler::kContentHeight_Changed:
                    name = "contentHeight";
                    value = v8::Integer::New(cx, msg.m_Args[2].toInt());
                    break;
            }

            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);
            JSObjectBuilder obj(m_Cx, eventObj);
            v8::Local<v8::Value> eventValue = obj.jsval();
            obj.set("property", name);
            obj.set("value", value);

            this->fireJSEvent("change", eventValue);

            break;
        }
        case NIDIUM_EVENT(CanvasHandler, DRAG_EVENT): {
            ndm_log(NDM_LOG_DEBUG, "JSCanvas", "Drag event detected");
        }
        case NIDIUM_EVENT(CanvasHandler, MOUSE_EVENT): {
            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);
            CanvasHandler *target
                = static_cast<CanvasHandler *>(msg.m_Args[8].toPtr());
            JSObjectBuilder obj(m_Cx, eventObj);
            obj.set("x", msg.m_Args[2].toInt());
            obj.set("y", msg.m_Args[3].toInt());
            obj.set("clientX", msg.m_Args[2].toInt());
            obj.set("clientY", msg.m_Args[3].toInt());
            obj.set("layerX", msg.m_Args[6].toInt());
            obj.set("layerY", msg.m_Args[7].toInt());

            /* The modifier keys held (InputEvent::m_Modifiers) */
            int mods = msg.m_Args[9].toInt();
            obj.set("shiftKey", (mods & InputEvent::kKeyModifier_Shift) != 0);
            obj.set("ctrlKey", (mods & InputEvent::kKeyModifier_Control) != 0);
            obj.set("altKey", (mods & InputEvent::kKeyModifier_Alt) != 0);
            obj.set("metaKey", (mods & InputEvent::kKeyModifier_Meta) != 0);

            v8::Local<v8::Object> self = this->getJSObject();

            int evtype = (InputEvent::Type)msg.m_Args[1].toInt();

            /*
                Something dragged over this canvas, or dropped on it : the canvas
                is the target, and what is dragged the source. A property of an
                event is defined once (it can't be changed).
            */
            if (evtype == InputEvent::kMouseDragOver_Type || evtype == InputEvent::kMouseDrop_Type) {
                obj.set("source", LiveObject(target));
                obj.set("target", self);
            } else {
                obj.set("target", LiveObject(target));
            }

            switch (evtype) {
                case InputEvent::kMouseMove_Type:
                case InputEvent::kMouseDrag_Type:
                case InputEvent::kMouseDragOver_Type:
                    obj.set("xrel", msg.m_Args[4].toInt());
                    obj.set("yrel", msg.m_Args[5].toInt());
                    break;
                case InputEvent::kMouseWheel_Type:
                    /* In points, as the system says it: not whole numbers */
                    obj.set("xrel", msg.m_Args[4].toDouble());
                    obj.set("yrel", msg.m_Args[5].toDouble());
                    break;
                default:
                    break;
            }

            switch (evtype) {
                case InputEvent::kMouseClick_Type:
                case InputEvent::kMouseDoubleClick_Type:
                case InputEvent::kMouseClickRelease_Type:
                    obj.set("which", msg.m_Args[4].toInt());

                    /* What JSWindow::mouseClick() was told of it (JSWindow::MouseFlags) */
                    if (evtype != InputEvent::kMouseDoubleClick_Type) {
                        int flags = msg.m_Args[5].toInt();

                        if (flags & JSWindow::kMouse_Cancelled) {
                            obj.set("cancelled", true);
                        }

                        if (flags & JSWindow::kMouse_Touch) {
                            obj.set("touch", true);
                        }
                    }
                    break;
                case InputEvent::kMouseDrag_Type:
                case InputEvent::kMouseDragStart_Type:
                case InputEvent::kMouseDragEnd_Type:
                    obj.set("source", self);
                    break;
                default:
                    break;
            }

            if (!this->fireInputEvent(msg.m_Args[1].toInt(), eventObj, msg)) {
                break;
            }
        } break;
        case NIDIUM_EVENT(CanvasHandler, SCROLL_EVENT): {
            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);

            JSObjectBuilder obj(m_Cx, eventObj);
            obj.set("x", msg.m_Args[2].toInt());
            obj.set("y", msg.m_Args[3].toInt());
            obj.set("relX", msg.m_Args[4].toDouble());
            obj.set("relY", msg.m_Args[5].toDouble());
            obj.set("velocityX", msg.m_Args[6].toInt());
            obj.set("velocityY", msg.m_Args[7].toInt());
            obj.set("state", msg.m_Args[8].toInt());

            if (!this->fireInputEvent(msg.m_Args[1].toInt(), eventObj, msg)) {
                break;
            }
        } break;
        case NIDIUM_EVENT(CanvasHandler, TOUCH_EVENT): {
            Frontend::InputHandler *inputHandler
                = Context::GetObject<Frontend::Context>(m_Cx)->getInputHandler();
            std::vector<std::shared_ptr<Frontend::InputTouch>> touches
                = inputHandler->getTouches();
            std::set<std::shared_ptr<Frontend::InputTouch>> changedTouches
                = inputHandler->getChangedTouches();
            InputEvent::Type evType = static_cast<InputEvent::Type>(msg.m_Args[1].toInt());

            std::vector<v8::Local<v8::Value>> jsTouchesVector;
            std::vector<v8::Local<v8::Value>> jsTargetTouchesVector;
            for(auto const& touch : touches) {
                if (!touch) continue;

                jsTouchesVector.push_back(TouchToJSVal(m_Cx, touch.get()));

                if (touch->hasOrigin(this->getHandler())) {
                    jsTargetTouchesVector.push_back(TouchToJSVal(m_Cx, touch.get()));
                }
            }

            std::vector<v8::Local<v8::Value>> jsChangedTouchesVector;
            if (evType == InputEvent::kTouchStart_Type || evType == InputEvent::kTouchEnd_Type) {
                Frontend::InputTouch *touch
                    = static_cast<Frontend::InputTouch *>(msg.m_Args[2].toPtr());
                if (touch) {
                    jsChangedTouchesVector.push_back(TouchToJSVal(m_Cx, touch));
                }
            } else {
                for(auto const& touch : changedTouches) {
                    if (!touch) continue;
                    jsChangedTouchesVector.push_back(TouchToJSVal(m_Cx, touch.get()));
                }
            }

            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);
            JSObjectBuilder obj(m_Cx, eventObj);

            v8::Local<v8::Object> jsTouchesObj = JSUtils::NewArray(m_Cx, jsTouchesVector);
            v8::Local<v8::Object> jsChangedTouchesObj = JSUtils::NewArray(m_Cx, jsChangedTouchesVector);
            v8::Local<v8::Object> jsTargetTouchesObj = JSUtils::NewArray(m_Cx, jsTargetTouchesVector);

            obj.set("touches", (v8::Local<v8::Object>)jsTouchesObj);
            obj.set("changedTouches", (v8::Local<v8::Object>)jsChangedTouchesObj);
            obj.set("targetTouches", (v8::Local<v8::Object>)jsTargetTouchesObj);

            if (!this->fireInputEvent(msg.m_Args[1].toInt(), eventObj, msg)) {
                break;
            }
        } break;
        default:
            break;
    }
}

void JSCanvas::onMessageLost(const SharedMessages::Message &msg)
{
}

JSCanvas::JSCanvas(CanvasHandler *handler)
    : m_CanvasHandler(handler)
{
    m_CanvasHandler->m_JsCanvas = this;
    m_CanvasHandler->addListener(this);

    /*
        Trigger "loaded" event if not lazy loaded
    */
    m_CanvasHandler->checkLoaded(true);
}

bool JSCanvas::fireInputEvent(int ev, v8::Local<v8::Object> evObj, const Core::SharedMessages::Message &msg)
{
    v8::Local<v8::Value> evVal;
    evVal = JSUtils::ObjectOrNullValue(m_Cx, evObj);
    if (!this->fireJSEvent(InputEvent::GetName(ev), evVal)) {
        // No listeners
        return true;
    }

    SharedMessages::Message *nonconstmsg = (SharedMessages::Message *)&msg;

    /* TODO: sort out this dirty hack */

    v8::Local<v8::Value> cancelBubble;
    if (JSUtils::GetProperty(m_Cx, evObj, "cancelBubble", &cancelBubble)) {
        if (cancelBubble->IsBoolean() && cancelBubble->IsTrue()) {
            nonconstmsg->m_Priv |= Events::kEventStateFlag_stopped;;
        }
    }

    v8::Local<v8::Value> defaultPrevented;
    if (JSUtils::GetProperty(m_Cx, evObj, "defaultPrevented", &defaultPrevented)) {
        if (defaultPrevented->IsBoolean() && defaultPrevented->IsTrue()) {
            nonconstmsg->m_Priv |= Events::kEventStateFlag_prevented;
        }
    }

    return true;
}

JSCanvas::~JSCanvas()
{
    delete m_CanvasHandler;
}
// }}}

/*
    What JS is given of a canvas it didn't give (its parent, its siblings, a
    canvas found by its id) : the weak m_Instance of its JSCanvas, empty from the
    collection that found it dead. m_JsObj still had it until the C++ heap was
    swept, and gave JS a dead object (a crash, since 2026-12-19 on V8).
*/
v8::Local<v8::Object> JSCanvas::LiveObject(CanvasHandler *handler)
{
    if (!handler || !handler->m_JsCanvas) {
        return v8::Local<v8::Object>();
    }

    return handler->m_JsCanvas->getJSObject();
}

void JSCanvas::RegisterObject(v8::Isolate *cx)
{
    JSCanvas::ExposeClass(cx, "Canvas",
        NIDIUM_JSCLASS_HAS_SLOTS(1), kJSTracer_ExposeFlag);

}

} // namespace Binding
} // namespace Nidium
