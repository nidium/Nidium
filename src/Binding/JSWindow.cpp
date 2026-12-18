/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSWindow.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <strings.h>

#include "Binding/JSFile.h"
#include "Binding/JSUtils.h"

#include "Interface/SystemInterface.h"
#include "Interface/UIInterface.h"

#include "Frontend/Context.h"
#include "Frontend/InputHandler.h"
#include "Graphics/Image.h"
#include "Graphics/SkiaContext.h"
#include "Binding/JSCanvas.h"
#include "Binding/JSImage.h"
#include "Binding/JSParagraph.h"

using Nidium::Frontend::NML;
using Nidium::Frontend::NMLTag;
using Nidium::Frontend::Context;
using Nidium::Frontend::InputEvent;
using Nidium::Graphics::Image;
using Nidium::Graphics::SkiaContext;
using Nidium::Graphics::CanvasHandler;
using namespace Nidium::Interface;

namespace Nidium {
namespace Binding {

// {{{ Preamble
static JSClass MouseEvent_class = { "MouseEvent", 0};
static JSClass DragEvent_class = { "DragEvent", 0};
static JSClass TextEvent_class = { "TextInputEvent", 0};
static JSClass KeyEvent_class = { "KeyEvent", 0};
static JSClass NMLEvent_class = { "NMLEvent", 0};

// }}}

// {{{ Implementation
/*
    The window is the global object, whose class has the tracer of the
    engine : its listeners are traced as roots instead.
*/
static void JSWindow_TraceEvents(JSTracer *trc, void *data)
{
    static_cast<JSWindow *>(data)->traceEvents(trc);
}

JSWindow::~JSWindow()
{
    if (m_Dragging) {
        /* cleanup drag files */
    }

    if (m_Cx) {
        JS_RemoveExtraGCRootsTracer(m_Cx, JSWindow_TraceEvents, this);
    }
};

void JSWindow::onReady(JS::HandleObject layout)
{
    JS::RootedValueArray<1> arg(m_Cx);

    if (layout) {
        JS::RootedObject rlayout(m_Cx, layout);
        arg[0].setObjectOrNull(rlayout);
    } else {
        JS::RootedObject lobj(m_Cx, JS::NewArrayObject(m_Cx, 0));
        arg[0].setObjectOrNull(lobj);
    }
    JS::RootedObject obj(m_Cx, m_Instance);
    JS::RootedValue onready(m_Cx);
    if (JS_GetProperty(m_Cx, obj, "_onready", &onready) && onready.isObject()
        && JS::IsCallable(&onready.toObject())) {
        JS::RootedValue rval(m_Cx);
        JSUtils::CallFunctionValue(m_Cx, obj, onready, arg, &rval);
    }
}

/* After the module scripts of <assets> (NML::onAssetsBlockReady()) */
void JSWindow::onLoaded()
{
    Frontend::Context *context = Context::GetObject<Frontend::Context>(m_Cx);

    /* What the window shows from now on is the application : one frame at least */
    context->setApplicationReady();
    context->requestFrame();

    JS::RootedObject obj(m_Cx, m_Instance);
    JS::RootedValue onloaded(m_Cx);
    if (JS_GetProperty(m_Cx, obj, "_onloaded", &onloaded)
        && onloaded.isObject() && JS::IsCallable(&onloaded.toObject())) {
        JS::RootedValue rval(m_Cx);
        JSUtils::CallFunctionValue(m_Cx, obj, onloaded,
                                   JS::HandleValueArray::empty(), &rval);
    }
}

bool JSWindow::onClose()
{
    JS::RootedValue onclose(m_Cx);
    JS::RootedObject obj(m_Cx, m_Instance);
    if (JS_GetProperty(m_Cx, obj, "_onbeforeclose", &onclose)
        && onclose.isObject()
        && JS::IsCallable(&onclose.toObject())) {
        JS::RootedValue rval(m_Cx);
        JSUtils::CallFunctionValue(m_Cx, obj, onclose, JS::HandleValueArray::empty(),
                             &rval);

        return (rval.isUndefined() || rval.toBoolean());
    }

    return true;
}

void JSWindow::assetReady(const NMLTag &tag)
{
#define EVENT_PROP(name, val)                 \
    JS_DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_ENUMERATE)

    JSContext *cx = m_Cx;
    JS::RootedValueArray<1> jevent(cx);

    JS::RootedObject event(cx, JS_NewObject(cx, &NMLEvent_class));
    jevent[0].set(JS::ObjectValue(*event));

    JS::RootedValue onassetready(cx);
    JS::RootedObject obj(cx, m_Instance);

    if (JS_GetProperty(cx, obj, "_onassetready", &onassetready)
        && onassetready.isObject()
        && JS::IsCallable(&onassetready.toObject())) {

        JS::RootedString tagStr(cx, JSUtils::NewString(cx, (const char *)tag.tag));
        JS::RootedString idStr(cx, JSUtils::NewString(cx, (const char *)tag.id));
        JS::RootedString dataStr(
            cx, JSUtils::NewStringWithEncoding(cx, (const char *)tag.content.data,
                                               tag.content.len, "utf8"));
        EVENT_PROP("tag", tagStr);
        EVENT_PROP("id", idStr);
        EVENT_PROP("data", dataStr);        

        JS::RootedValue rval(cx);
        JSUtils::CallFunctionValue(cx, event, onassetready, jevent, &rval);
    }
#undef EVENT_PROP
}

void JSWindow::windowFocus()
{
    JS::RootedValue onfocus(m_Cx);
    JS::RootedObject obj(m_Cx, m_Instance);
    if (JS_GetProperty(m_Cx, obj, "_onfocus", &onfocus) && onfocus.isObject()
        && JS::IsCallable(&onfocus.toObject())) {
        JS::RootedValue rval(m_Cx);
        JSUtils::CallFunctionValue(m_Cx, nullptr, onfocus,
                             JS::HandleValueArray::empty(), &rval);
    }
}

void JSWindow::windowBlur()
{
    JS::RootedValue onblur(m_Cx);
    JS::RootedObject obj(m_Cx, m_Instance);
    if (JS_GetProperty(m_Cx, obj, "_onblur", &onblur) && onblur.isObject()
        && JS::IsCallable(&onblur.toObject())) {
        JS::RootedValue rval(m_Cx);
        JSUtils::CallFunctionValue(m_Cx, nullptr, onblur,
                             JS::HandleValueArray::empty(), &rval);
    }
}

/*
    The "safeareachange" event, with what the system covers now at the edges of the window :
    { top, right, bottom, left }, in points
*/
void JSWindow::safeAreaChanged(const float *area)
{
    JS::RootedObject obje(m_Cx, JSEvents::CreateEventObject(m_Cx));
    JSObjectBuilder obj(m_Cx, obje);

    obj.set("top", static_cast<double>(area[0]));
    obj.set("right", static_cast<double>(area[1]));
    obj.set("bottom", static_cast<double>(area[2]));
    obj.set("left", static_cast<double>(area[3]));

    JS::RootedValue evVal(m_Cx, obj.jsval());

    this->fireJSEvent("safeareachange", &evVal);
}

/* The "colorschemechange" event : { scheme : "light" or "dark" } */
void JSWindow::colorSchemeChanged(bool dark)
{
    JS::RootedObject obje(m_Cx, JSEvents::CreateEventObject(m_Cx));

    if (!obje) {
        return;
    }

    JSObjectBuilder obj(m_Cx, obje);

    obj.set("scheme", dark ? "dark" : "light");

    JS::RootedValue evVal(m_Cx, obj.jsval());

    this->fireJSEvent("colorschemechange", &evVal);
}

/* The mouse left the window : the "_onmouseleave" function of the window, if it has one */
void JSWindow::windowMouseLeave()
{
    JS::RootedValue onleave(m_Cx);
    JS::RootedObject obj(m_Cx, m_Instance);
    if (JS_GetProperty(m_Cx, obj, "_onmouseleave", &onleave) && onleave.isObject()
        && JS::IsCallable(&onleave.toObject())) {
        JS::RootedValue rval(m_Cx);
        JSUtils::CallFunctionValue(m_Cx, nullptr, onleave,
                             JS::HandleValueArray::empty(), &rval);
    }
}

/*
    The wheel turned by (xrel, yrel) points, positive away from the user and to
    the left: the "mousewheel" event of the canvas under the mouse and of its
    parents, which the DOM makes its "wheel" event of. Scrolling is another
    event (kScroll_type): this one is for what does something else with the
    wheel (a zoom, a list to flip through).
*/
void JSWindow::mouseWheel(double xrel, double yrel, int x, int y)
{
#define EVENT_PROP(name, val)                 \
    JS_DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY)


