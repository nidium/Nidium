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
#include "Core/Port.h"

using Nidium::Core::SharedMessages;
using Nidium::Interface::UIInterface;
using Nidium::Graphics::CanvasContext;
using Nidium::Graphics::Canvas3DContext;
using Nidium::Graphics::AnimatedProperty;
using Nidium::Graphics::AnimatedSetter;
using Nidium::Graphics::Animation;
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

using LayoutLength = Graphics::YogaLength;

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

    switch (which) {
        case 0: case 1: case 2: case 3: NIDIUM_YOGA_LENGTH_OR_AUTO(node, Position, length, edges[which]); break;
        case 4: NIDIUM_YOGA_LENGTH_OR_AUTO(node, Width, length); break;
        case 5: NIDIUM_YOGA_LENGTH_OR_AUTO(node, Height, length); break;
        case 6: NIDIUM_YOGA_LENGTH(node, MinWidth, length, YGUndefined); break;
        case 7: NIDIUM_YOGA_LENGTH(node, MinHeight, length, YGUndefined); break;
        case 8: NIDIUM_YOGA_LENGTH(node, MaxWidth, length, YGUndefined); break;
        case 9: NIDIUM_YOGA_LENGTH(node, MaxHeight, length, YGUndefined); break;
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
    /* It decides of all that an animation can change */
    Animation::Forget(handler);

    /*
        Another canvas : its style is copied. Many boxes have the same
        style, which is then read once, on a canvas kept for that.
    */
    if (JSCanvas::InstanceOf(style)) {
        Graphics::CanvasHandler *from = JSCanvas::GetInstanceUnsafe(style)->getHandler();

        if (from != nullptr && from != handler) {
            handler->setLayoutFrom(from->m_YogaRef, from->m_Lengths);
            handler->setClipsContent(!from->canOverflow());
        }

        return true;
    }

    YGNodeRef node = handler->m_YogaRef;
    bool fixed = false;

    if (!ReadLayout(cx, style, node, &fixed)) {
        return false;
    }

    /* Fixed : not scrolled with what its parent has. What is out of the box is drawn unless the canvas clips its content */
    handler->setFixedInParent(fixed);
    handler->setClipsContent(YGNodeStyleGetOverflow(node) != YGOverflowVisible);

    if (!handler->m_ContentHasEdges) {
        handler->m_ContentHasEdges = true;
        handler->spilled();
    }

    return true;
}

bool JSCanvas::ReadLayout(v8::Isolate *cx, v8::Local<v8::Object> style, YGNodeRef node, bool *fixed)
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

    YGNodeStyleSetOverflow(node, keyword == "hidden" ? YGOverflowHidden
                                 : keyword == "scroll" ? YGOverflowScroll : YGOverflowVisible);

    if (!ReadLayoutKeyword(cx, style, "flexDirection", &keyword)) {
        return false;
    }

    YGNodeStyleSetFlexDirection(node, Graphics::YogaFlexDirectionFromString(keyword.c_str()));

    if (!ReadLayoutKeyword(cx, style, "flexWrap", &keyword)) {
        return false;
    }

    YGNodeStyleSetFlexWrap(node, Graphics::YogaWrapFromString(keyword.c_str()));

    if (!ReadLayoutKeyword(cx, style, "justifyContent", &keyword)) {
        return false;
    }

    YGNodeStyleSetJustifyContent(node, Graphics::YogaJustifyFromString(keyword.c_str()));

    if (!ReadLayoutKeyword(cx, style, "alignItems", &keyword)) {
        return false;
    }

    YGNodeStyleSetAlignItems(node, Graphics::YogaAlignFromString(keyword.c_str(), YGAlignStretch));

    if (!ReadLayoutKeyword(cx, style, "alignSelf", &keyword)) {
        return false;
    }

    YGNodeStyleSetAlignSelf(node, Graphics::YogaAlignFromString(keyword.c_str(), YGAlignAuto));

    if (!ReadLayoutKeyword(cx, style, "alignContent", &keyword)) {
        return false;
    }

    YGNodeStyleSetAlignContent(node, Graphics::YogaAlignFromString(keyword.c_str(), YGAlignFlexStart));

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

    /* What has no value is what CSS says of it */
