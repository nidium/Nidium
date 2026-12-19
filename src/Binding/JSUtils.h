/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsutils_h__
#define binding_jsutils_h__

#include <functional>
#include <mutex>
#include <span>
#include <cmath>
#include <vector>

#include "Binding/JSApi.h"

#include <type_traits>
#include "Binding/JSInstancePtr.h"

#include "Binding/JSMacros.h"
#include "Binding/JSArgs.h"

namespace Nidium {
namespace Binding {

struct NidiumConstDoubleSpec
{
    const char *name;
    double val;
};

/* What a property defined by JSUtils::DefineProperty() is */
enum JSPropertyFlags {
    JSPROP_ENUMERATE = 1 << 0,
    JSPROP_READONLY  = 1 << 1,
    JSPROP_PERMANENT = 1 << 2
};

/* The arguments of a call into JS : an array, a vector, or {} for none */
typedef std::span<v8::Local<v8::Value>> JSCallValues;

class JSUtils
{
public:
    /*
        The memory of |value|, a typed array of the kind of T (float : Float32Array, double :
        Float64Array, int32_t, uint32_t, int16_t, uint16_t, int8_t, uint8_t), and its length in
        elements ; null when it's something else (nothing is thrown). The pointer is valid until
        the array is detached or JS runs again. WithTypedArray() does it all.
    */
    /* Is |value| a typed array of the kind of T (see TypedArrayData()) */
    template<typename T>
    static bool IsTypedArrayOf(v8::Local<v8::Value> value)
    {
        if (value.IsEmpty()) {
            return false;
        }
        if constexpr (std::is_same_v<T, float>) {
            return value->IsFloat32Array();
        } else if constexpr (std::is_same_v<T, double>) {
            return value->IsFloat64Array();
        } else if constexpr (std::is_same_v<T, int32_t>) {
            return value->IsInt32Array();
        } else if constexpr (std::is_same_v<T, uint32_t>) {
            return value->IsUint32Array();
        } else if constexpr (std::is_same_v<T, int16_t>) {
            return value->IsInt16Array();
        } else if constexpr (std::is_same_v<T, uint16_t>) {
            return value->IsUint16Array();
        } else if constexpr (std::is_same_v<T, int8_t>) {
            return value->IsInt8Array();
        } else if constexpr (std::is_same_v<T, uint8_t>) {
            return value->IsUint8Array();
        }

        return false;
    }

    template<typename T>
    static T *TypedArrayData(v8::Local<v8::Value> value, size_t *length)
    {
        const bool kind = IsTypedArrayOf<T>(value);

        if (!kind) {
            *length = 0;
            return nullptr;
        }

        v8::Local<v8::TypedArray> array = value.As<v8::TypedArray>();
        /* Buffer() gives the array a store of its own (a small one is in the heap of JS until then) */
        uint8_t *bytes = static_cast<uint8_t *>(array->Buffer()->Data());

        *length = array->Length();

        return bytes ? reinterpret_cast<T *>(bytes + array->ByteOffset()) : nullptr;
    }

    /*
        Calls |use|(data, length) with the memory of |value|, a typed array of the kind of T, without
        a copy : how a native module gives one to C (docs/guide/native/native-modules.md). |use| may
        not call the engine. False, with an exception thrown after, when |value| isn't such an array.
        Give C the length too, always.
    */
    template<typename T, typename F>
    static bool WithTypedArray(v8::Isolate *cx, v8::Local<v8::Value> value, F &&use)
    {
        size_t length = 0;
        T *data       = TypedArrayData<T>(value, &length);

        if (!IsTypedArrayOf<T>(value)) {
            JSUtils::ReportError(cx, "Not a typed array of the kind expected (a %s)",
                                 std::is_same_v<T, float>    ? "Float32Array"
                                 : std::is_same_v<T, double> ? "Float64Array"
                                                             : "typed array");
            return false;
        }

        use(data, length);

        return true;
    }

    /*
        Define some read-only numbers. The list ends with a null name.
    */
    static bool DefineConstDoubles(v8::Isolate *cx,
                                   v8::Local<v8::Object> obj,
                                   const NidiumConstDoubleSpec *cds);