    Context *nctx  = Context::GetObject<Frontend::Context>(m_Cx);
    InputEvent ev(InputEvent::kMouseWheel_Type, x, y);
    ev.m_ScrollX = xrel;
    ev.m_ScrollY = yrel;

    nctx->getInputHandler()->pushEvent(ev);

    JS::RootedObject event(m_Cx, JS_NewObject(m_Cx, &MouseEvent_class));
    JS::RootedValue xrelv(m_Cx, JS::NumberValue(xrel));
    JS::RootedValue yrelv(m_Cx, JS::NumberValue(yrel));
    JS::RootedValue xv(m_Cx, JS::Int32Value(x));
    JS::RootedValue yv(m_Cx, JS::Int32Value(y));
    EVENT_PROP("xrel", xrelv);
    EVENT_PROP("yrel", yrelv);
    EVENT_PROP("x", xv);
    EVENT_PROP("y", yv);

    JS::RootedValueArray<1> jevent(m_Cx);
    jevent[0].setObjectOrNull(event);

    JS::RootedObject obj(m_Cx, m_Instance);
    JS::RootedValue onwheel(m_Cx);
    if (JS_GetProperty(m_Cx, obj, "_onmousewheel", &onwheel)
        && onwheel.isObject()
        && JS::IsCallable(&onwheel.toObject())) {

        JS::RootedValue rval(m_Cx);
        JSUtils::CallFunctionValue(m_Cx, event, onwheel, jevent, &rval);
    }

/*
    JS::RootedObject obje(cx, JSEvents::CreateEventObject(m_Cx));
    this->fireJSEvent("wheel", JS::ObjectValue(*obje));
    */

#undef EVENT_PROP
}

void JSWindow::keyupdown(
    int keycode, int mod, int state, int repeat, int location)
{
#define EVENT_PROP(name, val)                 \
    JS_DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_ENUMERATE)


    JS::RootedObject event(m_Cx, JS_NewObject(m_Cx, &KeyEvent_class));
    JS::RootedValue keyV(m_Cx, JS::Int32Value(keycode));
    JS::RootedValue locationV(m_Cx, JS::Int32Value(location));
    JS::RootedValue alt(
        m_Cx, JS::BooleanValue(!!(mod & InputEvent::kKeyModifier_Alt)));
    JS::RootedValue ctl(
        m_Cx, JS::BooleanValue(!!(mod & InputEvent::kKeyModifier_Control)));
    JS::RootedValue shift(
        m_Cx, JS::BooleanValue(!!(mod & InputEvent::kKeyModifier_Shift)));
    JS::RootedValue meta(
        m_Cx, JS::BooleanValue(!!(mod & InputEvent::kKeyModifier_Meta)));
    JS::RootedValue space(m_Cx, JS::BooleanValue(keycode == 32));
    JS::RootedValue rep(m_Cx, JS::BooleanValue(!!(repeat)));
    EVENT_PROP("keyCode", keyV);
    EVENT_PROP("location", locationV);
    EVENT_PROP("altKey", alt);
    EVENT_PROP("ctrlKey", ctl);
    EVENT_PROP("shiftKey", shift);
    EVENT_PROP("metaKey", meta);
    EVENT_PROP("spaceKey", space);
    EVENT_PROP("repeat", rep);

    JS::RootedValueArray<1> jevent(m_Cx);
    jevent[0].setObjectOrNull(event);

    JS::RootedObject obj(m_Cx, m_Instance);
    JS::RootedValue onkeyupdown(m_Cx);
    if (JS_GetProperty(m_Cx, obj, (state ? "_onkeydown" : "_onkeyup"),
                       &onkeyupdown)
        && onkeyupdown.isObject()
        && JS::IsCallable(&onkeyupdown.toObject())) {

        JS::RootedValue rval(m_Cx);

        JSUtils::CallFunctionValue(m_Cx, event, onkeyupdown, jevent, &rval);
    }
#undef EVENT_PROP
}

#define EVENT_PROP(name, val)                 \
    JS_DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE)
/*
    The text being composed : |start| is where its caret is and |length| what
    is selected after it, in characters (-1 when the system doesn't tell)
*/
void JSWindow::textEdit(const char *data, int start, int length)
{

    JS::RootedObject event(m_Cx, JS_NewObject(m_Cx, &TextEvent_class));
    JS::RootedString str(
        m_Cx, JSUtils::NewStringWithEncoding(m_Cx, data, strlen(data), "utf8"));
    EVENT_PROP("val", str);
    EVENT_PROP("start", start);
    EVENT_PROP("length", length);

    JS::RootedValueArray<1> jevent(m_Cx);
    jevent[0].setObjectOrNull(event);

    JS::RootedValue ontextedit(m_Cx);
    JS::RootedObject obj(m_Cx, m_Instance);
    if (JS_GetProperty(m_Cx, obj, "_ontextedit", &ontextedit)
        && ontextedit.isObject()
        && JS::IsCallable(&ontextedit.toObject())) {
        JS::RootedValue rval(m_Cx);
        JSUtils::CallFunctionValue(m_Cx, event, ontextedit, jevent, &rval);
    }
}

bool JSWindow::finger(int phase, int id, float x, float y)
{
    static const char *phases[] = { "start", "move", "end", "cancel" };
    JS::RootedObject obje(m_Cx, JSEvents::CreateEventObject(m_Cx));

    if (!obje || phase < 0 || phase > 3) {
        return false;
    }

    JSObjectBuilder obj(m_Cx, obje);

    obj.set("phase", phases[phase]);
    obj.set("id", static_cast<int32_t>(id));
    obj.set("x", static_cast<double>(x));
    obj.set("y", static_cast<double>(y));

    JS::RootedValue evVal(m_Cx, obj.jsval());

    this->fireJSEvent("finger", &evVal);

    JS::RootedValue prevented(m_Cx);

    return JS_GetProperty(m_Cx, obje, "defaultPrevented", &prevented) && prevented.isTrue();
}

void JSWindow::textSelect(int start, int end)
{
    JS::RootedObject event(m_Cx, JS_NewObject(m_Cx, &TextEvent_class));
    EVENT_PROP("start", start);
    EVENT_PROP("end", end);

    JS::RootedValueArray<1> jevent(m_Cx);
    jevent[0].setObjectOrNull(event);

    JS::RootedValue ontextselect(m_Cx);
    JS::RootedObject obj(m_Cx, m_Instance);
    if (JS_GetProperty(m_Cx, obj, "_ontextselect", &ontextselect)
        && ontextselect.isObject()
        && JS::IsCallable(&ontextselect.toObject())) {
        JS::RootedValue rval(m_Cx);
        JSUtils::CallFunctionValue(m_Cx, event, ontextselect, jevent, &rval);
    }
}

void JSWindow::textInput(const char *data)
{

    JS::RootedObject event(m_Cx, JS_NewObject(m_Cx, &TextEvent_class));
    JS::RootedString str(
        m_Cx, JSUtils::NewStringWithEncoding(m_Cx, data, strlen(data), "utf8"));
    EVENT_PROP("val", str);

    JS::RootedValueArray<1> jevent(m_Cx);
    jevent[0].setObjectOrNull(event);

    JS::RootedValue ontextinput(m_Cx);
    JS::RootedObject obj(m_Cx, m_Instance);
    if (JS_GetProperty(m_Cx, obj, "_ontextinput", &ontextinput)
        && ontextinput.isObject()
        && JS::IsCallable(&ontextinput.toObject())) {
        JS::RootedValue rval(m_Cx);
        JSUtils::CallFunctionValue(m_Cx, event, ontextinput, jevent, &rval);
    }
}
#undef EVENT_PROP