#define LAYOUT_LENGTH(property, set)                           \
    if (!ReadLayoutLength(cx, style, property, &length)) {     \
        return false;                                          \
    }                                                          \
    set;

    LAYOUT_LENGTH("flexBasis", NIDIUM_YOGA_LENGTH_OR_AUTO(node, FlexBasis, length))
    LAYOUT_LENGTH("width", NIDIUM_YOGA_LENGTH_OR_AUTO(node, Width, length))
    LAYOUT_LENGTH("height", NIDIUM_YOGA_LENGTH_OR_AUTO(node, Height, length))
    LAYOUT_LENGTH("minWidth", NIDIUM_YOGA_LENGTH(node, MinWidth, length, YGUndefined))
    LAYOUT_LENGTH("minHeight", NIDIUM_YOGA_LENGTH(node, MinHeight, length, YGUndefined))
    LAYOUT_LENGTH("maxWidth", NIDIUM_YOGA_LENGTH(node, MaxWidth, length, YGUndefined))
    LAYOUT_LENGTH("maxHeight", NIDIUM_YOGA_LENGTH(node, MaxHeight, length, YGUndefined))
    LAYOUT_LENGTH("rowGap", NIDIUM_YOGA_LENGTH(node, Gap, length, 0, YGGutterRow))
    LAYOUT_LENGTH("columnGap", NIDIUM_YOGA_LENGTH(node, Gap, length, 0, YGGutterColumn))

    for (const auto &edge : edges) {
        /* "top", "right"... : where the box is, or how far it's moved */
        snprintf(name, sizeof(name), "%c%s", tolower(edge.suffix[0]), edge.suffix + 1);
        LAYOUT_LENGTH(name, NIDIUM_YOGA_LENGTH_OR_AUTO(node, Position, length, edge.edge))

        snprintf(name, sizeof(name), "margin%s", edge.suffix);

        if (!ReadLayoutLength(cx, style, name, &length)) {
            return false;
        }

        if (length.kind == LayoutLength::kAuto) {
            YGNodeStyleSetMarginAuto(node, edge.edge);
        } else {
            NIDIUM_YOGA_LENGTH(node, Margin, length, 0, edge.edge);
        }

        snprintf(name, sizeof(name), "padding%s", edge.suffix);
        LAYOUT_LENGTH(name, NIDIUM_YOGA_LENGTH(node, Padding, length, 0, edge.edge))

        snprintf(name, sizeof(name), "border%sWidth", edge.suffix);
        LAYOUT_LENGTH(name, YGNodeStyleSetBorder(node, edge.edge, length.kind == LayoutLength::kPoints ? length.value : 0))
    }