    // {{{ Slots
    /*
        The slots of an object whose class was exposed with
        NIDIUM_JSCLASS_HAS_SLOTS(n). An empty handle is undefined.
    */
    static v8::Local<v8::Value> GetSlot(v8::Local<v8::Object> obj, uint32_t slot)
    {
        return obj->GetInternalField(slot + 1).As<v8::Value>();
    }

    static void SetSlot(v8::Local<v8::Object> obj,
                        uint32_t slot,
                        v8::Local<v8::Value> val)
    {
        if (val.IsEmpty()) {
            val = v8::Undefined(v8::Isolate::GetCurrent());
        }

        obj->SetInternalField(slot + 1, val);
    }
    // }}}

    // {{{ Errors
    /*
        Throws an Error with this message, formatted as printf() does (UTF-8).
        Always returns false : what a native that failed returns.
    */
    static bool ReportError(v8::Isolate *cx, const char *format, ...)
        __attribute__((format(printf, 2, 3)));

    /*
        Throws a value, what every other function here that throws calls. When
        no JS is running that could catch it (C++ called from the loop), it's
        reported at once as an exception nobody caught. Always returns false.
    */
    static bool Throw(v8::Isolate *cx, v8::Local<v8::Value> exception);

    /*
        Gives an exception nobody caught to the application (the "_onuncaught"
        function of the global object, what fires the "error" event of a
        window), and writes it on the console if it isn't handled there.
        |message| is what V8 knows of where it was thrown, |promise| the promise
        that was rejected with it : both can be empty.
    */
    static void ReportUncaught(v8::Isolate *cx,
                               v8::Local<v8::Value> exception,
                               v8::Local<v8::Message> message,
                               v8::Local<v8::Object> promise
                               = v8::Local<v8::Object>());

    /* Throws a TypeError with this message (UTF-8). Always returns false */
    static bool ThrowTypeError(v8::Isolate *cx, const char *message);
    static bool ThrowRangeError(v8::Isolate *cx, const char *message);

    static bool ReportOutOfMemory(v8::Isolate *cx);

    /* Written on the console, nothing is thrown */
    static void ReportWarning(v8::Isolate *cx, const char *format, ...)
        __attribute__((format(printf, 2, 3)));

    /* An exception was thrown and goes up to the caller of the native */
    static bool IsExceptionPending(v8::Isolate *cx)
    {
        return cx->HasPendingException();
    }
    // }}}

    // {{{ Strings
    /*
        Create a string from text coming from the system or the network : paths,
        environment, ... It's decoded as UTF-8, or as latin1 if it isn't valid.
        Never empty : a string that is too long for V8 gives the empty string.
    */
    static v8::Local<v8::String>
    NewString(v8::Isolate *cx, const char *str, size_t len);
    static v8::Local<v8::String> NewString(v8::Isolate *cx, const char *str);

    /* One byte per character */
    static v8::Local<v8::String>
    NewStringLatin1(v8::Isolate *cx, const char *str, size_t len);

    static v8::Local<v8::String>
    NewStringUTF16(v8::Isolate *cx, const char16_t *str, size_t len);

    /* The name of a property or of a function : kept once by the engine */
    static v8::Local<v8::String> Name(v8::Isolate *cx, const char *name);

    /* "utf8" : decoded as UTF-8, invalid sequences replaced. Otherwise latin1 */
    static v8::Local<v8::String> NewStringWithEncoding(v8::Isolate *cx,
                                                       const char *buf,
                                                       size_t len,
                                                       const char *encoding);
    // }}}

    // {{{ Conversions : what JS does, so they can call JS and throw
    /* Empty when it threw */
    static v8::Local<v8::String>
    ToString(v8::Isolate *cx, v8::Local<v8::Value> val);
    static v8::Local<v8::Object>
    ToObject(v8::Isolate *cx, v8::Local<v8::Value> val);

    /* false when it threw */
    static bool ToNumber(v8::Isolate *cx, v8::Local<v8::Value> val, double *out);

    /*
        A promise and what settles it are one object for the engine : the
        one that is made is given to JS as it is.
    */
    static v8::Local<v8::Object> NewPromise(v8::Isolate *cx)
    {
        v8::Local<v8::Promise::Resolver> resolver;

        if (!v8::Promise::Resolver::New(cx->GetCurrentContext()).ToLocal(&resolver)) {
            return {};
        }

        return resolver;
    }