void JSWindow::onKeyUpDown(int keyCode, int location, int mod, bool repeat, bool isUpKey)
{
    JS::RootedObject obje(m_Cx, JSEvents::CreateEventObject(m_Cx));
    JSObjectBuilder obj(m_Cx, obje);

    JS::RootedValue space(m_Cx, JS::BooleanValue(keyCode == 32));
    JS::RootedValue repeatValue(m_Cx, JS::BooleanValue(!!(repeat)));
    JS::RootedValue locationValue(m_Cx, JS::Int32Value(location));

    JS::RootedValue alt(
        m_Cx, JS::BooleanValue(!!(mod & InputEvent::kKeyModifier_Alt)));
    JS::RootedValue ctl(
        m_Cx, JS::BooleanValue(!!(mod & InputEvent::kKeyModifier_Control)));
    JS::RootedValue shift(
        m_Cx, JS::BooleanValue(!!(mod & InputEvent::kKeyModifier_Shift)));
    JS::RootedValue meta(
        m_Cx, JS::BooleanValue(!!(mod & InputEvent::kKeyModifier_Meta)));

    obj.set("keyCode", keyCode);
    obj.set("location", locationValue);
    obj.set("repeat", repeatValue);
    obj.set("altKey", alt);
    obj.set("ctrlKey", ctl);
    obj.set("shiftKey", shift);
    obj.set("metaKey", meta);
    obj.set("spaceKey", space);

    JS::RootedValue evVal(m_Cx, obj.jsval());

    if (isUpKey) {
        this->fireJSEvent("keyup", &evVal);
    } else {
        this->fireJSEvent("keydown", &evVal);
    }
}

void JSWindow::onKeyPress(const char *c)
{
    JS::RootedObject obje(m_Cx, JSEvents::CreateEventObject(m_Cx));
    JSObjectBuilder obj(m_Cx, obje);

    obj.set("char", c);

    JS::RootedValue evVal(m_Cx, obj.jsval());
    this->fireJSEvent("keypress", &evVal);
}


void JSWindow::onCompositionStart()
{
    JS::RootedObject obje(m_Cx, JSEvents::CreateEventObject(m_Cx));
    JSObjectBuilder obj(m_Cx, obje);

    obj.set("data", "");

    JS::RootedValue evVal(m_Cx, obj.jsval());
    this->fireJSEvent("compositionstart", &evVal);
}

void JSWindow::onCompositionUpdate(const char *data)
{
    JS::RootedObject obje(m_Cx, JSEvents::CreateEventObject(m_Cx));
    JSObjectBuilder obj(m_Cx, obje);

    JS::RootedString dataStr(m_Cx, JSUtils::NewStringWithEncoding(
                                   m_Cx, data, strlen(data), "utf8"));

    obj.set("data", (JS::HandleString)(&dataStr));

    JS::RootedValue evVal(m_Cx, obj.jsval());
    this->fireJSEvent("compositionupdate", &evVal);
}

void JSWindow::onCompositionEnd()
{
    JS::RootedObject obje(m_Cx, JSEvents::CreateEventObject(m_Cx));
    JSObjectBuilder obj(m_Cx, obje);

    obj.set("data", "");

    JS::RootedValue evVal(m_Cx, obj.jsval());
    this->fireJSEvent("compositionend", &evVal);
}

void JSWindow::systemMenuClicked(const char *id)
{
    JSContext *cx = m_Cx;
    JS::RootedObject event(cx, JS_NewPlainObject(m_Cx));

    NIDIUM_JSOBJ_SET_PROP_CSTR(event, "id", id);
    JS::RootedValueArray<1> ev(cx);
    ev[0].setObjectOrNull(event);
    JS::RootedObject obj(cx, m_Instance);
    JSOBJ_CALLFUNCNAME(obj, "_onsystemtrayclick", ev);
}

bool JSWindow::onHardwareKey(InputEvent::Type evType)
{
    JS::RootedObject evObj(m_Cx, JSEvents::CreateEventObject(m_Cx));
    JS::RootedValue evValue(m_Cx);

    evValue.setObjectOrNull(evObj);

    const char *evName = InputEvent::GetName(evType);

    this->fireJSEvent(evName, &evValue);

    JS::RootedValue defaultPrevented(m_Cx);
    if (JS_GetProperty(m_Cx, evObj, "defaultPrevented", &defaultPrevented)) {
        if (defaultPrevented.isBoolean() && defaultPrevented.toBoolean()) {
            return true;
        }
    }

    return false;
}

void JSWindow::mouseClick(int x, int y, int state, int button, int clicks, int flags)
{
#define EVENT_PROP(name, val)                 \
    JS_DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE)


    JS::RootedObject event(m_Cx, JS_NewObject(m_Cx, &MouseEvent_class));

    Context *nctx  = Context::GetObject<Frontend::Context>(m_Cx);
    InputEvent ev(state ? InputEvent::kMouseClick_Type
                        : InputEvent::kMouseClickRelease_Type,
                  x, y);

    ev.setData(0, button);
    bool cancelled = (flags & kMouse_Cancelled) != 0;

    ev.setData(1, flags);

    nctx->getInputHandler()->pushEvent(ev);

    /*
        Handle double click.
        clicks receiv the number of successive clicks.
        Only trigger for even number on release.
    */
    if (clicks % 2 == 0 && !state && !cancelled) {
        InputEvent dcEv(InputEvent::kMouseDoubleClick_Type, x, y);

        dcEv.setData(0, button);
        nctx->getInputHandler()->pushEvent(dcEv);
    }
    JS::RootedValue xv(m_Cx, JS::Int32Value(x));
    JS::RootedValue yv(m_Cx, JS::Int32Value(y));
    JS::RootedValue bv(m_Cx, JS::Int32Value(button));
    EVENT_PROP("x", xv);
    EVENT_PROP("y", yv);
    EVENT_PROP("clientX", xv);
    EVENT_PROP("clientY", yv);
    EVENT_PROP("which", bv);

    JS::RootedValue truev(m_Cx, JS::TrueValue());

    if (cancelled) {
        EVENT_PROP("cancelled", truev);
    }

    if (flags & kMouse_Touch) {
        EVENT_PROP("touch", truev);
    }

    JS::RootedValueArray<1> jevent(m_Cx);
    jevent[0].setObjectOrNull(event);
    JS::RootedValue onclick(m_Cx);
    JS::RootedObject obj(m_Cx, m_Instance);
    if (JS_GetProperty(m_Cx, obj, (state ? "_onmousedown" : "_onmouseup"),
                       &onclick)
        && onclick.isObject()
        && JS::IsCallable(&onclick.toObject())) {

        JS::RootedValue rval(m_Cx);
        JSUtils::CallFunctionValue(m_Cx, event, onclick, jevent, &rval);
    }
#undef EVENT_PROP
}

bool JSWindow::dragEvent(const char *name, int x, int y)
{
#define EVENT_PROP(name, val)                 \
    JS_DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE)

    JS::RootedObject event(m_Cx, JS_NewObject(m_Cx, &DragEvent_class));
    JS::RootedValue xv(m_Cx, JS::Int32Value(x));
    JS::RootedValue yv(m_Cx, JS::Int32Value(y));
    EVENT_PROP("x", xv);
    EVENT_PROP("y", yv);
    EVENT_PROP("clientX", xv);
    EVENT_PROP("clientY", yv);

    if (m_DraggedFiles) {
        JS::RootedObject drag(m_Cx, m_DraggedFiles);
        EVENT_PROP("files", drag);
    }

    JS::RootedValueArray<1> jevent(m_Cx);
    jevent[0].setObjectOrNull(event);

    JS::RootedValue ondragevent(m_Cx);
    JS::RootedObject obj(m_Cx, m_Instance);
    if (JS_GetProperty(m_Cx, obj, name, &ondragevent) && ondragevent.isObject()
        && JS::IsCallable(&ondragevent.toObject())) {
        JS::RootedValue rval(m_Cx);

        if (!JSUtils::CallFunctionValue(m_Cx, event, ondragevent, jevent, &rval)) {
            ndm_log(NDM_LOG_ERROR, "Window", "Failed to exec func");
            return false;
        }

        return rval.toBoolean();
    }

    return false;