#undef LAYOUT_LENGTH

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
    v8::Local<v8::Object> children = JSUtils::NewArray(cx, 0);
    uint32_t count = 0;

    for (CanvasHandler *child = m_CanvasHandler->getFirstChild(); child; child = child->m_Next) {
        /* Without the ones nidium puts there itself (the buttons of the window) */
        if (v8::Local<v8::Object> object = LiveObject(child); !object.IsEmpty()) {
            JSUtils::SetElement(cx, children, count++, JSUtils::ObjectOrNullValue(cx, object));
        }
    }

    args.rval().setObjectOrNull(children);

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
    Animation::Release(m_CanvasHandler, AnimatedProperty::kLeft);
    Animation::Release(m_CanvasHandler, AnimatedProperty::kTop);
    m_CanvasHandler->p_Left.setIsPercentageValue(false);
    m_CanvasHandler->p_Top.setIsPercentageValue(false);
    m_CanvasHandler->setPropLeft(left);
    m_CanvasHandler->setPropTop(top);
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
    } else if (strcmp(cmode.ptr(), "webgl2") == 0) {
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

                JSWebGLRenderingContext *ctxWebGL = new JSWebGLRenderingContext(
                    m_CanvasHandler, cx,
                    width,
                    height,
                    ui, attributes);

                if (!ctxWebGL->useANGLE()) {
                    delete ctxWebGL;
                    args.rval().setNull();
                    return true;
                }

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

    AnimatedSetter animated(m_CanvasHandler, AnimatedProperty::kScrollLeft);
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

    AnimatedSetter animated(m_CanvasHandler, AnimatedProperty::kScrollTop);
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

/*
    Whether the mouse and the fingers are for the canvas : "auto", "none" (they are for what is under it), or null
    for what its parent says. Read, it's what holds for the canvas.
*/
bool JSCanvas::JSSetter_pointerEvents(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    CanvasHandler::PointerEvents events = CanvasHandler::kPointerEvents_Inherit;

    if (!vp->IsNullOrUndefined()) {
        v8::Local<v8::String> str;

        if (!vp->ToString(cx->GetCurrentContext()).ToLocal(&str)) {
            return false;
        }

        JSAutoByteString value(cx, str);

        if (strcmp(value.ptr(), "none") == 0) {
            events = CanvasHandler::kPointerEvents_None;
        } else if (strcmp(value.ptr(), "auto") == 0) {
            events = CanvasHandler::kPointerEvents_Auto;
        } else if (strcmp(value.ptr(), "inherit") != 0) {
            /* As a value CSS doesn't know : nothing changes */
            return true;
        }
    }

    m_CanvasHandler->setPointerEvents(events);

    return true;
}

bool JSCanvas::JSGetter_pointerEvents(v8::Isolate *cx, JSRval vp)
{
    vp.setString(JSUtils::NewString(cx, m_CanvasHandler->getsPointer() ? "auto" : "none"));

    return true;
}

/*
    0 until the first layout, as clientWidth is on the web for what isn't
    rendered : the cached value is NaN until then, and the int32 of a NaN is
    -2147483648, which is what reached JS until 2026-12-30. `layoutWidth` has
    what Yoga gave, which is there before this is.
*/
bool JSCanvas::JSGetter_clientWidth(v8::Isolate *cx, JSRval vp)
{
    const float width = m_CanvasHandler->p_Width.getCachedValue();

    vp.setInt32(isnan(width) ? 0 : width + (m_CanvasHandler->p_Coating * 2));

    return true;
}

/* 0 until the first layout, as clientWidth above */
bool JSCanvas::JSGetter_clientHeight(v8::Isolate *cx, JSRval vp)
{
    const float height = m_CanvasHandler->p_Height.getCachedValue();

    vp.setInt32(isnan(height) ? 0 : height + (m_CanvasHandler->p_Coating * 2));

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
    double left, top;

    m_CanvasHandler->absolutePosition(&left, &top);
    vp.setDouble(top);

    return true;
}

bool JSCanvas::JSGetter___left(v8::Isolate *cx, JSRval vp)
{
    double left, top;

    m_CanvasHandler->absolutePosition(&left, &top);
    vp.setDouble(left);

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
    vp.setDouble(Animation::End(m_CanvasHandler, AnimatedProperty::kOpacity, m_CanvasHandler->getPropOpacity()));

    return true;
}

bool JSCanvas::JSSetter_opacity(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    double dval;

    if (!JSUtils::ToNumber(cx, vp, &dval)) {

        return true;
    }

    AnimatedSetter animated(m_CanvasHandler, AnimatedProperty::kOpacity);
    m_CanvasHandler->setPropOpacity(dval);

    return true;
}

// {{{ Its transform (Graphics::CanvasTransform)
/* False, and nothing changes, for what isn't a number that can be drawn */
static bool TransformValue(v8::Isolate *cx, v8::Local<v8::Value> vp, double *value)
{
    /* (the matrices are made of floats) */
    return JSUtils::ToNumber(cx, vp, value) && std::isfinite(static_cast<float>(*value));
}

#define X(name, field)                                                                          \
    bool JSCanvas::JSGetter_##field(v8::Isolate *cx, JSRval vp)                                 \
    {                                                                                           \
        vp.setDouble(Animation::End(m_CanvasHandler, AnimatedProperty::k##name,                 \
                                    m_CanvasHandler->getTransform().field));                    \
                                                                                                \
        return true;                                                                            \
    }                                                                                           \
                                                                                                \
    bool JSCanvas::JSSetter_##field(v8::Isolate *cx, v8::Local<v8::Value> vp)                   \
    {                                                                                           \
        double value;                                                                           \
                                                                                                \
        if (TransformValue(cx, vp, &value)) {                                                   \
            AnimatedSetter animated(m_CanvasHandler, AnimatedProperty::k##name);                \
            Graphics::CanvasTransform transform = m_CanvasHandler->getTransform();              \
                                                                                                \
            transform.field = value;                                                            \
            m_CanvasHandler->setTransform(transform);                                           \
        }                                                                                       \
                                                                                                \
        return true;                                                                            \
    }

NIDIUM_ANIMATED_TRANSFORMS(X)
#undef X

/* Both */
bool JSCanvas::JSGetter_scale(v8::Isolate *cx, JSRval vp)
{
    return this->JSGetter_scaleX(cx, vp);
}

bool JSCanvas::JSSetter_scale(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    return this->JSSetter_scaleX(cx, vp) && this->JSSetter_scaleY(cx, vp);
}
// }}}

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
    vp.setNumber(Animation::End(m_CanvasHandler, AnimatedProperty::kScrollLeft, m_CanvasHandler->m_Content.scrollLeft));

    return true;
}

bool JSCanvas::JSGetter_scrollTop(v8::Isolate *cx, JSRval vp)
{
    vp.setNumber(Animation::End(m_CanvasHandler, AnimatedProperty::kScrollTop, m_CanvasHandler->m_Content.scrollTop));

    return true;
}

bool JSCanvas::JSGetter_allowNegativeScroll(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_CanvasHandler->getAllowNegativeScroll());

    return true;
}

