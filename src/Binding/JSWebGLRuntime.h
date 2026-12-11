/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jswebglruntime_h__
#define binding_jswebglruntime_h__

/*
    What the natives of WebGL that tools/webgl/generate.py writes use : the
    conversions of Web IDL (the types of webgl.idl), and what calls them.
*/

#include <cstdint>
#include <string>
#include <vector>

#include "Binding/JSApi.h"
#include "Binding/JSUtils.h"

#include <js/Array.h>
#include <js/ArrayBuffer.h>
#include <js/ForOfIterator.h>
#include <js/SharedArrayBuffer.h>
#include <js/experimental/TypedData.h>

namespace Nidium {
namespace Binding {

class WebGLContext;

namespace WebGL {

// {{{ Tables
struct Constant {
    const char *name;
    /* A GLenum, but for one GLint64 of WebGL 2 that is -1 */
    double value;
};

/* An extension of the IDL, as rules.py has it */
struct ExtensionInfo {
    const char *name;
    /* 1 : WebGL 1, 2 : WebGL 2, 3 : both */
    int versions;
    /* What OpenGL must have (and what is enabled with it), ended by null */
    const char *gl[4];
    /* The same for a context of WebGL 2, where some of them are a part of OpenGL ES 3 */
    const char *gl2[4];
    /* What is enabled with it when OpenGL has it, ended by null */
    const char *also[4];
    const Constant *constants;
    const JSFunctionSpec *methods;
};
// }}}

// {{{ Values
inline bool Convert(JSContext *cx, JS::HandleValue v, bool *out)
{
    *out = JS::ToBoolean(v);

    return true;
}

inline bool Convert(JSContext *cx, JS::HandleValue v, int32_t *out)
{
    return JS::ToInt32(cx, v, out);
}

inline bool Convert(JSContext *cx, JS::HandleValue v, uint32_t *out)
{
    return JS::ToUint32(cx, v, out);
}

inline bool Convert(JSContext *cx, JS::HandleValue v, int64_t *out)
{
    return JS::ToInt64(cx, v, out);
}

inline bool Convert(JSContext *cx, JS::HandleValue v, uint64_t *out)
{
    return JS::ToUint64(cx, v, out);
}

inline bool Convert(JSContext *cx, JS::HandleValue v, double *out)
{
    return JS::ToNumber(cx, v, out);
}

/* A DOMString of a sequence, as UTF-8 */
inline bool Convert(JSContext *cx, JS::HandleValue v, std::string *out)
{
    JS::RootedString string(cx, JS::ToString(cx, v));

    if (!string) {
        return false;
    }

    JS::UniqueChars chars = JS_EncodeStringToUTF8(cx, string);

    if (!chars) {
        return false;
    }

    *out = chars.get();

    return true;
}

/* "unrestricted float" : any number, the closest float */
inline bool Convert(JSContext *cx, JS::HandleValue v, float *out)
{
    double number;

    if (!JS::ToNumber(cx, v, &number)) {
        return false;
    }

    *out = static_cast<float>(number);

    return true;
}

inline bool ToString(JSContext *cx, JS::HandleValue v, JS::MutableHandleString out)
{
    out.set(JS::ToString(cx, v));

    return out.get() != nullptr;
}

bool NotA(JSContext *cx, const char *what, const char *expected);

/* An object of nidium of the class T, or null when |nullable| */
template <typename T>
bool ToObject(JSContext *cx, JS::HandleValue v, T **out, bool nullable, const char *what, const char *interface)
{
    if (v.isNullOrUndefined() && nullable) {
        *out = nullptr;

        return true;
    }

    if (v.isObject() && (*out = T::GetInstance(&v.toObject())) != nullptr) {
        return true;
    }

    return NotA(cx, what, interface);
}

/* The items of anything that is iterated */
bool ToItems(JSContext *cx, JS::HandleValue v, JS::MutableHandleValueVector items, const char *what);

template <typename T>
bool ToVector(JSContext *cx, JS::HandleValue v, std::vector<T> *out, const char *what)
{
    JS::RootedValueVector items(cx);

    if (!ToItems(cx, v, &items, what)) {
        return false;
    }

    out->resize(items.length());

    for (size_t i = 0; i < items.length(); i++) {
        if (!Convert(cx, items[i], &(*out)[i])) {
            return false;
        }
    }

    return true;
}

/* Something that has bytes : a view, an ArrayBuffer, a SharedArrayBuffer */
inline bool IsBuffer(JS::HandleValue v)
{
    if (!v.isObject()) {
        return false;
    }

    JSObject *obj = &v.toObject();

    return JS_IsArrayBufferViewObject(obj) || JS::IsArrayBufferObject(obj) || JS::IsSharedArrayBufferObject(obj);
}

/*
    Float32List, Int32List, Uint32List : a typed array of that type, used
    where it is, or a sequence, which is copied. data() is valid until
    something can run JS (or collect).
*/
template <typename T>
class List
{
public:
    explicit List(JSContext *cx) : m_Array(cx) {}