    static bool ResolvePromise(v8::Isolate *cx, v8::Local<v8::Object> promise, v8::Local<v8::Value> value)
    {
        return promise.As<v8::Promise::Resolver>()->Resolve(cx->GetCurrentContext(), value).FromMaybe(false);
    }

    static bool RejectPromise(v8::Isolate *cx, v8::Local<v8::Object> promise, v8::Local<v8::Value> value)
    {
        return promise.As<v8::Promise::Resolver>()->Reject(cx->GetCurrentContext(), value).FromMaybe(false);
    }

    /* "unsigned long long" and "long long" of Web IDL : the number, modulo 2^64 */
    static bool ToUint64(v8::Isolate *cx, v8::Local<v8::Value> val, uint64_t *out)
    {
        const double two64 = 18446744073709551616.0;
        double number;

        if (val->IsNumber()) {
            number = val.As<v8::Number>()->Value();
        } else if (!ToNumber(cx, val, &number)) {
            return false;
        }

        if (!std::isfinite(number)) {
            *out = 0;

            return true;
        }

        /* Between -2^64 and 2^64. Adding 2^64 to a small negative number would round to 2^64 */
        number = std::fmod(std::trunc(number), two64);

        *out = number < 0 ? 0 - static_cast<uint64_t>(-number) : static_cast<uint64_t>(number);

        return true;
    }

    static bool ToInt64(v8::Isolate *cx, v8::Local<v8::Value> val, int64_t *out)
    {
        uint64_t wrapped;

        if (!ToUint64(cx, val, &wrapped)) {
            return false;
        }

        *out = static_cast<int64_t>(wrapped);

        return true;
    }
    static bool ToInt32(v8::Isolate *cx, v8::Local<v8::Value> val, int32_t *out);
    static bool
    ToUint32(v8::Isolate *cx, v8::Local<v8::Value> val, uint32_t *out);
    static bool
    ToUint16(v8::Isolate *cx, v8::Local<v8::Value> val, uint16_t *out);

    static bool ToBoolean(v8::Isolate *cx, v8::Local<v8::Value> val)
    {
        return val->BooleanValue(cx);
    }

    /* The object a value is, or an empty handle : nothing is converted */
    static v8::Local<v8::Object> ToObjectOrNull(v8::Local<v8::Value> val)
    {
        return !val.IsEmpty() && val->IsObject() ? val.As<v8::Object>()
                                                 : v8::Local<v8::Object>();
    }

    /* The value an object is, null for an empty handle */
    static v8::Local<v8::Value>
    ObjectOrNullValue(v8::Isolate *cx, v8::Local<v8::Object> obj)
    {
        return obj.IsEmpty() ? v8::Null(cx).As<v8::Value>()
                             : obj.As<v8::Value>();
    }

    static bool IsCallable(v8::Local<v8::Value> val)
    {
        return !val.IsEmpty() && val->IsFunction();
    }
    // }}}

    // {{{ Properties : false when it threw (a getter, a proxy)
    static bool GetProperty(v8::Isolate *cx,
                            v8::Local<v8::Object> obj,
                            const char *name,
                            v8::Local<v8::Value> *out);
    static bool GetProperty(v8::Isolate *cx,
                            v8::Local<v8::Object> obj,
                            v8::Local<v8::Value> key,
                            v8::Local<v8::Value> *out);
    static bool SetProperty(v8::Isolate *cx,
                            v8::Local<v8::Object> obj,
                            const char *name,
                            v8::Local<v8::Value> val);
    static bool SetProperty(v8::Isolate *cx,
                            v8::Local<v8::Object> obj,
                            v8::Local<v8::Value> key,
                            v8::Local<v8::Value> val);
    static bool HasProperty(v8::Isolate *cx,
                            v8::Local<v8::Object> obj,
                            const char *name,
                            bool *found);
    static bool DeleteProperty(v8::Isolate *cx,
                               v8::Local<v8::Object> obj,
                               const char *name);

    static bool GetElement(v8::Isolate *cx,
                           v8::Local<v8::Object> obj,
                           uint32_t index,
                           v8::Local<v8::Value> *out);
    static bool SetElement(v8::Isolate *cx,
                           v8::Local<v8::Object> obj,
                           uint32_t index,
                           v8::Local<v8::Value> val);