#undef EVENT_PROP
}

bool JSWindow::dragBegin(int x, int y, const char *const *files, size_t nfiles)
{
#define EVENT_PROP(name, val)                 \
    JS_DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE)

    if (m_Dragging) {
        return false;
    }
    m_Dragging = true; // Duh..

    m_DraggedFiles = JS::NewArrayObject(m_Cx, (int)nfiles);
    NidiumLocalContext::RootObjectUntilShutdown(m_DraggedFiles);

    JS::RootedObject dragged(m_Cx, m_DraggedFiles);

    for (int i = 0; i < nfiles; i++) {
        JS::RootedValue val(
            m_Cx, JS::ObjectValue(*JSFile::GenerateJSObject(m_Cx, files[i])));
        JS_SetElement(m_Cx, dragged, i, val);
    }

    return this->dragEvent("_onFileDragEnter", x, y);
#undef EVENT_PROP
}

void JSWindow::dragLeave()
{
    if (!m_Dragging) {
        return;
    }
    this->dragEvent("_onFileDragLeave", 0, 0);
    this->dragEnd();
}

bool JSWindow::dragUpdate(int x, int y)
{
    if (!m_Dragging) {
        return false;
    }
    bool drag = this->dragEvent("_onFileDrag", x, y);

    return drag;
}

bool JSWindow::dragDroped(int x, int y)
{
    if (!m_Dragging) {
        return false;
    }

    return this->dragEvent("_onFileDrop", x, y);
}

void JSWindow::dragEnd()
{
    if (!m_Dragging) {
        return;
    }

    NidiumLocalContext::UnrootObject(m_DraggedFiles);

    m_DraggedFiles = NULL;
    m_Dragging     = false;
}

void JSWindow::resized(int width, int height)
{
    Context::GetObject<Frontend::Context>(m_Cx)->sizeChanged(width, height);
}

void JSWindow::mouseMove(int x, int y, int xrel, int yrel)
{
#define EVENT_PROP(name, val)                 \
    JS_DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE)

    Context *nctx = Context::GetObject<Frontend::Context>(m_Cx);

    CanvasHandler *rootHandler = nctx->getRootHandler();

    rootHandler->m_MousePosition.x = x;
    rootHandler->m_MousePosition.y = y;
    rootHandler->m_MousePosition.xrel += xrel;
    rootHandler->m_MousePosition.yrel += yrel;
    rootHandler->m_MousePosition.consumed = false;

    InputEvent ev(InputEvent::kMouseMove_Type, x, y);

    ev.setData(0, xrel);
    ev.setData(1, yrel);

    nctx->getInputHandler()->pushEvent(ev);

    JS::RootedObject event(m_Cx, JS_NewObject(m_Cx, &MouseEvent_class));
    JS::RootedValue xv(m_Cx, JS::Int32Value(x));
    JS::RootedValue yv(m_Cx, JS::Int32Value(y));
    JS::RootedValue xrelv(m_Cx, JS::Int32Value(xrel));
    JS::RootedValue yrelv(m_Cx, JS::Int32Value(yrel));
    EVENT_PROP("x", xv);
    EVENT_PROP("y", yv);
    EVENT_PROP("xrel", xrelv);
    EVENT_PROP("yrel", yrelv);
    EVENT_PROP("clientX", xv);
    EVENT_PROP("clientY", yv);

    JS::RootedValueArray<1> jevent(m_Cx);
    jevent[0].setObjectOrNull(event);

    JS::RootedValue onmove(m_Cx);
    JS::RootedObject obj(m_Cx, m_Instance);
    if (JS_GetProperty(m_Cx, obj, "_onmousemove", &onmove) && onmove.isObject()
        && JS::IsCallable(&onmove.toObject())) {

        JS::RootedValue rval(m_Cx);
        JSUtils::CallFunctionValue(m_Cx, event, onmove, jevent, &rval);
    }
#undef EVENT_PROP
}


/* The pixels of a point : what a <canvas> of a standard application sizes its bitmap with */
bool JSWindow::JSGetter_devicePixelRatio(JSContext *cx,
    JS::MutableHandleValue vp)
{
    vp.setNumber(static_cast<double>(
        Interface::SystemInterface::GetInstance()->backingStorePixelRatio()));

    return true;
}

/*
    safeAreaInsets : what the system covers at the edges of the window (the status bar, the
    camera, the bar to go home), { top, right, bottom, left } in points. Zeros on a desktop.
*/
bool JSWindow::JSGetter_safeAreaInsets(JSContext *cx, JS::MutableHandleValue vp)
{
    const float *area = Context::GetObject<Frontend::Context>(cx)->getUI()->getSafeArea();
    JS::RootedObject obje(cx, JS_NewPlainObject(cx));

    if (!obje) {
        return false;
    }

    JSObjectBuilder obj(cx, obje);

    obj.set("top", static_cast<double>(area[0]));
    obj.set("right", static_cast<double>(area[1]));
    obj.set("bottom", static_cast<double>(area[2]));
    obj.set("left", static_cast<double>(area[3]));

    vp.set(obj.jsval());

    return true;
}

/* colorScheme : "dark" when the system is (its appearance), "light" otherwise */
bool JSWindow::JSGetter_colorScheme(JSContext *cx, JS::MutableHandleValue vp)
{
    const bool dark = Context::GetObject<Frontend::Context>(cx)->getUI()->isDark();
    JSString *str   = JS_NewStringCopyZ(cx, dark ? "dark" : "light");

    if (!str) {
        return false;
    }

    vp.setString(str);

    return true;
}

bool JSWindow::JSGetter_left(JSContext *cx,
    JS::MutableHandleValue vp)
{
    int x;
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();
    NUI->getWindowPosition(&x, NULL);

    vp.setInt32(x);

    return true;
}

bool JSWindow::JSSetter_left(JSContext *cx,
    JS::MutableHandleValue vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    int32_t dval;

    if (!JS::ToInt32(cx, vp, &dval)) {
        return true;
    }

    NUI->setWindowPosition((int)dval, NIDIUM_WINDOWPOS_UNDEFINED_MASK);

    return true;
}

bool JSWindow::JSGetter_top(JSContext *cx,
    JS::MutableHandleValue vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    int y;
    NUI->getWindowPosition(NULL, &y);
    vp.setInt32(y);

    return true;
}

bool JSWindow::JSSetter_top(JSContext *cx,
    JS::MutableHandleValue vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    int32_t dval;

    if (!JS::ToInt32(cx, vp, &dval)) {
        return true;
    }

    NUI->setWindowPosition(NIDIUM_WINDOWPOS_UNDEFINED_MASK, (int)dval);

    return true;
}

bool JSWindow::JSGetter_innerWidth(JSContext *cx,
    JS::MutableHandleValue vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    vp.setInt32(NUI->getWidth());

    return true;
}

bool JSWindow::JSSetter_innerWidth(JSContext *cx,
    JS::MutableHandleValue vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    int32_t dval;

    if (!JS::ToInt32(cx, vp, &dval)) {
        return true;
    }

    dval = ape_max(dval, 1);

    Context::GetObject<Frontend::Context>(cx)
        ->setWindowSize((int)dval, NUI->getHeight());

    return true;
}

bool JSWindow::JSGetter_innerHeight(JSContext *cx,
    JS::MutableHandleValue vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    vp.setInt32(NUI->getHeight());

    return true;
}

bool JSWindow::JSSetter_innerHeight(JSContext *cx,
    JS::MutableHandleValue vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    int32_t dval;

    if (!JS::ToInt32(cx, vp, &dval)) {
        return true;
    }

    dval = ape_max(dval, 1);

    Context::GetObject<Frontend::Context>(cx)
        ->setWindowSize((int)NUI->getWidth(), (int)dval);

    return true;
}

