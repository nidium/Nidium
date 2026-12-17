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
static void EachSide(JSContext *cx, JS::HandleObject options, const char *name, F one)
{
    JS::RootedValue value(cx);
    bool isArray = false;

    if (!GetOption(cx, options, name, &value)) {
        return;
    }

    if (!value.isObject() || !JS::IsArrayObject(cx, value, &isArray) || !isArray) {
        for (int side = 0; side < 4; side++) {
            one(value, side);
        }

        return;
    }

    JS::RootedObject list(cx, &value.toObject());
    JS::RootedValue item(cx);

    for (int side = 0; side < 4; side++) {
        if (JS_GetElement(cx, list, side, &item)) {
            one(item, side);
        }
    }
}

JSBoxStyle *JSBoxStyle::Constructor(JSContext *cx, JS::CallArgs &args, JS::HandleObject obj)
{
    JSBoxStyle *self = new JSBoxStyle();
    auto style       = std::make_shared<Graphics::BoxStyle>();

    if (args.length() > 0 && args[0].isObject()) {
        JS::RootedObject options(cx, &args[0].toObject());
        JS::RootedValue value(cx);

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

        EachSide(cx, options, "borderWidth", [&](JS::HandleValue width, int side) {
            if (width.isNumber() && std::isfinite(width.toNumber())) {
                style->borderWidths[side] = std::max(width.toNumber(), 0.);
            }
        });

        EachSide(cx, options, "borderColor", [&](JS::HandleValue color, int side) {
            style->borderColors[side] = ColorValue(cx, color).value_or(0);
        });

        if (GetOption(cx, options, "shadows", &value) && value.isObject()) {
            JS::RootedObject list(cx, &value.toObject());
            JS::RootedValue item(cx);
            uint32_t length = 0;

            JS::GetArrayLength(cx, list, &length);

            for (uint32_t i = 0; i < length; i++) {
                if (!JS_GetElement(cx, list, i, &item) || !item.isObject()) {
                    continue;
                }

                JS::RootedObject shadow(cx, &item.toObject());

                style->shadows.push_back({ NumberOption(cx, shadow, "x").value_or(0),
                                           NumberOption(cx, shadow, "y").value_or(0),
                                           std::max(NumberOption(cx, shadow, "blur").value_or(0), 0.),
                                           NumberOption(cx, shadow, "spread").value_or(0),
                                           ColorOption(cx, shadow, "color").value_or(0xFF000000),
                                           BoolOption(cx, shadow, "inset", false) });
            }
        }

        if (GetOption(cx, options, "outline", &value) && value.isObject()) {
            JS::RootedObject outline(cx, &value.toObject());

            style->outlineWidth  = std::max(NumberOption(cx, outline, "width").value_or(0), 0.);
            style->outlineOffset = NumberOption(cx, outline, "offset").value_or(0);
            style->outlineColor  = ColorOption(cx, outline, "color").value_or(0xFF000000);
        }

        if (GetOption(cx, options, "effect", &value) && value.isObject()) {
            if (JSBackgroundEffect *effect = JSBackgroundEffect::GetInstance(&value.toObject())) {
                style->effect = effect->effect();
            }
        }

        /* A getter that threw is a member that isn't given */
        JS_ClearPendingException(cx);
    }

    self->m_Style = std::move(style);

    return self;
}

void JSBoxStyle::RegisterObject(JSContext *cx)
{
    JSBoxStyle::ExposeClass(cx, "BoxStyle");
}

} // namespace Binding
} // namespace Nidium
