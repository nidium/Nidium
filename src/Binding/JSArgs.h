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
        JS::RootedObject obj(cx);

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
    static bool To(JSContext *cx, JS::MutableHandleValue arg, bool *out)
    {
        *out = JS::ToBoolean(arg);
        return true;
    }

    static bool To(JSContext *cx, JS::MutableHandleValue arg, int32_t *out)
    {
        return JS::ToInt32(cx, arg, out);
    }

    static bool To(JSContext *cx, JS::MutableHandleValue arg, uint32_t *out)
    {
        return JS::ToUint32(cx, arg, out);
    }

    static bool To(JSContext *cx, JS::MutableHandleValue arg, uint16_t *out)
    {
        return JS::ToUint16(cx, arg, out);
    }

    static bool To(JSContext *cx, JS::MutableHandleValue arg, double *out)
    {
        return JS::ToNumber(cx, arg, out);
    }

    static bool To(JSContext *cx, JS::MutableHandleValue arg, float *out)
    {
        double d;

        if (!JS::ToNumber(cx, arg, &d)) {
            return false;
        }

        *out = static_cast<float>(d);

        return true;
    }

    /* A size or an offset : the integer part of the number */
    static bool To(JSContext *cx, JS::MutableHandleValue arg, int64_t *out)
    {
        double d;

        if (!JS::ToNumber(cx, arg, &d)) {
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

    /*
        The converted string or object replaces the argument, which keeps
        it alive for the call.
    */
    static bool
    To(JSContext *cx, JS::MutableHandleValue arg, JS::MutableHandleString out)
    {
        JSString *str = JS::ToString(cx, arg);

        if (!str) {
            return false;
        }

        arg.setString(str);
        out.set(str);

        return true;
    }

    /* null and undefined give a null object */
    static bool
    To(JSContext *cx, JS::MutableHandleValue arg, JS::MutableHandleObject out)
    {
        if (arg.isNullOrUndefined()) {
            out.set(nullptr);
        } else {
            JSObject *obj = JS::ToObject(cx, arg);

            if (!obj) {
                return false;
            }

            out.set(obj);
        }

        arg.setObjectOrNull(out);

        return true;
    }

    static bool
    To(JSContext *cx, JS::MutableHandleValue arg, JS::MutableHandleValue out)
    {
        out.set(arg);
        return true;
    }
};
// }}}

// {{{ ConvertArgs
template <typename... Out>
bool ConvertArgs(JSContext *cx,
                 const JS::CallArgs &args,
                 unsigned required,
                 Out &&...out)
{
    if (args.length() < required) {
        JS_ReportErrorUTF8(cx, "Not enough arguments (%u given)",
                           args.length());
        return false;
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
     - JS::HandleString, JS::HandleObject (null for null and undefined),
       JS::HandleValue
     - a reference to a class exposed with ClassMapper : the native object of
       the argument, an error if it's not one
     - a pointer to such a class : the same, but null for null and undefined
     - std::optional<> of a number or a boolean : an argument that can be
       left out, only after the required ones
     - JSContext * as first parameter, if the method needs it

    Return types : void, bool, numbers, JSObject *, JSString *, JS::Value.
    A null object or string is null for JS, or the failure of the native if
    the method left an exception. A method that reports its own errors
    otherwise keeps the JSContext * / JS::CallArgs & signature.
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

    explicit Storage(JSContext *)
    {
    }

    bool convert(JSContext *cx, JS::MutableHandleValue arg)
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

    explicit Storage(JSContext *)
    {
    }

    bool convert(JSContext *cx, JS::MutableHandleValue arg)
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

template <typename G>
struct Storage<JS::Handle<G>>
{
    JS::Rooted<G> value;

    explicit Storage(JSContext *cx) : value(cx)
    {
    }

    bool convert(JSContext *cx, JS::MutableHandleValue arg)
    {
        return JSArg::To(cx, arg, &value);
    }

    JS::Handle<G> get()
    {
        return value;
    }
};

/* A native object : U::GetInstance() of the argument */
template <typename U>
struct Storage<U *, std::void_t<decltype(U::GetInstance(
                        std::declval<JSObject *>()))>>
{
    U *value = nullptr;

    explicit Storage(JSContext *)
    {
    }

    bool convert(JSContext *cx, JS::MutableHandleValue arg)
    {
        if (arg.isNullOrUndefined()) {
            return true;
        }

        if (arg.isObject()) {
            value = U::GetInstance(&arg.toObject());
        }

        if (!value) {
            JS_ReportErrorUTF8(cx, "Invalid argument");
            return false;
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
                        std::declval<JSObject *>()))>>
{
    U *value = nullptr;

    explicit Storage(JSContext *)
    {
    }

    bool convert(JSContext *cx, JS::MutableHandleValue arg)
    {
        if (arg.isObject()) {
            value = U::GetInstance(&arg.toObject());
        }

        if (!value) {
            JS_ReportErrorUTF8(cx, "Invalid argument");
            return false;
        }

        return true;
    }

    U &get()
    {
        return *value;
    }
};

/*
    Sets the result of the native. A null object or string is the null
    value, unless the method left an exception : the native then fails
*/
inline bool SetReturn(JSContext *cx, JS::MutableHandleValue rval, bool value)
{
    rval.setBoolean(value);
    return true;
}

inline bool
SetReturn(JSContext *cx, JS::MutableHandleValue rval, int32_t value)
{
    rval.setInt32(value);
    return true;
}

inline bool
SetReturn(JSContext *cx, JS::MutableHandleValue rval, uint32_t value)
{
    rval.setNumber(value);
    return true;
}

inline bool SetReturn(JSContext *cx, JS::MutableHandleValue rval, double value)
{
    rval.setNumber(value);
    return true;
}

inline bool
SetReturn(JSContext *cx, JS::MutableHandleValue rval, JSObject *value)
{
    rval.setObjectOrNull(value);
    return value || !JS_IsExceptionPending(cx);
}

inline bool
SetReturn(JSContext *cx, JS::MutableHandleValue rval, JSString *value)
{
    if (value) {
        rval.setString(value);
        return true;
    }

    rval.setNull();
    return !JS_IsExceptionPending(cx);
}

inline bool
SetReturn(JSContext *cx, JS::MutableHandleValue rval, JS::Value value)
{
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
    static bool Run(JSContext *cx,
                    JS::CallArgs &args,
                    F &&call,
                    std::index_sequence<I...>)
    {
        /* The error of the natives listed with CLASSMAPPER_FN() */
        if (!args.requireAtLeast(cx, "method", Required<P...>())) {
            return false;
        }

        /* Each one is built in place from cx : the rooted ones can't move */
        std::tuple<Storage<P>...> store{ ((void)I, cx)... };

        if (!(... && (I >= args.length()
                      || std::get<I>(store).convert(cx, args[I])))) {
            return false;
        }

        if constexpr (std::is_void_v<R>) {
            call(std::get<I>(store).get()...);
            args.rval().setUndefined();
        } else {
            return SetReturn(cx, args.rval(),
                             call(std::get<I>(store).get()...));
        }

        return true;
    }
};

/* |S| is the exposed class, |C| the class of the method : the same, or one of its bases */
template <typename S, typename C, typename R, typename... P>
bool Call(JSContext *cx, S *self, R (C::*method)(P...), JS::CallArgs &args)
{
    return Invoker<R, P...>::Run(
        cx, args, [&](P... p) -> R { return (self->*method)(p...); },
        std::index_sequence_for<P...>{});
}

template <typename S, typename C, typename R, typename... P>
bool Call(JSContext *cx,
          S *self,
          R (C::*method)(JSContext *, P...),
          JS::CallArgs &args)
{
    return Invoker<R, P...>::Run(
        cx, args, [&](P... p) -> R { return (self->*method)(cx, p...); },
        std::index_sequence_for<P...>{});
}

/* Number of arguments a typed native needs, for the JSFunctionSpec */
template <typename C, typename R, typename... P>
constexpr unsigned Argc(R (C::*)(P...))
{
    return Required<P...>();
}

template <typename C, typename R, typename... P>
constexpr unsigned Argc(R (C::*)(JSContext *, P...))
{
    return Required<P...>();
}

} // namespace typednative
// }}}

} // namespace Binding
} // namespace Nidium

#endif
