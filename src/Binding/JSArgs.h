/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsargs_h__
#define binding_jsargs_h__

#include <cmath>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>

#include "Binding/JSApi.h"

/*
    Conversion of the arguments of a native, chosen by the C++ types : no
    format string that could disagree with the variables.

    ConvertArgs() fills variables :

        GLenum mode;
        double x, y = 0;
        v8::Local<v8::Object> obj;

        if (!ConvertArgs(cx, args, 2, &mode, &x, &y, &obj)) {
            return false;
        }

    The first |required| arguments must be given, the variables of the
    others are left as they are when the argument is missing.

    A typed native is a method with C++ parameters, listed with
    CLASSMAPPER_FN_TYPED() : see JSTypedNative below.
*/

namespace Nidium {
namespace Binding {

// {{{ JSArg : one value
struct JSArg
{
    static bool To(v8::Isolate *cx, v8::Local<v8::Value> arg, bool *out)
    {
        *out = arg->BooleanValue(cx);
        return true;
    }

    static bool To(v8::Isolate *cx, v8::Local<v8::Value> arg, int32_t *out)
    {
        /* What most arguments are : nothing to convert, no context to ask for */
        if (arg->IsInt32()) {
            *out = arg.As<v8::Int32>()->Value();
            return true;
        }

        return arg->Int32Value(cx->GetCurrentContext()).To(out);
    }

    static bool To(v8::Isolate *cx, v8::Local<v8::Value> arg, uint32_t *out)
    {
        if (arg->IsUint32()) {
            *out = arg.As<v8::Uint32>()->Value();
            return true;
        }

        return arg->Uint32Value(cx->GetCurrentContext()).To(out);
    }

    static bool To(v8::Isolate *cx, v8::Local<v8::Value> arg, uint16_t *out)
    {
        uint32_t value;

        if (!To(cx, arg, &value)) {
            return false;
        }

        *out = static_cast<uint16_t>(value);

        return true;
    }

    static bool To(v8::Isolate *cx, v8::Local<v8::Value> arg, double *out)
    {
        if (arg->IsNumber()) {
            *out = arg.As<v8::Number>()->Value();
            return true;
        }

        return arg->NumberValue(cx->GetCurrentContext()).To(out);
    }

    static bool To(v8::Isolate *cx, v8::Local<v8::Value> arg, float *out)
    {
        double d;

        if (!To(cx, arg, &d)) {
            return false;
        }

        *out = static_cast<float>(d);

        return true;
    }

    /* A size or an offset : the integer part of the number */
    static bool To(v8::Isolate *cx, v8::Local<v8::Value> arg, int64_t *out)
    {
        double d;

        if (!To(cx, arg, &d)) {
            return false;
        }

        if (std::isnan(d)) {
            *out = 0;
        } else if (d >= 9223372036854775807.0) {
            *out = INT64_MAX;
        } else if (d <= -9223372036854775808.0) {
            *out = INT64_MIN;
        } else {
            *out = static_cast<int64_t>(d);
        }

        return true;
    }

    static bool
    To(v8::Isolate *cx, v8::Local<v8::Value> arg, v8::Local<v8::String> *out)
    {
        if (arg->IsString()) {
            *out = arg.As<v8::String>();
            return true;
        }

        return arg->ToString(cx->GetCurrentContext()).ToLocal(out);
    }

    /* null and undefined give an empty handle */
    static bool
    To(v8::Isolate *cx, v8::Local<v8::Value> arg, v8::Local<v8::Object> *out)
    {
        if (arg->IsObject()) {
            *out = arg.As<v8::Object>();
            return true;
        }

        if (arg->IsNullOrUndefined()) {
            *out = v8::Local<v8::Object>();
            return true;
        }

        return arg->ToObject(cx->GetCurrentContext()).ToLocal(out);
    }