bool JSWindow::JSGetter_title(JSContext *cx,
    JS::MutableHandleValue vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    const char *title = NUI->getWindowTitle();
    JS::RootedString str(m_Cx, JSUtils::NewStringWithEncoding(
                                   m_Cx, title, strlen(title), "utf8"));
    vp.setString(str);

    return true;
}

/*
    keyboardResize : what the window does while the keyboard of the screen comes or goes (a phone) :
    "animated" (its height follows the keyboard at each frame) or "once" (it changes when the
    keyboard starts to move)
*/
bool JSWindow::JSGetter_keyboardResize(JSContext *cx, JS::MutableHandleValue vp)
{
    UIInterface *ui = Context::GetObject<Frontend::Context>(cx)->getUI();
    const char *mode
        = ui->getKeyboardResize() == UIInterface::kKeyboardResize_Once ? "once" : "animated";

    JSString *str = JS_NewStringCopyZ(cx, mode);

    if (!str) {
        return false;
    }

    vp.setString(str);

    return true;
}

bool JSWindow::JSSetter_keyboardResize(JSContext *cx, JS::MutableHandleValue vp)
{
    UIInterface *ui = Context::GetObject<Frontend::Context>(cx)->getUI();
    JS::RootedString str(cx, JS::ToString(cx, vp));

    if (!str) {
        return false;
    }

    JSAutoByteString mode(cx, str);

    if (mode.ptr() && strcmp(mode.ptr(), "once") == 0) {
        ui->setKeyboardResize(UIInterface::kKeyboardResize_Once);
    } else if (mode.ptr() && strcmp(mode.ptr(), "animated") == 0) {
        ui->setKeyboardResize(UIInterface::kKeyboardResize_Animated);
    }

    return true;
}

bool JSWindow::JSSetter_title(JSContext *cx,
    JS::MutableHandleValue vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    JS::RootedString vpStr(cx, JS::ToString(cx, vp));

    JSAutoByteString title(cx, vpStr);
    NUI->setWindowTitle(title.ptr());

    return true;
}

/* Made with new : the callback is a root, which memory that was only allocated isn't (the dialog lets the loop run) */
struct _nidiumopenfile
{
    _nidiumopenfile(JSContext *cx, JS::HandleValue callback)
        : m_Cx(cx), m_Cb(cx, callback)
    {
    }

    JSContext *m_Cx;
    JS::PersistentRootedValue m_Cb;
};

static void
nidium_window_openfilecb(void *_nof, const char *lst[], uint32_t len)
{
    struct _nidiumopenfile *nof = (struct _nidiumopenfile *)_nof;
    JS::RootedObject arr(nof->m_Cx, JS::NewArrayObject(nof->m_Cx, len));
    for (int i = 0; i < len; i++) {
        JS::RootedValue val(nof->m_Cx, JS::ObjectValue(*JSFile::GenerateJSObject(
                                           nof->m_Cx, lst[i])));
        JS_SetElement(nof->m_Cx, arr, i, val);
    }

    JS::RootedValueArray<1> jarr(nof->m_Cx);
    jarr[0].setObjectOrNull(arr);
    JS::RootedValue rval(nof->m_Cx);
    JS::RootedValue cb(nof->m_Cx, nof->m_Cb);
    JS::RootedObject global(nof->m_Cx, JS::CurrentGlobalOrNull(nof->m_Cx));
    JSUtils::CallFunctionValue(nof->m_Cx, global, cb, jarr, &rval);

    delete nof;
}

/*
    What the wheel or the trackpad does, for tests (the system can't be asked to
    scroll): with the mouse at (x, y), a scroll of (dx, dy) points. |state| is
    0 for the start of a gesture, 1 while it moves (the default), 2 for its
    end; |flags| 1 for a gesture, 3 for its momentum, 0 for a notch of a wheel.
*/
void JSWindow::JS_scrollWheel(JSContext *cx, double x, double y, double dx, double dy,
                              std::optional<int32_t> state, std::optional<int32_t> flags)
{
    Context::GetObject<Frontend::Context>(cx)->getUI()->scrollWheel(
        x, y, dx, dy, state.value_or(InputEvent::kScrollState_move), flags.value_or(0));
}

/*
    touch(phase, id, x, y) : a finger of a touch screen, as the system gives one ("start", "move",
    "end", "cancel"), for tests : the application gets it, its mouse and what scrolls with it
*/
void JSWindow::JS_touch(JSContext *cx, JS::HandleString phase, double id, double x, double y)
{
    JSAutoByteString name(cx, phase);
    const char *what = name.ptr() ? name.ptr() : "";
    int value        = strcmp(what, "start") == 0  ? Interface::TouchScroll::kDown
                       : strcmp(what, "end") == 0    ? Interface::TouchScroll::kUp
                       : strcmp(what, "cancel") == 0 ? Interface::TouchScroll::kCancel
                                                     : Interface::TouchScroll::kMotion;

    Context::GetObject<Frontend::Context>(cx)->getUI()->finger(
        value, static_cast<uint64_t>(id), static_cast<float>(x), static_cast<float>(y));
}

/*
    Whether a press at this point of the window would move it : what the system is answered, as
    of the last frame (canvas.windowDrag, "app-region" in CSS). For tests : a press can't be made
    from a script.
*/
bool JSWindow::JS_dragsWindowAt(JSContext *cx, double x, double y)
{
    return Context::GetObject<Frontend::Context>(cx)->isWindowDragAt(x, y);
}

/*
    The window takes these sizes (an array : a width, a height, a width...) one after the other,
    as it does when the user drags its edge : at each step the system tells the size and a frame
    is drawn from there, and nothing else runs between two steps (no timer, no frame of the
    display). For tests : an edge can't be dragged from a script, and setSize() goes another way.
*/
bool JSWindow::JS_resizeByUser(JSContext *cx, JS::HandleObject sizes)
{
    uint32_t length = 0;
    std::vector<int> list;

    if (!JS::GetArrayLength(cx, sizes, &length)) {
        return false;
    }

    for (uint32_t i = 0; i < length; i++) {
        JS::RootedValue value(cx);
        int32_t size;

        if (!JS_GetElement(cx, sizes, i, &value) || !JS::ToInt32(cx, value, &size)) {
            return false;
        }

        list.push_back(size);
    }

    Context::GetObject<Frontend::Context>(cx)->getUI()->resizeByUser(std::move(list));

    return true;
}

bool JSWindow::JS_setSize(JSContext *cx, JS::CallArgs &args)
{
    double w, h;

    if (!ConvertArgs(cx, args, 2, &w, &h)) {
        return false;
    }

    Context::GetObject<Frontend::Context>(cx)->setWindowSize(w, h);

    return true;
}

bool JSWindow::JS_openURL(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedString url(cx);
    if (!ConvertArgs(cx, args, 1, &url)) {
        return false;
    }

    JSAutoByteString curl(cx, url);

    SystemInterface::GetInstance()->openURLInBrowser(curl.ptr());

    return true;
}

bool JSWindow::JS_exec(JSContext *cx, JS::CallArgs &args)
{

    JS::RootedString url(cx);
    if (!ConvertArgs(cx, args, 1, &url)) {
        return false;
    }

    JSAutoByteString curl(cx, url);
    const char *ret = SystemInterface::GetInstance()->execute(curl.ptr());

    JS::RootedString retStr(cx, JSUtils::NewString(cx, ret));
    args.rval().setString(retStr);

    return true;
}

bool JSWindow::JS_alert(JSContext *cx, JS::CallArgs &args)
{

    JS::RootedString msg(cx);
    if (!ConvertArgs(cx, args, 1, &msg)) {
        return false;
    }

    JSAutoByteString cmsg(cx, msg);
    SystemInterface::GetInstance()->alert(cmsg.ptr());

    return true;
}

bool JSWindow::JS_openDirDialog(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedValue callback(cx);
    if (!ConvertArgs(cx, args, 1, &callback)) {
        return false;
    }

    struct _nidiumopenfile *nof = new _nidiumopenfile(cx, callback);

    Context::GetObject<Frontend::Context>(cx)->getUI()->openFileDialog(
        NULL, nidium_window_openfilecb, nof,
        UIInterface::kOpenFile_CanChooseDir);

    return true;
}

