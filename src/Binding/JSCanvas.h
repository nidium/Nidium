/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jscanvas_h__
#define binding_jscanvas_h__

#include <yoga/Yoga.h>

#include "Binding/ClassMapperWithEvents.h"
#include "Core/Messages.h"
#include "Graphics/Animation.h"

namespace Nidium {
namespace Interface {
class UIInterface;
}
namespace Graphics {
class CanvasHandler;
class CanvasContext;
class Image;
}
namespace Binding {


#define JSCANVAS_GENERIC_PERCENT_PROP_GETTER(name, prop) \
    bool JSCanvas::JSGetter_##prop(v8::Isolate *cx, JSRval vp) \
    { \
        float name = Graphics::Animation::End(m_CanvasHandler, Graphics::AnimatedProperty::k##name, m_CanvasHandler->getProp##name()); \
        if (isnan(name)) { \
            vp.setUndefined(); \
            return true; \
        } \
        if (m_CanvasHandler->p_##name.isPercentageValue()) { \
            char ret[32]; \
            int len = snprintf(ret, sizeof(ret), "%.2f%%", name); \
            vp.setString(JSUtils::NewStringLatin1(cx, ret, len)); \
            return true; \
        }   \
        vp.setNumber(static_cast<double>(name)); \
        return true; \
    }

#define JSCANVAS_GENERIC_PERCENT_PROP_SETTER(name, prop) \
    bool JSCanvas::JSSetter_##prop(v8::Isolate *cx, v8::Local<v8::Value> vp) \
    { \
        double dval; \
        Graphics::AnimatedSetter animated(m_CanvasHandler, Graphics::AnimatedProperty::k##name); \
        if (vp->IsNullOrUndefined()) { \
            m_CanvasHandler->setProp##name(NAN); \
            return true; \
        } \
        m_CanvasHandler->p_##name.setIsPercentageValue(JSUtils::ValuePercent(cx, vp, &dval)); \
        m_CanvasHandler->setProp##name((float)dval); \
        return true; \
    }

class JSCanvas : public ClassMapperWithEvents<JSCanvas>, public Core::Messages
{
public:
    virtual void onMessage(const Core::SharedMessages::Message &msg) override;
    virtual void onMessageLost(const Core::SharedMessages::Message &msg) override;
    static void RegisterObject(v8::Isolate *cx);

    JSCanvas(Graphics::CanvasHandler *handler);
    virtual ~JSCanvas();

    Graphics::CanvasHandler *getHandler() const
    {
        return m_CanvasHandler;
    }


    /*
        The JS object of a canvas JS didn't give (its parent, a canvas found by its
        id), empty for one without a JS object or whose object the collector found
        dead : such a canvas is only deleted when the C++ heap is swept, and is in
        the tree and the tables until then.
    */
    static v8::Local<v8::Object> LiveObject(Graphics::CanvasHandler *handler);

    static JSCanvas *Constructor(v8::Isolate *cx, JSCallArgs &args,
        v8::Local<v8::Object> obj);

    /*
        Gives a Yoga node the style setLayout() reads in an object, with the
        names and the meanings of CSS. |fixed| : "position: fixed".
    */
    static bool ReadLayout(v8::Isolate *cx, v8::Local<v8::Object> style, YGNodeRef node, bool *fixed);

    /* setLayout() : the style of |style| (an object, or a canvas whose style is copied) given to a canvas */
    static bool ApplyLayout(v8::Isolate *cx,
                            Graphics::CanvasHandler *handler,
                            v8::Local<v8::Object> style);

    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();

    /*
        What a context has now, as an image to delete : the surface of a 2D
        context, the drawing buffer of a WebGL one (read by the CPU). Null
        when there is nothing to read (no context, a WebGPU one).
    */
    static Graphics::Image *Snapshot(Graphics::CanvasContext *context);

    NIDIUM_DECL_JSTRACER();

protected:

    bool JS_requestPaint();
    NIDIUM_DECL_JSCALL(getContext);
    void JS_setMeasure(class JSParagraph *paragraph);
    NIDIUM_DECL_JSCALL(setBox);
    void JS_setLayoutPosition(double left, double top);
    void JS_setLayoutLength(v8::Isolate *cx, int32_t which, v8::Local<v8::Value> value);
    bool JS_setSurfaceSize(int32_t width, int32_t height);
    v8::Local<v8::String> JS_toDataURL(v8::Isolate *cx);
    NIDIUM_DECL_JSGETTER(layoutWidth);
    NIDIUM_DECL_JSGETTER(layoutHeight);
    NIDIUM_DECL_JSGETTER(layoutLeft);
    NIDIUM_DECL_JSGETTER(layoutTop);
    NIDIUM_DECL_JSCALL(setContext);
    NIDIUM_DECL_JSCALL(addSubCanvas);
    NIDIUM_DECL_JSCALL(insertBefore);
    NIDIUM_DECL_JSCALL(insertAfter);
    void JS_removeFromParent();
    bool JS_bringToFront();
    bool JS_sendToBack();
    NIDIUM_DECL_JSCALL(getParent);
    NIDIUM_DECL_JSCALL(getFirstChild);
    NIDIUM_DECL_JSCALL(getLastChild);
    NIDIUM_DECL_JSCALL(getNextSibling);
    NIDIUM_DECL_JSCALL(getPrevSibling);
    NIDIUM_DECL_JSCALL(getChildren);
    NIDIUM_DECL_JSCALL(getVisibleRect);
    void JS_setCoordinates(double left, double top);
    void JS_show();
    void JS_hide();
    void JS_setSize(double width, double height);
    void JS_clear();
    void JS_setZoom(double zoom);
    void JS_setScale(double x, double y);
    NIDIUM_DECL_JSCALL(getDimensions);
    NIDIUM_DECL_JSCALL(setLayout);

    NIDIUM_DECL_JSGETTERSETTER(opacity);
    NIDIUM_DECL_JSGETTERSETTER(translateX);
    NIDIUM_DECL_JSGETTERSETTER(translateY);
    NIDIUM_DECL_JSGETTERSETTER(scaleX);
    NIDIUM_DECL_JSGETTERSETTER(scaleY);
    NIDIUM_DECL_JSGETTERSETTER(scale);
    NIDIUM_DECL_JSGETTERSETTER(rotation);
    NIDIUM_DECL_JSGETTERSETTER(originX);
    NIDIUM_DECL_JSGETTERSETTER(originY);
    NIDIUM_DECL_JSGETTERSETTER(overflow);
    NIDIUM_DECL_JSGETTERSETTER(ownSurface);
    NIDIUM_DECL_JSGETTERSETTER(scrollable);
    NIDIUM_DECL_JSGETTERSETTER(scrollableX);
    NIDIUM_DECL_JSGETTERSETTER(scrollableY);
    NIDIUM_DECL_JSGETTERSETTER(scrollLeft);
    NIDIUM_DECL_JSGETTERSETTER(scrollTop);
    NIDIUM_DECL_JSGETTERSETTER(allowNegativeScroll);
    NIDIUM_DECL_JSGETTERSETTER(overscrollBehavior);
    NIDIUM_DECL_JSGETTERSETTER(width);
    NIDIUM_DECL_JSGETTERSETTER(height);
    NIDIUM_DECL_JSGETTERSETTER(maxWidth);
    NIDIUM_DECL_JSGETTERSETTER(maxHeight);
    NIDIUM_DECL_JSGETTERSETTER(minWidth);
    NIDIUM_DECL_JSGETTERSETTER(minHeight);
    NIDIUM_DECL_JSGETTERSETTER(position);
    NIDIUM_DECL_JSGETTERSETTER(display);
    NIDIUM_DECL_JSGETTERSETTER(top);
    NIDIUM_DECL_JSGETTERSETTER(left);
    NIDIUM_DECL_JSGETTERSETTER(right);
    NIDIUM_DECL_JSGETTERSETTER(bottom);
    NIDIUM_DECL_JSGETTERSETTER(visible);
    NIDIUM_DECL_JSGETTERSETTER(id);
    NIDIUM_DECL_JSGETTERSETTER(marginLeft);
    NIDIUM_DECL_JSGETTERSETTER(marginRight);
    NIDIUM_DECL_JSGETTERSETTER(marginTop);
    NIDIUM_DECL_JSGETTERSETTER(marginBottom);

    NIDIUM_DECL_JSGETTERSETTER(paddingLeft);
    NIDIUM_DECL_JSGETTERSETTER(paddingRight);
    NIDIUM_DECL_JSGETTERSETTER(paddingTop);
    NIDIUM_DECL_JSGETTERSETTER(paddingBottom);

    NIDIUM_DECL_JSGETTERSETTER(coating);
    NIDIUM_DECL_JSGETTERSETTER(backgroundEffect);
    NIDIUM_DECL_JSGETTERSETTER(cursor);
    NIDIUM_DECL_JSGETTERSETTER(windowDrag);
    NIDIUM_DECL_JSGETTERSETTER(pointerEvents);

    /* Flexbox container */
    NIDIUM_DECL_JSGETTERSETTER(flexDirection);
    NIDIUM_DECL_JSGETTERSETTER(flexWrap);
    NIDIUM_DECL_JSGETTERSETTER(justifyContent);
    NIDIUM_DECL_JSGETTERSETTER(alignItems);
    NIDIUM_DECL_JSGETTERSETTER(alignContent);
    NIDIUM_DECL_JSGETTERSETTER(gap);
    NIDIUM_DECL_JSGETTERSETTER(rowGap);
    NIDIUM_DECL_JSGETTERSETTER(columnGap);

    /* Flexbox items */
    NIDIUM_DECL_JSGETTERSETTER(flexGrow);
    NIDIUM_DECL_JSGETTERSETTER(flexShrink);
    NIDIUM_DECL_JSGETTERSETTER(flexBasis);
    NIDIUM_DECL_JSGETTERSETTER(alignSelf);
    NIDIUM_DECL_JSGETTERSETTER(aspectRatio);

    NIDIUM_DECL_JSGETTER(idx);
    NIDIUM_DECL_JSGETTER(clientWidth);
    NIDIUM_DECL_JSGETTER(clientHeight);
    NIDIUM_DECL_JSGETTER(clientTop);
    NIDIUM_DECL_JSGETTER(clientLeft);
    NIDIUM_DECL_JSGETTER(innerWidth);
    NIDIUM_DECL_JSGETTER(innerHeight);
    NIDIUM_DECL_JSGETTER(__visible);
    NIDIUM_DECL_JSGETTER(__top);
    NIDIUM_DECL_JSGETTER(__left);
    NIDIUM_DECL_JSGETTER(__fixed);
    NIDIUM_DECL_JSGETTER(__outofbound);
    NIDIUM_DECL_JSGETTER(ctx);


private:
    Graphics::CanvasHandler *m_CanvasHandler;
    /* The BackgroundEffect it was given */
    JSHeap<v8::Object> m_BackgroundEffect;

    bool fireInputEvent(int event, v8::Local<v8::Object> ev, const Core::SharedMessages::Message &msg);
};

} // namespace Binding
} // namespace Nidium

#endif
