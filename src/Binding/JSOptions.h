/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsoptions_h__
#define binding_jsoptions_h__

#include <cmath>
#include <optional>
#include <string>

#include "Binding/JSApi.h"
#include "Binding/JSUtils.h"
#include "Graphics/SkiaContext.h"

/*
    Reading the members of an object of options ({ size: 12, color: "red" }) :
    what isn't given, or isn't of the right type, is nothing.
*/
namespace Nidium {
namespace Binding {

/* The property |name| of |obj|, false when it isn't given */
inline bool GetOption(JSContext *cx, JS::HandleObject obj, const char *name, JS::MutableHandleValue out)
{
    if (!JS_GetProperty(cx, obj, name, out)) {
        JS_ClearPendingException(cx);
        return false;
    }

    return !out.isNullOrUndefined();
}

inline std::optional<double> NumberOption(JSContext *cx, JS::HandleObject obj, const char *name)
{
    JS::RootedValue value(cx);
    double number;

    if (!GetOption(cx, obj, name, &value) || !value.isNumber()) {
        return std::nullopt;
    }

    number = value.toNumber();

    return std::isfinite(number) ? std::optional<double>(number) : std::nullopt;
}

inline bool BoolOption(JSContext *cx, JS::HandleObject obj, const char *name, bool fallback)
{
    JS::RootedValue value(cx);

    return GetOption(cx, obj, name, &value) ? JS::ToBoolean(value) : fallback;
}

inline std::optional<std::string> StringOption(JSContext *cx, JS::HandleObject obj, const char *name)
{
    JS::RootedValue value(cx);

    if (!GetOption(cx, obj, name, &value) || !value.isString()) {
        return std::nullopt;
    }

    JS::RootedString str(cx, value.toString());
    JSAutoByteString text;

    text.encodeUtf8(cx, str);

    return text.ptr() ? std::optional<std::string>(text.ptr()) : std::nullopt;
}

/* A color : a 0xAARRGGBB number, or what the 2D context takes */
inline std::optional<uint32_t> ColorValue(JSContext *cx, JS::HandleValue value)
{
    if (value.isNumber()) {
        return static_cast<uint32_t>(value.toNumber());
    }

    if (value.isString()) {
        JS::RootedString str(cx, value.toString());
        JSAutoByteString text;

        text.encodeUtf8(cx, str);

        if (text.ptr()) {
            return Graphics::SkiaContext::ParseColor(text.ptr());
        }
    }

    return std::nullopt;
}

inline std::optional<uint32_t> ColorOption(JSContext *cx, JS::HandleObject obj, const char *name)
{
    JS::RootedValue value(cx);

    return GetOption(cx, obj, name, &value) ? ColorValue(cx, value) : std::nullopt;
}

} // namespace Binding
} // namespace Nidium

#endif