    static bool
    To(v8::Isolate *cx, v8::Local<v8::Value> arg, v8::Local<v8::Value> *out)
    {
        *out = arg;
        return true;
    }
};
// }}}

/* Throws an Error, as JSUtils::ReportError() which this header can't include */
bool JSArgsReportError(v8::Isolate *cx, const char *format, ...)
    __attribute__((format(printf, 2, 3)));

// {{{ ConvertArgs
template <typename... Out>
bool ConvertArgs(v8::Isolate *cx,
                 const JSCallArgs &args,
                 unsigned required,
                 Out &&...out)
{
    if (args.length() < required) {
        return JSArgsReportError(cx, "Not enough arguments (%u given)",
                                 args.length());
    }

    unsigned index = 0;

    /* Stops at the first failure, and at the last argument given */
    return (...
            && (index >= args.length()
                || JSArg::To(cx, args[index++], std::forward<Out>(out))));
}
// }}}

// {{{ JSTypedNative
/*
    Calls a method with the arguments of a native converted to the types of
    its parameters, and returns what it returns :

        void JS_drawArrays(GLenum mode, GLint first, GLsizei count);
        bool JS_isEnabled(GLenum cap);
        void JS_bindBuffer(GLenum target, JSWebGLBuffer *buffer);
        void JS_arc(double x, double y, double r, double start, double end,
                    std::optional<bool> ccw);

        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, drawArrays)

    Parameters :
     - bool, int32_t, uint32_t, uint16_t, float, double, int64_t (integer
       part of a number)
     - v8::Local<v8::String>, v8::Local<v8::Object> (empty for null and
       undefined), v8::Local<v8::Value>
     - a reference to a class exposed with ClassMapper : the native object of
       the argument, an error if it's not one
     - a pointer to such a class : the same, but null for null and undefined
     - std::optional<> of a number or a boolean : an argument that can be
       left out, only after the required ones
     - v8::Isolate * as first parameter, if the method needs it

    Return types : void, bool, numbers, v8::Local<> of an object, a string or a
    value. An empty object or string is null for JS, or the failure of the native
    if the method threw. A method that reports its own errors otherwise keeps
    the v8::Isolate * / JSCallArgs & signature.
*/
namespace typednative {

template <typename T>
struct IsOptional : std::false_type
{
};

template <typename T>
struct IsOptional<std::optional<T>> : std::true_type
{
};

/* What holds a converted argument until the call */
template <typename P, typename = void>
struct Storage
{
    using Type = std::decay_t<P>;

    Type value{};

    bool convert(v8::Isolate *cx, v8::Local<v8::Value> arg)
    {
        return JSArg::To(cx, arg, &value);
    }

    P get()
    {
        return value;
    }
};

template <typename U>
struct Storage<std::optional<U>>
{
    std::optional<U> value;

    bool convert(v8::Isolate *cx, v8::Local<v8::Value> arg)
    {
        U converted{};

        if (!JSArg::To(cx, arg, &converted)) {
            return false;
        }

        value = converted;

        return true;
    }

