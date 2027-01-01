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

#include <algorithm>
#include <cmath>

#include "Binding/JSFile.h"
#include "Binding/JSUtils.h"

#include "Core/System.h"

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
JSWindow::~JSWindow()
{
    if (m_Dragging) {
        /* cleanup drag files */
    }

};

void JSWindow::onReady(v8::Local<v8::Object> layout)
{
    v8::Local<v8::Value> arg[1];

    if (!layout.IsEmpty()) {
        v8::Local<v8::Object> rlayout = layout;
        arg[0] = JSUtils::ObjectOrNullValue(m_Cx, rlayout);
    } else {
        v8::Local<v8::Object> lobj = JSUtils::NewArray(m_Cx, 0);
        arg[0] = JSUtils::ObjectOrNullValue(m_Cx, lobj);
    }
    v8::Local<v8::Object> obj = m_Instance;
    v8::Local<v8::Value> onready;
    if (JSUtils::GetProperty(m_Cx, obj, "_onready", &onready) && onready->IsObject()
        && JSUtils::IsCallable(onready.As<v8::Object>())) {
        v8::Local<v8::Value> rval;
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

    v8::Local<v8::Object> obj = m_Instance;
    v8::Local<v8::Value> onloaded;
    if (JSUtils::GetProperty(m_Cx, obj, "_onloaded", &onloaded)
        && onloaded->IsObject() && JSUtils::IsCallable(onloaded.As<v8::Object>())) {
        v8::Local<v8::Value> rval;
        JSUtils::CallFunctionValue(m_Cx, obj, onloaded,
                                   JSCallValues(), &rval);
    }
}

bool JSWindow::onClose()
{
    v8::Local<v8::Value> onclose;
    v8::Local<v8::Object> obj = m_Instance;
    if (JSUtils::GetProperty(m_Cx, obj, "_onbeforeclose", &onclose)
        && onclose->IsObject()
        && JSUtils::IsCallable(onclose.As<v8::Object>())) {
        /* A handler that threw closes the window, as one that returns nothing */
        v8::Local<v8::Value> rval = v8::Undefined(m_Cx);
        JSUtils::CallFunctionValue(m_Cx, obj, onclose, JSCallValues(),
                             &rval);

        return (rval.IsEmpty() || rval->IsUndefined() || rval->IsTrue());
    }

    return true;
}

void JSWindow::assetReady(const NMLTag &tag)
{
#define EVENT_PROP(name, val)                 \
    JSUtils::DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_ENUMERATE)

    v8::Isolate *cx = m_Cx;
    v8::Local<v8::Value> jevent[1];

    v8::Local<v8::Object> event = JSUtils::NewObject(cx);
    jevent[0] = event;

    v8::Local<v8::Value> onassetready;
    v8::Local<v8::Object> obj = m_Instance;

    if (JSUtils::GetProperty(cx, obj, "_onassetready", &onassetready)
        && onassetready->IsObject()
        && JSUtils::IsCallable(onassetready.As<v8::Object>())) {

        v8::Local<v8::String> tagStr = JSUtils::NewString(cx, (const char *)tag.tag);
        v8::Local<v8::String> idStr = JSUtils::NewString(cx, (const char *)tag.id);
        v8::Local<v8::String> dataStr = JSUtils::NewStringWithEncoding(cx, (const char *)tag.content.data,
                                               tag.content.len, "utf8");
        EVENT_PROP("tag", tagStr);
        EVENT_PROP("id", idStr);
        EVENT_PROP("data", dataStr);        

        v8::Local<v8::Value> rval;
        JSUtils::CallFunctionValue(cx, event, onassetready, jevent, &rval);
    }
#undef EVENT_PROP
}

void JSWindow::windowFocus()
{
    v8::Local<v8::Value> onfocus;
    v8::Local<v8::Object> obj = m_Instance;
    if (JSUtils::GetProperty(m_Cx, obj, "_onfocus", &onfocus) && onfocus->IsObject()
        && JSUtils::IsCallable(onfocus.As<v8::Object>())) {
        v8::Local<v8::Value> rval;
        JSUtils::CallFunctionValue(m_Cx, {}, onfocus,
                             JSCallValues(), &rval);
    }
}

void JSWindow::windowBlur()
{
    v8::Local<v8::Value> onblur;
    v8::Local<v8::Object> obj = m_Instance;
    if (JSUtils::GetProperty(m_Cx, obj, "_onblur", &onblur) && onblur->IsObject()
        && JSUtils::IsCallable(onblur.As<v8::Object>())) {
        v8::Local<v8::Value> rval;
        JSUtils::CallFunctionValue(m_Cx, {}, onblur,
                             JSCallValues(), &rval);
    }
}

/*
    The "safeareachange" event, with what the system covers now at the edges of the window :
    { top, right, bottom, left }, in points
*/
void JSWindow::safeAreaChanged(const float *area)
{
    v8::Local<v8::Object> obje = JSEvents::CreateEventObject(m_Cx);

    if (obje.IsEmpty()) {
        return;
    }
    JSObjectBuilder obj(m_Cx, obje);

    obj.set("top", static_cast<double>(area[0]));
    obj.set("right", static_cast<double>(area[1]));
    obj.set("bottom", static_cast<double>(area[2]));
    obj.set("left", static_cast<double>(area[3]));

    v8::Local<v8::Value> evVal = obj.jsval();

    this->fireJSEvent("safeareachange", evVal);
}

/*
    The "keyboardchange" event : where the keyboard of the screen goes (x, y, width, height in the points
    of the window, 0 when it leaves) and in how long (duration, in seconds), when it starts to move
*/
void JSWindow::keyboardChanged(const float *rect, double duration)
{
    v8::Local<v8::Object> obje = JSEvents::CreateEventObject(m_Cx);

    if (obje.IsEmpty()) {
        return;
    }

    JSObjectBuilder obj(m_Cx, obje);

    obj.set("x", static_cast<double>(rect[0]));
    obj.set("y", static_cast<double>(rect[1]));
    obj.set("width", static_cast<double>(rect[2]));
    obj.set("height", static_cast<double>(rect[3]));
    obj.set("duration", duration);

    v8::Local<v8::Value> evVal = obj.jsval();

    this->fireJSEvent("keyboardchange", evVal);
}

/* The "colorschemechange" event : { scheme : "light" or "dark" } */
void JSWindow::colorSchemeChanged(bool dark)
{
    v8::Local<v8::Object> obje = JSEvents::CreateEventObject(m_Cx);

    if (obje.IsEmpty()) {
        return;
    }

    JSObjectBuilder obj(m_Cx, obje);

    obj.set("scheme", dark ? "dark" : "light");

    v8::Local<v8::Value> evVal = obj.jsval();

    this->fireJSEvent("colorschemechange", evVal);
}

/* The "openfiles" event : { files : their absolute paths } */
void JSWindow::openFiles(const std::vector<std::string> &files)
{
    v8::Local<v8::Object> obje = JSEvents::CreateEventObject(m_Cx);

    if (obje.IsEmpty()) {
        return;
    }

    v8::Local<v8::Object> paths = JSUtils::NewArray(m_Cx, files.size());

    for (size_t i = 0; i < files.size(); i++) {
        JSUtils::SetElement(m_Cx, paths, i,
                            JSUtils::NewStringWithEncoding(m_Cx, files[i].data(), files[i].size(), "utf8"));
    }

    JSObjectBuilder obj(m_Cx, obje);

    obj.set("files", paths);

    v8::Local<v8::Value> evVal = obj.jsval();

    this->fireJSEvent("openfiles", evVal);
}

void JSWindow::onListenerAdded(const char *name)
{
    if (strcmp(name, "openfiles") == 0) {
        Context::GetObject<Frontend::Context>(m_Cx)->getUI()->giveOpenedFiles();
    }
}

/* The mouse left the window : the "_onmouseleave" function of the window, if it has one */
void JSWindow::windowMouseLeave()
{
    v8::Local<v8::Value> onleave;
    v8::Local<v8::Object> obj = m_Instance;
    if (JSUtils::GetProperty(m_Cx, obj, "_onmouseleave", &onleave) && onleave->IsObject()
        && JSUtils::IsCallable(onleave.As<v8::Object>())) {
        v8::Local<v8::Value> rval;
        JSUtils::CallFunctionValue(m_Cx, {}, onleave,
                             JSCallValues(), &rval);
    }
}

/*
    The modifier keys held when a mouse event comes : on the event of the
    window, and on the ones of the canvases (InputEvent::m_Modifiers)
*/
static int MouseModifiers(Context *nctx)
{
    UIInterface *ui = nctx->getUI();

    return ui ? ui->keyModifiers() : 0;
}

static void SetModifierProps(v8::Isolate *cx,
                             v8::Local<v8::Object> event,
                             int mods)
{
    static const struct
    {
        const char *name;
        int flag;
    } props[] = { { "shiftKey", InputEvent::kKeyModifier_Shift },
                  { "ctrlKey", InputEvent::kKeyModifier_Control },
                  { "altKey", InputEvent::kKeyModifier_Alt },
                  { "metaKey", InputEvent::kKeyModifier_Meta } };

    for (const auto &prop : props) {
        JSUtils::DefineProperty(
            cx, event, prop.name, v8::Boolean::New(cx, (mods & prop.flag) != 0),
            JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE);
    }
}