    bool from(JSContext *cx, JS::HandleValue v, JS::Scalar::Type type, const char *what)
    {
        if (v.isObject()) {
            JSObject *obj = &v.toObject();

            if (JS_IsTypedArrayObject(obj) && JS_GetArrayBufferViewType(obj) == type) {
                m_Array = obj;

                return true;
            }
        }

        return ToVector(cx, v, &m_Values, what);
    }

    size_t length() const
    {
        return m_Array ? JS_GetTypedArrayLength(m_Array) : m_Values.size();
    }

    const T *data() const
    {
        if (m_Array) {
            JS::AutoCheckCannotGC nogc;
            bool shared;

            return static_cast<const T *>(JS_GetArrayBufferViewData(m_Array, &shared, nogc));
        }

        return m_Values.data();
    }

private:
    JS::RootedObject m_Array;
    std::vector<T> m_Values;
};

/*
    An ArrayBufferView or a BufferSource (and null, when the IDL allows it).
    data() is valid until something can run JS (or collect).
*/
class Bytes
{
public:
    explicit Bytes(JSContext *cx) : m_Object(cx) {}

    /* |views| : only a view is taken (ArrayBufferView), not a buffer */
    bool from(JSContext *cx, JS::HandleValue v, bool nullable, bool views, const char *what);

    bool isNull() const
    {
        return !m_Object;
    }

    uint8_t *data() const;
    size_t length() const;

    /* The type of its elements : MaxTypedArrayViewType for what isn't a typed array */
    JS::Scalar::Type type() const;
    size_t elementSize() const;

    JSObject *object() const
    {
        return m_Object;
    }

private:
    JS::RootedObject m_Object;
};
// }}}

// {{{ Calls
/* The context of a version of WebGL a native was called on, null (and an exception) for anything else */
WebGLContext *ContextOf(JSContext *cx, JS::HandleValue thisv, int version);
/* The same for a method of the object of an extension : the one of rank |extension| */
WebGLContext *ContextOfExtension(JSContext *cx, JS::HandleValue thisv, int extension);
bool MissingArguments(JSContext *cx, unsigned required, unsigned given);

/*
    NIDIUM_WEBGL_DEBUG=1 : each error of WebGL is written on the console when
    it's made, with the method that made it and what ANGLE says about it.
    OpenGL is then asked for its errors after each call, which is slow.
*/
extern const bool Debugging;
void DebugEnter(JSContext *cx, const JS::CallArgs &args, WebGLContext *context);
void DebugLeave(WebGLContext *context);

template <auto Method>
bool Call(JSContext *cx, JS::CallArgs &args, WebGLContext *self)
{
    if (!Debugging) {
        return (self->*Method)(cx, args);
    }

    DebugEnter(cx, args, self);

    bool ok = (self->*Method)(cx, args);

    DebugLeave(self);

    return ok;
}

template <auto Method, unsigned MinArgs, int Version>
bool NativeOf(JSContext *cx, unsigned argc, JS::Value *vp)
{
    JS::CallArgs args = JS::CallArgsFromVp(argc, vp);
    WebGLContext *self = ContextOf(cx, args.thisv(), Version);

    if (self == nullptr) {
        return false;
    }

    if (args.length() < MinArgs) {
        return MissingArguments(cx, MinArgs, args.length());
    }

    return Call<Method>(cx, args, self);
}

/* A method of WebGLRenderingContext */
template <auto Method, unsigned MinArgs>
bool Native(JSContext *cx, unsigned argc, JS::Value *vp)
{
    return NativeOf<Method, MinArgs, 1>(cx, argc, vp);
}

/* A method of WebGL2RenderingContext : the same natives for what the two have, on a context of WebGL 2 */
template <auto Method, unsigned MinArgs>
bool Native2(JSContext *cx, unsigned argc, JS::Value *vp)
{
    return NativeOf<Method, MinArgs, 2>(cx, argc, vp);
}

template <int Extension>
struct ExtensionNative {
    template <auto Method, unsigned MinArgs>
    static bool Call(JSContext *cx, unsigned argc, JS::Value *vp)
    {
        JS::CallArgs args = JS::CallArgsFromVp(argc, vp);
        WebGLContext *self = ContextOfExtension(cx, args.thisv(), Extension);

        if (self == nullptr) {
            return false;
        }

        if (args.length() < MinArgs) {
            return MissingArguments(cx, MinArgs, args.length());
        }

        return WebGL::Call<Method>(cx, args, self);
    }
};
// }}}

} // namespace WebGL
} // namespace Binding
} // namespace Nidium

#endif