    std::optional<U> get()
    {
        return value;
    }
};

/* A native object : U::GetInstance() of the argument */
template <typename U>
struct Storage<U *, std::void_t<decltype(U::GetInstance(
                        std::declval<v8::Local<v8::Object>>()))>>
{
    U *value = nullptr;

    bool convert(v8::Isolate *cx, v8::Local<v8::Value> arg)
    {
        if (arg->IsNullOrUndefined()) {
            return true;
        }

        if (arg->IsObject()) {
            value = U::GetInstance(arg.As<v8::Object>(), cx);
        }

        if (!value) {
            return JSArgsReportError(cx, "Invalid argument");
        }

        return true;
    }

    U *get()
    {
        return value;
    }
};

/* A native object that must be given : anything else is an error */
template <typename U>
struct Storage<U &, std::void_t<decltype(U::GetInstance(
                        std::declval<v8::Local<v8::Object>>()))>>
{
    U *value = nullptr;

    bool convert(v8::Isolate *cx, v8::Local<v8::Value> arg)
    {
        if (arg->IsObject()) {
            value = U::GetInstance(arg.As<v8::Object>(), cx);
        }

        if (!value) {
            return JSArgsReportError(cx, "Invalid argument");
        }

        return true;
    }

    U &get()
    {
        return *value;
    }
};

/*
    Sets the result of the native. An empty object or string is the null
    value, unless the method threw : the native then fails
*/
inline bool SetReturn(v8::Isolate *cx, JSRval rval, bool value)
{
    rval.setBoolean(value);
    return true;
}

inline bool SetReturn(v8::Isolate *cx, JSRval rval, int32_t value)
{
    rval.setInt32(value);
    return true;
}

inline bool SetReturn(v8::Isolate *cx, JSRval rval, uint32_t value)
{
    rval.setNumber(value);
    return true;
}

inline bool SetReturn(v8::Isolate *cx, JSRval rval, double value)
{
    rval.setNumber(value);
    return true;
}

inline bool SetReturn(v8::Isolate *cx, JSRval rval, v8::Local<v8::Value> value)
{
    rval.set(value);
    return true;
}

/* Objects, arrays, strings... */
template <typename T>
inline bool SetReturn(v8::Isolate *cx, JSRval rval, v8::Local<T> value)
{
    if (value.IsEmpty()) {
        rval.setNull();
        return !cx->HasPendingException();
    }

    rval.set(value);

    return true;
}

/* Number of arguments that must be given : the optional ones are the last */
template <typename... P>
constexpr unsigned Required()
{
    const bool optional[] = { false, IsOptional<std::decay_t<P>>::value... };
    unsigned required     = 0;

    for (size_t i = 1; i <= sizeof...(P); i++) {
        if (!optional[i]) {
            required = i;
        }
    }

    return required;
}

/* Converts the arguments to the types |P| and gives them to |call| */
template <typename R, typename... P>
struct Invoker
{
    template <typename F, size_t... I>
    static bool Run(v8::Isolate *cx,
                    JSCallArgs &args,
                    F &&call,
                    std::index_sequence<I...>)
    {
        /* The error of the natives listed with CLASSMAPPER_FN() */
        if (!args.requireAtLeast(cx, "method", Required<P...>())) {
            return false;
        }

        std::tuple<Storage<P>...> store;

        if (!(... && (I >= args.length()
                      || std::get<I>(store).convert(cx, args[I])))) {
            return false;
        }

        if constexpr (std::is_void_v<R>) {
            call(std::get<I>(store).get()...);
        } else {
            return SetReturn(cx, args.rval(),
                             call(std::get<I>(store).get()...));
        }

        return true;
    }
};

/* |S| is the exposed class, |C| the class of the method : the same, or one of its bases */
template <typename S, typename C, typename R, typename... P>
bool Call(v8::Isolate *cx, S *self, R (C::*method)(P...), JSCallArgs &args)
{
    return Invoker<R, P...>::Run(
        cx, args, [&](P... p) -> R { return (self->*method)(p...); },
        std::index_sequence_for<P...>{});
}

template <typename S, typename C, typename R, typename... P>
bool Call(v8::Isolate *cx,
          S *self,
          R (C::*method)(v8::Isolate *, P...),
          JSCallArgs &args)
{
    return Invoker<R, P...>::Run(
        cx, args, [&](P... p) -> R { return (self->*method)(cx, p...); },
        std::index_sequence_for<P...>{});
}

/* Number of arguments a typed native needs */
template <typename C, typename R, typename... P>
constexpr unsigned Argc(R (C::*)(P...))
{
    return Required<P...>();
}

template <typename C, typename R, typename... P>
constexpr unsigned Argc(R (C::*)(v8::Isolate *, P...))
{
    return Required<P...>();
}

} // namespace typednative
// }}}

} // namespace Binding
} // namespace Nidium

#endif
