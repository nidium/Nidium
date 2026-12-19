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

#include <cmath>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "Binding/JSApi.h"
#include "Binding/JSUtils.h"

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
/* The type of the elements of a typed array */
namespace Scalar {
enum Type {
    Int8,
    Uint8,
    Int16,
    Uint16,
    Int32,
    Uint32,
    Float32,
    Float64,
    Uint8Clamped,
    BigInt64,
    BigUint64,
    Float16,
    /* What isn't a typed array : a DataView, a buffer */
    MaxTypedArrayViewType
};

inline Type Of(v8::Local<v8::Value> v)
{
    if (v.IsEmpty() || !v->IsTypedArray()) {
        return MaxTypedArrayViewType;
    }

    if (v->IsUint8Array()) return Uint8;
    if (v->IsFloat32Array()) return Float32;
    if (v->IsUint16Array()) return Uint16;
    if (v->IsUint32Array()) return Uint32;
    if (v->IsInt32Array()) return Int32;
    if (v->IsUint8ClampedArray()) return Uint8Clamped;
    if (v->IsInt8Array()) return Int8;
    if (v->IsInt16Array()) return Int16;
    if (v->IsFloat64Array()) return Float64;
    if (v->IsFloat16Array()) return Float16;
    if (v->IsBigInt64Array()) return BigInt64;
    if (v->IsBigUint64Array()) return BigUint64;

    return MaxTypedArrayViewType;
}

inline size_t byteSize(Type type)
{
    switch (type) {
        case Int8:
        case Uint8:
        case Uint8Clamped:
            return 1;
        case Int16:
        case Uint16:
        case Float16:
            return 2;
        case Int32:
        case Uint32:
        case Float32:
            return 4;
        case Float64:
        case BigInt64:
        case BigUint64:
            return 8;
        default:
            return 1;
    }
}
} // namespace Scalar

inline bool Convert(v8::Isolate *cx, v8::Local<v8::Value> v, bool *out)
{
    *out = v->BooleanValue(cx);

    return true;
}

inline bool Convert(v8::Isolate *cx, v8::Local<v8::Value> v, int32_t *out)
{
    /* What most arguments are : no conversion, so nothing that can throw */
    if (v->IsInt32()) {
        *out = v.As<v8::Int32>()->Value();

        return true;
    }

    return JSUtils::ToInt32(cx, v, out);
}

inline bool Convert(v8::Isolate *cx, v8::Local<v8::Value> v, uint32_t *out)
{
    if (v->IsUint32()) {
        *out = v.As<v8::Uint32>()->Value();

        return true;
    }

    return JSUtils::ToUint32(cx, v, out);
}

inline bool Convert(v8::Isolate *cx, v8::Local<v8::Value> v, double *out)
{
    if (v->IsNumber()) {
        *out = v.As<v8::Number>()->Value();

        return true;
    }

    return JSUtils::ToNumber(cx, v, out);
}

inline bool Convert(v8::Isolate *cx, v8::Local<v8::Value> v, uint64_t *out)
{
    return JSUtils::ToUint64(cx, v, out);
}

inline bool Convert(v8::Isolate *cx, v8::Local<v8::Value> v, int64_t *out)
{
    return JSUtils::ToInt64(cx, v, out);
}

/* A DOMString of a sequence, as UTF-8 */
inline bool Convert(v8::Isolate *cx, v8::Local<v8::Value> v, std::string *out)
{
    v8::Local<v8::String> string = JSUtils::ToString(cx, v);

    if (string.IsEmpty()) {
        return false;
    }

    JSAutoByteString chars(cx, string);

    if (!chars.ptr()) {
        return false;
    }

    *out = chars.ptr();

    return true;
}

/* "unrestricted float" : any number, the closest float */
inline bool Convert(v8::Isolate *cx, v8::Local<v8::Value> v, float *out)
{
    double number;

    if (!Convert(cx, v, &number)) {
        return false;
    }

    *out = static_cast<float>(number);

    return true;
}

inline bool ToString(v8::Isolate *cx, v8::Local<v8::Value> v, v8::Local<v8::String> *out)
{
    if (v->IsString()) {
        *out = v.As<v8::String>();

        return true;
    }

    *out = JSUtils::ToString(cx, v);

    return !out->IsEmpty();
}

bool NotA(v8::Isolate *cx, const char *what, const char *expected);

/* An object of nidium of the class T, or null when |nullable| */
template <typename T>
bool ToObject(v8::Isolate *cx, v8::Local<v8::Value> v, T **out, bool nullable, const char *what, const char *interface)
{
    if (v->IsNullOrUndefined() && nullable) {
        *out = nullptr;

        return true;
    }

    if (v->IsObject() && (*out = T::GetInstance(v.As<v8::Object>(), cx)) != nullptr) {
        return true;
    }

    return NotA(cx, what, interface);
}

/* The items of anything that is iterated */
bool ToItems(v8::Isolate *cx, v8::Local<v8::Value> v, std::vector<v8::Local<v8::Value>> *items, const char *what);

template <typename T>
bool ToVector(v8::Isolate *cx, v8::Local<v8::Value> v, std::vector<T> *out, const char *what)
{
    std::vector<v8::Local<v8::Value>> items;

    if (!ToItems(cx, v, &items, what)) {
        return false;
    }

    out->resize(items.size());

    for (size_t i = 0; i < items.size(); i++) {
        if (!Convert(cx, items[i], &(*out)[i])) {
            return false;
        }
    }

    return true;
}

