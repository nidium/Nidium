/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsmacros_h__
#define binding_jsmacros_h__

#include "Binding/JSApi.h"

#define NidiumJSObj(cx) (Nidium::Binding::NidiumJS::GetObject(cx))

/*
    The options of an object given to a native :

        NIDIUM_JS_INIT_OPT();
        NIDIUM_JS_GET_OPT_TYPE(options, "port", Number) {
            port = __curopt.As<v8::Number>()->Value();
        }

    |type| is what follows "Is" in the methods of v8::Value.
*/
#define NIDIUM_JS_INIT_OPT() v8::Local<v8::Value> __curopt;

#define NIDIUM_JS_GET_OPT(obj, name)                                          \
    if (!obj.IsEmpty()                                                        \
        && Nidium::Binding::JSUtils::GetProperty(cx, obj, name, &__curopt)    \
        && !__curopt->IsNullOrUndefined())

#define NIDIUM_JS_GET_OPT_TYPE(obj, name, type)                               \
    if (!obj.IsEmpty()                                                        \
        && Nidium::Binding::JSUtils::GetProperty(cx, obj, name, &__curopt)    \
        && !__curopt->IsNullOrUndefined()                                     \
        && __curopt->Is##type())

#define JSOBJ_CALLFUNCNAME(where, name, argv)                                 \
    {                                                                         \
        v8::Local<v8::Value> _oncallback;                                     \
        if (Nidium::Binding::JSUtils::GetProperty(cx, where, name,            \
                                                  &_oncallback)               \
            && _oncallback->IsFunction()) {                                   \
            Nidium::Binding::JSUtils::CallFunctionValue(cx, where,            \
                                                        _oncallback, argv,    \
                                                        nullptr);             \
        }                                                                     \
    }

#define JSOBJ_CALLFUNCNAME_RVAL(where, name, argv, rval)                      \
    v8::Local<v8::Value> rval;                                                \
    {                                                                         \
        v8::Local<v8::Value> _oncallback;                                     \
        if (Nidium::Binding::JSUtils::GetProperty(cx, where, name,            \
                                                  &_oncallback)               \
            && _oncallback->IsFunction()) {                                   \
            Nidium::Binding::JSUtils::CallFunctionValue(cx, where,            \
                                                        _oncallback, argv,    \
                                                        &rval);               \
        }                                                                     \
    }

#define NIDIUM_JSOBJ_SET_PROP_FLAGS(where, name, val, flags)                  \
    Nidium::Binding::JSUtils::DefineProperty(                                 \
        m_Cx, where, reinterpret_cast<const char *>(name), val, flags)

#define NIDIUM_JSOBJ_SET_PROP(where, name, val)                               \
    NIDIUM_JSOBJ_SET_PROP_FLAGS(where, name, val,                             \
                                Nidium::Binding::JSPROP_PERMANENT             \
                                    | Nidium::Binding::JSPROP_READONLY        \
                                    | Nidium::Binding::JSPROP_ENUMERATE)

#define NIDIUM_JSOBJ_SET_PROP_CSTR(where, name, val)                          \
    NIDIUM_JSOBJ_SET_PROP(where, name,                                        \
                          Nidium::Binding::JSUtils::NewString(m_Cx, val))

#define NIDIUM_JSOBJ_SET_PROP_STR(where, name, val) \
    NIDIUM_JSOBJ_SET_PROP(where, name, val)

#define NIDIUM_JSOBJ_SET_PROP_INT(where, name, val) \
    NIDIUM_JSOBJ_SET_PROP(where, name, val)

#define NIDIUM_JSOBJ_SET_PROP_FLOAT(where, name, val) \
    NIDIUM_JSOBJ_SET_PROP(where, name, (double)val)

#define NIDIUM_JSOBJ_SET_PROP_DOUBLE(where, name, val) \
    NIDIUM_JSOBJ_SET_PROP(where, name, val)

#endif