    /* An own property, whatever the object had under this name */
    static bool DefineProperty(v8::Isolate *cx,
                               v8::Local<v8::Object> obj,
                               const char *name,
                               v8::Local<v8::Value> val,
                               unsigned flags = JSPROP_ENUMERATE);

    template <typename T>
    static bool DefineProperty(v8::Isolate *cx,
                               v8::Local<v8::Object> obj,
                               const char *name,
                               v8::Local<T> val,
                               unsigned flags = JSPROP_ENUMERATE)
    {
        return DefineProperty(cx, obj, name, ToValue(cx, val), flags);
    }

    static bool DefineProperty(v8::Isolate *cx,
                               v8::Local<v8::Object> obj,
                               const char *name,
                               double val,
                               unsigned flags = JSPROP_ENUMERATE)
    {
        return DefineProperty(cx, obj, name,
                              v8::Number::New(cx, val).As<v8::Value>(), flags);
    }

    static bool DefineProperty(v8::Isolate *cx,
                               v8::Local<v8::Object> obj,
                               const char *name,
                               int32_t val,
                               unsigned flags = JSPROP_ENUMERATE)
    {
        return DefineProperty(cx, obj, name,
                              v8::Integer::New(cx, val).As<v8::Value>(), flags);
    }

    static bool DefineProperty(v8::Isolate *cx,
                               v8::Local<v8::Object> obj,
                               const char *name,
                               uint32_t val,
                               unsigned flags = JSPROP_ENUMERATE)
    {
        return DefineProperty(
            cx, obj, name,
            v8::Integer::NewFromUnsigned(cx, val).As<v8::Value>(), flags);
    }

    static bool DefineProperty(v8::Isolate *cx,
                               v8::Local<v8::Object> obj,
                               const char *name,
                               bool val,
                               unsigned flags = JSPROP_ENUMERATE)
    {
        return DefineProperty(cx, obj, name,
                              v8::Boolean::New(cx, val).As<v8::Value>(), flags);
    }

    static bool DefineElement(v8::Isolate *cx,
                              v8::Local<v8::Object> obj,
                              uint32_t index,
                              v8::Local<v8::Value> val);

    /* A function of this object that calls |callback| */
    static bool DefineFunction(v8::Isolate *cx,
                               v8::Local<v8::Object> obj,
                               const char *name,
                               v8::FunctionCallback callback,
                               int nargs = 0);
    /*
        What for...of gives of a value, one call each. False with an exception
        when the value isn't iterable, when its iterator throws or when the
        function returns false (which then throws, or stops for its own reason)
    */
    static bool Iterate(v8::Isolate *cx,
                        v8::Local<v8::Value> iterable,
                        const std::function<bool(v8::Local<v8::Value>)> &each);

    /*
        The same values as a list, which the caller keeps (they are handles
        of its scope). |iterable| is false, with nothing thrown, for a value
        that has no iterator.
    */
    static bool Items(v8::Isolate *cx,
                      v8::Local<v8::Value> value,
                      std::vector<v8::Local<v8::Value>> *out,
                      bool *iterable);

    /* As the functions of SpiderMonkey with these names : what natives ask of a list */
    static bool IsArrayObject(v8::Isolate *cx, v8::Local<v8::Value> value, bool *isArray)
    {
        *isArray = !value.IsEmpty() && value->IsArray();

        return true;
    }

    static bool GetArrayLength(v8::Isolate *cx, v8::Local<v8::Value> value, uint32_t *length)
    {
        if (value.IsEmpty() || !value->IsArray()) {
            return ThrowTypeError(cx, "The value is not an array");
        }

        *length = value.As<v8::Array>()->Length();

        return true;
    }