/* Something that has bytes : a view, an ArrayBuffer, a SharedArrayBuffer */
inline bool IsBuffer(v8::Local<v8::Value> v)
{
    return v->IsArrayBufferView() || v->IsArrayBuffer() || v->IsSharedArrayBuffer();
}

/*
    Float32List, Int32List, Uint32List : a typed array of that type, used
    where it is, or a sequence, which is copied. data() is valid until
    something can run JS (the script can detach or resize the buffer).
*/
template <typename T>
class List
{
public:
    explicit List(v8::Isolate *cx) {}

    bool from(v8::Isolate *cx, v8::Local<v8::Value> v, Scalar::Type type, const char *what)
    {
        if (Scalar::Of(v) == type) {
            m_Array = v.As<v8::TypedArray>();

            return true;
        }

        return ToVector(cx, v, &m_Values, what);
    }

    size_t length() const
    {
        return !m_Array.IsEmpty() ? m_Array->Length() : m_Values.size();
    }

    const T *data() const
    {
        if (!m_Array.IsEmpty()) {
            /*
                A small array (64 bytes at most : a vector, a matrix) is in
                the JS heap : it's read from a copy, V8 would have to make
                it a buffer out of the heap to give its address.
            */
            return reinterpret_cast<const T *>(m_Array->GetContents(std::span<uint8_t>(m_Small)).data());
        }

        return m_Values.data();
    }

private:
    v8::Local<v8::TypedArray> m_Array;
    std::vector<T> m_Values;
    alignas(8) mutable uint8_t m_Small[64];
};

/*
    An ArrayBufferView or a BufferSource (and null, when the IDL allows it).
    data() is valid until something can run JS.
*/
class Bytes
{
public:
    explicit Bytes(v8::Isolate *cx) {}

    /* |views| : only a view is taken (ArrayBufferView), not a buffer */
    bool from(v8::Isolate *cx, v8::Local<v8::Value> v, bool nullable, bool views, const char *what);

    bool isNull() const
    {
        return m_Object.IsEmpty();
    }

    uint8_t *data() const;
    size_t length() const;

    /* The type of its elements : MaxTypedArrayViewType for what isn't a typed array */
    Scalar::Type type() const
    {
        return Scalar::Of(m_Object);
    }

    size_t elementSize() const
    {
        return Scalar::byteSize(this->type());
    }

    v8::Local<v8::Object> object() const
    {
        return m_Object;
    }

private:
    v8::Local<v8::Object> m_Object;
};
// }}}

// {{{ Calls
/* The context of a version of WebGL a native was called on, null (and an exception) for anything else */
WebGLContext *ContextOf(v8::Isolate *cx, v8::Local<v8::Value> thisv, int version);
/* The same for a method of the object of an extension : the one of rank |extension| */
WebGLContext *ContextOfExtension(v8::Isolate *cx, v8::Local<v8::Value> thisv, int extension);
bool MissingArguments(v8::Isolate *cx, unsigned required, unsigned given);

/*
    NIDIUM_WEBGL_DEBUG=1 : each error of WebGL is written on the console when
    it's made, with the method that made it and what ANGLE says about it.
    OpenGL is then asked for its errors after each call, which is slow.
*/
extern const bool Debugging;
void DebugEnter(v8::Isolate *cx, const JSCallArgs &args, WebGLContext *context);
void DebugLeave(WebGLContext *context);

template <auto Method>
bool Call(v8::Isolate *cx, JSCallArgs &args, WebGLContext *self)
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
void NativeOf(const v8::FunctionCallbackInfo<v8::Value> &info)
{
    v8::Isolate *cx = info.GetIsolate();
    JSCallArgs args(info);
    WebGLContext *self = ContextOf(cx, args.thisv(), Version);

    if (self == nullptr) {
        return;
    }

    if (args.length() < MinArgs) {
        MissingArguments(cx, MinArgs, args.length());
        return;
    }

    Call<Method>(cx, args, self);
}

/* A method of WebGLRenderingContext */
template <auto Method, unsigned MinArgs>
void Native(const v8::FunctionCallbackInfo<v8::Value> &info)
{
    NativeOf<Method, MinArgs, 1>(info);
}

/* A method of WebGL2RenderingContext : the same natives for what the two have, on a context of WebGL 2 */
template <auto Method, unsigned MinArgs>
void Native2(const v8::FunctionCallbackInfo<v8::Value> &info)
{
    NativeOf<Method, MinArgs, 2>(info);
}

template <int Extension>
struct ExtensionNative {
    template <auto Method, unsigned MinArgs>
    static void Call(const v8::FunctionCallbackInfo<v8::Value> &info)
    {
        v8::Isolate *cx = info.GetIsolate();
        JSCallArgs args(info);
        WebGLContext *self = ContextOfExtension(cx, args.thisv(), Extension);

        if (self == nullptr) {
            return;
        }

        if (args.length() < MinArgs) {
            MissingArguments(cx, MinArgs, args.length());
            return;
        }

        WebGL::Call<Method>(cx, args, self);
    }
};
// }}}

} // namespace WebGL
} // namespace Binding
} // namespace Nidium

#endif