/* TODO: leak if the user click "cancel" */
bool JSWindow::JS_openFileDialog(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedObject types(cx);
    JS::RootedValue callback(cx);
    if (!ConvertArgs(cx, args, 2, &types, &callback)) {
        return false;
    }

    bool isarray = false;

    if (!JS::ObjectValue(*types).isNull()
        && (!JS::IsArrayObject(cx, types, &isarray) || !isarray)) {
        JS_ReportErrorUTF8(cx, "First parameter must be an array or null");
        return false;
    }
    uint32_t len = 0;

    char **ctypes = NULL;

    if (!JS::ObjectValue(*types).isNull()) {
        JS::GetArrayLength(cx, types, &len);

        ctypes = (char **)malloc(sizeof(char *) * (len + 1));
        memset(ctypes, 0, sizeof(char *) * (len + 1));
        int j = 0;
        for (int i = 0; i < len; i++) {
            JS::RootedValue val(cx);
            if (!JS_GetElement(cx, types, i, &val)) {
                JS_ClearPendingException(cx);
                continue;
            }
            if (val.isString()) {
                JS::RootedString valStr(cx, JS::ToString(cx, val));
                JS::RootedString str(cx, valStr);
                JS::UniqueChars chars = JS_EncodeStringToUTF8(cx, str);
                if (chars) {
                    ctypes[j] = chars.release();
                    j++;
                }
            }
        }
        ctypes[j] = NULL;
    }

    struct _nidiumopenfile *nof = new _nidiumopenfile(cx, callback);

    Context::GetObject<Frontend::Context>(cx)->getUI()->openFileDialog(
        (const char **)ctypes, nidium_window_openfilecb, nof,
        UIInterface::kOpenFile_CanChooseFile
            | UIInterface::kOpenFile_AlloMultipleSelection);

    if (ctypes) {
        for (int i = 0; i < len; i++) {
            JS_free(cx, ctypes[i]);
        }
        free(ctypes);
    }
    return true;
}

bool JSWindow::JS_requestAnimationFrame(JSContext *cx, JS::CallArgs &args)
{
    if (!JSUtils::ReportIfNotFunction(cx, args[0])) {

        return false;
    }

    args.rval().setNumber(this->addFrameCallback(args[0]));

    return true;
}

bool JSWindow::JS_cancelAnimationFrame(JSContext *cx, JS::CallArgs &args)
{
    uint32_t id = 0;

    if (!JS::ToUint32(cx, args[0], &id)) {
        return false;
    }

    this->cancelFrameCallback(id);

    return true;
}

bool JSWindow::JS_center(JSContext *cx, JS::CallArgs &args)
{
    Context::GetObject<Frontend::Context>(cx)->getUI()->centerWindow();

    return true;
}

bool JSWindow::JS_setPosition(JSContext *cx, JS::CallArgs &args)
{
    int x = (args[0].isUndefined() || args[0].isNull())
                ? NIDIUM_WINDOWPOS_UNDEFINED_MASK
                : args[0].toInt32();

    int y = (args[1].isUndefined() || args[1].isNull())
                ? NIDIUM_WINDOWPOS_UNDEFINED_MASK
                : args[1].toInt32();

    Context::GetObject<Frontend::Context>(cx)->getUI()->setWindowPosition(x, y);

    return true;
}

bool JSWindow::JS_notify(JSContext *cx, JS::CallArgs &args)
{
    bool sound = false;

    JS::RootedString title(cx);
    JS::RootedString body(cx);

    if (!ConvertArgs(cx, args, 2, &title, &body, &sound)) {
        return false;
    }

    JSAutoByteString ctitle;
    ctitle.encodeUtf8(cx, title);

    JSAutoByteString cbody;
    cbody.encodeUtf8(cx, body);

    SystemInterface::GetInstance()->sendNotification(ctitle.ptr(), cbody.ptr(),
                                                     sound);

    return true;
}

static int nidium_window_quit(void *arg)
{
    static_cast<UIInterface *>(arg)->quit();

    return 0;
}

bool JSWindow::JS_quit(JSContext *cx, JS::CallArgs &args)
{
    ape_global *ape
        = static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx));
    UIInterface *NUI = Context::GetObject<Frontend::Context>(cx)->getUI();

    // The JS context is destroyed by quit(), it can't be done while it's executing
    // this function
    timer_dispatch_async(nidium_window_quit, NUI);

    return true;
}

bool JSWindow::JS_close(JSContext *cx, JS::CallArgs &args)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(cx)->getUI();

    NUI->hideWindow();

    return true;
}

bool JSWindow::JS_open(JSContext *cx, JS::CallArgs &args)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(cx)->getUI();

    NUI->showWindow();

    return true;
}

bool JSWindow::JS_setSystemTray(JSContext *cx, JS::CallArgs &args)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(cx)->getUI();
    JS::RootedObject jobj(cx, &args[0].toObject());
    if (!jobj.get()) {
        NUI->disableSysTray();
        return true;
    }

    NIDIUM_JS_INIT_OPT();

    SystemMenu &menu = NUI->getSystemMenu();
    menu.deleteItems();

    NIDIUM_JS_GET_OPT_TYPE(jobj, "icon", Object)
    {
        JS::RootedObject jsimg(cx, __curopt.toObjectOrNull());
        Image *skimage;
        if (JSImage::InstanceOf(jsimg)
            && (skimage = JSImage::JSObjectToImage(jsimg))) {

            std::vector<uint8_t> pixels(skimage->getSize());

            if (skimage->readPixels(pixels.data(), false, false)) {
                menu.setIcon(std::move(pixels), skimage->getWidth(),
                             skimage->getHeight());
            }
        }
    }

    NIDIUM_JS_GET_OPT_TYPE(jobj, "menu", Object)
    {
        JS::RootedObject arr(cx, __curopt.toObjectOrNull());
        bool isarray;
        if (JS::IsArrayObject(cx, arr, &isarray) && isarray) {
            uint32_t len;
            JS::GetArrayLength(cx, arr, &len);

            /*
                The list is a FIFO
                Walk in inverse order to keep the same Array definition order
            */
            for (int i = len - 1; i >= 0; i--) {
                JS::RootedValue val(cx);
                if (!JS_GetElement(cx, arr, i, &val)) {
                    JS_ClearPendingException(cx);
                    continue;
                }
                if (val.isObject()) {
                    JS::RootedObject valObj(cx, &val.toObject());
                    SystemMenuItem *menuItem = new SystemMenuItem();
                    NIDIUM_JS_GET_OPT_TYPE(valObj, "title", String)
                    {

                        JSAutoByteString ctitle;
                        JS::RootedString str(cx, __curopt.toString());
                        ctitle.encodeUtf8(cx, str);
                        menuItem->title(ctitle.ptr());
                    }
                    else
                    {
                        menuItem->title("");
                    }
                    NIDIUM_JS_GET_OPT_TYPE(valObj, "id", String)
                    {
                        JSAutoByteString cid;
                        JS::RootedString str(cx, __curopt.toString());
                        cid.encodeUtf8(cx, str);
                        menuItem->id(cid.ptr());
                    }
                    else
                    {
                        menuItem->id("");
                    }
                    menu.addItem(menuItem);
                }
            }
        }
    }

    NUI->enableSysTray();

    return true;
}

/*
    setTextInputArea(x, y, width, height) : where the caret of the text being
    typed is in the window. The system puts what an input method shows (the
    candidates of a composition, the emojis) next to it.
*/
void JSWindow::JS_setTextInputArea(JSContext *cx, double x, double y, double width, double height)
{
    Context::GetObject<Frontend::Context>(cx)->getUI()->setTextInputArea(
        static_cast<int>(x), static_cast<int>(y), static_cast<int>(width), static_cast<int>(height));
}