static const char *const s_Overscroll[] = { "auto", "contain", "none" };

bool JSCanvas::JSGetter_overscrollBehavior(v8::Isolate *cx, JSRval vp)
{
    vp.setString(JSUtils::NewString(cx, s_Overscroll[m_CanvasHandler->getOverscroll(true)]));

    return true;
}

/* What it does at the ends of what it scrolls, along both axes */
bool JSCanvas::JSSetter_overscrollBehavior(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (!vp->IsString()) {
        return true;
    }

    JSAutoByteString value(cx, vp.As<v8::String>());

    for (int i = 0; i < 3; i++) {
        if (strcasecmp(value.ptr(), s_Overscroll[i]) == 0) {
            const auto overscroll = static_cast<CanvasHandler::Overscroll>(i);

            m_CanvasHandler->setOverscroll(overscroll, overscroll);
        }
    }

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
#define KEYWORD_SETTER(property, name, FromString)                                       \
    bool JSCanvas::JSSetter_##property(v8::Isolate *cx, v8::Local<v8::Value> vp)         \
    {                                                                                    \
        if (vp->IsString()) {                                                            \
            JSAutoByteString value(cx, vp.As<v8::String>());                             \
                                                                                         \
            YGNodeStyleSet##name(m_CanvasHandler->m_YogaRef, Graphics::FromString(value.ptr())); \
        }                                                                                \
                                                                                         \
        return true;                                                                     \
    }

KEYWORD_SETTER(flexDirection, FlexDirection, YogaFlexDirectionFromString)
KEYWORD_SETTER(flexWrap, FlexWrap, YogaWrapFromString)
KEYWORD_SETTER(justifyContent, JustifyContent, YogaJustifyFromString)
KEYWORD_SETTER(alignItems, AlignItems, YogaAlignFromString)
KEYWORD_SETTER(alignContent, AlignContent, YogaAlignFromString)

/*
    Space between the children of a flexbox container : a number, or a
    percentage ("5%") of the size of the container
*/
static bool GetYogaGap(CanvasHandler *canvas, AnimatedProperty property, YGGutter gutter, JSRval vp)
{
    YGNodeRef node = canvas->getYogaNode();
    /* Not YGNodeStyleGetGap() : it gives the number without its unit */
    const YGValue val = static_cast<YGValue>(
        facebook::yoga::resolveRef(node)->style().gap(facebook::yoga::scopedEnum(gutter)));

    if (val.unit == YGUnitPercent) {
        char str[32];

        snprintf(str, sizeof(str), "%g%%", Animation::End(canvas, property, val.value));
        vp.setString(JSUtils::NewString(v8::Isolate::GetCurrent(), str));
    } else if (val.unit != YGUnitPoint || isnan(val.value)) {
        vp.setUndefined();
    } else {
        vp.setNumber(Animation::End(canvas, property, val.value));
    }

    return true;
}

static bool SetYogaGap(v8::Isolate *cx, CanvasHandler *canvas, AnimatedProperty property, YGGutter gutter,
                       v8::Local<v8::Value> vp)
{
    YGNodeRef node = canvas->getYogaNode();
    AnimatedSetter animated(canvas, property);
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
    return GetYogaGap(m_CanvasHandler, AnimatedProperty::kGap, YGGutterAll, vp);
}

bool JSCanvas::JSGetter_rowGap(v8::Isolate *cx, JSRval vp)
{
    return GetYogaGap(m_CanvasHandler, AnimatedProperty::kRowGap, YGGutterRow, vp);
}

bool JSCanvas::JSGetter_columnGap(v8::Isolate *cx, JSRval vp)
{
    return GetYogaGap(m_CanvasHandler, AnimatedProperty::kColumnGap, YGGutterColumn, vp);
}

bool JSCanvas::JSSetter_gap(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    return SetYogaGap(cx, m_CanvasHandler, AnimatedProperty::kGap, YGGutterAll, vp);
}

bool JSCanvas::JSSetter_rowGap(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    return SetYogaGap(cx, m_CanvasHandler, AnimatedProperty::kRowGap, YGGutterRow, vp);
}

bool JSCanvas::JSSetter_columnGap(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    return SetYogaGap(cx, m_CanvasHandler, AnimatedProperty::kColumnGap, YGGutterColumn, vp);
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

    if (vpStr.IsEmpty()) {
        return false;
    }

    JSAutoByteString setstr(cx, vpStr);

    if (setstr.ptr() && strcmp("auto", setstr.ptr()) == 0) {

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

KEYWORD_SETTER(alignSelf, AlignSelf, YogaAlignFromString)
#undef KEYWORD_SETTER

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
        CLASSMAPPER_PROP_GS(JSCanvas, translateX),
        CLASSMAPPER_PROP_GS(JSCanvas, translateY),
        CLASSMAPPER_PROP_GS(JSCanvas, scaleX),
        CLASSMAPPER_PROP_GS(JSCanvas, scaleY),
        CLASSMAPPER_PROP_GS(JSCanvas, scale),
        CLASSMAPPER_PROP_GS(JSCanvas, rotation),
        CLASSMAPPER_PROP_GS(JSCanvas, originX),
        CLASSMAPPER_PROP_GS(JSCanvas, originY),
        CLASSMAPPER_PROP_GS(JSCanvas, overflow),
        CLASSMAPPER_PROP_GS(JSCanvas, ownSurface),
        CLASSMAPPER_PROP_GS(JSCanvas, scrollable),
        CLASSMAPPER_PROP_GS(JSCanvas, scrollableX),
        CLASSMAPPER_PROP_GS(JSCanvas, scrollableY),
        CLASSMAPPER_PROP_GS(JSCanvas, scrollLeft),
        CLASSMAPPER_PROP_GS(JSCanvas, scrollTop),
        CLASSMAPPER_PROP_GS(JSCanvas, allowNegativeScroll),
        CLASSMAPPER_PROP_GS(JSCanvas, overscrollBehavior),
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
        CLASSMAPPER_PROP_GS(JSCanvas, pointerEvents),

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

    /* An event that says nothing but its name */
    auto fire = [&](const char *name) {
        v8::Local<v8::Object> event = JSEvents::CreateEventObject(cx);

        this->fireJSEvent(name, JSUtils::ObjectOrNullValue(cx, event));

        return event;
    };

    switch (msg.event()) {
        case NIDIUM_EVENT(CanvasHandler, RESIZE_EVENT):
            fire("resize");
            break;
        case NIDIUM_EVENT(CanvasHandler, PAINT_EVENT):
            /* Painted by a listener, it can be painted again : its surface can go to another canvas */
            m_CanvasHandler->setPaintListened(this->hasJSEventListener("paint"));
            fire("paint");
            break;
        case NIDIUM_EVENT(CanvasHandler, CONTEXTLOST_EVENT):
            /* No longer retain a reference to the context */
            JSUtils::SetSlot(m_Instance, 0, v8::Undefined(cx));
            fire("contextlost");
            break;
        case NIDIUM_EVENT(CanvasHandler, CONTEXTRESTORED_EVENT):
            fire("contextrestored");
            break;
        case NIDIUM_EVENT(CanvasHandler, WEBGLCONTEXTLOST_EVENT): {
            v8::Local<v8::Object> event     = fire("webglcontextlost");
            v8::Local<v8::Value> prevented = v8::Undefined(cx);

            /* A listener that calls preventDefault() says that it can handle a context that is restored */
            if (!event.IsEmpty()) {
                (void)NIDIUM_JS_QUIET(cx, JSUtils::GetProperty(cx, event, "defaultPrevented", &prevented));
            }

            CanvasContext *context = m_CanvasHandler ? m_CanvasHandler->getContext() : nullptr;

            if (context && context->m_Mode == CanvasContext::CONTEXT_WEBGL) {
                static_cast<Canvas3DContext *>(context)->contextLostEventFired(!prevented.IsEmpty() && prevented->IsTrue());
            }
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, WEBGLCONTEXTRESTORED_EVENT): {
            CanvasContext *context = m_CanvasHandler ? m_CanvasHandler->getContext() : nullptr;

            if (context && context->m_Mode == CanvasContext::CONTEXT_WEBGL
                && static_cast<Canvas3DContext *>(context)->restoreLostContext()) {
                fire("webglcontextrestored");
            }
            break;
        }
        case NIDIUM_EVENT(CanvasHandler, LOADED_EVENT):
            fire("load");
            break;
        case NIDIUM_EVENT(CanvasHandler, MOUNT_EVENT):
            fire("mount");
            break;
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

            this->fireInputEvent(msg.m_Args[1].toInt(), eventObj, msg);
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

            this->fireInputEvent(msg.m_Args[1].toInt(), eventObj, msg);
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
