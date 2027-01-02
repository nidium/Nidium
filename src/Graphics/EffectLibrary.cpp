/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/EffectLibrary.h"

#include <cstdio>
#include <unordered_map>

#include "include/effects/SkRuntimeEffect.h"

namespace Nidium {
namespace Graphics {

// {{{ liquid-glass
/*
    The glass is flat in the middle and round on its rim (the profile of a squircle). A ray that comes straight
    down is bent by the slope of the surface where it enters (Snell, an index of 1.5), then goes through the
    thickness of the glass : where it lands is what the point shows. In the middle nothing moves ; on the rim the
    picture is pulled inwards, more and more, until it is seen flipped. Red and blue aren't bent as much as
    green, and the edge catches the light on two sides.
*/
static const char *const kLiquidGlass = R"(
// How far a point is from the edge of a rounded rectangle : negative inside
float edge(float2 p) {
    float2 side = p.x < 0.0 ? corners.xw : corners.yz;
    float corner = p.y < 0.0 ? side.x : side.y;
    float2 q = abs(p) - extent + float2(corner);
    return length(max(q, float2(0.0))) + min(max(q.x, q.y), 0.0) - corner;
}

half4 main(float2 at) {
    float2 p = at - resolution / 2.0;
    float inside = max(-edge(p), 0.0);

    // Which way the edge is
    float2 away = float2(edge(p + float2(1.0, 0.0)) - edge(p - float2(1.0, 0.0)),
                         edge(p + float2(0.0, 1.0)) - edge(p - float2(0.0, 1.0)));
    away = away / max(length(away), 0.0001);

    // The surface : its height (0 to 1) and its slope, across the rim
    float rim = max(bevel, 0.001);
    float u = 1.0 - clamp(inside / rim, 0.0, 1.0);
    float u4 = u * u * u * u;
    float height = pow(1.0 - u4, 0.25);
    float slope = u * u * u / pow(max(1.0 - u4, 0.02), 0.75) * depth / rim;
    float3 normal = normalize(float3(away * slope, 1.0));

    // The ray in the glass, and how far it goes sideways before it's out
    float eta = 1.0 / 1.5;
    float bent = eta * normal.z - sqrt(1.0 - eta * eta * (1.0 - normal.z * normal.z));
    float3 ray = float3(bent * normal.xy, -eta + bent * normal.z);
    float2 shift = ray.xy / -ray.z * depth * (0.3 + height);

    half4 middle = backdrop.eval(at + shift);
    half3 color = half3(backdrop.eval(at + shift * (1.0 - 0.22 * dispersion)).r, middle.g,
                        backdrop.eval(at + shift * (1.0 + 0.22 * dispersion)).b);

    // The light comes from the top left : a line on the edge there and across, a glow on the rim
    float facing = dot(away, normalize(float2(-0.55, -1.0)));
    float line = 1.0 - smoothstep(0.0, 1.8, inside);
    float glow = u * u * (0.05 + 0.2 * max(facing, 0.0));

    color = mix(color, half3(middle.a), half(clamp(shine * (0.05 + glow), 0.0, 1.0)));
    color += half3(half(shine * line * (0.18 + 0.82 * pow(abs(facing), 2.5)))) * middle.a;
    color *= half(1.0 - 0.1 * min(shine, 1.0) * u * u * max(-facing, 0.0));

    return half4(clamp(color, half3(0.0), half3(middle.a)), middle.a);
}
)";
// }}}

static const std::vector<LibraryEffect> &Library()
{
    static const auto *effects = new std::vector<LibraryEffect>{
        { "liquid-glass",
          { { "depth", true, 48 }, { "bevel", true, 30 }, { "dispersion", false, 0.35f }, { "shine", false, 1 } },
          kLiquidGlass },
    };

    return *effects;
}

const LibraryEffect *LibraryEffect::Find(const std::string &name)
{
    for (const LibraryEffect &effect : Library()) {
        if (name == effect.name) {
            return &effect;
        }
    }

    return nullptr;
}

const LibraryEffect::Parameter *LibraryEffect::parameter(const std::string &parameter) const
{
    for (const Parameter &one : parameters) {
        if (parameter == one.name) {
            return &one;
        }
    }

    return nullptr;
}

sk_sp<SkRuntimeEffect> LibraryEffect::program() const
{
    /* Only the thread of the window makes them. Never destroyed : the process may end before Skia is done */
    static auto *programs = new std::unordered_map<const LibraryEffect *, sk_sp<SkRuntimeEffect>>();
    auto found            = programs->find(this);

    if (found != programs->end()) {
        return found->second;
    }

    std::string source = "uniform float2 resolution; uniform shader backdrop; "
                         "uniform float2 extent; uniform float4 corners; ";

    for (const Parameter &one : parameters) {
        source += "uniform float ";
        source += one.name;
        source += "; ";
    }

    SkRuntimeEffect::Result result = SkRuntimeEffect::MakeForShader(SkString(source + shader));

    if (!result.effect) {
        fprintf(stderr, "The effect %s doesn't compile: %s\n", name, result.errorText.c_str());
    }

    return programs->emplace(this, std::move(result.effect)).first->second;
}

std::string LibraryEffect::Describe()
{
    std::string text;

    for (const LibraryEffect &effect : Library()) {
        text += effect.name;

        for (const Parameter &one : effect.parameters) {
            char value[32];

            snprintf(value, sizeof(value), "%g", one.value);
            text += std::string(" ") + one.name + (one.length ? ":px:" : "::") + value;
        }

        text += '\n';
    }

    return text;
}

} // namespace Graphics
} // namespace Nidium