/*
    startTextInput(options) : a field that text is typed in has the focus. Where the keyboard
    is on the screen it comes, made for what |options| says : { type, enterKey,
    autocapitalize (strings), autocorrect, multiline (booleans) } (Interface::TextInputOptions).
    stopTextInput() : no field has it anymore, the keyboard of the screen goes.
*/
bool JSWindow::JS_startTextInput(JSContext *cx, JS::CallArgs &args)
{
    Interface::TextInputOptions options;

    if (args.length() > 0 && args[0].isObject()) {
        JS::RootedObject obj(cx, &args[0].toObject());
        JS::RootedValue val(cx);

        auto string = [&](const char *name, std::string *out) -> bool {
            if (!JS_GetProperty(cx, obj, name, &val)) {
                return false;
            }

            if (val.isString()) {
                JS::RootedString str(cx, val.toString());
                JSAutoByteString bytes(cx, str);

                if (bytes.ptr()) {
                    *out = bytes.ptr();
                }
            }

            return true;
        };
        auto boolean = [&](const char *name, bool *out) -> bool {
            if (!JS_GetProperty(cx, obj, name, &val)) {
                return false;
            }

            if (val.isBoolean()) {
                *out = val.toBoolean();
            }

            return true;
        };

        if (!string("type", &options.type)
            || !string("enterKey", &options.enterKey)
            || !string("autocapitalize", &options.autocapitalize)
            || !boolean("autocorrect", &options.autocorrect)
            || !boolean("multiline", &options.multiline)) {
            return false;
        }
    }

    Context::GetObject<Frontend::Context>(cx)->getUI()->startTextInput(options);

    return true;
}

void JSWindow::JS_stopTextInput(JSContext *cx)
{
    Context::GetObject<Frontend::Context>(cx)->getUI()->stopTextInput();
}

/*
    setTextInputLayout(canvas, paragraph, x, y) : where the text of the field that has the focus is
    drawn, |paragraph| at |x|, |y| in |canvas| (null : not known). Returns true when the system draws
    the caret and the selection (iOS), with its handles : the field doesn't.
*/
bool JSWindow::JS_setTextInputLayout(JSContext *cx,
                                     JSCanvas *canvas,
                                     JSParagraph *paragraph,
                                     double x,
                                     double y)
{
    UIInterface *ui = Context::GetObject<Frontend::Context>(cx)->getUI();

    if (!canvas || !paragraph) {
        return ui->setTextInputLayout(0, nullptr, 0, 0);
    }

    return ui->setTextInputLayout(canvas->getHandler()->getIdentifier(),
                                  paragraph->paragraph(), static_cast<float>(x),
                                  static_cast<float>(y));
}

/*
    setTextInputState(text, selectionStart, selectionEnd) : the field that has the focus, as it is
    now (UTF-16 offsets). The system keeps a copy of it where it edits it itself (iOS).
*/
void JSWindow::JS_setTextInputState(JSContext *cx,
                                    JS::HandleString text,
                                    double start,
                                    double end)
{
    JSAutoByteString bytes(cx, text);

    Context::GetObject<Frontend::Context>(cx)->getUI()->setTextInputState(
        bytes.ptr() ? bytes.ptr() : "", static_cast<int>(start),
        static_cast<int>(end));
}

/*
    setFullscreen(on) : the window alone on its display, or back to what it was. Its size
    changes as when the user resizes it, a moment later (the system does it).
*/
bool JSWindow::JS_setFullscreen(JSContext *cx, JS::CallArgs &args)
{
    Context::GetObject<Frontend::Context>(cx)->getUI()->setWindowFullscreen(JS::ToBoolean(args[0]));

    return true;
}

bool JSWindow::JS_isFullscreen(JSContext *cx, JS::CallArgs &args)
{
    args.rval().setBoolean(Context::GetObject<Frontend::Context>(cx)->getUI()->isWindowFullscreen());

    return true;
}

bool JSWindow::JS_setFrame(JSContext *cx, JS::CallArgs &args)
{
    int32_t x = 0, y = 0;
    int32_t w, h;

    if (args[0].isString()) {
        JS::RootedString xstr(cx, args[0].toString());
        JSAutoByteString cxstr(cx, xstr);

        if (strcmp(cxstr.ptr(), "center") == 0) {
            x = NIDIUM_WINDOWPOS_CENTER_MASK;
        } else if (!JS::ToInt32(cx, args[0], &x)) {
            x = 0;
        }

    } else if (args[0].isNumber()) {
        JS::ToInt32(cx, args[0], &x);
    } else {
        JS_ReportErrorUTF8(cx, "setFrame() invalid position");

        return false;
    }
    if (args[1].isString()) {
        JS::RootedString ystr(cx, args[1].toString());
        JSAutoByteString cystr(cx, ystr);

        if (strcmp(cystr.ptr(), "center") == 0) {
            y = NIDIUM_WINDOWPOS_CENTER_MASK;
        } else if (!JS::ToInt32(cx, args[1], &y)) {
            y = 0;
        }

    } else if (args[1].isNumber()) {
        JS::ToInt32(cx, args[1], &y);
    } else {
        JS_ReportErrorUTF8(cx, "setFrame() invalid position");

        return false;
    }
    if (JS::ToInt32(cx, args[2], &w)) {
        w = ape_max(w, 1);
    } else {
        JS_ReportErrorUTF8(cx, "setFrame() invalid width");

        return false;
    }

    if (JS::ToInt32(cx, args[3], &h)) {
        h = ape_max(h, 1);

    } else {
        JS_ReportErrorUTF8(cx, "setFrame() invalid height");

        return false;
    }


    Context::GetObject<Frontend::Context>(cx)
        ->setWindowFrame((int)x, (int)y, (int)w, (int)h);

    return true;
}

uint32_t JSWindow::addFrameCallback(JS::HandleValue cb)
{
    if (++m_LastFrameCallbackId == 0) {
        m_LastFrameCallbackId = 1;
    }

    m_FrameCallbacks.push_back(
        std::make_unique<FrameCallback>(m_Cx, m_LastFrameCallbackId, cb));

    return m_LastFrameCallbackId;
}

void JSWindow::cancelFrameCallback(uint32_t id)
{
    for (auto it = m_FrameCallbacks.begin(); it != m_FrameCallbacks.end(); ++it) {
        if ((*it)->m_Id == id) {
            m_FrameCallbacks.erase(it);
            return;
        }
    }

    /* Cancelled by a callback of the same frame */
    if (m_RunningFrameCallbacks) {
        for (auto &frame : *m_RunningFrameCallbacks) {
            if (frame->m_Id == id) {
                frame->m_Cancelled = true;
                return;
            }
        }
    }
}

void JSWindow::callFrameCallbacks(double ts, bool garbage)
{
    /* The callbacks registered from now on are for the next frame */
    std::vector<std::unique_ptr<FrameCallback>> frames;
    frames.swap(m_FrameCallbacks);

    if (garbage || frames.empty()) {
        return;
    }

    NIDIUM_PROFILE_SCOPE("frame callbacks (its self time: the JS of requestAnimationFrame)");

    JS::RootedValueArray<1> arg(m_Cx);
    /* The same clock as performance.now() */
    arg[0].setNumber(JSGlobal::TimeSinceOrigin(static_cast<uint64_t>(ts)));

    m_RunningFrameCallbacks = &frames;

    for (auto &frame : frames) {
        if (frame->m_Cancelled) {
            continue;
        }

        JS::RootedObject global(m_Cx, JS::CurrentGlobalOrNull(m_Cx));
        JS::RootedValue cb(m_Cx, frame->m_Cb);
        JS::RootedValue rval(m_Cx);
        JSUtils::CallFunctionValue(m_Cx, global, cb, arg, &rval);
    }

    m_RunningFrameCallbacks = nullptr;
}

