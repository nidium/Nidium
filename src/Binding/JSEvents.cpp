/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSEvents.h"

#include "Binding/JSMacros.h"

namespace Nidium {
namespace Binding {


v8::Local<v8::Object> JSEvents::CreateEventObject(v8::Isolate *cx)
{
    return JSEvent::CreateObject(cx);
}

v8::Local<v8::Object>
JSEvents::CreateErrorEventObject(v8::Isolate *cx, int code, const char *err)
{
    v8::Isolate *m_Cx         = cx;
    v8::Local<v8::Object> ret = JSEvent::CreateObject(cx);

    NIDIUM_JSOBJ_SET_PROP_INT(ret, "errorCode", code);
    NIDIUM_JSOBJ_SET_PROP_CSTR(ret, "error", err);

    return ret;
}

bool JSEvent::JS_stopPropagation(v8::Isolate *cx, JSCallArgs &args)
{
    return JSUtils::SetProperty(cx, m_Instance.get(cx), "cancelBubble",
                                v8::True(cx));
}

bool JSEvent::JS_preventDefault(v8::Isolate *cx, JSCallArgs &args)
{
    return JSUtils::SetProperty(cx, m_Instance.get(cx), "defaultPrevented",
                                v8::True(cx));
}

bool JSEvent::JS_forcePropagation(v8::Isolate *cx, JSCallArgs &args)
{
    return true;
}


void JSEvent::RegisterObject(v8::Isolate *cx)
{
    JSEvent::ExposeClass(cx, "JSEvent");
}

JSFunctionSpec *JSEvent::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSEvent, stopPropagation, 0),
        CLASSMAPPER_FN(JSEvent, forcePropagation, 0),
        CLASSMAPPER_FN(JSEvent, preventDefault, 0),
        JS_FS_END
    };

    return funcs;
}

} // namespace Binding
} // namespace Nidium