/*
    The wheel turned by (xrel, yrel) points, positive away from the user and to
    the left: the "mousewheel" event of the canvas under the mouse and of its
    parents, which the DOM makes its "wheel" event of. Scrolling is another
    event (kScroll_type): this one is for what does something else with the
    wheel (a zoom, a list to flip through).
*/
void JSWindow::mouseWheel(double xrel, double yrel, int x, int y, int modifiers)
{
#define EVENT_PROP(name, val)                 \
    JSUtils::DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY)


    Context *nctx  = Context::GetObject<Frontend::Context>(m_Cx);
    InputEvent ev(InputEvent::kMouseWheel_Type, x, y);
    ev.m_ScrollX = xrel;
    ev.m_ScrollY = yrel;
    ev.m_Modifiers = MouseModifiers(nctx) | modifiers;

    nctx->getInputHandler()->pushEvent(ev);

    v8::Local<v8::Object> event = JSUtils::NewObject(m_Cx);
    v8::Local<v8::Value> xrelv = v8::Number::New(m_Cx, xrel);
    v8::Local<v8::Value> yrelv = v8::Number::New(m_Cx, yrel);
    v8::Local<v8::Value> xv = v8::Integer::New(m_Cx, x);
    v8::Local<v8::Value> yv = v8::Integer::New(m_Cx, y);
    EVENT_PROP("xrel", xrelv);
    EVENT_PROP("yrel", yrelv);
    EVENT_PROP("x", xv);
    EVENT_PROP("y", yv);
    SetModifierProps(m_Cx, event, ev.m_Modifiers);

    v8::Local<v8::Value> jevent[1];
    jevent[0] = JSUtils::ObjectOrNullValue(m_Cx, event);

    v8::Local<v8::Object> obj = m_Instance;
    v8::Local<v8::Value> onwheel;
    if (JSUtils::GetProperty(m_Cx, obj, "_onmousewheel", &onwheel)
        && onwheel->IsObject()
        && JSUtils::IsCallable(onwheel.As<v8::Object>())) {

        v8::Local<v8::Value> rval;
        JSUtils::CallFunctionValue(m_Cx, event, onwheel, jevent, &rval);
    }

/*
    v8::Local<v8::Object> obje = JSEvents::CreateEventObject(m_Cx);
    this->fireJSEvent("wheel", obje);
    */

#undef EVENT_PROP
}

void JSWindow::keyupdown(
    int keycode, int mod, int state, int repeat, int location)
{
#define EVENT_PROP(name, val)                 \
    JSUtils::DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_ENUMERATE)


    v8::Local<v8::Object> event = JSUtils::NewObject(m_Cx);
    v8::Local<v8::Value> keyV = v8::Integer::New(m_Cx, keycode);
    v8::Local<v8::Value> locationV = v8::Integer::New(m_Cx, location);
    v8::Local<v8::Value> alt = v8::Boolean::New(m_Cx, !!(mod & InputEvent::kKeyModifier_Alt));
    v8::Local<v8::Value> ctl = v8::Boolean::New(m_Cx, !!(mod & InputEvent::kKeyModifier_Control));
    v8::Local<v8::Value> shift = v8::Boolean::New(m_Cx, !!(mod & InputEvent::kKeyModifier_Shift));
    v8::Local<v8::Value> meta = v8::Boolean::New(m_Cx, !!(mod & InputEvent::kKeyModifier_Meta));
    v8::Local<v8::Value> space = v8::Boolean::New(m_Cx, keycode == 32);
    v8::Local<v8::Value> rep = v8::Boolean::New(m_Cx, !!(repeat));
    EVENT_PROP("keyCode", keyV);
    EVENT_PROP("location", locationV);
    EVENT_PROP("altKey", alt);
    EVENT_PROP("ctrlKey", ctl);
    EVENT_PROP("shiftKey", shift);
    EVENT_PROP("metaKey", meta);
    EVENT_PROP("spaceKey", space);
    EVENT_PROP("repeat", rep);

    v8::Local<v8::Value> jevent[1];
    jevent[0] = JSUtils::ObjectOrNullValue(m_Cx, event);

    v8::Local<v8::Object> obj = m_Instance;
    v8::Local<v8::Value> onkeyupdown;
    if (JSUtils::GetProperty(m_Cx, obj, (state ? "_onkeydown" : "_onkeyup"),
                       &onkeyupdown)
        && onkeyupdown->IsObject()
        && JSUtils::IsCallable(onkeyupdown.As<v8::Object>())) {

        v8::Local<v8::Value> rval;

        JSUtils::CallFunctionValue(m_Cx, event, onkeyupdown, jevent, &rval);
    }
#undef EVENT_PROP
}

#define EVENT_PROP(name, val)                 \
    JSUtils::DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE)
/*
    The text being composed : |start| is where its caret is and |length| what
    is selected after it, in characters (-1 when the system doesn't tell)
*/
void JSWindow::textEdit(const char *data, int start, int length)
{

    v8::Local<v8::Object> event = JSUtils::NewObject(m_Cx);
    v8::Local<v8::String> str = JSUtils::NewStringWithEncoding(m_Cx, data, strlen(data), "utf8");
    EVENT_PROP("val", str);
    EVENT_PROP("start", start);
    EVENT_PROP("length", length);

    v8::Local<v8::Value> jevent[1];
    jevent[0] = JSUtils::ObjectOrNullValue(m_Cx, event);

    v8::Local<v8::Value> ontextedit;
    v8::Local<v8::Object> obj = m_Instance;
    if (JSUtils::GetProperty(m_Cx, obj, "_ontextedit", &ontextedit)
        && ontextedit->IsObject()
        && JSUtils::IsCallable(ontextedit.As<v8::Object>())) {
        v8::Local<v8::Value> rval;
        JSUtils::CallFunctionValue(m_Cx, event, ontextedit, jevent, &rval);
    }
}

bool JSWindow::finger(int phase, int id, float x, float y, int *pan)
{
    static const char *phases[] = { "start", "move", "end", "cancel" };
    v8::Local<v8::Object> obje = JSEvents::CreateEventObject(m_Cx);

    if (obje.IsEmpty() || phase < 0 || phase > 3) {
        return false;
    }

    JSObjectBuilder obj(m_Cx, obje);

    obj.set("phase", phases[phase]);
    obj.set("id", static_cast<int32_t>(id));
    obj.set("x", static_cast<double>(x));
    obj.set("y", static_cast<double>(y));

    v8::Local<v8::Value> evVal = obj.jsval();

    this->fireJSEvent("finger", evVal);

    /* What the finger may scroll (touch-action : pan-x, pan-y), set on the event by the document */
    v8::Local<v8::Value> axis;

    if (pan && JSUtils::GetProperty(m_Cx, obje, "pan", &axis)
        && axis->IsString()) {
        JSAutoByteString value(m_Cx, axis.As<v8::String>());

        *pan = value.ptr() && strcmp(value.ptr(), "x") == 0   ? 1
               : value.ptr() && strcmp(value.ptr(), "y") == 0 ? 2
                                                              : 0;
    }

    v8::Local<v8::Value> prevented;

    return JSUtils::GetProperty(m_Cx, obje, "defaultPrevented", &prevented) && prevented->IsTrue();
}

void JSWindow::textSelect(int start, int end)
{
    v8::Local<v8::Object> event = JSUtils::NewObject(m_Cx);
    EVENT_PROP("start", start);
    EVENT_PROP("end", end);

    v8::Local<v8::Value> jevent[1];
    jevent[0] = JSUtils::ObjectOrNullValue(m_Cx, event);

    v8::Local<v8::Value> ontextselect;
    v8::Local<v8::Object> obj = m_Instance;
    if (JSUtils::GetProperty(m_Cx, obj, "_ontextselect", &ontextselect)
        && ontextselect->IsObject()
        && JSUtils::IsCallable(ontextselect.As<v8::Object>())) {
        v8::Local<v8::Value> rval;
        JSUtils::CallFunctionValue(m_Cx, event, ontextselect, jevent, &rval);
    }
}

void JSWindow::textInput(const char *data)
{

    v8::Local<v8::Object> event = JSUtils::NewObject(m_Cx);
    v8::Local<v8::String> str = JSUtils::NewStringWithEncoding(m_Cx, data, strlen(data), "utf8");
    EVENT_PROP("val", str);

    v8::Local<v8::Value> jevent[1];
    jevent[0] = JSUtils::ObjectOrNullValue(m_Cx, event);

    v8::Local<v8::Value> ontextinput;
    v8::Local<v8::Object> obj = m_Instance;
    if (JSUtils::GetProperty(m_Cx, obj, "_ontextinput", &ontextinput)
        && ontextinput->IsObject()
        && JSUtils::IsCallable(ontextinput.As<v8::Object>())) {
        v8::Local<v8::Value> rval;
        JSUtils::CallFunctionValue(m_Cx, event, ontextinput, jevent, &rval);
    }
}
#undef EVENT_PROP

void JSWindow::onKeyUpDown(int keyCode, int location, int mod, bool repeat, bool isUpKey)
{
    v8::Local<v8::Object> obje = JSEvents::CreateEventObject(m_Cx);
    JSObjectBuilder obj(m_Cx, obje);

    v8::Local<v8::Value> space = v8::Boolean::New(m_Cx, keyCode == 32);
    v8::Local<v8::Value> repeatValue = v8::Boolean::New(m_Cx, !!(repeat));
    v8::Local<v8::Value> locationValue = v8::Integer::New(m_Cx, location);

    v8::Local<v8::Value> alt = v8::Boolean::New(m_Cx, !!(mod & InputEvent::kKeyModifier_Alt));
    v8::Local<v8::Value> ctl = v8::Boolean::New(m_Cx, !!(mod & InputEvent::kKeyModifier_Control));
    v8::Local<v8::Value> shift = v8::Boolean::New(m_Cx, !!(mod & InputEvent::kKeyModifier_Shift));
    v8::Local<v8::Value> meta = v8::Boolean::New(m_Cx, !!(mod & InputEvent::kKeyModifier_Meta));

    obj.set("keyCode", keyCode);
    obj.set("location", locationValue);
    obj.set("repeat", repeatValue);
    obj.set("altKey", alt);
    obj.set("ctrlKey", ctl);
    obj.set("shiftKey", shift);
    obj.set("metaKey", meta);
    obj.set("spaceKey", space);

    v8::Local<v8::Value> evVal = obj.jsval();

    if (isUpKey) {
        this->fireJSEvent("keyup", evVal);
    } else {
        this->fireJSEvent("keydown", evVal);
    }
}