/*
    The two hooks of the layout run at each frame, and running JS is what asks for a frame
    (Context::needsFrame()): a hook that says it had nothing to do (true for the first, null
    for the second) isn't counted, or an application with a document would never be at rest.
    A hook that did something is: what it ran (the listeners of an event it fired, and the
    jobs of their promises) can have changed what is displayed after it looked.
*/
void JSWindow::callBeforeLayout()
{
    NIDIUM_PROFILE_SCOPE("before the layout (its self time: the JS of the DOM, styles and boxes)");

    JS::RootedObject obj(m_Cx, m_Instance);
    JS::RootedValue hook(m_Cx);

    if (obj && JS_GetProperty(m_Cx, obj, "_onbeforelayout", &hook) && hook.isObject()
        && JS::IsCallable(&hook.toObject())) {
        JS::RootedValue rval(m_Cx);
        uint64_t before = JSAutoEntry::Count();

        if (JSUtils::CallFunctionValue(m_Cx, obj, hook, JS::HandleValueArray::empty(), &rval)
            && rval.isTrue()) {
            m_IdleEntries += JSAutoEntry::Count() - before;
        }
    }
}

/* True when the hook changed what was laid out : the layout is computed again */
bool JSWindow::callAfterLayout()
{
    NIDIUM_PROFILE_SCOPE("after the layout (its self time: the JS of the DOM)");

    JS::RootedObject obj(m_Cx, m_Instance);
    JS::RootedValue hook(m_Cx);

    if (obj && JS_GetProperty(m_Cx, obj, "_onafterlayout", &hook) && hook.isObject()
        && JS::IsCallable(&hook.toObject())) {
        JS::RootedValue rval(m_Cx);
        uint64_t before = JSAutoEntry::Count();

        if (!JSUtils::CallFunctionValue(m_Cx, obj, hook, JS::HandleValueArray::empty(), &rval)) {
            return false;
        }

        if (rval.isNull()) {
            m_IdleEntries += JSAutoEntry::Count() - before;
        }

        return JS::ToBoolean(rval);
    }

    return false;
}

JSWindow *JSWindow::GetObject(JSContext *cx)
{
    return Context::GetObject<Frontend::Context>(cx)->getJSWindow();
}

JSWindow *JSWindow::GetObject(NidiumJS *njs)
{
    return Context::GetObject<Frontend::Context>(njs)->getJSWindow();
}
// }}}

// {{{ Registration

JSClass *JSWindow::GetJSClass()
{
    static JSClass global_class = {
        "Window",
        JSCLASS_GLOBAL_FLAGS_WITH_SLOTS(16),
        &JS::DefaultGlobalClassOps
    };

    return &global_class;
}


JSPropertySpec *JSWindow::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_G(JSWindow, devicePixelRatio),
        CLASSMAPPER_PROP_G(JSWindow, safeAreaInsets),
        CLASSMAPPER_PROP_G(JSWindow, colorScheme),
        CLASSMAPPER_PROP_GS(JSWindow, top),
        CLASSMAPPER_PROP_GS(JSWindow, left),
        CLASSMAPPER_PROP_GS(JSWindow, innerWidth),
        CLASSMAPPER_PROP_GS_ALIAS(JSWindow, outerWidth, innerWidth),
        CLASSMAPPER_PROP_GS(JSWindow, innerHeight),
        CLASSMAPPER_PROP_GS(JSWindow, keyboardResize),
        CLASSMAPPER_PROP_GS_ALIAS(JSWindow, outerHeight, innerHeight),
        CLASSMAPPER_PROP_GS(JSWindow, title),
        JS_PS_END
    };

    return props;
}

JSFunctionSpec *JSWindow::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSWindow, requestAnimationFrame, 1),
        CLASSMAPPER_FN(JSWindow, cancelAnimationFrame, 1),
        CLASSMAPPER_FN(JSWindow, openFileDialog, 2),
        CLASSMAPPER_FN(JSWindow, openDirDialog, 1),
        CLASSMAPPER_FN(JSWindow, setSize, 2),
        CLASSMAPPER_FN(JSWindow, center, 0),
        CLASSMAPPER_FN(JSWindow, setPosition, 2),
        CLASSMAPPER_FN(JSWindow, setFrame, 4),
        CLASSMAPPER_FN(JSWindow, setFullscreen, 1),
        CLASSMAPPER_FN(JSWindow, isFullscreen, 0),
        CLASSMAPPER_FN(JSWindow, notify, 2),
        CLASSMAPPER_FN(JSWindow, quit, 0),
        CLASSMAPPER_FN(JSWindow, close, 0),
        CLASSMAPPER_FN(JSWindow, open, 0),
        CLASSMAPPER_FN(JSWindow, setSystemTray, 1),
        CLASSMAPPER_FN(JSWindow, openURL, 1),
        CLASSMAPPER_FN_TYPED(JSWindow, setTextInputArea),
        CLASSMAPPER_FN(JSWindow, startTextInput, 0),
        CLASSMAPPER_FN_TYPED(JSWindow, stopTextInput),
        CLASSMAPPER_FN_TYPED(JSWindow, setTextInputState),
        CLASSMAPPER_FN_TYPED(JSWindow, setTextInputLayout),
        CLASSMAPPER_FN_TYPED(JSWindow, touch),
        CLASSMAPPER_FN_TYPED(JSWindow, scrollWheel),
        CLASSMAPPER_FN_TYPED(JSWindow, dragsWindowAt),
        CLASSMAPPER_FN_TYPED(JSWindow, resizeByUser),
        CLASSMAPPER_FN(JSWindow, exec, 1),
        CLASSMAPPER_FN(JSWindow, alert, 1),
        JS_FS_END
    };

    return funcs;
}

JSWindow *JSWindow::RegisterObject(JSContext *cx,
                                   int width,
                                   int height,
                                   JS::HandleObject docObj)
{
    JS::RootedObject globalObj(cx, JS::CurrentGlobalOrNull(cx));
    JS::RootedObject windowObj(cx, globalObj);

    JSWindow *jwin = new JSWindow(NidiumJS::GetObject(cx));

    JSWindow::AssociateObject(cx, jwin, globalObj, true);
    jwin->setUniqueInstance();

    JS_AddExtraGCRootsTracer(cx, JSWindow_TraceEvents, jwin);

    // Set the __nidium__ properties
    JS::RootedObject nidiumObj(cx, JS_NewPlainObject(cx));

    JS::RootedValue val(cx);

    JS::RootedString jVersion(cx, JS_NewStringCopyZ(cx, NIDIUM_VERSION_STR));
    JS_DefineProperty(cx, nidiumObj, "version", jVersion,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);

    JS::RootedString jBuild(cx, JS_NewStringCopyZ(cx, NIDIUM_BUILD));
    JS_DefineProperty(cx, nidiumObj, "build", jBuild,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);

    JS::RootedString jRevision(cx, JS_NewStringCopyZ(cx, NIDIUM_BUILD));
    JS_DefineProperty(cx, nidiumObj, "revision", jRevision,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);

    /*
        __nidium__.profile : what JS times goes in the table of NIDIUM_NATIVE_PROFILE, as
        scopes that are opened and closed (Binding/NativeProfile.h)
    */
    JS::RootedObject profileObj(cx, JS_NewPlainObject(cx));
    JS::RootedValue profileVal(cx, JS::ObjectValue(*profileObj));

    JS_DefineProperty(cx, profileObj, "enabled", NativeProfile::s_Enabled,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
    JS_DefineFunction(cx, profileObj, "begin", [](JSContext *cx, unsigned argc, JS::Value *vp) {
        JS::CallArgs args = JS::CallArgsFromVp(argc, vp);

        if (NativeProfile::s_Enabled && args.get(0).isString()) {
            JS::RootedString name(cx, args[0].toString());
            JSAutoByteString cname(cx, name);

            NativeProfile::Begin(cname.ptr());
        }

        args.rval().setUndefined();

        return true;
    }, 1, JSPROP_ENUMERATE);
    JS_DefineFunction(cx, profileObj, "end", [](JSContext *cx, unsigned argc, JS::Value *vp) {
        NativeProfile::End();
        JS::CallArgsFromVp(argc, vp).rval().setUndefined();

        return true;
    }, 0, JSPROP_ENUMERATE);
    JS_DefineProperty(cx, nidiumObj, "profile", profileVal,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);

    val = JS::ObjectValue(*nidiumObj);
    JS_SetProperty(cx, windowObj, "__nidium__", val);


    return jwin;
}
// }}}

} // namespace Binding
} // namespace Nidium