    /* A typed array with the numbers of an array (new Int32Array(array)). Empty when one throws */
    template <typename T>
    static v8::Local<v8::Object> NewTypedArrayFrom(v8::Isolate *cx, v8::Local<v8::Value> list)
    {
        v8::EscapableHandleScope scope(cx);
        v8::Local<v8::Context> context = cx->GetCurrentContext();

        if (list.IsEmpty() || !list->IsArray()) {
            ThrowTypeError(cx, "The value is not an array");
            return {};
        }

        v8::Local<v8::Array> array = list.As<v8::Array>();
        uint32_t length            = array->Length();
        std::vector<double> numbers(length);

        /* Read first : a valueOf() can do anything, the bytes of a buffer included */
        for (uint32_t i = 0; i < length; i++) {
            v8::Local<v8::Value> item;

            if (!array->Get(context, i).ToLocal(&item)
                || !item->NumberValue(context).To(&numbers[i])) {
                return {};
            }
        }

        v8::Local<v8::Object> global = context->Global();
        v8::Local<v8::Value> ctor, result;
        v8::Local<v8::Value> argv[] = { v8::Number::New(cx, length) };
        const char *name = TypedArrayName(static_cast<T *>(nullptr));

        if (!global->Get(context, Name(cx, name)).ToLocal(&ctor) || !ctor->IsFunction()
            || !ctor.As<v8::Function>()->NewInstance(context, 1, argv).ToLocal(&result)) {
            return {};
        }

        v8::Local<T> typed = result.As<T>();

        for (uint32_t i = 0; i < length; i++) {
            if (typed->Set(context, i, v8::Number::New(cx, numbers[i])).IsNothing()) {
                return {};
            }
        }

        return scope.Escape(result.As<v8::Object>());
    }

    static const char *TypedArrayName(v8::Int32Array *) { return "Int32Array"; }
    static const char *TypedArrayName(v8::Float32Array *) { return "Float32Array"; }
    static const char *TypedArrayName(v8::Uint8Array *) { return "Uint8Array"; }
    static const char *TypedArrayName(v8::Uint16Array *) { return "Uint16Array"; }
    static const char *TypedArrayName(v8::Uint32Array *) { return "Uint32Array"; }
    static const char *TypedArrayName(v8::Float64Array *) { return "Float64Array"; }

    /* The functions of a list that JS_FS_END ends */
    static bool DefineFunctions(v8::Isolate *cx,
                                v8::Local<v8::Object> obj,
                                const JSFunctionSpec *functions)
    {
        for (; functions && functions->name; functions++) {
            if (!DefineFunction(cx, obj, functions->name, functions->call,
                                functions->nargs)) {
                return false;
            }
        }

        return true;
    }
    // }}}

    // {{{ Objects
    /* False, and nothing thrown, when |str| isn't JSON */
    static bool ParseJSON(v8::Isolate *cx,
                          v8::Local<v8::String> str,
                          v8::Local<v8::Value> *out);

    /* The names of the properties an object has of its own, that are enumerable */
    static bool OwnKeys(v8::Isolate *cx,
                        v8::Local<v8::Object> obj,
                        v8::Local<v8::Array> *out)
    {
        return obj->GetOwnPropertyNames(cx->GetCurrentContext()).ToLocal(out);
    }

    static v8::Local<v8::Object> NewObject(v8::Isolate *cx)
    {
        return v8::Object::New(cx);
    }

    /* An array of these values */
    static v8::Local<v8::Array> NewArray(v8::Isolate *cx, JSCallValues values)
    {
        return v8::Array::New(cx, values.data(), values.size());
    }

    /* The code units of a string */
    static std::u16string StringChars(v8::Isolate *cx, v8::Local<v8::String> str)
    {
        std::u16string chars(static_cast<size_t>(str->Length()), 0);

        if (!chars.empty()) {
            str->Write(cx, 0, static_cast<uint32_t>(chars.size()),
                         reinterpret_cast<uint16_t *>(chars.data()));
        }

        return chars;
    }

    static v8::Local<v8::Array> NewArray(v8::Isolate *cx, uint32_t length = 0)
    {
        return v8::Array::New(cx, static_cast<int>(length));
    }

    /* The bytes of the buffer of a view, which is shared or not */
    static uint8_t *BufferBytes(v8::Local<v8::ArrayBufferBase> buffer)
    {
        return static_cast<uint8_t *>(
            buffer->IsShared() ? buffer.As<v8::SharedArrayBuffer>()->Data()
                               : buffer.As<v8::ArrayBuffer>()->Data());
    }