void JSWindow::onKeyPress(const char *c)
{
    v8::Local<v8::Object> obje = JSEvents::CreateEventObject(m_Cx);
    JSObjectBuilder obj(m_Cx, obje);

    obj.set("char", c);

    v8::Local<v8::Value> evVal = obj.jsval();
    this->fireJSEvent("keypress", evVal);
}


void JSWindow::onCompositionStart()
{
    v8::Local<v8::Object> obje = JSEvents::CreateEventObject(m_Cx);
    JSObjectBuilder obj(m_Cx, obje);

    obj.set("data", "");

    v8::Local<v8::Value> evVal = obj.jsval();
    this->fireJSEvent("compositionstart", evVal);
}

void JSWindow::onCompositionUpdate(const char *data)
{
    v8::Local<v8::Object> obje = JSEvents::CreateEventObject(m_Cx);
    JSObjectBuilder obj(m_Cx, obje);

    v8::Local<v8::String> dataStr = JSUtils::NewStringWithEncoding(
                                   m_Cx, data, strlen(data), "utf8");

    obj.set("data", dataStr);

    v8::Local<v8::Value> evVal = obj.jsval();
    this->fireJSEvent("compositionupdate", evVal);
}

void JSWindow::onCompositionEnd()
{
    v8::Local<v8::Object> obje = JSEvents::CreateEventObject(m_Cx);
    JSObjectBuilder obj(m_Cx, obje);

    obj.set("data", "");

    v8::Local<v8::Value> evVal = obj.jsval();
    this->fireJSEvent("compositionend", evVal);
}

void JSWindow::systemMenuClicked(const char *id)
{
    v8::Isolate *cx = m_Cx;
    v8::Local<v8::Object> event = JSUtils::NewObject(m_Cx);

    NIDIUM_JSOBJ_SET_PROP_CSTR(event, "id", id);
    v8::Local<v8::Value> ev[1];
    ev[0] = JSUtils::ObjectOrNullValue(cx, event);
    v8::Local<v8::Object> obj = m_Instance;
    JSOBJ_CALLFUNCNAME(obj, "_onsystemtrayclick", ev);
}

bool JSWindow::onHardwareKey(InputEvent::Type evType)
{
    v8::Local<v8::Object> evObj = JSEvents::CreateEventObject(m_Cx);
    v8::Local<v8::Value> evValue;

    evValue = JSUtils::ObjectOrNullValue(m_Cx, evObj);

    const char *evName = InputEvent::GetName(evType);

    this->fireJSEvent(evName, evValue);

    v8::Local<v8::Value> defaultPrevented;
    if (JSUtils::GetProperty(m_Cx, evObj, "defaultPrevented", &defaultPrevented)) {
        if (defaultPrevented->IsBoolean() && defaultPrevented->IsTrue()) {
            return true;
        }
    }

    return false;
}

void JSWindow::mouseClick(int x, int y, int state, int button, int clicks, int flags)
{
#define EVENT_PROP(name, val)                 \
    JSUtils::DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE)


    v8::Local<v8::Object> event = JSUtils::NewObject(m_Cx);

    Context *nctx  = Context::GetObject<Frontend::Context>(m_Cx);
    InputEvent ev(state ? InputEvent::kMouseClick_Type
                        : InputEvent::kMouseClickRelease_Type,
                  x, y);

    ev.setData(0, button);
    ev.m_Modifiers = MouseModifiers(nctx);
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
        dcEv.m_Modifiers = ev.m_Modifiers;
        nctx->getInputHandler()->pushEvent(dcEv);
    }
    v8::Local<v8::Value> xv = v8::Integer::New(m_Cx, x);
    v8::Local<v8::Value> yv = v8::Integer::New(m_Cx, y);
    v8::Local<v8::Value> bv = v8::Integer::New(m_Cx, button);
    EVENT_PROP("x", xv);
    EVENT_PROP("y", yv);
    EVENT_PROP("clientX", xv);
    EVENT_PROP("clientY", yv);
    EVENT_PROP("which", bv);
    SetModifierProps(m_Cx, event, ev.m_Modifiers);

    v8::Local<v8::Value> truev = v8::True(m_Cx);

    if (cancelled) {
        EVENT_PROP("cancelled", truev);
    }

    if (flags & kMouse_Touch) {
        EVENT_PROP("touch", truev);
    }

    v8::Local<v8::Value> jevent[1];
    jevent[0] = JSUtils::ObjectOrNullValue(m_Cx, event);
    v8::Local<v8::Value> onclick;
    v8::Local<v8::Object> obj = m_Instance;
    if (JSUtils::GetProperty(m_Cx, obj, (state ? "_onmousedown" : "_onmouseup"),
                       &onclick)
        && onclick->IsObject()
        && JSUtils::IsCallable(onclick.As<v8::Object>())) {

        v8::Local<v8::Value> rval;
        JSUtils::CallFunctionValue(m_Cx, event, onclick, jevent, &rval);
    }
#undef EVENT_PROP
}

bool JSWindow::dragEvent(const char *name, int x, int y)
{
#define EVENT_PROP(name, val)                 \
    JSUtils::DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE)

    v8::Local<v8::Object> event = JSUtils::NewObject(m_Cx);
    v8::Local<v8::Value> xv = v8::Integer::New(m_Cx, x);
    v8::Local<v8::Value> yv = v8::Integer::New(m_Cx, y);
    EVENT_PROP("x", xv);
    EVENT_PROP("y", yv);
    EVENT_PROP("clientX", xv);
    EVENT_PROP("clientY", yv);

    if (m_DraggedFiles) {
        v8::Local<v8::Object> drag = m_DraggedFiles;
        EVENT_PROP("files", drag);
    }

    v8::Local<v8::Value> jevent[1];
    jevent[0] = JSUtils::ObjectOrNullValue(m_Cx, event);

    v8::Local<v8::Value> ondragevent;
    v8::Local<v8::Object> obj = m_Instance;
    if (JSUtils::GetProperty(m_Cx, obj, name, &ondragevent) && ondragevent->IsObject()
        && JSUtils::IsCallable(ondragevent.As<v8::Object>())) {
        v8::Local<v8::Value> rval;

        if (!JSUtils::CallFunctionValue(m_Cx, event, ondragevent, jevent, &rval)) {
            ndm_log(NDM_LOG_ERROR, "Window", "Failed to exec func");
            return false;
        }

        return rval->IsTrue();
    }

    return false;
#undef EVENT_PROP
}

bool JSWindow::dragBegin(int x, int y, const char *const *files, size_t nfiles)
{
#define EVENT_PROP(name, val)                 \
    JSUtils::DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE)

    if (m_Dragging) {
        return false;
    }
    m_Dragging = true; // Duh..

    m_DraggedFiles.set(m_Cx, JSUtils::NewArray(m_Cx, (int)nfiles));

    v8::Local<v8::Object> dragged = m_DraggedFiles;

    for (int i = 0; i < nfiles; i++) {
        v8::Local<v8::Value> val = JSFile::GenerateJSObject(m_Cx, files[i]);
        JSUtils::SetElement(m_Cx, dragged, i, val);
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

    m_DraggedFiles.reset();
    m_Dragging     = false;
}

void JSWindow::resized(int width, int height)
{
    Context::GetObject<Frontend::Context>(m_Cx)->sizeChanged(width, height);
}

void JSWindow::mouseMove(int x, int y, int xrel, int yrel)
{
#define EVENT_PROP(name, val)                 \
    JSUtils::DefineProperty(m_Cx, event, name, val, \
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE)

    Context *nctx = Context::GetObject<Frontend::Context>(m_Cx);


    InputEvent ev(InputEvent::kMouseMove_Type, x, y);

    ev.setData(0, xrel);
    ev.setData(1, yrel);
    ev.m_Modifiers = MouseModifiers(nctx);

    nctx->getInputHandler()->pushEvent(ev);

    v8::Local<v8::Object> event = JSUtils::NewObject(m_Cx);
    v8::Local<v8::Value> xv = v8::Integer::New(m_Cx, x);
    v8::Local<v8::Value> yv = v8::Integer::New(m_Cx, y);
    v8::Local<v8::Value> xrelv = v8::Integer::New(m_Cx, xrel);
    v8::Local<v8::Value> yrelv = v8::Integer::New(m_Cx, yrel);
    EVENT_PROP("x", xv);
    EVENT_PROP("y", yv);
    EVENT_PROP("xrel", xrelv);
    EVENT_PROP("yrel", yrelv);
    EVENT_PROP("clientX", xv);
    EVENT_PROP("clientY", yv);
    SetModifierProps(m_Cx, event, ev.m_Modifiers);

    v8::Local<v8::Value> jevent[1];
    jevent[0] = JSUtils::ObjectOrNullValue(m_Cx, event);

    v8::Local<v8::Value> onmove;
    v8::Local<v8::Object> obj = m_Instance;
    if (JSUtils::GetProperty(m_Cx, obj, "_onmousemove", &onmove) && onmove->IsObject()
        && JSUtils::IsCallable(onmove.As<v8::Object>())) {

        v8::Local<v8::Value> rval;
        JSUtils::CallFunctionValue(m_Cx, event, onmove, jevent, &rval);
    }
#undef EVENT_PROP
}


/* The pixels of a point : what a <canvas> of a standard application sizes its bitmap with */
bool JSWindow::JSGetter_devicePixelRatio(v8::Isolate *cx,
    JSRval vp)
{
    vp.setNumber(static_cast<double>(
        Interface::SystemInterface::GetInstance()->backingStorePixelRatio()));

    return true;
}

