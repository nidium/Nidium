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
bool JSBackgroundEffect::SetUniform(v8::Isolate *cx, BackgroundEffect *effect, const char *name, v8::Local<v8::Value> value)
{
    const size_t size = effect->uniformSize(name);
    std::vector<float> values;

    if (size == 0) {
        JSUtils::ReportError(cx, "BackgroundEffect: the shader has no uniform %s", name);
        return false;
    }

    if (value->IsNumber() || value->IsBoolean()) {
        values.push_back(value->IsNumber() ? static_cast<float>(value.As<v8::Number>()->Value()) : value->IsTrue());
    } else if (value->IsString()) {
        const std::optional<uint32_t> color = ColorValue(cx, value);

        if (color && (size == 3 || size == 4)) {
            for (int shift : { 16, 8, 0, 24 }) {
                values.push_back(((*color >> shift) & 0xff) / 255.f);
            }

            values.resize(size);
        }
    } else if (value->IsObject()) {
        v8::Local<v8::Object> list = value.As<v8::Object>();
        v8::Local<v8::Value> item;

        if (!JSUtils::GetProperty(cx, list, "length", &item)) {
            return false;
        }

        const double length = item->IsNumber() ? item.As<v8::Number>()->Value() : 0;

        for (uint32_t i = 0; length == size && i < size; i++) {
            double number;

            if (!JSUtils::GetElement(cx, list, i, &item) || !JSUtils::ToNumber(cx, item, &number)) {
                return false;
            }

            values.push_back(static_cast<float>(number));
        }
    }

    if (!effect->setUniform(name, values.data(), values.size())) {
        JSUtils::ReportError(cx, "BackgroundEffect: the uniform %s is made of %d number(s)", name, static_cast<int>(size));
        return false;
    }

    return true;
}

JSBackgroundEffect *JSBackgroundEffect::Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj)
{
    auto effect = std::make_shared<BackgroundEffect>();

    if (!args.get(0)->IsObject()) {
        JSUtils::ReportError(cx, "BackgroundEffect: an object is expected ({ blur, filter, radius, spread, shader, uniforms })");
        return nullptr;
    }

    v8::Local<v8::Object> options = args[0].As<v8::Object>();
    v8::Local<v8::Value> value;

    effect->setBlur(NumberOption(cx, options, "blur").value_or(0));

    if (auto filter = StringOption(cx, options, "filter")) {
        if (!effect->addFilter(*filter)) {
            JSUtils::ReportError(cx, "BackgroundEffect: not a filter: %s", filter->c_str());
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

        if (effect->hasShader()) {
            JSUtils::ReportError(cx, "BackgroundEffect: the effect in filter is a shader, there can't be another one");
            return nullptr;
        }

        if (!effect->setShader(*shader, &error)) {
            JSUtils::ReportError(cx, "BackgroundEffect: the shader doesn't compile: %s", error.c_str());
            return nullptr;
        }
    }

    if (GetOption(cx, options, "uniforms", &value) && value->IsObject()) {
        v8::Local<v8::Object> uniforms = value.As<v8::Object>();
        v8::Local<v8::Context> context  = cx->GetCurrentContext();
        v8::Local<v8::Array> names;

        if (!JSUtils::OwnKeys(cx, uniforms, &names)) {
            return nullptr;
        }

        for (uint32_t i = 0; i < names->Length(); i++) {
            v8::Local<v8::Value> id;

            if (!names->Get(context, i).ToLocal(&id) || !id->IsString()
                || !uniforms->Get(context, id).ToLocal(&value)) {
                continue;
            }

            v8::Local<v8::String> string = id.As<v8::String>();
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

bool JSBackgroundEffect::JS_setUniform(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> string = JSUtils::ToString(cx, args.get(0));
    v8::Local<v8::Value> value = args.get(1);
    JSAutoByteString name;

    if (string.IsEmpty()) {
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

void JSBackgroundEffect::RegisterObject(v8::Isolate *cx)
{
    JSBackgroundEffect::ExposeClass(cx, "BackgroundEffect");
}

} // namespace Binding
} // namespace Nidium
