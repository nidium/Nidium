/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSBoxStyle.h"

#include <algorithm>
#include <cstdlib>

#include "Binding/JSBackgroundEffect.h"
#include "Binding/JSOptions.h"

namespace Nidium {
namespace Binding {

/* |one|(value, side) for the four sides : one value for all, or a list of them (top, right, bottom, left) */
template <typename F>
static void EachSide(v8::Isolate *cx, v8::Local<v8::Object> options, const char *name, F one)
{
    v8::Local<v8::Value> value;
    bool isArray = false;

    if (!GetOption(cx, options, name, &value)) {
        return;
    }

    if (!value->IsObject() || !JSUtils::IsArrayObject(cx, value, &isArray) || !isArray) {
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

JSBoxStyle *JSBoxStyle::Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj)
{
    JSBoxStyle *self = new JSBoxStyle();
    auto style       = std::make_shared<Graphics::BoxStyle>();

    if (args.length() > 0 && args[0]->IsObject()) {
        v8::Local<v8::Object> options = args[0].As<v8::Object>();
        v8::Local<v8::Value> value;

        style->background = ColorOption(cx, options, "background").value_or(0);

        if (auto percent = StringOption(cx, options, "radius")) {
            style->radius        = strtod(percent->c_str(), nullptr);
            style->radiusPercent = percent->find('%') != std::string::npos;
        } else {
            style->radius = NumberOption(cx, options, "radius").value_or(0);
        }

        if (!(style->radius >= 0 && std::isfinite(style->radius))) {
            style->radius = 0;
        }

        EachSide(cx, options, "borderWidth", [&](v8::Local<v8::Value> width, int side) {
            if (width->IsNumber() && std::isfinite(width.As<v8::Number>()->Value())) {
                style->borderWidths[side] = std::max(width.As<v8::Number>()->Value(), 0.);
            }
        });

        EachSide(cx, options, "borderColor", [&](v8::Local<v8::Value> color, int side) {
            style->borderColors[side] = ColorValue(cx, color).value_or(0);
        });

        if (GetOption(cx, options, "shadows", &value) && value->IsObject()) {
            v8::Local<v8::Object> list = value.As<v8::Object>();
            v8::Local<v8::Value> item;
            uint32_t length = 0;

            JSUtils::GetArrayLength(cx, list, &length);

            for (uint32_t i = 0; i < length; i++) {
                if (!JSUtils::GetElement(cx, list, i, &item) || !item->IsObject()) {
                    continue;
                }

                v8::Local<v8::Object> shadow = item.As<v8::Object>();

                style->shadows.push_back({ NumberOption(cx, shadow, "x").value_or(0),
                                           NumberOption(cx, shadow, "y").value_or(0),
                                           std::max(NumberOption(cx, shadow, "blur").value_or(0), 0.),
                                           NumberOption(cx, shadow, "spread").value_or(0),
                                           ColorOption(cx, shadow, "color").value_or(0xFF000000),
                                           BoolOption(cx, shadow, "inset", false) });
            }
        }

        if (GetOption(cx, options, "outline", &value) && value->IsObject()) {
            v8::Local<v8::Object> outline = value.As<v8::Object>();

            style->outlineWidth  = std::max(NumberOption(cx, outline, "width").value_or(0), 0.);
            style->outlineOffset = NumberOption(cx, outline, "offset").value_or(0);
            style->outlineColor  = ColorOption(cx, outline, "color").value_or(0xFF000000);
        }

        if (GetOption(cx, options, "effect", &value) && value->IsObject()) {
            if (JSBackgroundEffect *effect = JSBackgroundEffect::GetInstance(value.As<v8::Object>())) {
                style->effect = effect->effect();
            }
        }
    }

    self->m_Style = std::move(style);

    return self;
}

void JSBoxStyle::RegisterObject(v8::Isolate *cx)
{
    JSBoxStyle::ExposeClass(cx, "BoxStyle");
}

} // namespace Binding
} // namespace Nidium