    /*
        The bytes of an ArrayBuffer, a SharedArrayBuffer or a view of one (a
        typed array, a DataView) : false for anything else. They don't move,
        and last as long as the value does.
    */
    static bool GetBufferData(v8::Local<v8::Value> val, uint8_t **data,
                              size_t *len)
    {
        if (val.IsEmpty()) {
            return false;
        }

        if (val->IsArrayBufferView()) {
            v8::Local<v8::ArrayBufferView> view = val.As<v8::ArrayBufferView>();

            *data = BufferBytes(view->GetBuffer()) + view->ByteOffset();
            *len = view->ByteLength();

            return true;
        }

        if (val->IsArrayBuffer()) {
            *data = static_cast<uint8_t *>(val.As<v8::ArrayBuffer>()->Data());
            *len  = val.As<v8::ArrayBuffer>()->ByteLength();

            return true;
        }

        if (val->IsSharedArrayBuffer()) {
            *data = static_cast<uint8_t *>(
                val.As<v8::SharedArrayBuffer>()->Data());
            *len = val.As<v8::SharedArrayBuffer>()->ByteLength();

            return true;
        }

        return false;
    }

    /* The first byte of what a view shows of its buffer */
    static void *ViewData(v8::Local<v8::Value> val)
    {
        v8::Local<v8::ArrayBufferView> view = val.As<v8::ArrayBufferView>();

        return BufferBytes(view->GetBuffer()) + view->ByteOffset();
    }

    /* The bytes of an ArrayBuffer */
    static uint8_t *BufferData(v8::Local<v8::Value> val)
    {
        return static_cast<uint8_t *>(val.As<v8::ArrayBuffer>()->Data());
    }

    /*
        An ArrayBuffer of |len| bytes set to zero, for a size the application
        gives : empty when the memory can't be had (an exception is thrown),
        where v8::ArrayBuffer::New() ends the process
    */
    static v8::Local<v8::ArrayBuffer> NewArrayBuffer(v8::Isolate *cx,
                                                     size_t len);

    static v8::Local<v8::ArrayBuffer>
    NewArrayBufferWithCopiedContents(v8::Isolate *cx,
                                     size_t len,
                                     const void *data);
    // }}}

    // {{{ Calls
    /*
        Every call from C++ to JS must use one of these methods (or
        instantiate a JSAutoEntry), otherwise the jobs of the Promises are not
        executed.

        |obj| is the value of this, undefined when it's empty. Returns false when
        the function threw : the exception goes up to the JS that called the
        native, or is reported at once when there is none (see JSAutoReport).
        |rval| can be null.
    */
    static bool CallFunctionValue(v8::Isolate *cx,
                                  v8::Local<v8::Object> obj,
                                  v8::Local<v8::Value> fval,
                                  JSCallValues args,
                                  v8::Local<v8::Value> *rval);
    static bool CallFunctionName(v8::Isolate *cx,
                                 v8::Local<v8::Object> obj,
                                 const char *name,
                                 JSCallValues args,
                                 v8::Local<v8::Value> *rval);
    // }}}

    /*
        Compile the body of a function, without arguments, encoded in UTF-8.
        If |scope| is given, it's added to the scope of the function.
        Empty when it doesn't compile : a SyntaxError was thrown.
    */
    static v8::Local<v8::Function>
    CompileFunction(v8::Isolate *cx,
                    const char *filename,
                    const char *body,
                    size_t len,
                    v8::Local<v8::Object> scope = v8::Local<v8::Object>(),
                    int line                    = 1);

    /*
        Structured clone algorithm, with the additions of nidium (see
        NidiumJS::setStructuredCloneAddition()).
        |data| is a contiguous buffer, that can be given to another thread or
        stored. It must be released with free().
    */
    static bool WriteStructuredClone(v8::Isolate *cx,
                                     v8::Local<v8::Value> val,
                                     uint64_t **data,
                                     size_t *nbytes,
                                     void *closure = nullptr);
    static bool ReadStructuredClone(v8::Isolate *cx,
                                    const void *data,
                                    size_t nbytes,
                                    v8::Local<v8::Value> *val,
                                    void *closure = nullptr);

    /*
        output a value corresponding to the given data.
        Encoding accepts : utf8, NULL, anything else.
        In case encoding is NULL, the value is an arraybuffer.
    */
    static bool StrToJsval(v8::Isolate *cx,
                           const char *buf,
                           size_t len,
                           v8::Local<v8::Value> *jval,
                           const char *encoding);

    /*
        Convert a value to a double and return true if it's a string representing a percentage.
        e.g.

        val == "90%" returns true  and set out to 90.00
        val ==  90   returns false and set out to 90.00
    */
    static bool
    ValuePercent(v8::Isolate *cx, v8::Local<v8::Value> val, double *out);

