/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsoptions_h__
#define binding_jsoptions_h__

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>

#include "Binding/JSApi.h"
#include "Binding/JSUtils.h"
#include "Graphics/BoxLength.h"
#include "Graphics/SkiaContext.h"

/*
    Reading the members of an object of options ({ size: 12, color: "red" }) :
    what isn't given, or isn't of the right type, is nothing.
*/
namespace Nidium {
namespace Binding {

/* The property |name| of |obj|, false when it isn't given */
inline bool GetOption(v8::Isolate *cx, v8::Local<v8::Object> obj, const char *name, v8::Local<v8::Value> *out)
{
    /* A getter that threw is a member that isn't given */
    if (!NIDIUM_JS_QUIET(cx, JSUtils::GetProperty(cx, obj, name, out))) {
        return false;
    }

    return !(*out)->IsNullOrUndefined();
}

inline std::optional<double> NumberOption(v8::Isolate *cx, v8::Local<v8::Object> obj, const char *name)
{
    v8::Local<v8::Value> value;
    double number;

    if (!GetOption(cx, obj, name, &value) || !value->IsNumber()) {
        return std::nullopt;
    }

    number = value.As<v8::Number>()->Value();

    return std::isfinite(number) ? std::optional<double>(number) : std::nullopt;
}

inline bool BoolOption(v8::Isolate *cx, v8::Local<v8::Object> obj, const char *name, bool fallback)
{
    v8::Local<v8::Value> value;

    return GetOption(cx, obj, name, &value) ? JSUtils::ToBoolean(cx, value) : fallback;
}

inline std::optional<std::string> StringOption(v8::Isolate *cx, v8::Local<v8::Object> obj, const char *name)
{
    v8::Local<v8::Value> value;

    if (!GetOption(cx, obj, name, &value) || !value->IsString()) {
        return std::nullopt;
    }

    v8::Local<v8::String> str = value.As<v8::String>();
    JSAutoByteString text;

    text.encodeUtf8(cx, str);

    return text.ptr() ? std::optional<std::string>(text.ptr()) : std::nullopt;
}

/* A color : a 0xAARRGGBB number, or what the 2D context takes */
inline std::optional<uint32_t> ColorValue(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    if (value->IsNumber()) {
        return static_cast<uint32_t>(value.As<v8::Number>()->Value());
    }

    if (value->IsString()) {
        v8::Local<v8::String> str = value.As<v8::String>();
        JSAutoByteString text;

        text.encodeUtf8(cx, str);

        if (text.ptr()) {
            return Graphics::SkiaContext::ParseColor(text.ptr());
        }
    }

    return std::nullopt;
}

inline std::optional<uint32_t> ColorOption(v8::Isolate *cx, v8::Local<v8::Object> obj, const char *name)
{
    v8::Local<v8::Value> value;

    return GetOption(cx, obj, name, &value) ? ColorValue(cx, value) : std::nullopt;
}

/* |one|(value, side) for the four sides : one value for all, or a list of them (top, right, bottom, left) */
template<typename F>
void EachSide(v8::Isolate *cx,
              v8::Local<v8::Object> options,
              const char *name,
              F one)
{
    v8::Local<v8::Value> value;
    bool isArray = false;

    if (!GetOption(cx, options, name, &value)) {
        return;
    }

    if (!value->IsObject() || !JSUtils::IsArrayObject(cx, value, &isArray)
        || !isArray) {
        for (int side = 0; side < 4; side++) {
            one(value, side);
        }

        return;
    }

    v8::Local<v8::Object> list = value.As<v8::Object>();
    v8::Local<v8::Value> item;

    for (int side = 0; side < 4; side++) {
        if (JSUtils::GetElement(cx, list, side, &item)) {
            one(item, side);
        }
    }
}

/* Round corners : a number of points or a string ("50%", of the width and of the height), one for all or a list (top left, top right, bottom right, bottom left) */
inline std::optional<Graphics::BoxCorners>
CornersOption(v8::Isolate *cx, v8::Local<v8::Object> obj, const char *name)
{
    Graphics::BoxCorners corners;
    bool given = false;

    EachSide(cx, obj, name, [&](v8::Local<v8::Value> value, int corner) {
        if (value->IsNumber()) {
            const double radius = value.As<v8::Number>()->Value();

            if (std::isfinite(radius)) {
                corners.across[corner].px = corners.along[corner].px
                    = static_cast<float>(std::max(radius, 0.));
                given = true;
            }
        } else if (value->IsString()) {
            v8::Local<v8::String> str = value.As<v8::String>();
            JSAutoByteString text;

            text.encodeUtf8(cx, str);

            if (text.ptr()) {
                /* (a number without unit is points too) */
                char *end          = nullptr;
                const float radius = strtof(text.ptr(), &end);

                corners.set(corner, *end == 0 && end != text.ptr()
                                        ? std::to_string(radius) + "px"
                                        : text.ptr());
                given = true;
            }
        }
    });

    return given ? std::optional<Graphics::BoxCorners>(corners) : std::nullopt;
}

} // namespace Binding
} // namespace Nidium

#endif
