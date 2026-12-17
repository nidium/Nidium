/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSBackgroundEffect.h"

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "Binding/JSOptions.h"

namespace Nidium {
namespace Binding {

using Graphics::BackgroundEffect;

/* A number, a list of them (an array, a typed array), or a color for what has three or four components */
bool JSBackgroundEffect::SetUniform(JSContext *cx, BackgroundEffect *effect, const char *name, JS::HandleValue value)
{
    const size_t size = effect->uniformSize(name);
    std::vector<float> values;

    if (size == 0) {
        JS_ReportErrorUTF8(cx, "BackgroundEffect: the shader has no uniform %s", name);
        return false;
    }

    if (value.isNumber() || value.isBoolean()) {
        values.push_back(value.isNumber() ? static_cast<float>(value.toNumber()) : value.toBoolean());
    } else if (value.isString()) {
        const std::optional<uint32_t> color = ColorValue(cx, value);

        if (color && (size == 3 || size == 4)) {
            for (int shift : { 16, 8, 0, 24 }) {
                values.push_back(((*color >> shift) & 0xff) / 255.f);
            }

            values.resize(size);
        }
    } else if (value.isObject()) {
        JS::RootedObject list(cx, &value.toObject());
        JS::RootedValue item(cx);

        if (!JS_GetProperty(cx, list, "length", &item)) {
            return false;
        }

        const double length = item.isNumber() ? item.toNumber() : 0;

        for (uint32_t i = 0; length == size && i < size; i++) {
            double number;

            if (!JS_GetElement(cx, list, i, &item) || !JS::ToNumber(cx, item, &number)) {
                return false;
            }

            values.push_back(static_cast<float>(number));
        }
    }

    if (!effect->setUniform(name, values.data(), values.size())) {
        JS_ReportErrorUTF8(cx, "BackgroundEffect: the uniform %s is made of %d number(s)", name, static_cast<int>(size));
        return false;
    }

    return true;
}

JSBackgroundEffect *JSBackgroundEffect::Constructor(JSContext *cx, JS::CallArgs &args, JS::HandleObject obj)
{
    auto effect = std::make_shared<BackgroundEffect>();

    if (!args.get(0).isObject()) {
        JS_ReportErrorUTF8(cx, "BackgroundEffect: an object is expected ({ blur, filter, radius, spread, shader, uniforms })");
        return nullptr;
    }

    JS::RootedObject options(cx, &args[0].toObject());
    JS::RootedValue value(cx);

    effect->setBlur(NumberOption(cx, options, "blur").value_or(0));

    if (auto filter = StringOption(cx, options, "filter")) {
        if (!effect->addFilter(*filter)) {
            JS_ReportErrorUTF8(cx, "BackgroundEffect: not a filter: %s", filter->c_str());
            return nullptr;
        }
    }

    if (auto percent = StringOption(cx, options, "radius")) {
        effect->setRadius(strtod(percent->c_str(), nullptr), percent->find('%') != std::string::npos);
    } else if (auto radius = NumberOption(cx, options, "radius")) {
        effect->setRadius(*radius, false);
    }

    effect->setSpread(NumberOption(cx, options, "spread").value_or(0));

    if (auto shader = StringOption(cx, options, "shader")) {
        std::string error;

        if (!effect->setShader(*shader, &error)) {
            JS_ReportErrorUTF8(cx, "BackgroundEffect: the shader doesn't compile: %s", error.c_str());
            return nullptr;
        }
    }

    if (GetOption(cx, options, "uniforms", &value) && value.isObject()) {
        JS::RootedObject uniforms(cx, &value.toObject());
        JS::Rooted<JS::IdVector> names(cx, JS::IdVector(cx));
        JS::RootedId id(cx);

        if (!JS_Enumerate(cx, uniforms, &names)) {
            return nullptr;
        }

        for (size_t i = 0; i < names.length(); i++) {
            id = names[i];

            if (!id.isString() || !JS_GetPropertyById(cx, uniforms, id, &value)) {
                continue;
            }

            JS::RootedString string(cx, id.toString());
            JSAutoByteString name;

            name.encodeUtf8(cx, string);

            if (!name.ptr() || !SetUniform(cx, effect.get(), name.ptr(), value)) {
                return nullptr;
            }
        }
    }

    JSBackgroundEffect *self = new JSBackgroundEffect();

    self->m_Effect = std::move(effect);

    return self;
}

bool JSBackgroundEffect::JS_setUniform(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedString string(cx, JS::ToString(cx, args.get(0)));
    JS::RootedValue value(cx, args.get(1));
    JSAutoByteString name;

    if (!string) {
        return false;
    }

    name.encodeUtf8(cx, string);

    return name.ptr() && SetUniform(cx, m_Effect.get(), name.ptr(), value);
}

JSFunctionSpec *JSBackgroundEffect::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSBackgroundEffect, setUniform, 2),
        JS_FS_END
    };

    return funcs;
}

void JSBackgroundEffect::RegisterObject(JSContext *cx)
{
    JSBackgroundEffect::ExposeClass(cx, "BackgroundEffect");
}

} // namespace Binding
} // namespace Nidium