/*
    safeAreaInsets : what the system covers at the edges of the window (the status bar, the
    camera, the bar to go home), { top, right, bottom, left } in points. Zeros on a desktop.
*/
bool JSWindow::JSGetter_safeAreaInsets(v8::Isolate *cx, JSRval vp)
{
    const float *area = Context::GetObject<Frontend::Context>(cx)->getUI()->getSafeArea();
    v8::Local<v8::Object> obje = JSUtils::NewObject(cx);

    if (obje.IsEmpty()) {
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

/*
    keyboardRect : where the keyboard of the screen is (or goes, while it moves), { x, y, width, height }
    in the points of the window, all 0 when it isn't there. Zeros on a desktop.
*/
bool JSWindow::JSGetter_keyboardRect(v8::Isolate *cx, JSRval vp)
{
    const float *rect
        = Context::GetObject<Frontend::Context>(cx)->getUI()->getKeyboardRect();
    v8::Local<v8::Object> obje = JSUtils::NewObject(cx);

    if (obje.IsEmpty()) {
        return false;
    }

    JSObjectBuilder obj(cx, obje);

    obj.set("x", static_cast<double>(rect[0]));
    obj.set("y", static_cast<double>(rect[1]));
    obj.set("width", static_cast<double>(rect[2]));
    obj.set("height", static_cast<double>(rect[3]));

    vp.set(obj.jsval());

    return true;
}

/*
    cacheBudget : how many bytes nidium keeps to draw faster (textures, decoded pictures). Over it, what
    was used the longest ago is dropped. cacheUsage : what is kept now.
*/
bool JSWindow::JSGetter_cacheBudget(v8::Isolate *cx, JSRval vp)
{
    vp.setDouble(static_cast<double>(Graphics::SkiaContext::GetCacheBudget()));

    return true;
}

bool JSWindow::JSSetter_cacheBudget(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    double bytes;

    if (!JSUtils::ToNumber(cx, vp, &bytes)) {
        return false;
    }

    if (!(bytes > 0) || std::isinf(bytes)) {
        JSUtils::ReportError(cx, "cacheBudget is a number of bytes");
        return false;
    }

    Graphics::SkiaContext::SetCacheBudget(static_cast<size_t>(bytes));

    return true;
}

bool JSWindow::JSGetter_cacheUsage(v8::Isolate *cx, JSRval vp)
{
    vp.setDouble(static_cast<double>(Graphics::SkiaContext::GetCacheUsage()));

    return true;
}

/* colorScheme : "dark" when the system is (its appearance), "light" otherwise */
bool JSWindow::JSGetter_colorScheme(v8::Isolate *cx, JSRval vp)
{
    const bool dark = Context::GetObject<Frontend::Context>(cx)->getUI()->isDark();
    v8::Local<v8::String> str   = JSUtils::NewString(cx, dark ? "dark" : "light");

    if (str.IsEmpty()) {
        return false;
    }

    vp.setString(str);

    return true;
}

bool JSWindow::JSGetter_left(v8::Isolate *cx,
    JSRval vp)
{
    int x;
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();
    NUI->getWindowPosition(&x, NULL);

    vp.setInt32(x);

    return true;
}

bool JSWindow::JSSetter_left(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    int32_t dval;

    if (!JSUtils::ToInt32(cx, vp, &dval)) {
        return true;
    }

    NUI->setWindowPosition((int)dval, NIDIUM_WINDOWPOS_UNDEFINED_MASK);

    return true;
}

bool JSWindow::JSGetter_top(v8::Isolate *cx,
    JSRval vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    int y;
    NUI->getWindowPosition(NULL, &y);
    vp.setInt32(y);

    return true;
}

bool JSWindow::JSSetter_top(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    int32_t dval;

    if (!JSUtils::ToInt32(cx, vp, &dval)) {
        return true;
    }

    NUI->setWindowPosition(NIDIUM_WINDOWPOS_UNDEFINED_MASK, (int)dval);

    return true;
}

bool JSWindow::JSGetter_innerWidth(v8::Isolate *cx,
    JSRval vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    vp.setInt32(NUI->getWidth());

    return true;
}

bool JSWindow::JSSetter_innerWidth(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    int32_t dval;

    if (!JSUtils::ToInt32(cx, vp, &dval)) {
        return true;
    }

    dval = ape_max(dval, 1);

    Context::GetObject<Frontend::Context>(cx)
        ->setWindowSize((int)dval, NUI->getHeight());

    return true;
}

bool JSWindow::JSGetter_innerHeight(v8::Isolate *cx,
    JSRval vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    vp.setInt32(NUI->getHeight());

    return true;
}

bool JSWindow::JSSetter_innerHeight(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    int32_t dval;

    if (!JSUtils::ToInt32(cx, vp, &dval)) {
        return true;
    }

    dval = ape_max(dval, 1);

    Context::GetObject<Frontend::Context>(cx)
        ->setWindowSize((int)NUI->getWidth(), (int)dval);

    return true;
}

bool JSWindow::JSGetter_title(v8::Isolate *cx,
    JSRval vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    const char *title = NUI->getWindowTitle();
    v8::Local<v8::String> str = JSUtils::NewStringWithEncoding(
                                   m_Cx, title, strlen(title), "utf8");
    vp.setString(str);

    return true;
}

/*
    keyboardResize : what the window does while the keyboard of the screen comes or goes (a phone) :
    "animated" (its height follows the keyboard at each frame), "once" (it changes when the
    keyboard starts to move) or "none" (it doesn't : the keyboard is over it, keyboardRect says where)
*/
bool JSWindow::JSGetter_keyboardResize(v8::Isolate *cx, JSRval vp)
{
    UIInterface *ui = Context::GetObject<Frontend::Context>(cx)->getUI();
    const UIInterface::KeyboardResize resize = ui->getKeyboardResize();
    const char *mode = resize == UIInterface::kKeyboardResize_Once ? "once"
                       : resize == UIInterface::kKeyboardResize_None
                           ? "none"
                           : "animated";

    v8::Local<v8::String> str = JSUtils::NewString(cx, mode);

    if (str.IsEmpty()) {
        return false;
    }

    vp.setString(str);

    return true;
}

bool JSWindow::JSSetter_keyboardResize(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    UIInterface *ui = Context::GetObject<Frontend::Context>(cx)->getUI();
    v8::Local<v8::String> str = JSUtils::ToString(cx, vp);

    if (str.IsEmpty()) {
        return false;
    }

    JSAutoByteString mode(cx, str);

    if (mode.ptr() && strcmp(mode.ptr(), "once") == 0) {
        ui->setKeyboardResize(UIInterface::kKeyboardResize_Once);
    } else if (mode.ptr() && strcmp(mode.ptr(), "animated") == 0) {
        ui->setKeyboardResize(UIInterface::kKeyboardResize_Animated);
    } else if (mode.ptr() && strcmp(mode.ptr(), "none") == 0) {
        ui->setKeyboardResize(UIInterface::kKeyboardResize_None);
    }

    return true;
}

// {{{ The bars of the system (a phone)
/*
    statusBarText : the color of the text of the status bar, "dark" (for a light application),
    "light" (for a dark one) or "auto" (the one of the appearance of the system)
*/
bool JSWindow::JSGetter_statusBarText(v8::Isolate *cx, JSRval vp)
{
    const UIInterface::StatusBarText text
        = Context::GetObject<Frontend::Context>(cx)
              ->getUI()
              ->getSystemBars()
              .statusBarText;
    v8::Local<v8::String> str = JSUtils::NewString(
        cx, text == UIInterface::kStatusBarText_Dark    ? "dark"
            : text == UIInterface::kStatusBarText_Light ? "light"
                                                        : "auto");

    if (str.IsEmpty()) {
        return false;
    }

    vp.setString(str);

    return true;
}

bool JSWindow::JSSetter_statusBarText(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    UIInterface *ui = Context::GetObject<Frontend::Context>(cx)->getUI();
    v8::Local<v8::String> str = JSUtils::ToString(cx, vp);

    if (str.IsEmpty()) {
        return false;
    }

    JSAutoByteString text(cx, str);
    UIInterface::SystemBars bars = ui->getSystemBars();

    if (!text.ptr()) {
        return true;
    }

    if (strcmp(text.ptr(), "dark") == 0) {
        bars.statusBarText = UIInterface::kStatusBarText_Dark;
    } else if (strcmp(text.ptr(), "light") == 0) {
        bars.statusBarText = UIInterface::kStatusBarText_Light;
    } else if (strcmp(text.ptr(), "auto") == 0) {
        bars.statusBarText = UIInterface::kStatusBarText_Auto;
    } else {
        /* Ignored, as a value CSS doesn't know */
        return true;
    }

    ui->setSystemBars(bars);

    return true;
}

/*
    titleBarButtons : the buttons of a window without title bar (<titlebar>hidden</titlebar>). "none" : without
    them. Where nidium draws them (Windows) : "dark" or "light", the color of what they show; "auto", the one that
    is read over what is under them.
*/
static const char *const kTitleBarButtons[] = { "auto", "dark", "light", "none" };

bool JSWindow::JSGetter_titleBarButtons(v8::Isolate *cx, JSRval vp)
{
    const UIInterface::TitleBarButtons buttons
        = Context::GetObject<Frontend::Context>(cx)->getUI()->getTitleBarButtons();
    v8::Local<v8::String> str = JSUtils::NewString(cx, kTitleBarButtons[buttons]);

    if (str.IsEmpty()) {
        return false;
    }

    vp.setString(str);

    return true;
}

bool JSWindow::JSSetter_titleBarButtons(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    v8::Local<v8::String> str = JSUtils::ToString(cx, vp);

    if (str.IsEmpty()) {
        return false;
    }

    JSAutoByteString text(cx, str);

    /* What it doesn't know is ignored, as a value of CSS */
    for (int i = 0; text.ptr() && i < 4; i++) {
        if (strcmp(text.ptr(), kTitleBarButtons[i]) == 0) {
            Context::GetObject<Frontend::Context>(cx)->getUI()->setTitleBarButtons(
                static_cast<UIInterface::TitleBarButtons>(i));
        }
    }

    return true;
}

/* A flag of the bars : read, and given back to the platform once changed */
static bool SystemBarFlag(v8::Isolate *cx,
                          bool UIInterface::SystemBars::*flag,
                          v8::Local<v8::Value> *set,
                          JSRval *get)
{
    UIInterface *ui = Context::GetObject<Frontend::Context>(cx)->getUI();

    if (get) {
        get->setBoolean(ui->getSystemBars().*flag);
        return true;
    }

    UIInterface::SystemBars bars = ui->getSystemBars();

    bars.*flag = JSUtils::ToBoolean(cx, *set);
    ui->setSystemBars(bars);

    return true;
}

/* statusBarHidden : the status bar is hidden (what it covered is the application's : safeAreaInsets) */
bool JSWindow::JSGetter_statusBarHidden(v8::Isolate *cx, JSRval vp)
{
    return SystemBarFlag(cx, &UIInterface::SystemBars::statusBarHidden, nullptr,
                         &vp);
}

bool JSWindow::JSSetter_statusBarHidden(v8::Isolate *cx,
                                        v8::Local<v8::Value> vp)
{
    return SystemBarFlag(cx, &UIInterface::SystemBars::statusBarHidden, &vp,
                         nullptr);
}

/* homeIndicatorHidden : the bar to go home hides itself a moment after the screen was last touched */
bool JSWindow::JSGetter_homeIndicatorHidden(v8::Isolate *cx, JSRval vp)
{
    return SystemBarFlag(cx, &UIInterface::SystemBars::homeIndicatorHidden,
                         nullptr, &vp);
}

bool JSWindow::JSSetter_homeIndicatorHidden(v8::Isolate *cx,
                                            v8::Local<v8::Value> vp)
{
    return SystemBarFlag(cx, &UIInterface::SystemBars::homeIndicatorHidden, &vp,
                         nullptr);
}

/*
    edgeGesturesDeferred : a swipe from an edge of the screen goes to the application first, and to
    the system (home, notifications) only when it's done again (a game)
*/
bool JSWindow::JSGetter_edgeGesturesDeferred(v8::Isolate *cx, JSRval vp)
{
    return SystemBarFlag(cx, &UIInterface::SystemBars::edgeGesturesDeferred,
                         nullptr, &vp);
}

bool JSWindow::JSSetter_edgeGesturesDeferred(v8::Isolate *cx,
                                             v8::Local<v8::Value> vp)
{
    return SystemBarFlag(cx, &UIInterface::SystemBars::edgeGesturesDeferred,
                         &vp, nullptr);
}
// }}}

bool JSWindow::JSSetter_title(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(m_Cx)->getUI();

    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);

    if (vpStr.IsEmpty()) {
        return false;
    }

    JSAutoByteString title(cx, vpStr);
    NUI->setWindowTitle(title.ptr());

    return true;
}

/*
    What the wheel or the trackpad does, for tests (the system can't be asked to
    scroll): with the mouse at (x, y), a scroll of (dx, dy) points. |state| is
    0 for the start of a gesture, 1 while it moves (the default), 2 for its
    end; |flags| 1 for a gesture, 3 for its momentum, 0 for a notch of a wheel.
*/
void JSWindow::JS_scrollWheel(v8::Isolate *cx, double x, double y, double dx, double dy,
                              std::optional<int32_t> state, std::optional<int32_t> flags)
{
    Context::GetObject<Frontend::Context>(cx)->getUI()->scrollWheel(
        x, y, dx, dy, state.value_or(InputEvent::kScrollState_move), flags.value_or(0));
}

/* pinch(x, y, scale) : two fingers that open (more than 1) or close on the trackpad, for tests */
void JSWindow::JS_pinch(v8::Isolate *cx, double x, double y, double scale)
{
    Context::GetObject<Frontend::Context>(cx)->getUI()->pinch(x, y, scale);
}

/*
    mouse(phase, x, y, [button]) : the mouse, as the system gives it ("move", "down", "up"), for tests : it goes the way of a
    real one, to the canvas that is under it
*/
void JSWindow::JS_mouse(v8::Isolate *cx,
                        v8::Local<v8::String> phase,
                        double x,
                        double y,
                        std::optional<int32_t> button)
{
    JSAutoByteString name(cx, phase);
    const char *what = name.ptr() ? name.ptr() : "";
    Interface::UIInterface *ui
        = Context::GetObject<Frontend::Context>(cx)->getUI();

    if (strcmp(what, "down") == 0 || strcmp(what, "up") == 0) {
        ui->mouseButton(x, y, strcmp(what, "down") == 0, button.value_or(1), 1,
                        false);
    } else {
        ui->mouseMoved(x, y, x - m_MouseX, y - m_MouseY, false);
    }

    m_MouseX = x;
    m_MouseY = y;
}

/*
    touch(phase, id, x, y) : a finger of a touch screen, as the system gives one ("start", "move",
    "end", "cancel"), for tests : the application gets it, its mouse and what scrolls with it
*/
void JSWindow::JS_touch(v8::Isolate *cx, v8::Local<v8::String> phase, double id, double x, double y)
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
    Files let go over the window, as the system reports them, for tests : a drag of the file
    manager can't be made from a script, and only macOS follows a real one. |files| are their
    paths, (x, y) where the pointer is in the window. Answers whether the application took them,
    which is what the system is told.
*/
bool JSWindow::JS_dropFiles(v8::Isolate *cx,
                            v8::Local<v8::Object> files,
                            double x,
                            double y)
{
    std::vector<std::string> paths;
    uint32_t len = 0;
    bool isarray = false;

    if (!JSUtils::IsArrayObject(cx, files, &isarray) || !isarray) {
        JSUtils::ReportError(cx, "The files must be an array of paths");
        return false;
    }

    JSUtils::GetArrayLength(cx, files, &len);

    for (uint32_t i = 0; i < len; i++) {
        v8::Local<v8::Value> val;

        if (!JSUtils::GetElement(cx, files, i, &val)) {
            return false;
        }
        if (!val->IsString()) {
            JSUtils::ReportError(cx, "The files must be an array of paths");
            return false;
        }

        JSAutoByteString path(cx, val.As<v8::String>());

        if (!path.ptr()) {
            return false;
        }

        paths.push_back(path.ptr());
    }

    return Context::GetObject<Frontend::Context>(cx)->getUI()->filesDropped(
        paths, static_cast<int>(x), static_cast<int>(y));
}

/*
    Whether a press at this point of the window would move it : what the system is answered, as
    of the last frame (canvas.windowDrag, "app-region" in CSS). For tests : a press can't be made
    from a script.
*/
bool JSWindow::JS_dragsWindowAt(v8::Isolate *cx, double x, double y)
{
    return Context::GetObject<Frontend::Context>(cx)->isWindowDragAt(x, y);
}

/*
    The window takes these sizes (an array : a width, a height, a width...) one after the other,
    as it does when the user drags its edge : at each step the system tells the size and a frame
    is drawn from there, and nothing else runs between two steps (no timer, no frame of the
    display). For tests : an edge can't be dragged from a script, and setSize() goes another way.
*/
bool JSWindow::JS_resizeByUser(v8::Isolate *cx, v8::Local<v8::Object> sizes)
{
    uint32_t length = 0;
    std::vector<int> list;

    if (!JSUtils::GetArrayLength(cx, sizes, &length)) {
        return false;
    }

    for (uint32_t i = 0; i < length; i++) {
        v8::Local<v8::Value> value;
        int32_t size;

        if (!JSUtils::GetElement(cx, sizes, i, &value) || !JSUtils::ToInt32(cx, value, &size)) {
            return false;
        }

        list.push_back(size);
    }

    Context::GetObject<Frontend::Context>(cx)->getUI()->resizeByUser(std::move(list));

    return true;
}

bool JSWindow::JS_setSize(v8::Isolate *cx, JSCallArgs &args)
{
    double w, h;

    if (!ConvertArgs(cx, args, 2, &w, &h)) {
        return false;
    }

    Context::GetObject<Frontend::Context>(cx)->setWindowSize(w, h);

    return true;
}

/*
    haptic(kind, intensity) : the feedback of the system ("light", "medium", "heavy", "soft", "rigid" : an
    impact, of intensity 0 to 1 ; "success", "warning", "error" ; "selection"), or haptic([events]) : a pattern,
    each event { time, duration, intensity, sharpness } (seconds, and 0 to 1 ; a duration of 0 is a tap). True
    when it's played : false where there is no haptics (a desktop).
*/
bool JSWindow::JS_haptic(v8::Isolate *cx, JSCallArgs &args)
{
    UIInterface *ui = Context::GetObject<Frontend::Context>(cx)->getUI();
    v8::Local<v8::Context> context = cx->GetCurrentContext();

    if (args[0]->IsArray()) {
        v8::Local<v8::Array> list = args[0].As<v8::Array>();
        std::vector<UIInterface::HapticEvent> events;

        for (uint32_t i = 0; i < list->Length() && i < 4096; i++) {
            v8::Local<v8::Value> item;

            if (!list->Get(context, i).ToLocal(&item) || !item->IsObject()) {
                return JSUtils::ReportError(
                    cx, "haptic() : each event of a pattern is an object");
            }

            UIInterface::HapticEvent event;
            v8::Local<v8::Object> obj = item.As<v8::Object>();
            auto number               = [&](const char *name, double fallback) {
                v8::Local<v8::Value> value;
                double out = fallback;

                if (JSUtils::GetProperty(cx, obj, name, &value)
                    && value->IsNumber()) {
                    out = value.As<v8::Number>()->Value();
                }

                return std::isfinite(out) ? out : fallback;
            };

            event.time      = std::max(number("time", 0), 0.0);
            event.duration  = std::max(number("duration", 0), 0.0);
            event.intensity = static_cast<float>(
                std::min(std::max(number("intensity", 1), 0.0), 1.0));
            event.sharpness = static_cast<float>(
                std::min(std::max(number("sharpness", 0.5), 0.0), 1.0));
            events.push_back(event);
        }

        args.rval().setBoolean(!events.empty() && ui->hapticPattern(events));

        return true;
    }

    static const char *const kinds[]
        = { "light",   "medium",  "heavy", "soft",     "rigid",
            "success", "warning", "error", "selection" };
    v8::Local<v8::String> str = JSUtils::ToString(cx, args[0]);

    if (str.IsEmpty()) {
        return false;
    }

    JSAutoByteString kind(cx, str);
    double intensity = 1;

    if (args.length() > 1 && args[1]->IsNumber()) {
        intensity = args[1].As<v8::Number>()->Value();
    }

    for (size_t i = 0; kind.ptr() && i < sizeof(kinds) / sizeof(kinds[0]);
         i++) {
        if (strcmp(kind.ptr(), kinds[i]) == 0) {
            const float level = static_cast<float>(
                std::isfinite(intensity)
                    ? std::min(std::max(intensity, 0.0), 1.0)
                    : 1.0);

            args.rval().setBoolean(
                ui->haptic(static_cast<UIInterface::Haptic>(i), level));

            return true;
        }
    }

    return JSUtils::ReportError(cx,
                                "haptic() : \"%s\" isn't a feedback (light, "
                                "medium, heavy, soft, rigid, "
                                "success, warning, error, selection)",
                                kind.ptr() ? kind.ptr() : "");
}

bool JSWindow::JS_openURL(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> url;
    if (!ConvertArgs(cx, args, 1, &url)) {
        return false;
    }

    JSAutoByteString curl(cx, url);

    SystemInterface::GetInstance()->openURLInBrowser(curl.ptr());

    return true;
}

bool JSWindow::JS_exec(v8::Isolate *cx, JSCallArgs &args)
{

    v8::Local<v8::String> url;
    if (!ConvertArgs(cx, args, 1, &url)) {
        return false;
    }

    JSAutoByteString curl(cx, url);
    const char *ret = SystemInterface::GetInstance()->execute(curl.ptr());

    v8::Local<v8::String> retStr = JSUtils::NewString(cx, ret ? ret : "");
    args.rval().setString(retStr);

    return true;
}

bool JSWindow::JS_alert(v8::Isolate *cx, JSCallArgs &args)
{

    v8::Local<v8::String> msg;
    if (!ConvertArgs(cx, args, 1, &msg)) {
        return false;
    }

    JSAutoByteString cmsg(cx, msg);
    SystemInterface::GetInstance()->alert(cmsg.ptr());

    return true;
}

/*
    What the two open dialogs share : the window is asked, or nobody is there to answer it, and
    either way the callback is called at the next turn of the loop with the paths as File objects
*/
bool JSWindow::askToOpen(v8::Isolate *cx,
                         const std::vector<std::string> &types,
                         bool directories,
                         bool multiple,
                         v8::Local<v8::Value> callback)
{
    /* Here, not once the dialog is answered : nothing looks at what is thrown from there */
    if (!callback->IsFunction()) {
        JSUtils::ReportError(cx, "The callback must be a function");
        return false;
    }

    UIInterface::OpenFileOptions options;

    options.types       = types;
    options.directories = directories;
    options.multiple    = multiple;

    const DialogAnswer done
        = this->armDialog(true, callback.As<v8::Function>());

    /*
        Nobody is there to answer a dialog : the panels of macOS and of Windows hang off a
        window that is never on screen, and the one of GTK waits in gtk_dialog_run() until
        somebody closes it. A run that shows nothing (a test, a CI job) opened one on the
        desktop of whoever was there, and waited (2026-12-30). saveFileDialog() below asks the
        same question.
    */
    if (SystemInterface::HidesWindow()) {
        done({});
    } else {
        Context::GetObject<Frontend::Context>(cx)->getUI()->openFileDialog(
            options, done);
    }

    return true;
}

bool JSWindow::JS_openDirDialog(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Value> callback;
    if (!ConvertArgs(cx, args, 1, &callback)) {
        return false;
    }

    /* One directory : what the reference says it answers with, in an array of one */
    return this->askToOpen(cx, {}, true, false, callback);
}

static bool ReadSaveOptions(v8::Isolate *cx, v8::Local<v8::Value> value, UIInterface::SaveFileOptions *options)
{
    if (value->IsNullOrUndefined()) {
        return true;
    }
    if (!value->IsObject()) {
        JSUtils::ReportError(cx, "The options must be an object or null");
        return false;
    }

    v8::Local<v8::Object> obj = value.As<v8::Object>();
    v8::Local<v8::Value> types;

    const std::pair<const char *, std::string *> strings[]
        = { { "name", &options->name }, { "directory", &options->directory } };

    for (const auto &entry : strings) {
        v8::Local<v8::Value> str;

        if (!JSUtils::GetProperty(cx, obj, entry.first, &str)) {
            return false;
        }
        if (str->IsNullOrUndefined()) {
            continue;
        }
        if (!str->IsString()) {
            JSUtils::ReportError(cx, (std::string("options.") + entry.first + " must be a string").c_str());
            return false;
        }

        *entry.second = JSAutoByteString(cx, str.As<v8::String>()).ptr();
    }

    if (!JSUtils::GetProperty(cx, obj, "types", &types)) {
        return false;
    }
    if (types->IsNullOrUndefined()) {
        return true;
    }
    if (!types->IsArray()) {
        JSUtils::ReportError(cx, "options.types must be an array of extensions");
        return false;
    }

    for (uint32_t i = 0; i < types.As<v8::Array>()->Length(); i++) {
        v8::Local<v8::Value> type;

        if (!JSUtils::GetElement(cx, types.As<v8::Object>(), i, &type)) {
            return false;
        }

        std::string extension = type->IsString() ? JSAutoByteString(cx, type.As<v8::String>()).ptr() : "";

        /* ".sick" is accepted too */
        extension.erase(0, extension.find_first_not_of('.'));

        if (extension.empty()) {
            JSUtils::ReportError(cx, "options.types must be an array of extensions");
            return false;
        }

        options->types.push_back(extension);
    }

    return true;
}

/*
    At the next turn of the loop, on every system and for the three dialogs : a dialog can run
    a loop of its own (GTK, the dialogs of COM) or be a sheet that answers much later (macOS).
    Inside either there is no HandleScope and no turn of the loop to run the jobs of the
    promises, and a native that is still on the stack would see its own call end after the
    callback of JS ran. openFileDialog() answered from in there until 2026-12-31, which is also
    the difference of the platforms nobody had settled : Linux and Windows called back before
    they returned, macOS long after.
*/
int JSWindow::DialogDone(void *arg)
{
    std::unique_ptr<std::weak_ptr<Dialog>> ref(
        static_cast<std::weak_ptr<Dialog> *>(arg));
    std::shared_ptr<Dialog> dialog = ref->lock();

    if (!dialog) {
        /* The application ended, or was loaded again */
        return 0;
    }

    v8::Isolate *cx  = v8::Isolate::GetCurrent();
    JSWindow *window = JSWindow::GetObject(cx);
    v8::HandleScope scope(cx);
    v8::Local<v8::Function> cb = dialog->m_Cb;
    v8::Local<v8::Value> answer, rval;

    if (dialog->m_List) {
        v8::Local<v8::Object> files
            = JSUtils::NewArray(cx, static_cast<int>(dialog->m_Paths.size()));

        for (size_t i = 0; i < dialog->m_Paths.size(); i++) {
            JSUtils::SetElement(
                cx, files, static_cast<int>(i),
                JSFile::GenerateJSObject(cx, dialog->m_Paths[i].c_str()));
        }

        answer = files;
    } else if (dialog->m_Paths.empty()) {
        answer = v8::Null(cx);
    } else {
        answer = JSUtils::NewStringWithEncoding(
            cx, dialog->m_Paths[0].data(), dialog->m_Paths[0].size(), "utf8");
    }

    window->m_Dialogs.erase(
        std::find(window->m_Dialogs.begin(), window->m_Dialogs.end(), dialog));

    JSUtils::CallFunctionValue(cx, cx->GetCurrentContext()->Global(), cb,
                               JSCallValues(&answer, 1), &rval);

    return 0;
}

JSWindow::DialogAnswer JSWindow::armDialog(bool list,
                                           v8::Local<v8::Function> cb)
{
    std::shared_ptr<Dialog> dialog = std::make_shared<Dialog>();
    std::weak_ptr<Dialog> ref      = dialog;

    dialog->m_Cb   = cb;
    dialog->m_List = list;
    m_Dialogs.push_back(dialog);
    dialog.reset();

    return [ref](const std::vector<std::string> &paths) {
        std::shared_ptr<Dialog> dialog = ref.lock();

        if (!dialog) {
            return;
        }

        dialog->m_Paths = paths;

        APE_timer_create(NidiumJS::GetNet(), 0, DialogDone,
                         new std::weak_ptr<Dialog>(ref));
    };
}

bool JSWindow::JS_saveFileDialog(v8::Isolate *cx, v8::Local<v8::Value> options, v8::Local<v8::Value> callback)
{
    UIInterface::SaveFileOptions what;

    if (!ReadSaveOptions(cx, options, &what)) {
        return false;
    }
    if (!callback->IsFunction()) {
        JSUtils::ReportError(cx, "The callback must be a function");
        return false;
    }

    const DialogAnswer answered
        = this->armDialog(false, callback.As<v8::Function>());
    const auto done = [answered](const char *path) {
        answered(path ? std::vector<std::string>{ path }
                      : std::vector<std::string>());
    };

    if (SystemInterface::HidesWindow()) {
        /* Nobody is there to answer : askToOpen() above says what that is */
        done(nullptr);
    } else {
        Context::GetObject<Frontend::Context>(cx)->getUI()->saveFileDialog(what, done);
    }

    return true;
}

bool JSWindow::JS_openFileDialog(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Object> types;
    v8::Local<v8::Value> callback;
    if (!ConvertArgs(cx, args, 2, &types, &callback)) {
        return false;
    }

    bool isarray = false;

    /*
        Empty, never null : ConvertArgs() answers an empty handle for null and for undefined
        (JSArgs.h), and reading one is a dereference of nothing. window.openFileDialog(null, cb),
        which is how the reference asks for every type, ended the process here until 2026-12-30.
    */
    if (!types.IsEmpty()
        && (!JSUtils::IsArrayObject(cx, types, &isarray) || !isarray)) {
        JSUtils::ReportError(cx, "First parameter must be an array or null");
        return false;
    }

    std::vector<std::string> extensions;

    if (!types.IsEmpty()) {
        uint32_t len = 0;

        JSUtils::GetArrayLength(cx, types, &len);

        for (uint32_t i = 0; i < len; i++) {
            v8::Local<v8::Value> val;

            if (!NIDIUM_JS_QUIET(cx, JSUtils::GetElement(cx, types, i, &val))) {
                continue;
            }
            if (!val->IsString()) {
                continue;
            }

            JSAutoByteString chars(cx, JSUtils::ToString(cx, val));

            if (chars.ptr()) {
                extensions.push_back(chars.ptr());
            }
        }
    }

    /* More than one may be picked : what the reference says of it */
    return this->askToOpen(cx, extensions, false, true, callback);
}

bool JSWindow::JS_requestAnimationFrame(v8::Isolate *cx, JSCallArgs &args)
{
    if (!JSUtils::ReportIfNotFunction(cx, args[0])) {

        return false;
    }

    args.rval().setNumber(this->addFrameCallback(args[0]));

    return true;
}

bool JSWindow::JS_cancelAnimationFrame(v8::Isolate *cx, JSCallArgs &args)
{
    uint32_t id = 0;

    if (!JSUtils::ToUint32(cx, args[0], &id)) {
        return false;
    }

    this->cancelFrameCallback(id);

    return true;
}

bool JSWindow::JS_center(v8::Isolate *cx, JSCallArgs &args)
{
    Context::GetObject<Frontend::Context>(cx)->getUI()->centerWindow();

    return true;
}

bool JSWindow::JS_setPosition(v8::Isolate *cx, JSCallArgs &args)
{
    int x = (args[0]->IsUndefined() || args[0]->IsNull())
                ? NIDIUM_WINDOWPOS_UNDEFINED_MASK
                : args[0].As<v8::Int32>()->Value();

    int y = (args[1]->IsUndefined() || args[1]->IsNull())
                ? NIDIUM_WINDOWPOS_UNDEFINED_MASK
                : args[1].As<v8::Int32>()->Value();

    Context::GetObject<Frontend::Context>(cx)->getUI()->setWindowPosition(x, y);

    return true;
}

bool JSWindow::JS_notify(v8::Isolate *cx, JSCallArgs &args)
{
    bool sound = false;

    v8::Local<v8::String> title;
    v8::Local<v8::String> body;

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

bool JSWindow::JS_quit(v8::Isolate *cx, JSCallArgs &args)
{
    ape_global *ape
        = static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx));
    UIInterface *NUI = Context::GetObject<Frontend::Context>(cx)->getUI();

    // The JS context is destroyed by quit(), it can't be done while it's executing
    // this function
    timer_dispatch_async(nidium_window_quit, NUI);

    return true;
}

