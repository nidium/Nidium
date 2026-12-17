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
#include "Binding/JSWebGL.h"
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

bool ToLayoutLength(JSContext *cx, JS::HandleValue val, LayoutLength *out);

bool ReadLayoutLength(JSContext *cx, JS::HandleObject style, const char *name, LayoutLength *out)
{
    JS::RootedValue val(cx);

    *out = LayoutLength();

    if (!JS_GetProperty(cx, style, name, &val)) {
        return false;
    }

    return ToLayoutLength(cx, val, out);
}

bool ToLayoutLength(JSContext *cx, JS::HandleValue val, LayoutLength *out)
{
    *out = LayoutLength();

    if (val.isNumber()) {
        if (!std::isnan(val.toNumber())) {
            out->kind  = LayoutLength::kPoints;
            out->value = static_cast<float>(val.toNumber());
        }
    } else if (val.isString()) {
        JS::RootedString str(cx, val.toString());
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
bool ReadLayoutKeyword(JSContext *cx, JS::HandleObject style, const char *name, std::string *out)
{
    JS::RootedValue val(cx);

    out->clear();

    if (!JS_GetProperty(cx, style, name, &val)) {
        return false;
    }

    if (val.isString()) {
        JS::RootedString str(cx, val.toString());
        JSAutoByteString text(cx, str);

        if (!text.ptr()) {
            return false;
        }

        *out = text.ptr();
    }

    return true;
}

bool ReadLayoutNumber(JSContext *cx, JS::HandleObject style, const char *name, float fallback, float *out)
{
    JS::RootedValue val(cx);

    if (!JS_GetProperty(cx, style, name, &val)) {
        return false;
    }

    *out = val.isNumber() && !std::isnan(val.toNumber()) ? static_cast<float>(val.toNumber()) : fallback;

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
bool JSCanvas::JS_setBox(JSContext *cx, JS::CallArgs &args)
{
    JSBoxStyle *style      = nullptr;
    JSParagraph *paragraph = nullptr;
    JS::RootedValue first(cx, args.get(0)), second(cx, args.get(1));

    if (first.isObject()) {
        style = JSBoxStyle::GetInstance(&first.toObject());
    }

    if (second.isObject()) {
        paragraph = JSParagraph::GetInstance(&second.toObject());
    }

    if ((!style && !first.isNullOrUndefined()) || (!paragraph && !second.isNullOrUndefined())) {
        JS_ReportErrorUTF8(cx, "setBox() expects a BoxStyle and a Paragraph, or null");
        return false;
    }

    if (!m_CanvasHandler->setBox(style ? style->style() : nullptr, paragraph ? paragraph->paragraph() : nullptr)) {
        JS_ReportErrorUTF8(cx, "setBox() : the canvas already has a context, or a surface with its own size");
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
JSString *JSCanvas::JS_toDataURL(JSContext *cx)
{
    static const char kEmpty[]  = "data:,";
    static const char kPrefix[] = "data:image/png;base64,";
    Graphics::Image *image = Snapshot(m_CanvasHandler->getContext());
    sk_sp<SkData> png      = image ? image->getPNG() : nullptr;

    delete image;

    if (!png || png->size() == 0) {
        return JS_NewStringCopyZ(cx, kEmpty);
    }

    char *encoded = Core::Utils::B64Encode(png->bytes(), png->size());

    if (encoded == nullptr) {
        JS_ReportOutOfMemory(cx);
        return nullptr;
    }

    std::string url(kPrefix);

    url += encoded;
    free(encoded);

    return JS_NewStringCopyN(cx, url.data(), url.size());
}

/*
    setLayoutLength(which, value) : one length of the style given by
    setLayout(), alone, with the same values (a number of pixels, "50%",
    "auto", undefined). |which| : 0 to 3 for "top", "right", "bottom" and
    "left", 4 "width", 5 "height", 6 "minWidth", 7 "minHeight", 8 "maxWidth",
    9 "maxHeight". What an animation changes at each frame : setLayout()
    reads some forty properties.
*/
void JSCanvas::JS_setLayoutLength(JSContext *cx, int32_t which, JS::HandleValue value)
{
    static const YGEdge edges[] = { YGEdgeTop, YGEdgeRight, YGEdgeBottom, YGEdgeLeft };
    YGNodeRef node = m_CanvasHandler->m_YogaRef;
    LayoutLength length;

    if (!ToLayoutLength(cx, value, &length)) {
        JS_ClearPendingException(cx);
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
    bool JSCanvas::JSGetter_##name(JSContext *cx, JS::MutableHandleValue vp) \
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

bool JSCanvas::JS_setLayout(JSContext *cx, JS::CallArgs &args)
{
    if (!args[0].isObject()) {
        JS_ReportErrorUTF8(cx, "setLayout() expects an object");
        return false;
    }

    JS::RootedObject style(cx, &args[0].toObject());

    /*
        Another canvas : its style is copied. Many boxes have the same
        style, which is then read once, on a canvas kept for that.
    */
    if (JSCanvas::InstanceOf(style)) {
        Graphics::CanvasHandler *from = JSCanvas::GetInstanceUnsafe(style)->getHandler();

        if (from != nullptr && from != m_CanvasHandler) {
            m_CanvasHandler->setLayoutFrom(from->m_YogaRef, !from->canOverflow());
        }

        return true;
    }

    /*
        The boxes of CSS are laid out as the specification says : without
        what the configuration of the other canvases keeps of the old Yoga
    */
    YGNodeRef node = m_CanvasHandler->m_YogaRef;
    bool fixed = false, clips = false;

    if (YGNodeGetConfig(node) != Graphics::CanvasHandler::StandardLayoutConfig()) {
        YGNodeSetConfig(node, Graphics::CanvasHandler::StandardLayoutConfig());
    }

    if (!ReadLayout(cx, style, node, &fixed, &clips)) {
        return false;
    }

    /* Fixed : not scrolled with what its parent has. What is out of the box is drawn unless the canvas clips its content */
    m_CanvasHandler->setFixedInParent(fixed);
    m_CanvasHandler->setClipsContent(clips);
    m_CanvasHandler->m_ContentHasEdges = true;

    return true;
}

bool JSCanvas::ReadLayout(JSContext *cx, JS::HandleObject style, YGNodeRef node, bool *fixed, bool *clips)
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

bool JSCanvas::JS_getDimensions(JSContext *cx, JS::CallArgs &args)
{
    float width = NAN, height = NAN, left = NAN, top = NAN, aleft = NAN, atop = NAN;
    bool nocheck = false;

    if (args.length() >= 1 && args[0].isBoolean()) {
        nocheck = args[0].toBoolean();
    }

    if (!m_CanvasHandler->getDimensions(&width, &height, &left,
        &top, &aleft, &atop)) {

        if (!nocheck) {
            width = height = left = top = aleft = atop = top = NAN;
        }
    }

    JS::RootedObject out(cx, JS_NewPlainObject(cx));

    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "width", width);
    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "height", height);
    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "left", left);
    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "top", top);

    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "aleft", aleft);
    NIDIUM_JSOBJ_SET_PROP_FLOAT(out, "atop", atop);

    args.rval().setObject(*out);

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

bool JSCanvas::JS_getParent(JSContext *cx, JS::CallArgs &args)
{
    CanvasHandler *parent = m_CanvasHandler->getParent();
    if (parent) {
        args.rval().setObjectOrNull(parent->m_JsObj);
    } else {
        args.rval().setNull();
    }

    return true;
}

bool JSCanvas::JS_getFirstChild(JSContext *cx, JS::CallArgs &args)
{
    CanvasHandler *val = m_CanvasHandler->getFirstChild();
    if (val) {
        args.rval().setObjectOrNull(val->m_JsObj);
    } else {
        args.rval().setNull();
    }

    return true;
}

bool JSCanvas::JS_getLastChild(JSContext *cx, JS::CallArgs &args)
{
    CanvasHandler *val = m_CanvasHandler->getLastChild();
    if (val) {
        args.rval().setObjectOrNull(val->m_JsObj);
    } else {
        args.rval().setNull();
    }

    return true;
}

bool JSCanvas::JS_getNextSibling(JSContext *cx, JS::CallArgs &args)
{
    CanvasHandler *val = m_CanvasHandler->getNextSibling();
    if (val) {
        args.rval().setObjectOrNull(val->m_JsObj);
    } else {
        args.rval().setNull();
    }

    return true;
}

bool JSCanvas::JS_getPrevSibling(JSContext *cx, JS::CallArgs &args)
{
    CanvasHandler *val = m_CanvasHandler->getPrevSibling();
    if (val) {
        args.rval().setObjectOrNull(val->m_JsObj);
    } else {
        args.rval().setNull();
    }

    return true;
}

bool JSCanvas::JS_getChildren(JSContext *cx, JS::CallArgs &args)
{
    uint32_t i;
    int32_t count = m_CanvasHandler->countChildren();

    if (!count) {
        JS::RootedObject retObj(cx, JS::NewArrayObject(cx, 0));
        args.rval().setObjectOrNull(retObj);
        return true;
    }

    CanvasHandler *list[count];

    m_CanvasHandler->getChildren(list);
    JS::RootedObject jlist(cx, JS::NewArrayObject(cx, count));
    for (i = 0; i < count; i++) {
        JS::RootedValue objVal(cx, JS::ObjectOrNullValue(list[i]->m_JsObj));
        JS_SetElement(cx, jlist, i, objVal);
    }
    JS::RootedValue val(cx, JS::ObjectValue(*jlist));

    args.rval().set(val);

    return true;
}

bool JSCanvas::JS_getVisibleRect(JSContext *cx, JS::CallArgs &args)
{
    Rect rect = m_CanvasHandler->getVisibleRect();
    JS::RootedObject ret(cx, JS_NewPlainObject(cx));

#define SET_PROP(where, name, val)                        \
    JS_DefineProperty(cx, where, (const char *)name, val, \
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

bool JSCanvas::JS_addSubCanvas(JSContext *cx, JS::CallArgs &args)
{
    CanvasHandler *handler = NULL;
    JSCanvas *csub;

    JS::RootedObject sub(cx);
    if (!ConvertArgs(cx, args, 1, &sub)) {
        return false;
    }

    if ((csub = JSCanvas::GetInstance(sub)) == NULL) {
        JS_ReportErrorUTF8(cx, "add() First parameter is not a Canvas Object");
        return false;
    }

    if ((handler = csub->getHandler()) == NULL) {
        return true;
    }

    if (m_CanvasHandler == handler) {
        JS_ReportErrorUTF8(cx, "Canvas: Can't add to itself");
        return false;
    }

    m_CanvasHandler->addChild(handler);

    return true;
}

bool JSCanvas::JS_insertBefore(JSContext *cx, JS::CallArgs &args)
{
    CanvasHandler *handler_insert = NULL, *handler_ref = NULL;

    JS::RootedObject ref(cx);
    JS::RootedObject insert(cx);

    if (!ConvertArgs(cx, args, 2, &insert, &ref)) {
        return false;
    }

    if (!insert || !JSCanvas::InstanceOf(insert)) {
        JS_ReportErrorUTF8(cx, "add() First parameter is not a Canvas Object");
        return false;
    }

    if ((handler_insert = JSCanvas::GetInstanceUnsafe(insert)->getHandler())
        == NULL) {

        return true;
    }

    if (ref && JSCanvas::InstanceOf(ref)) {
        handler_ref = JSCanvas::GetInstanceUnsafe(ref)->getHandler();
    }

    if (m_CanvasHandler == handler_insert) {
        JS_ReportErrorUTF8(cx, "Canvas: Can't add to itself");
        return false;
    }

    m_CanvasHandler->insertBefore(handler_insert, handler_ref);

    return true;
}

bool JSCanvas::JS_insertAfter(JSContext *cx, JS::CallArgs &args)
{
    CanvasHandler *handler_insert = NULL, *handler_ref = NULL;

    JS::RootedObject insert(cx);
    JS::RootedObject ref(cx);

    if (!ConvertArgs(cx, args, 2, &insert, &ref)) {
        return false;
    }

    if (!insert || !JSCanvas::InstanceOf(insert)) {
        JS_ReportErrorUTF8(cx, "add() First parameter is not a Canvas Object");
        return false;
    }

    if ((handler_insert = JSCanvas::GetInstanceUnsafe(insert)->getHandler())
        == NULL) {

        return true;
    }

    if (ref && JSCanvas::InstanceOf(ref)) {
        handler_ref = JSCanvas::GetInstanceUnsafe(ref)->getHandler();
    }

    if (m_CanvasHandler == handler_insert) {
        JS_ReportErrorUTF8(cx, "Canvas: Can't add to itself");
        return false;
    }

    m_CanvasHandler->insertAfter(handler_insert, handler_ref);

    return true;
}

bool JSCanvas::JS_requestPaint()
{
    m_CanvasHandler->invalidate();

    return true;
}

bool JSCanvas::JS_getContext(JSContext *cx, JS::CallArgs &args)
{

    Context *nctx   = Context::GetObject<Frontend::Context>(cx);
    UIInterface *ui = nctx->getUI();

    JS::RootedString mode(cx, args[0].toString());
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
    JS::RootedObject JSCanvasCtx(cx);

    /* The context is lazy-created */
    if (canvasctx == NULL) {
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
                    m_CanvasHandler, cx,
                    width,
                    height,
                    ui, m_CanvasHandler->m_OwnSurface);

                if (ctx2d->getSkiaContext() == NULL) {
                    delete ctx2d;
                    JS_ReportErrorUTF8(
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

                if (args.length() > 1 && args[1].isObject()) {
                    JS::RootedObject asked(cx, &args[1].toObject());
                    JS::RootedValue value(cx);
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
                        if (!JS_GetProperty(cx, asked, member.name, &value)) {
                            return false;
                        }

                        if (!value.isUndefined()) {
                            *member.member = JS::ToBoolean(value);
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

        assert(JSCanvasCtx != nullptr);

        /*  Protect against GC
            Canvas.slot[0] = context
        */
        JSUtils::SetSlot(m_Instance, 0, JS::ObjectValue(*JSCanvasCtx));

    } else if (canvasctx->m_Mode != ctxmode
               || (ctxmode == CanvasContext::CONTEXT_WEBGL
                   && static_cast<Canvas3DContext *>(canvasctx)->getAttributes().version != version)) {
        JS::WarnUTF8(cx, "Bad context requested");
        /* A mode is requested but another one was already created */
        args.rval().setNull();
        return true;
    } else {
        JSCanvasCtx = canvasctx->getJSInstance();
    }

    args.rval().setObjectOrNull(JSCanvasCtx);

    return true;
}

bool JSCanvas::JS_setContext(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedObject obj(cx, args[0].toObjectOrNull());
    if (!obj.get()) {
        return true;
    }

    CanvasContext *context = Canvas2DContext::GetInstance(obj);

    if (!context) {
        JS_ReportErrorUTF8(
            cx, "setContext() argument must a CanvasRenderingContext2D object");
        return false;
    }

    m_CanvasHandler->setContext(context);

    /*
        If a context was already attached, it's going to be GC'd
        since it's not longer reachable from slot 0.
    */
    JS::RootedValue slot(cx, JS::ObjectValue(*obj));
    JSUtils::SetSlot(m_CanvasHandler->m_JsObj, 0, slot);

    return true;
}

bool JSCanvas::JSSetter_scrollLeft(JSContext *cx, JS::MutableHandleValue vp)
{
    double dval;

    /* A pixel of the display isn't always a whole point */
    if (!JS::ToNumber(cx, vp, &dval) || !std::isfinite(dval)) {
        JS_ClearPendingException(cx);
        return true;
    }

    m_CanvasHandler->setScrollLeft(dval);

    return true;
}

bool JSCanvas::JSSetter_scrollTop(JSContext *cx, JS::MutableHandleValue vp)
{
    double dval;

    /* A pixel of the display isn't always a whole point */
    if (!JS::ToNumber(cx, vp, &dval) || !std::isfinite(dval)) {
        JS_ClearPendingException(cx);
        return true;
    }

    m_CanvasHandler->setScrollTop(dval);

    return true;
}

bool JSCanvas::JSSetter_allowNegativeScroll(JSContext *cx, JS::MutableHandleValue vp)
{
    if (!vp.isBoolean()) {

        return true;
    }

    m_CanvasHandler->setAllowNegativeScroll(vp.toBoolean());

    return true;
}





bool JSCanvas::JSSetter_visible(JSContext *cx, JS::MutableHandleValue vp)
{
    if (!vp.isBoolean()) {

        return true;
    }

    m_CanvasHandler->setHidden(!vp.toBoolean());

    return true;
}

bool JSCanvas::JSSetter_coating(JSContext *cx, JS::MutableHandleValue vp)
{
    int32_t dval;

    if (!JS::ToInt32(cx, vp, &dval)) {
        return true;
    }

    m_CanvasHandler->setPropCoating(dval);

    return true;
}


bool JSCanvas::JSSetter_position(JSContext *cx, JS::MutableHandleValue vp)
{
    if (!vp.isString()) {
        vp.setNull();
        return true;
    }
    JS::RootedString vpStr(cx, JS::ToString(cx, vp));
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

bool JSCanvas::JSSetter_display(JSContext *cx, JS::MutableHandleValue vp)
{
    JS::RootedString sdisplay(cx, JS::ToString(cx, vp));

    if (!sdisplay.get()) {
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


bool JSCanvas::JSSetter_id(JSContext *cx, JS::MutableHandleValue vp)
{
    JS::RootedString sid(cx, JS::ToString(cx, vp));

    if (!sid.get()) {
        return true;
    }

    JSAutoByteString cid(cx, sid);

    m_CanvasHandler->setId(cid.ptr());

    return true;
}

bool JSCanvas::JSSetter_cursor(JSContext *cx, JS::MutableHandleValue vp)
{
    if (!vp.isString()) {

        return true;
    }

    JS::RootedString vpStr(cx, vp.toString());
    JSAutoByteString type(cx, vpStr);
    for (int i = 0; nidium_cursors_list[i].str != NULL; i++) {
        if (strncasecmp(nidium_cursors_list[i].str, type.ptr(),
                        strlen(nidium_cursors_list[i].str)) == 0) {

            m_CanvasHandler->setCursor(nidium_cursors_list[i].type);
            break;
        }
    }

    return true;
}


bool JSCanvas::JSGetter_cursor(JSContext *cx, JS::MutableHandleValue vp)
{
    int cursor = m_CanvasHandler->getCursor();

    for (int i = 0; nidium_cursors_list[i].str != NULL; i++) {
        if (nidium_cursors_list[i].type == cursor) {
            vp.setString(
                JS_NewStringCopyZ(cx, nidium_cursors_list[i].str));

            break;
        }
    }
    return true;
}

/*
    Whether a press on the canvas drags the window, for a window without title bar : true, false
    (a button in a bar that drags), or null for what its parent says
*/
bool JSCanvas::JSSetter_windowDrag(JSContext *cx, JS::MutableHandleValue vp)
{
    m_CanvasHandler->setWindowDrag(vp.isNullOrUndefined() ? CanvasHandler::kWindowDrag_Inherit
                                   : JS::ToBoolean(vp) ? CanvasHandler::kWindowDrag_Yes
                                   : CanvasHandler::kWindowDrag_No);

    return true;
}

bool JSCanvas::JSGetter_windowDrag(JSContext *cx, JS::MutableHandleValue vp)
{
    CanvasHandler::WindowDrag drag = m_CanvasHandler->getWindowDrag();

    if (drag == CanvasHandler::kWindowDrag_Inherit) {
        vp.setNull();
    } else {
        vp.setBoolean(drag == CanvasHandler::kWindowDrag_Yes);
    }

    return true;
}

bool JSCanvas::JSGetter_clientWidth(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setInt32(m_CanvasHandler->p_Width.getCachedValue() +
        (m_CanvasHandler->p_Coating * 2));

    return true;
}

bool JSCanvas::JSGetter_clientHeight(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setInt32(m_CanvasHandler->p_Height.getCachedValue() +
        (m_CanvasHandler->p_Coating * 2));

    return true;
}

bool JSCanvas::JSGetter_clientTop(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setInt32(m_CanvasHandler->getPropTop() - m_CanvasHandler->p_Coating);

    return true;
}

bool JSCanvas::JSGetter_clientLeft(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setInt32(m_CanvasHandler->getPropLeft() - m_CanvasHandler->p_Coating);

    return true;
}


bool JSCanvas::JSGetter_innerWidth(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setInt32(m_CanvasHandler->getContentWidth());

    return true;
}

bool JSCanvas::JSGetter_innerHeight(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setInt32(m_CanvasHandler->getContentHeight());

    return true;
}

bool JSCanvas::JSGetter___visible(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_CanvasHandler->isDisplayed());

    return true;
}

bool JSCanvas::JSGetter___top(JSContext *cx, JS::MutableHandleValue vp)
{
    m_CanvasHandler->computeAbsolutePosition();
    vp.setDouble(m_CanvasHandler->getPropTopAbsolute());

    return true;
}

bool JSCanvas::JSGetter___left(JSContext *cx, JS::MutableHandleValue vp)
{
    m_CanvasHandler->computeAbsolutePosition();
    vp.setDouble(m_CanvasHandler->getPropLeftAbsolute());

    return true;
}

bool JSCanvas::JSGetter___fixed(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_CanvasHandler->hasAFixedAncestor());

    return true;
}

bool JSCanvas::JSGetter___outofbound(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_CanvasHandler->isOutOfBound());

    return true;
}

bool JSCanvas::JSGetter_ctx(JSContext *cx, JS::MutableHandleValue vp)
{
    if (m_CanvasHandler->m_Context == NULL) {
        vp.setNull();

        return true;
    }
    JS::RootedObject retObj(cx, m_CanvasHandler->m_Context->getJSInstance());
    vp.setObjectOrNull(retObj);

    return true;
}

/*
    What is drawn behind the canvas, in its rectangle, whatever draws in it (a context, a box, nothing) : a
    BackgroundEffect, or null
*/
bool JSCanvas::JSGetter_backgroundEffect(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setObjectOrNull(m_BackgroundEffect);

    return true;
}

bool JSCanvas::JSSetter_backgroundEffect(JSContext *cx, JS::MutableHandleValue vp)
{
    JSBackgroundEffect *effect = vp.isObject() ? JSBackgroundEffect::GetInstance(&vp.toObject()) : nullptr;

    if (!effect && !vp.isNullOrUndefined()) {
        JS_ReportErrorUTF8(cx, "backgroundEffect is a BackgroundEffect, or null");
        return false;
    }

    m_BackgroundEffect = effect ? &vp.toObject() : nullptr;
    m_CanvasHandler->setBackgroundEffect(effect ? effect->effect() : nullptr);

    return true;
}

bool JSCanvas::JSGetter_opacity(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setDouble(m_CanvasHandler->getPropOpacity());

    return true;
}

bool JSCanvas::JSSetter_opacity(JSContext *cx, JS::MutableHandleValue vp)
{
    double dval;

    if (!JS::ToNumber(cx, vp, &dval)) {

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
bool JSCanvas::JSGetter_ownSurface(JSContext *cx, JS::MutableHandleValue vp)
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

bool JSCanvas::JSSetter_ownSurface(JSContext *cx, JS::MutableHandleValue vp)
{
    bool ownSurface = JS::ToBoolean(vp);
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

bool JSCanvas::JSGetter_overflow(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_CanvasHandler->canOverflow());

    return true;
}

bool JSCanvas::JSSetter_overflow(JSContext *cx, JS::MutableHandleValue vp)
{
    if (!vp.isBoolean()) {

        return true;
    }

    m_CanvasHandler->setOverflow(vp.toBoolean());

    return true;
}

bool JSCanvas::JSGetter_scrollable(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_CanvasHandler->m_ScrollableX && m_CanvasHandler->m_ScrollableY);

    return true;
}

bool JSCanvas::JSSetter_scrollable(JSContext *cx, JS::MutableHandleValue vp)
{
    if (!vp.isBoolean()) {
        return true;
    }

    m_CanvasHandler->m_ScrollableX = vp.toBoolean();
    m_CanvasHandler->m_ScrollableY = vp.toBoolean();

    return true;
}

bool JSCanvas::JSGetter_scrollableX(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_CanvasHandler->m_ScrollableX);

    return true;
}

bool JSCanvas::JSSetter_scrollableX(JSContext *cx, JS::MutableHandleValue vp)
{
    if (!vp.isBoolean()) {
        return true;
    }

    m_CanvasHandler->m_ScrollableX = vp.toBoolean();

    return true;
}

bool JSCanvas::JSGetter_scrollableY(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_CanvasHandler->m_ScrollableY);

    return true;
}

bool JSCanvas::JSSetter_scrollableY(JSContext *cx, JS::MutableHandleValue vp)
{
    if (!vp.isBoolean()) {
        return true;
    }

    m_CanvasHandler->m_ScrollableY = vp.toBoolean();

    return true;
}

bool JSCanvas::JSGetter_scrollLeft(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setNumber(m_CanvasHandler->m_Content.scrollLeft);

    return true;
}

bool JSCanvas::JSGetter_scrollTop(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setNumber(m_CanvasHandler->m_Content.scrollTop);

    return true;
}

bool JSCanvas::JSGetter_allowNegativeScroll(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_CanvasHandler->getAllowNegativeScroll());

    return true;
}

bool JSCanvas::JSGetter_display(JSContext *cx, JS::MutableHandleValue vp)
{
    if (m_CanvasHandler->getPropDisplay()) {
        vp.setString(JS_NewStringCopyZ(cx, "flex"));

        return true;
    }

    vp.setString(JS_NewStringCopyZ(cx, "none"));

    return true;
}

bool JSCanvas::JSGetter_position(JSContext *cx, JS::MutableHandleValue vp)
{
    JS::RootedString jstr(cx);

    switch (m_CanvasHandler->getPositioning()) {
        case CanvasHandler::COORD_RELATIVE:
            jstr = JS_NewStringCopyZ(cx, "relative");
            vp.setString(jstr);
            break;
        case CanvasHandler::COORD_ABSOLUTE:
            jstr = JS_NewStringCopyZ(cx, "absolute");
            vp.setString(jstr);
            break;
        case CanvasHandler::COORD_FIXED:
            jstr = JS_NewStringCopyZ(cx, "fixed");
            vp.setString(jstr);
            break;
        case CanvasHandler::COORD_DEFAULT:
            jstr = JS_NewStringCopyZ(cx, "default");
            vp.setString(jstr);
            break;
    }

    return true;
}

bool JSCanvas::JSGetter_visible(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(!m_CanvasHandler->isHidden());

    return true;
}

bool JSCanvas::JSGetter_coating(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setInt32(m_CanvasHandler->p_Coating);

    return true;
}

bool JSCanvas::JSGetter_id(JSContext *cx, JS::MutableHandleValue vp)
{
    char *cid;
    m_CanvasHandler->getIdentifier(&cid);

    if (cid == nullptr) {
        vp.setNull();

        return true;
    }

    JS::RootedString jstr(cx, JSUtils::NewString(cx, cid));
    vp.setString(jstr);

    return true;
}

bool JSCanvas::JSGetter_idx(JSContext *cx, JS::MutableHandleValue vp)
{
    uint64_t idx = m_CanvasHandler->getIdentifier();

    vp.setNumber((double)idx);

    return true;
}

/* Flexbox container getter */
bool JSCanvas::JSGetter_flexDirection(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setString(JS_NewStringCopyZ(cx,
        YGFlexDirectionToString(
            YGNodeStyleGetFlexDirection(m_CanvasHandler->m_YogaRef))));

    return true;
}

bool JSCanvas::JSGetter_flexWrap(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setString(JS_NewStringCopyZ(cx,
        YGWrapToString(
            YGNodeStyleGetFlexWrap(m_CanvasHandler->m_YogaRef))));

    return true;
}

bool JSCanvas::JSGetter_justifyContent(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setString(JS_NewStringCopyZ(cx,
        YGJustifyToString(
            YGNodeStyleGetJustifyContent(m_CanvasHandler->m_YogaRef))));

    return true;
}

bool JSCanvas::JSGetter_alignItems(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setString(JS_NewStringCopyZ(cx,
        YGAlignToString(
            YGNodeStyleGetAlignItems(m_CanvasHandler->m_YogaRef))));

    return true;
}

bool JSCanvas::JSGetter_alignContent(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setString(JS_NewStringCopyZ(cx,
        YGAlignToString(
            YGNodeStyleGetAlignContent(m_CanvasHandler->m_YogaRef))));

    return true;
}

/* Flexbox items getter */
bool JSCanvas::JSGetter_flexGrow(JSContext *cx, JS::MutableHandleValue vp)
{
    float val = YGNodeStyleGetFlexGrow(m_CanvasHandler->m_YogaRef);

    if (isnan(val)) {
        vp.setUndefined();

        return true;
    }

    vp.setNumber(val);

    return true;
}

bool JSCanvas::JSGetter_flexShrink(JSContext *cx, JS::MutableHandleValue vp)
{
    float val = YGNodeStyleGetFlexShrink(m_CanvasHandler->m_YogaRef);

    if (isnan(val)) {
        vp.setUndefined();

        return true;
    }

    vp.setNumber(val);

    return true;
}

bool JSCanvas::JSGetter_flexBasis(JSContext *cx, JS::MutableHandleValue vp)
{
    YGValue val = YGNodeStyleGetFlexBasis(m_CanvasHandler->m_YogaRef);
    if (isnan(val.value)) {
        vp.setUndefined();

        return true;
    }

    vp.setNumber(val.value);

    return true;
}

bool JSCanvas::JSGetter_alignSelf(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setString(JS_NewStringCopyZ(cx,
        YGAlignToString(
            YGNodeStyleGetAlignSelf(m_CanvasHandler->m_YogaRef))));

    return true;
}

bool JSCanvas::JSGetter_aspectRatio(JSContext *cx, JS::MutableHandleValue vp)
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
bool JSCanvas::JSSetter_flexDirection(JSContext *cx, JS::MutableHandleValue vp)
{
    if (!vp.isString()) {
        return true;
    }
    JS::RootedString vpStr(cx, JS::ToString(cx, vp));
    JSAutoByteString setstr(cx, vpStr);

    YGNodeStyleSetFlexDirection(m_CanvasHandler->m_YogaRef,
        Graphics::YogaFlexDirectionFromString(setstr.ptr()));

    return true;
}

bool JSCanvas::JSSetter_flexWrap(JSContext *cx, JS::MutableHandleValue vp)
{
    if (!vp.isString()) {
        return true;
    }
    JS::RootedString vpStr(cx, JS::ToString(cx, vp));
    JSAutoByteString setstr(cx, vpStr);

    YGNodeStyleSetFlexWrap(m_CanvasHandler->m_YogaRef,
        Graphics::YogaWrapFromString(setstr.ptr()));

    return true;
}

bool JSCanvas::JSSetter_justifyContent(JSContext *cx, JS::MutableHandleValue vp)
{
    if (!vp.isString()) {
        return true;
    }
    JS::RootedString vpStr(cx, JS::ToString(cx, vp));
    JSAutoByteString setstr(cx, vpStr);

    YGNodeStyleSetJustifyContent(m_CanvasHandler->m_YogaRef,
        Graphics::YogaJustifyFromString(setstr.ptr()));

    return true;
}

bool JSCanvas::JSSetter_alignItems(JSContext *cx, JS::MutableHandleValue vp)
{
    if (!vp.isString()) {
        return true;
    }
    JS::RootedString vpStr(cx, JS::ToString(cx, vp));
    JSAutoByteString setstr(cx, vpStr);

    YGNodeStyleSetAlignItems(m_CanvasHandler->m_YogaRef,
        Graphics::YogaAlignFromString(setstr.ptr()));

    return true;
}

bool JSCanvas::JSSetter_alignContent(JSContext *cx, JS::MutableHandleValue vp)
{
    if (!vp.isString()) {
        return true;
    }
    JS::RootedString vpStr(cx, JS::ToString(cx, vp));
    JSAutoByteString setstr(cx, vpStr);

    YGNodeStyleSetAlignContent(m_CanvasHandler->m_YogaRef,
        Graphics::YogaAlignFromString(setstr.ptr()));

    return true;
}

/*
    Space between the children of a flexbox container : a number, or a
    percentage ("5%") of the size of the container
*/
static bool GetYogaGap(YGNodeRef node, YGGutter gutter,
                       JS::MutableHandleValue vp)
{
    float val = YGNodeStyleGetGap(node, gutter);

    if (isnan(val)) {
        vp.setUndefined();
    } else {
        vp.setNumber(val);
    }

    return true;
}

static bool SetYogaGap(JSContext *cx, YGNodeRef node, YGGutter gutter,
                       JS::MutableHandleValue vp)
{
    double dval;

    if (vp.isNullOrUndefined()) {
        YGNodeStyleSetGap(node, gutter, YGUndefined);
        return true;
    }

    if (vp.isString()) {
        JS::RootedString vpStr(cx, vp.toString());
        JSAutoByteString setstr(cx, vpStr);
        char *end;

        dval = strtod(setstr.ptr(), &end);

        if (end != setstr.ptr() && *end == '%') {
            YGNodeStyleSetGapPercent(node, gutter, nidium_max(0, dval));
            return true;
        }
    }

    if (!JS::ToNumber(cx, vp, &dval)) {
        return true;
    }

    YGNodeStyleSetGap(node, gutter, isnan(dval) ? YGUndefined
                                                : nidium_max(0, dval));

    return true;
}

bool JSCanvas::JSGetter_gap(JSContext *cx, JS::MutableHandleValue vp)
{
    return GetYogaGap(m_CanvasHandler->m_YogaRef, YGGutterAll, vp);
}

bool JSCanvas::JSGetter_rowGap(JSContext *cx, JS::MutableHandleValue vp)
{
    return GetYogaGap(m_CanvasHandler->m_YogaRef, YGGutterRow, vp);
}

bool JSCanvas::JSGetter_columnGap(JSContext *cx, JS::MutableHandleValue vp)
{
    return GetYogaGap(m_CanvasHandler->m_YogaRef, YGGutterColumn, vp);
}

bool JSCanvas::JSSetter_gap(JSContext *cx, JS::MutableHandleValue vp)
{
    return SetYogaGap(cx, m_CanvasHandler->m_YogaRef, YGGutterAll, vp);
}

bool JSCanvas::JSSetter_rowGap(JSContext *cx, JS::MutableHandleValue vp)
{
    return SetYogaGap(cx, m_CanvasHandler->m_YogaRef, YGGutterRow, vp);
}

bool JSCanvas::JSSetter_columnGap(JSContext *cx, JS::MutableHandleValue vp)
{
    return SetYogaGap(cx, m_CanvasHandler->m_YogaRef, YGGutterColumn, vp);
}

/* Flexbox items setter */
bool JSCanvas::JSSetter_flexGrow(JSContext *cx, JS::MutableHandleValue vp)
{
    double dval;

    if (!JS::ToNumber(cx, vp, &dval)) {
        return true;
    }

    dval = nidium_max(0, dval);

    YGNodeStyleSetFlexGrow(m_CanvasHandler->m_YogaRef, dval);

    return true;
}

bool JSCanvas::JSSetter_flexShrink(JSContext *cx, JS::MutableHandleValue vp)
{
    double dval;

    if (!JS::ToNumber(cx, vp, &dval)) {
        return true;
    }

    dval = nidium_max(0, dval);

    YGNodeStyleSetFlexShrink(m_CanvasHandler->m_YogaRef, dval);

    return true;
}

bool JSCanvas::JSSetter_flexBasis(JSContext *cx, JS::MutableHandleValue vp)
{
    JS::RootedString vpStr(cx, JS::ToString(cx, vp));
    JSAutoByteString setstr(cx, vpStr);

    if (strcmp("auto", setstr.ptr()) == 0) {

        YGNodeStyleSetFlexBasisAuto(m_CanvasHandler->m_YogaRef);

        return true;
    }

    double dval;

    if (!JS::ToNumber(cx, vp, &dval)) {
        return true;
    }

    dval = nidium_max(0, dval);

    YGNodeStyleSetFlexBasis(m_CanvasHandler->m_YogaRef, dval);

    return true;
}

bool JSCanvas::JSSetter_alignSelf(JSContext *cx, JS::MutableHandleValue vp)
{
    if (!vp.isString()) {
        return true;
    }

    JS::RootedString vpStr(cx, JS::ToString(cx, vp));
    JSAutoByteString setstr(cx, vpStr);

    YGNodeStyleSetAlignSelf(m_CanvasHandler->m_YogaRef,
        Graphics::YogaAlignFromString(setstr.ptr()));

    return true;
}

bool JSCanvas::JSSetter_aspectRatio(JSContext *cx, JS::MutableHandleValue vp)
{
    double dval;

    if (vp.isNullOrUndefined()) {
        YGNodeStyleSetAspectRatio(m_CanvasHandler->m_YogaRef, YGUndefined);
        return true;
    }

    if (!JS::ToNumber(cx, vp, &dval)) {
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

JSCanvas *JSCanvas::Constructor(JSContext *cx, JS::CallArgs &args,
    JS::HandleObject obj)
{
    double width = NAN, height = NAN;
    CanvasHandler *handler;

    if (args.length() >= 1 && !args[0].isNullOrUndefined() && !JS::ToNumber(cx, args[0], &width)) {
        width = NAN;
    }

    if (args.length() >= 2 && !args[1].isNullOrUndefined() && !JS::ToNumber(cx, args[1], &height)) {
        height = NAN;
    }

    handler = new CanvasHandler(width, height,
        Context::GetObject<Frontend::Context>(cx), true);

    handler->m_Context = NULL;
    handler->m_JsCx    = cx;
    handler->m_JsObj   = obj;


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

void JSCanvas::jsObjectMoved(JSObject *obj)
{
    if (m_CanvasHandler) {
        m_CanvasHandler->m_JsObj.unbarrieredSet(obj);
    }
}

void JSCanvas::jsTrace(class JSTracer *trc)
{
    if (m_BackgroundEffect) {
        JS::TraceEdge(trc, &m_BackgroundEffect, "Canvas background effect");
    }

    CanvasHandler *handler = this->getHandler();

    if (handler != NULL) {
        CanvasHandler *cur;

        for (cur = handler->getFirstChild(); cur != NULL; cur = cur->m_Next) {
            if (cur->m_JsObj) {
                JS::TraceEdge(trc, &cur->m_JsObj.heap(), "nidiumcanvasroot");
            }
        }
    }
}

static JS::Value TouchToJSVal(JSContext *cx, Frontend::InputTouch *touch)
{
    JSObjectBuilder obj(cx);

    JS::RootedObject targetObj(cx, touch->getTarget()->m_JsObj);

    obj.set("screenX", touch->x);
    obj.set("screenY", touch->y);
    obj.set("clientX", touch->x);
    obj.set("clientY", touch->y);
    obj.set("pageX", touch->x);
    obj.set("pageY", touch->y);

    obj.set("target", (JS::HandleObject)targetObj);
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

    JSContext *cx = m_Cx;
    JS::RootedObject ro(cx, m_Instance);

    /* The canvas is dead, its JS object waits for its finalizer */
    if (!ro) {
        return;
    }

    switch (msg.event()) {
        case NIDIUM_EVENT(CanvasHandler, RESIZE_EVENT): {
            JS::RootedObject eventObj(m_Cx, JSEvents::CreateEventObject(m_Cx));
            JS::RootedValue eventValue(m_Cx);

            eventValue.setObjectOrNull(eventObj);
            this->fireJSEvent("resize", &eventValue);
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, PAINT_EVENT): {
            JS::RootedObject eventObj(m_Cx, JSEvents::CreateEventObject(m_Cx));
            JS::RootedValue eventValue(m_Cx);

            eventValue.setObjectOrNull(eventObj);
            this->fireJSEvent("paint", &eventValue);
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, CONTEXTLOST_EVENT): {
            /* No longer retain a reference to the context */
            JSUtils::SetSlot(m_Instance, 0, JS::UndefinedValue());

            JS::RootedObject eventObj(m_Cx, JSEvents::CreateEventObject(m_Cx));
            JS::RootedValue eventValue(m_Cx);

            eventValue.setObjectOrNull(eventObj);
            this->fireJSEvent("contextlost", &eventValue);
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, WEBGLCONTEXTLOST_EVENT): {
            JS::RootedObject eventObj(m_Cx, JSEvents::CreateEventObject(m_Cx));
            JS::RootedValue eventValue(m_Cx);
            JS::RootedValue prevented(m_Cx);

            eventValue.setObjectOrNull(eventObj);
            this->fireJSEvent("webglcontextlost", &eventValue);

            /* A listener that calls preventDefault() says that it can handle a context that is restored */
            if (eventObj && !JS_GetProperty(m_Cx, eventObj, "defaultPrevented", &prevented)) {
                JS_ClearPendingException(m_Cx);
            }

            CanvasContext *context = m_CanvasHandler ? m_CanvasHandler->getContext() : nullptr;

            if (context && context->m_Mode == CanvasContext::CONTEXT_WEBGL) {
                static_cast<Canvas3DContext *>(context)->contextLostEventFired(prevented.isTrue());
            }
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, WEBGLCONTEXTRESTORED_EVENT): {
            CanvasContext *context = m_CanvasHandler ? m_CanvasHandler->getContext() : nullptr;

            if (!context || context->m_Mode != CanvasContext::CONTEXT_WEBGL
                || !static_cast<Canvas3DContext *>(context)->restoreLostContext()) {
                break;
            }

            JS::RootedObject eventObj(m_Cx, JSEvents::CreateEventObject(m_Cx));
            JS::RootedValue eventValue(m_Cx);

            eventValue.setObjectOrNull(eventObj);
            this->fireJSEvent("webglcontextrestored", &eventValue);
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, LOADED_EVENT): {
            JS::RootedObject eventObj(m_Cx, JSEvents::CreateEventObject(m_Cx));
            JS::RootedValue eventValue(m_Cx);

            eventValue.setObjectOrNull(eventObj);
            this->fireJSEvent("load", &eventValue);
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, MOUNT_EVENT): {
            JS::RootedObject eventObj(m_Cx, JSEvents::CreateEventObject(m_Cx));
            JS::RootedValue eventValue(m_Cx);

            eventValue.setObjectOrNull(eventObj);
            this->fireJSEvent("mount", &eventValue);
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, UNMOUNT_EVENT): {
            JS::RootedObject eventObj(m_Cx, JSEvents::CreateEventObject(m_Cx));
            JS::RootedValue eventValue(m_Cx);

            eventValue.setObjectOrNull(eventObj);
            this->fireJSEvent("unmount", &eventValue);
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, CHANGE_EVENT): {
            const char *name = NULL;
            JS::RootedValue value(cx);

            switch (msg.m_Args[1].toInt()) {
                case CanvasHandler::kContentWidth_Changed:
                    name = "contentWidth";
                    value.setInt32(msg.m_Args[2].toInt());
                    break;
                case CanvasHandler::kContentHeight_Changed:
                    name = "contentHeight";
                    value.setInt32(msg.m_Args[2].toInt());
                    break;
            }

            JS::RootedObject eventObj(m_Cx, JSEvents::CreateEventObject(m_Cx));
            JSObjectBuilder obj(m_Cx, eventObj);
            JS::RootedValue eventValue(m_Cx, obj.jsval());
            obj.set("property", name);
            obj.set("value", value);

            this->fireJSEvent("change", &eventValue);

            break;
        }
        case NIDIUM_EVENT(CanvasHandler, DRAG_EVENT): {
            ndm_log(NDM_LOG_DEBUG, "JSCanvas", "Drag event detected");
        }
        case NIDIUM_EVENT(CanvasHandler, MOUSE_EVENT): {
            JS::RootedObject eventObj(m_Cx, JSEvents::CreateEventObject(m_Cx));
            CanvasHandler *target
                = static_cast<CanvasHandler *>(msg.m_Args[8].toPtr());
            JSObjectBuilder obj(m_Cx, eventObj);
            obj.set("x", msg.m_Args[2].toInt());
            obj.set("y", msg.m_Args[3].toInt());
            obj.set("clientX", msg.m_Args[2].toInt());
            obj.set("clientY", msg.m_Args[3].toInt());
            obj.set("layerX", msg.m_Args[6].toInt());
            obj.set("layerY", msg.m_Args[7].toInt());
            JS::RootedObject self(m_Cx, this->getJSObject());

            int evtype = (InputEvent::Type)msg.m_Args[1].toInt();

            /*
                Something dragged over this canvas, or dropped on it : the canvas
                is the target, and what is dragged the source. A property of an
                event is defined once (it can't be changed).
            */
            if (evtype == InputEvent::kMouseDragOver_Type || evtype == InputEvent::kMouseDrop_Type) {
                obj.set("source", target->m_JsObj);
                obj.set("target", self);
            } else {
                obj.set("target", target->m_JsObj);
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
            JS::RootedObject eventObj(m_Cx, JSEvents::CreateEventObject(m_Cx));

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

            JS::RootedValueVector jsTouchesVector(m_Cx);
            JS::RootedValueVector jsTargetTouchesVector(m_Cx);
            for(auto const& touch : touches) {
                if (!touch) continue;

                jsTouchesVector.append(TouchToJSVal(m_Cx, touch.get()));

                if (touch->hasOrigin(this->getHandler())) {
                    jsTargetTouchesVector.append(TouchToJSVal(m_Cx, touch.get()));
                }
            }

            JS::RootedValueVector jsChangedTouchesVector(m_Cx);
            if (evType == InputEvent::kTouchStart_Type || evType == InputEvent::kTouchEnd_Type) {
                Frontend::InputTouch *touch
                    = static_cast<Frontend::InputTouch *>(msg.m_Args[2].toPtr());
                if (touch) {
                    jsChangedTouchesVector.append(TouchToJSVal(m_Cx, touch));
                }
            } else {
                for(auto const& touch : changedTouches) {
                    if (!touch) continue;
                    jsChangedTouchesVector.append(TouchToJSVal(m_Cx, touch.get()));
                }
            }

            JS::RootedObject eventObj(m_Cx, JSEvents::CreateEventObject(m_Cx));
            JSObjectBuilder obj(m_Cx, eventObj);

            JS::RootedObject jsTouchesObj(m_Cx, JS::NewArrayObject(m_Cx, jsTouchesVector));
            JS::RootedObject jsChangedTouchesObj(m_Cx, JS::NewArrayObject(m_Cx, jsChangedTouchesVector));
            JS::RootedObject jsTargetTouchesObj(m_Cx, JS::NewArrayObject(m_Cx, jsTargetTouchesVector));

            obj.set("touches", (JS::HandleObject)jsTouchesObj);
            obj.set("changedTouches", (JS::HandleObject)jsChangedTouchesObj);
            obj.set("targetTouches", (JS::HandleObject)jsTargetTouchesObj);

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
    m_CanvasHandler->addListener(this);

    /*
        Trigger "loaded" event if not lazy loaded
    */
    m_CanvasHandler->checkLoaded(true);
}

bool JSCanvas::fireInputEvent(int ev, JS::HandleObject evObj, const Core::SharedMessages::Message &msg)
{
    JS::RootedValue evVal(m_Cx);
    evVal.setObjectOrNull(evObj);
    if (!this->fireJSEvent(InputEvent::GetName(ev), &evVal)) {
        // No listeners
        return true;
    }

    SharedMessages::Message *nonconstmsg = (SharedMessages::Message *)&msg;

    /* TODO: sort out this dirty hack */

    JS::RootedValue cancelBubble(m_Cx);
    if (JS_GetProperty(m_Cx, evObj, "cancelBubble", &cancelBubble)) {
        if (cancelBubble.isBoolean() && cancelBubble.toBoolean()) {
            nonconstmsg->m_Priv |= Events::kEventStateFlag_stopped;;
        }
    }

    JS::RootedValue defaultPrevented(m_Cx);
    if (JS_GetProperty(m_Cx, evObj, "defaultPrevented", &defaultPrevented)) {
        if (defaultPrevented.isBoolean() && defaultPrevented.toBoolean()) {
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

void JSCanvas::RegisterObject(JSContext *cx)
{
    JSCanvas::ExposeClass(cx, "Canvas",
        NIDIUM_JSCLASS_HAS_SLOTS(1), kJSTracer_ExposeFlag);

}

} // namespace Binding
} // namespace Nidium