    /* The file of the script that called the native. To free() */
    static char *CurrentJSCaller(v8::Isolate *cx = NULL);

    static bool ReportIfNotFunction(v8::Isolate *cx, v8::Local<v8::Value> val);

private:
    template <typename T>
    static v8::Local<v8::Value> ToValue(v8::Isolate *cx, v8::Local<T> val)
    {
        return val.IsEmpty() ? v8::Null(cx).As<v8::Value>()
                             : val.template As<v8::Value>();
    }
};

// {{{ JSAutoEntry
/*
    Must be on the stack while C++ is running some JS. When the outermost
    JSAutoEntry of the thread is destroyed :
        - the jobs of the Promises are executed
        - the rejections nobody handled are reported
*/
class JSAutoEntry
{
public:
    explicit JSAutoEntry(v8::Isolate *cx);
    ~JSAutoEntry();

    /* Number of times this thread called into JS (the nested calls don't count) */
    static uint64_t Count();

    /*
        Runs the jobs of the promises, as the outermost entry does when it
        returns, unless one is on the stack (it will) : for what ran JS without
        an entry (the tasks of V8, NidiumJS::RunPlatformTasks()). Not counted.
    */
    static void RunJobs(v8::Isolate *cx);

private:
    v8::Isolate *m_Cx;
};
// }}}

// {{{ JSAutoReport
/*
    An exception thrown by a call into JS made while one of these is on the stack
    goes no further : it's reported as an uncaught one (the "error" event of the
    application, or the console). For what calls several functions that have
    nothing to do with each other (the listeners of an event), or calls JS from
    a native whose caller shouldn't get the exception.

    Without it, the exception of a call made from the loop is reported the same
    way, and the one of a call made from a native goes up to its caller.
*/
class JSAutoReport
{
public:
    explicit JSAutoReport(v8::Isolate *cx) : m_Try(cx)
    {
        m_Try.SetVerbose(true);
    }

    bool caught() const
    {
        return m_Try.HasCaught();
    }

private:
    v8::TryCatch m_Try;
};
// }}}

// {{{ JSTransferable
/*
    Catches what is thrown while it's there, by JS or by a native, also when no
    JS runs (JSUtils::Throw() then reports at once otherwise) : what replaces
    looking at the pending exception and clearing it.
*/
class JSAutoCatch
{
public:
    explicit JSAutoCatch(v8::Isolate *cx) : m_Try(cx)
    {
        Depth()++;
    }

    ~JSAutoCatch()
    {
        Depth()--;
    }

    bool caught() const
    {
        return m_Try.HasCaught();
    }

    v8::Local<v8::Value> exception() const
    {
        return m_Try.Exception();
    }

    v8::Local<v8::Message> message() const
    {
        return m_Try.Message();
    }

    /* Forgets what was caught */
    void reset()
    {
        m_Try.Reset();
    }

    /* How many of them the thread has */
    static int &Depth();

private:
    v8::TryCatch m_Try;
};

/*
    Move a value from a thread to another one. Once set(), the instance must only
    be used by the thread of the destination isolate.
*/
class JSTransferable
{
public:
    /* The value is given to the main context of the thread of |destCx| */
    explicit JSTransferable(v8::Isolate *destCx) : m_DestCx(destCx)
    {
    }

    JSTransferable(v8::Isolate *cx,
                   v8::Isolate *destCx,
                   v8::Local<v8::Value> val)
        : JSTransferable(destCx)
    {
        this->set(cx, val);
    }

    bool isSet()
    {
        std::lock_guard<std::mutex> lock(m_DataLock);

        return m_Data != nullptr || m_HasVal;
    }

    virtual bool set(v8::Isolate *cx, v8::Local<v8::Value> val);

    /* Undefined when nothing was set, null when it couldn't be read */
    v8::Local<v8::Value> get();

    v8::Isolate *getJSContext()
    {
        return m_DestCx;
    }

    void setPrivate(void *priv)
    {
        m_Private = priv;
    }
    template <typename T>
    T *getPrivate()
    {
        return reinterpret_cast<T *>(m_Private);
    }