bool JSWindow::JS_close(v8::Isolate *cx, JSCallArgs &args)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(cx)->getUI();

    NUI->hideWindow();

    return true;
}

bool JSWindow::JS_open(v8::Isolate *cx, JSCallArgs &args)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(cx)->getUI();

    NUI->showWindow();

    return true;
}

bool JSWindow::JS_setSystemTray(v8::Isolate *cx, JSCallArgs &args)
{
    UIInterface *NUI = Context::GetObject<Frontend::Context>(cx)->getUI();
    v8::Local<v8::Object> jobj = args[0].As<v8::Object>();
    if (jobj.IsEmpty()) {
        NUI->disableSysTray();
        return true;
    }

    NIDIUM_JS_INIT_OPT();

    SystemMenu &menu = NUI->getSystemMenu();
    menu.deleteItems();

    NIDIUM_JS_GET_OPT_TYPE(jobj, "icon", Object)
    {
        v8::Local<v8::Object> jsimg = JSUtils::ToObjectOrNull(__curopt);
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
        v8::Local<v8::Object> arr = JSUtils::ToObjectOrNull(__curopt);
        bool isarray;
        if (JSUtils::IsArrayObject(cx, arr, &isarray) && isarray) {
            uint32_t len;
            JSUtils::GetArrayLength(cx, arr, &len);

            /*
                The list is a FIFO
                Walk in inverse order to keep the same Array definition order
            */
            for (int i = len - 1; i >= 0; i--) {
                v8::Local<v8::Value> val;
                if (!NIDIUM_JS_QUIET(cx, JSUtils::GetElement(cx, arr, i, &val))) {
                    continue;
                }
                if (val->IsObject()) {
                    v8::Local<v8::Object> valObj = val.As<v8::Object>();
                    SystemMenuItem *menuItem = new SystemMenuItem();
                    NIDIUM_JS_GET_OPT_TYPE(valObj, "title", String)
                    {

                        JSAutoByteString ctitle;
                        v8::Local<v8::String> str = __curopt.As<v8::String>();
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
                        v8::Local<v8::String> str = __curopt.As<v8::String>();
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
void JSWindow::JS_setTextInputArea(v8::Isolate *cx, double x, double y, double width, double height)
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
bool JSWindow::JS_startTextInput(v8::Isolate *cx, JSCallArgs &args)
{
    Interface::TextInputOptions options;

    if (args.length() > 0 && args[0]->IsObject()) {
        v8::Local<v8::Object> obj = args[0].As<v8::Object>();
        v8::Local<v8::Value> val;

        auto string = [&](const char *name, std::string *out) -> bool {
            if (!JSUtils::GetProperty(cx, obj, name, &val)) {
                return false;
            }

            if (val->IsString()) {
                v8::Local<v8::String> str = val.As<v8::String>();
                JSAutoByteString bytes(cx, str);

                if (bytes.ptr()) {
                    *out = bytes.ptr();
                }
            }

            return true;
        };
        auto boolean = [&](const char *name, bool *out) -> bool {
            if (!JSUtils::GetProperty(cx, obj, name, &val)) {
                return false;
            }

            if (val->IsBoolean()) {
                *out = val->IsTrue();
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

void JSWindow::JS_stopTextInput(v8::Isolate *cx)
{
    Context::GetObject<Frontend::Context>(cx)->getUI()->stopTextInput();
}

/*
    setTextInputLayout(canvas, paragraph, x, y, caretColor) : where the text of the field that has the focus is
    drawn, |paragraph| at |x|, |y| in |canvas| (null : not known). Returns true when the system draws
    the caret and the selection (iOS), with its handles : the field doesn't.
*/
bool JSWindow::JS_setTextInputLayout(v8::Isolate *cx,
                                     JSCanvas *canvas,
                                     JSParagraph *paragraph,
                                     double x,
                                     double y,
                                     v8::Local<v8::Value> caretColor)
{
    UIInterface *ui = Context::GetObject<Frontend::Context>(cx)->getUI();
    /* 0xRRGGBBAA, or the one of the system */
    int64_t caret = -1;

    if (caretColor->IsString()) {
        JSAutoByteString color(cx, caretColor.As<v8::String>());
        const uint32_t argb = color.ptr() ? Graphics::SkiaContext::ParseColor(color.ptr()) : 0;

        caret = static_cast<int64_t>((argb << 8) | (argb >> 24));
    }

    if (!canvas || !paragraph) {
        return ui->setTextInputLayout(0, nullptr, 0, 0, caret);
    }

    return ui->setTextInputLayout(canvas->getHandler()->getIdentifier(),
                                  paragraph->paragraph(), static_cast<float>(x),
                                  static_cast<float>(y), caret);
}

/*
    setTextInputState(text, selectionStart, selectionEnd) : the field that has the focus, as it is
    now (UTF-16 offsets). The system keeps a copy of it where it edits it itself (iOS).
*/
void JSWindow::JS_setTextInputState(v8::Isolate *cx,
                                    v8::Local<v8::String> text,
                                    double start,
                                    double end)
{
    JSAutoByteString bytes(cx, text);

    Context::GetObject<Frontend::Context>(cx)->getUI()->setTextInputState(
        bytes.ptr() ? bytes.ptr() : "", static_cast<int>(start),
        static_cast<int>(end));
}

/* minimize(), maximize(), restore() : what the buttons of the window do */
void JSWindow::JS_minimize(v8::Isolate *cx)
{
    Context::GetObject<Frontend::Context>(cx)->getUI()->minimizeWindow();
}

void JSWindow::JS_maximize(v8::Isolate *cx)
{
    Context::GetObject<Frontend::Context>(cx)->getUI()->maximizeWindow();
}

void JSWindow::JS_restore(v8::Isolate *cx)
{
    Context::GetObject<Frontend::Context>(cx)->getUI()->restoreWindow();
}

bool JSWindow::JS_isMaximized(v8::Isolate *cx)
{
    return Context::GetObject<Frontend::Context>(cx)->getUI()->isWindowMaximized();
}

/*
    setFullscreen(on) : the window alone on its display, or back to what it was. Its size
    changes as when the user resizes it, a moment later (the system does it).
*/
bool JSWindow::JS_setFullscreen(v8::Isolate *cx, JSCallArgs &args)
{
    Context::GetObject<Frontend::Context>(cx)->getUI()->setWindowFullscreen(JSUtils::ToBoolean(cx, args[0]));

    return true;
}

bool JSWindow::JS_isFullscreen(v8::Isolate *cx, JSCallArgs &args)
{
    args.rval().setBoolean(Context::GetObject<Frontend::Context>(cx)->getUI()->isWindowFullscreen());

    return true;
}

bool JSWindow::JS_setFrame(v8::Isolate *cx, JSCallArgs &args)
{
    int32_t x = 0, y = 0;
    int32_t w, h;

    if (args[0]->IsString()) {
        v8::Local<v8::String> xstr = args[0].As<v8::String>();
        JSAutoByteString cxstr(cx, xstr);

        if (strcmp(cxstr.ptr(), "center") == 0) {
            x = NIDIUM_WINDOWPOS_CENTER_MASK;
        } else if (!JSUtils::ToInt32(cx, args[0], &x)) {
            x = 0;
        }

    } else if (args[0]->IsNumber()) {
        JSUtils::ToInt32(cx, args[0], &x);
    } else {
        JSUtils::ReportError(cx, "setFrame() invalid position");

        return false;
    }
    if (args[1]->IsString()) {
        v8::Local<v8::String> ystr = args[1].As<v8::String>();
        JSAutoByteString cystr(cx, ystr);

        if (strcmp(cystr.ptr(), "center") == 0) {
            y = NIDIUM_WINDOWPOS_CENTER_MASK;
        } else if (!JSUtils::ToInt32(cx, args[1], &y)) {
            y = 0;
        }

    } else if (args[1]->IsNumber()) {
        JSUtils::ToInt32(cx, args[1], &y);
    } else {
        JSUtils::ReportError(cx, "setFrame() invalid position");

        return false;
    }
    if (JSUtils::ToInt32(cx, args[2], &w)) {
        w = ape_max(w, 1);
    } else {
        JSUtils::ReportError(cx, "setFrame() invalid width");

        return false;
    }

    if (JSUtils::ToInt32(cx, args[3], &h)) {
        h = ape_max(h, 1);

    } else {
        JSUtils::ReportError(cx, "setFrame() invalid height");

        return false;
    }


    Context::GetObject<Frontend::Context>(cx)
        ->setWindowFrame((int)x, (int)y, (int)w, (int)h);

    return true;
}

uint32_t JSWindow::addFrameCallback(v8::Local<v8::Value> cb)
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

    v8::Local<v8::Value> arg[1];
    /* The same clock as performance.now() */
    arg[0] = v8::Number::New(m_Cx, JSGlobal::TimeSinceOrigin(static_cast<uint64_t>(ts)));

    m_RunningFrameCallbacks = &frames;

    for (auto &frame : frames) {
        if (frame->m_Cancelled) {
            continue;
        }

        v8::Local<v8::Object> global = m_Cx->GetCurrentContext()->Global();
        v8::Local<v8::Value> cb = frame->m_Cb;
        v8::Local<v8::Value> rval;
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

    v8::Local<v8::Object> obj = m_Instance;
    v8::Local<v8::Value> hook;

    if (!obj.IsEmpty() && JSUtils::GetProperty(m_Cx, obj, "_onbeforelayout", &hook) && hook->IsObject()
        && JSUtils::IsCallable(hook.As<v8::Object>())) {
        v8::Local<v8::Value> rval;
        uint64_t before = JSAutoEntry::Count();

        if (JSUtils::CallFunctionValue(m_Cx, obj, hook, JSCallValues(), &rval)
            && rval->IsTrue()) {
            m_IdleEntries += JSAutoEntry::Count() - before;
        }
    }
}

/* True when the hook changed what was laid out : the layout is computed again */
bool JSWindow::callAfterLayout()
{
    NIDIUM_PROFILE_SCOPE("after the layout (its self time: the JS of the DOM)");

    v8::Local<v8::Object> obj = m_Instance;
    v8::Local<v8::Value> hook;

    if (!obj.IsEmpty() && JSUtils::GetProperty(m_Cx, obj, "_onafterlayout", &hook) && hook->IsObject()
        && JSUtils::IsCallable(hook.As<v8::Object>())) {
        v8::Local<v8::Value> rval;
        uint64_t before = JSAutoEntry::Count();

        if (!JSUtils::CallFunctionValue(m_Cx, obj, hook, JSCallValues(), &rval)) {
            return false;
        }

        if (rval->IsNull()) {
            m_IdleEntries += JSAutoEntry::Count() - before;
        }

        return JSUtils::ToBoolean(m_Cx, rval);
    }

    return false;
}

JSWindow *JSWindow::GetObject(v8::Isolate *cx)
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
        0
    };

    return &global_class;
}


JSPropertySpec *JSWindow::ListProperties()
{
    static JSPropertySpec props[]
        = { CLASSMAPPER_PROP_G(JSWindow, devicePixelRatio),
            CLASSMAPPER_PROP_G(JSWindow, safeAreaInsets),
            CLASSMAPPER_PROP_G(JSWindow, keyboardRect),
            CLASSMAPPER_PROP_G(JSWindow, colorScheme),
            CLASSMAPPER_PROP_G(JSWindow, cacheUsage),
            CLASSMAPPER_PROP_GS(JSWindow, cacheBudget),
            CLASSMAPPER_PROP_GS(JSWindow, top),
            CLASSMAPPER_PROP_GS(JSWindow, left),
            CLASSMAPPER_PROP_GS(JSWindow, innerWidth),
            CLASSMAPPER_PROP_GS_ALIAS(JSWindow, outerWidth, innerWidth),
            CLASSMAPPER_PROP_GS(JSWindow, innerHeight),
            CLASSMAPPER_PROP_GS(JSWindow, keyboardResize),
            CLASSMAPPER_PROP_GS(JSWindow, statusBarText),
            CLASSMAPPER_PROP_GS(JSWindow, titleBarButtons),
            CLASSMAPPER_PROP_GS(JSWindow, statusBarHidden),
            CLASSMAPPER_PROP_GS(JSWindow, homeIndicatorHidden),
            CLASSMAPPER_PROP_GS(JSWindow, edgeGesturesDeferred),
            CLASSMAPPER_PROP_GS_ALIAS(JSWindow, outerHeight, innerHeight),
            CLASSMAPPER_PROP_GS(JSWindow, title),
            JS_PS_END };

    return props;
}

JSFunctionSpec *JSWindow::ListMethods()
{
    static JSFunctionSpec funcs[]
        = { CLASSMAPPER_FN(JSWindow, requestAnimationFrame, 1),
            CLASSMAPPER_FN(JSWindow, cancelAnimationFrame, 1),
            CLASSMAPPER_FN(JSWindow, openFileDialog, 2),
            CLASSMAPPER_FN_TYPED(JSWindow, saveFileDialog),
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
            CLASSMAPPER_FN(JSWindow, haptic, 1),
            CLASSMAPPER_FN_TYPED(JSWindow, setTextInputArea),
            CLASSMAPPER_FN(JSWindow, startTextInput, 0),
            CLASSMAPPER_FN_TYPED(JSWindow, stopTextInput),
            CLASSMAPPER_FN_TYPED(JSWindow, setTextInputState),
            CLASSMAPPER_FN_TYPED(JSWindow, setTextInputLayout),
            CLASSMAPPER_FN_TYPED(JSWindow, mouse),
            CLASSMAPPER_FN_TYPED(JSWindow, touch),
            CLASSMAPPER_FN_TYPED(JSWindow, scrollWheel),
            CLASSMAPPER_FN_TYPED(JSWindow, pinch),
            CLASSMAPPER_FN_TYPED(JSWindow, dragsWindowAt),
            CLASSMAPPER_FN_TYPED(JSWindow, dropFiles),
            CLASSMAPPER_FN_TYPED(JSWindow, minimize),
            CLASSMAPPER_FN_TYPED(JSWindow, maximize),
            CLASSMAPPER_FN_TYPED(JSWindow, restore),
            CLASSMAPPER_FN_TYPED(JSWindow, isMaximized),
            CLASSMAPPER_FN_TYPED(JSWindow, resizeByUser),
            CLASSMAPPER_FN(JSWindow, exec, 1),
            CLASSMAPPER_FN(JSWindow, alert, 1),
            JS_FS_END };

    return funcs;
}

JSWindow *JSWindow::RegisterObject(v8::Isolate *cx,
                                   int width,
                                   int height,
                                   v8::Local<v8::Object> docObj)
{
    v8::Local<v8::Object> globalObj = cx->GetCurrentContext()->Global();
    v8::Local<v8::Object> windowObj = globalObj;

    JSWindow *jwin = new JSWindow(NidiumJS::GetObject(cx));

    JSWindow::AssociateObject(cx, jwin, globalObj, true);
    jwin->setUniqueInstance();

    /* Its listeners are traced with its cell, which is a root : nothing wraps it */

    // Set the __nidium__ properties
    v8::Local<v8::Object> nidiumObj = JSUtils::NewObject(cx);

    v8::Local<v8::Value> val;

    v8::Local<v8::String> jVersion = JSUtils::NewString(cx, NIDIUM_VERSION_STR);
    JSUtils::DefineProperty(cx, nidiumObj, "version", jVersion,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);

    v8::Local<v8::String> jBuild = JSUtils::NewString(cx, NIDIUM_BUILD);
    JSUtils::DefineProperty(cx, nidiumObj, "build", jBuild,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);

    v8::Local<v8::String> jRevision = JSUtils::NewString(cx, NIDIUM_BUILD);
    JSUtils::DefineProperty(cx, nidiumObj, "revision", jRevision,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);

    /* What navigator.language says */
    v8::Local<v8::String> jLanguage
        = JSUtils::NewString(cx, Core::System::GetLanguage().c_str());
    JSUtils::DefineProperty(cx, nidiumObj, "language", jLanguage,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);

    /*
        __nidium__.profile : what JS times goes in the table of NIDIUM_NATIVE_PROFILE, as
        scopes that are opened and closed (Binding/NativeProfile.h)
    */
    v8::Local<v8::Object> profileObj = JSUtils::NewObject(cx);
    v8::Local<v8::Value> profileVal = profileObj;

    JSUtils::DefineProperty(cx, profileObj, "enabled", NativeProfile::s_Enabled,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
    JSUtils::DefineFunction(cx, profileObj, "begin", [](const v8::FunctionCallbackInfo<v8::Value> &info) {
        v8::Isolate *cx = info.GetIsolate();
        JSCallArgs args(info);

        if (NativeProfile::s_Enabled && args.get(0)->IsString()) {
            v8::Local<v8::String> name = args[0].As<v8::String>();
            JSAutoByteString cname(cx, name);

            NativeProfile::Begin(cname.ptr());
        }

    }, 1);
    JSUtils::DefineFunction(cx, profileObj, "end", [](const v8::FunctionCallbackInfo<v8::Value> &info) {
        NativeProfile::End();
    }, 0);
    JSUtils::DefineProperty(cx, nidiumObj, "profile", profileVal,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);

    val = nidiumObj;
    JSUtils::SetProperty(cx, windowObj, "__nidium__", val);


    return jwin;
}
// }}}

} // namespace Binding
} // namespace Nidium