    virtual ~JSTransferable();

protected:
    // Set by the first call to get() : this can only be done by the thread
    // of m_DestCx
    v8::Global<v8::Value> m_Val;
    // Something that isn't null nor undefined was read
    bool m_HasVal         = false;
    v8::Isolate *m_DestCx = nullptr;
    /*
        The serialized value, until the destination thread reads it.
        set() and get() are called by different threads.
    */
    std::mutex m_DataLock;
    uint64_t *m_Data    = nullptr;
    size_t m_Bytes      = 0;

private:
    void *m_Private = nullptr;

    bool transfert();
};
// }}}

/* The UTF-16 code units of a string, kept as long as the object */
class JSAutoStableChars
{
public:
    explicit JSAutoStableChars(v8::Isolate *cx)
    {
    }

    bool initTwoByte(v8::Isolate *cx, v8::Local<v8::String> str)
    {
        if (str.IsEmpty()) {
            return false;
        }

        m_Chars = JSUtils::StringChars(cx, str);

        return true;
    }

    const char16_t *twoByteChars() const
    {
        return m_Chars.data();
    }

    size_t length() const
    {
        return m_Chars.size();
    }

private:
    std::u16string m_Chars;
};

/*
    An expression evaluated under a JSAutoCatch : what it throws is dropped, and
    its value tells. For what was "if it failed, clear the exception and go on".
*/
#define NIDIUM_JS_QUIET(cx, expr)                                              \
    ([&]() {                                                                   \
        ::Nidium::Binding::JSAutoCatch __quiet(cx);                            \
        return (expr);                                                         \
    }())

// {{{ JSTransferableFunction
/* A function is given as its source : it's compiled again where it's read */
class JSTransferableFunction : public JSTransferable
{
public:
    explicit JSTransferableFunction(v8::Isolate *destCx)
        : JSTransferable(destCx)
    {
    }

    bool set(v8::Isolate *cx, v8::Local<v8::Value> val) override;

    /* In the thread of the destination. |rval| can be null */
    bool call(v8::Local<v8::Object> obj,
              JSCallValues params,
              v8::Local<v8::Value> *rval);
};
// }}}

// {{{ JSObjectBuilder
/* On the stack only : it keeps a handle */
class JSObjectBuilder
{
public:
    explicit JSObjectBuilder(v8::Isolate *cx)
        : m_Obj(v8::Object::New(cx)), m_Cx(cx){};

    JSObjectBuilder(v8::Isolate *cx, v8::Local<v8::Object> wrapped)
        : m_Obj(wrapped), m_Cx(cx){};

    template <typename T>
    void set(const char *name, v8::Local<T> value)
    {
        NIDIUM_JSOBJ_SET_PROP(m_Obj, name, value);
    }

    void set(const char *name, const JSInstancePtr &jobj)
    {
        NIDIUM_JSOBJ_SET_PROP(m_Obj, name, jobj.get(m_Cx));
    }

    void set(const char *name, const char *value)
    {
        NIDIUM_JSOBJ_SET_PROP_CSTR(m_Obj, name, value);
    }

    void set(const char *name, uint32_t value)
    {
        NIDIUM_JSOBJ_SET_PROP_INT(m_Obj, name, value);
    }

    void set(const char *name, int32_t value)
    {
        NIDIUM_JSOBJ_SET_PROP_INT(m_Obj, name, value);
    }

    void set(const char *name, double value)
    {
        NIDIUM_JSOBJ_SET_PROP(m_Obj, name, value);
    }

    void set(const char *name, bool value)
    {
        NIDIUM_JSOBJ_SET_PROP(m_Obj, name, value);
    }

    v8::Local<v8::Object> obj() const
    {
        return m_Obj;
    }

    v8::Local<v8::Value> jsval() const
    {
        return m_Obj;
    }

    operator v8::Local<v8::Object>()
    {
        return m_Obj;
    }

    operator v8::Local<v8::Value>()
    {
        return m_Obj;
    }

private:
    v8::Local<v8::Object> m_Obj;
    v8::Isolate *m_Cx;
};
// }}}

} // namespace Binding
} // namespace Nidium

/* As the flags of SpiderMonkey were : names of the global namespace */
using Nidium::Binding::JSPROP_ENUMERATE;
using Nidium::Binding::JSPROP_READONLY;
using Nidium::Binding::JSPROP_PERMANENT;

#endif
