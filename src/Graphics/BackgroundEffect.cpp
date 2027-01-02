/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/BackgroundEffect.h"
#include "Graphics/EffectLibrary.h"
#include "Graphics/SkiaGPU.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "include/core/SkCanvas.h"
#include "include/core/SkColorFilter.h"
#include "include/core/SkData.h"
#include "include/core/SkMatrix.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRRect.h"
#include "include/core/SkShader.h"
#include "include/core/SkTileMode.h"
#include "include/effects/SkImageFilters.h"
#include "include/effects/SkRuntimeEffect.h"

namespace Nidium {
namespace Graphics {

// {{{ Filters
/* The matrices of the specification of CSS (Filter Effects Module Level 1) */
static SkColorMatrix Saturate(float s)
{
    return SkColorMatrix(0.213f + 0.787f * s, 0.715f - 0.715f * s, 0.072f - 0.072f * s, 0, 0,
                         0.213f - 0.213f * s, 0.715f + 0.285f * s, 0.072f - 0.072f * s, 0, 0,
                         0.213f - 0.213f * s, 0.715f - 0.715f * s, 0.072f + 0.928f * s, 0, 0,
                         0, 0, 0, 1, 0);
}

static SkColorMatrix Sepia(float amount)
{
    const float s = 1 - amount;

    return SkColorMatrix(0.393f + 0.607f * s, 0.769f - 0.769f * s, 0.189f - 0.189f * s, 0, 0,
                         0.349f - 0.349f * s, 0.686f + 0.314f * s, 0.168f - 0.168f * s, 0, 0,
                         0.272f - 0.272f * s, 0.534f - 0.534f * s, 0.131f + 0.869f * s, 0, 0,
                         0, 0, 0, 1, 0);
}

static SkColorMatrix HueRotate(float radians)
{
    const float c = cosf(radians), s = sinf(radians);

    return SkColorMatrix(0.213f + c * 0.787f - s * 0.213f, 0.715f - c * 0.715f - s * 0.715f, 0.072f - c * 0.072f + s * 0.928f, 0, 0,
                         0.213f - c * 0.213f + s * 0.143f, 0.715f + c * 0.285f + s * 0.140f, 0.072f - c * 0.072f - s * 0.283f, 0, 0,
                         0.213f - c * 0.213f - s * 0.787f, 0.715f - c * 0.715f + s * 0.715f, 0.072f + c * 0.928f + s * 0.072f, 0, 0,
                         0, 0, 0, 1, 0);
}

/* color * scale + offset, the alpha left alone */
static SkColorMatrix Linear(float scale, float offset)
{
    return SkColorMatrix(scale, 0, 0, 0, offset, 0, scale, 0, 0, offset, 0, 0, scale, 0, offset, 0, 0, 0, 1, 0);
}

bool BackgroundEffect::addFilter(const std::string &functions)
{
    const char *at = functions.c_str();
    double variance = m_Blur * m_Blur;
    SkColorMatrix colors = m_Colors;
    bool changes = m_HasColors;
    const LibraryEffect *effect = nullptr;
    std::vector<float> parameters;

    auto skip = [&at]() {
        while (*at == ' ' || *at == '\t' || *at == '\n' || *at == '\r' || *at == '\f') {
            at++;
        }
    };

    /* A word in lower case : a name, a unit */
    auto word = [&at]() {
        std::string name;

        while ((*at >= 'a' && *at <= 'z') || (*at >= 'A' && *at <= 'Z') || *at == '-') {
            name += static_cast<char>(*at >= 'A' && *at <= 'Z' ? *at + 32 : *at);
            at++;
        }

        return name;
    };

    skip();

    if (*at == '\0') {
        return false;
    }

    while (*at != '\0') {
        const std::string name = word();

        if (name == "none" && *at == '\0') {
            return true;
        }

        if (name.empty() || *at != '(') {
            return false;
        }

        at++;
        skip();

        if (const LibraryEffect *found = LibraryEffect::Find(name)) {
            /* "depth 40px, shine 50%", in any order */
            effect = found;
            parameters.clear();

            for (const LibraryEffect::Parameter &parameter : found->parameters) {
                parameters.push_back(parameter.value);
            }

            while (*at != ')') {
                const LibraryEffect::Parameter *parameter = found->parameter(word());

                skip();

                char *end          = nullptr;
                const double value = strtod(at, &end);

                if (!parameter || end == at || !std::isfinite(value) || value < 0) {
                    return false;
                }

                at = end;

                const bool percent     = *at == '%';
                const std::string unit = percent ? "" : word();

                if (percent) {
                    at++;
                }

                if (parameter->length ? percent || (unit != "px" && (!unit.empty() || value != 0)) : !unit.empty()) {
                    return false;
                }

                parameters[parameter - found->parameters.data()] = static_cast<float>(percent ? value / 100 : value);
                skip();

                if (*at == ',') {
                    at++;
                    skip();

                    if (*at == ')') {
                        return false;
                    }
                } else if (*at != ')') {
                    return false;
                }
            }

            at++;
            skip();
            continue;
        }

        /* Without argument : what it is in CSS, 0 for a blur and an angle, 1 for the others */
        const bool isBlur = name == "blur", isAngle = name == "hue-rotate";
        double value = isBlur || isAngle ? 0 : 1;
        std::string unit;

        if (*at != ')') {
            char *end = nullptr;

            value = strtod(at, &end);

            if (end == at || !std::isfinite(value)) {
                return false;
            }

            at = end;

            if (*at == '%') {
                unit = "%";
                at++;
            } else {
                unit = word();
            }

            skip();
        }

        if (*at != ')') {
            return false;
        }

        at++;
        skip();

        if (isBlur) {
            if (value < 0 || (unit != "px" && (!unit.empty() || value != 0))) {
                return false;
            }

            /* One after the other : the squares are added */
            variance += value * value;
            continue;
        }

        if (isAngle) {
            const double turn = unit == "deg" ? value / 360 : unit == "rad" ? value / (2 * M_PI)
                                : unit == "grad" ? value / 400 : unit == "turn" ? value : 0;

            if (turn == 0 && value != 0) {
                return false;
            }

            colors.postConcat(HueRotate(static_cast<float>(turn * 2 * M_PI)));
            changes = changes || turn != 0;
            continue;
        }

        if (value < 0 || (!unit.empty() && unit != "%")) {
            return false;
        }

        const float amount = static_cast<float>(unit == "%" ? value / 100 : value);
        /* The ones that go from nothing to all of it */
        const float part = std::min(amount, 1.f);

        if (name == "brightness") {
            colors.postConcat(Linear(amount, 0));
        } else if (name == "contrast") {
            colors.postConcat(Linear(amount, 0.5f - 0.5f * amount));
        } else if (name == "saturate") {
            colors.postConcat(Saturate(amount));
        } else if (name == "grayscale") {
            colors.postConcat(Saturate(1 - part));
        } else if (name == "sepia") {
            colors.postConcat(Sepia(part));
        } else if (name == "invert") {
            colors.postConcat(Linear(1 - 2 * part, part));
        } else if (name == "opacity") {
            colors.postConcat(SkColorMatrix(1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, part, 0));
        } else {
            return false;
        }

        changes = true;
    }

    if (effect) {
        sk_sp<SkRuntimeEffect> program = effect->program();

        if (!program) {
            return false;
        }

        this->setProgram(std::move(program), true);
        m_IsLibrary = true;

        for (size_t i = 0; i < parameters.size(); i++) {
            this->setUniform(effect->parameters[i].name, &parameters[i], 1);
        }
    }

    m_Blur      = sqrt(variance);
    m_Colors    = colors;
    m_HasColors = changes;

    return true;
}

void BackgroundEffect::setBlur(double points)
{
    m_Blur = std::isfinite(points) ? std::max(points, 0.) : 0;
}
// }}}

// {{{ Shader
bool BackgroundEffect::setShader(const std::string &source, std::string *error)
{
    const bool reads = source.find("backdrop") != std::string::npos;
    /* On the first line of the program : the lines of the errors are the ones of who wrote it */
    std::string program = "uniform float2 resolution; ";

    if (reads) {
        program += "uniform shader backdrop; ";
    }

    program += source;

    SkRuntimeEffect::Result result = SkRuntimeEffect::MakeForShader(SkString(program.c_str(), program.size()));

    if (!result.effect) {
        *error = result.errorText.c_str();

        return false;
    }

    if (result.effect->children().size() != (reads ? 1 : 0)) {
        *error = "the only shader that can be read is backdrop";

        return false;
    }

    this->setProgram(std::move(result.effect), reads);

    return true;
}

void BackgroundEffect::setProgram(sk_sp<SkRuntimeEffect> program, bool reads)
{
    m_Shader      = std::move(program);
    m_ShaderReads = reads;
    m_IsLibrary   = false;
    m_Uniforms.assign(m_Shader->uniformSize(), 0);
}

bool BackgroundEffect::isOwnUniform(const std::string &name) const
{
    return name == "resolution"
           || (m_IsLibrary && (name == "extent" || name == "corners"));
}

static size_t CountOf(const SkRuntimeEffect::Uniform &uniform)
{
    /* Floats and halfs, vectors and matrices of them, int : four bytes for each */
    return uniform.sizeInBytes() / sizeof(float);
}

static bool IsInteger(const SkRuntimeEffect::Uniform &uniform)
{
    switch (uniform.type) {
        case SkRuntimeEffect::Uniform::Type::kInt:
        case SkRuntimeEffect::Uniform::Type::kInt2:
        case SkRuntimeEffect::Uniform::Type::kInt3:
        case SkRuntimeEffect::Uniform::Type::kInt4:
            return true;
        default:
            return false;
    }
}

size_t BackgroundEffect::uniformSize(const std::string &name) const
{
    const SkRuntimeEffect::Uniform *uniform = m_Shader && !this->isOwnUniform(name) ? m_Shader->findUniform(name) : nullptr;

    return uniform ? CountOf(*uniform) : 0;
}

bool BackgroundEffect::setUniform(const std::string &name, const float *values, size_t count)
{
    if (count == 0 || this->uniformSize(name) != count) {
        return false;
    }

    const SkRuntimeEffect::Uniform *uniform = m_Shader->findUniform(name);
    std::vector<uint8_t> bytes(count * sizeof(float));

    if (IsInteger(*uniform)) {
        for (size_t i = 0; i < count; i++) {
            const int32_t value = static_cast<int32_t>(values[i]);

            memcpy(&bytes[i * sizeof(value)], &value, sizeof(value));
        }
    } else {
        memcpy(bytes.data(), values, bytes.size());
    }

    if (memcmp(&m_Uniforms[uniform->offset], bytes.data(), bytes.size()) != 0) {
        memcpy(&m_Uniforms[uniform->offset], bytes.data(), bytes.size());
        m_Version = NextId();
    }

    return true;
}
// }}}

BackgroundEffect::BackgroundEffect() : m_Version(NextId())
{
}

BackgroundEffect::~BackgroundEffect() = default;

uint64_t BackgroundEffect::NextId()
{
    /* Only the thread of the window makes them */
    static uint64_t last = 0;

    return ++last;
}

uint64_t BackgroundEffect::filterId() const
{
    /*
        Of what it does, and not of the object : the style of an element that changes, at each frame of a transition,
        makes another effect, and the backdrop is only filtered again if that part of it is what changed
    */
    float values[21] = { static_cast<float>(m_Blur) };
    size_t count     = 1;

    if (m_HasColors) {
        m_Colors.getRowMajor(values + 1);
        count = 21;
    }

    uint64_t id = 0xcbf29ce484222325;

    for (size_t i = 0; i < count; i++) {
        uint32_t bits;

        memcpy(&bits, &values[i], sizeof(bits));
        id = (id ^ bits) * 0x100000001b3;
    }

    return id;
}

void BackgroundEffect::setCorners(const BoxCorners &corners)
{
    m_Corners = std::make_unique<BoxCorners>(corners);
}

void BackgroundEffect::setSpread(double points)
{
    m_Spread = std::isfinite(points) ? std::max(points, 0.) : 0;
}

SkRRect BackgroundEffect::shapeOf(double width,
                                  double height,
                                  const BoxCorners &fallback) const
{
    const SkRect box   = SkRect::MakeWH(width, height);
    const float spread = static_cast<float>(m_Spread);

    /* Around the corners of the box, as a shadow */
    return m_Corners ? m_Corners->of(box.makeOutset(spread, spread))
                     : BoxCorners::Around(fallback.of(box), spread);
}

SkVector BackgroundEffect::Pixels(const SkMatrix &matrix)
{
    if (matrix.isScaleTranslate()) {
        return { std::fabs(matrix.getScaleX()), std::fabs(matrix.getScaleY()) };
    }

    const float area = matrix.getScaleX() * matrix.getScaleY()
                       - matrix.getSkewX() * matrix.getSkewY();
    const float side = std::sqrt(std::fabs(area));

    return { side, side };
}

sk_sp<SkImage> BackgroundEffect::filter(SkSurface *window,
                                        const SkIRect &rect,
                                        SkVector pixels,
                                        Backdrop *kept) const
{
    if (!this->hasFilter(pixels)) {
        /* As it is : a copy, what the shader draws goes where it reads */
        return CopyOfSurface(window, &rect);
    }

    /* Read once, before anything else is drawn : the window itself, when it can be a texture, or a copy of this part */
    sk_sp<SkImage> under;
    SkRect from     = SkRect::Make(rect);
    const SkRect to = SkRect::MakeIWH(rect.width(), rect.height());

#ifdef NIDIUM_GRAPHITE
    /* (Ganesh would copy all of it) */
    under = window->makeTemporaryImage();
#endif

    if (!under) {
        under = CopyOfSurface(window, &rect);
        from  = to;
    }

    if (!under) {
        return nullptr;
    }

    if (!kept->surface || kept->surface->width() != rect.width() || kept->surface->height() != rect.height()) {
        kept->surface = window->makeSurface(window->imageInfo().makeWH(rect.width(), rect.height()));

        if (!kept->surface) {
            return nullptr;
        }
    }

    sk_sp<SkImageFilter> filter = SkImageFilters::Image(std::move(under), from, to, SkSamplingOptions());

    if (this->blurs(pixels)) {
        const float blur = static_cast<float>(m_Blur);

        /*
            Only the pixels under the canvas are read, and mirrored past its edges (as browsers do) : what is
            next to it can change, or pass, without any effect on it
        */
        filter
            = SkImageFilters::Blur(blur * pixels.x(), blur * pixels.y(),
                                   SkTileMode::kMirror, std::move(filter), to);
    }

    if (m_HasColors) {
        filter = SkImageFilters::ColorFilter(SkColorFilters::Matrix(m_Colors), std::move(filter), to);
    }

    SkPaint paint;

    paint.setImageFilter(std::move(filter));

    kept->image.reset();
    kept->surface->getCanvas()->clear(SK_ColorTRANSPARENT);
    kept->surface->getCanvas()->drawPaint(paint);

    /* Nothing is drawn on this surface while the image is used */
    sk_sp<SkImage> image = kept->surface->makeTemporaryImage();

    return image ? image : kept->surface->makeImageSnapshot();
}

void BackgroundEffect::draw(SkCanvas *canvas,
                            double width,
                            double height,
                            const SkRRect &shape,
                            const sk_sp<SkImage> &backdrop,
                            const SkIPoint &from,
                            const SkMatrix &pixels,
                            float opacity) const
{
    SkMatrix place;

    /* Flat : nothing of it shows */
    if (!pixels.invert(&place)) {
        return;
    }

    place.preTranslate(from.x(), from.y());

    sk_sp<SkShader> under;
    SkPaint paint;

    paint.setAntiAlias(true);
    paint.setAlphaf(opacity);

    if (backdrop) {
        under = backdrop->makeShader(SkTileMode::kMirror, SkTileMode::kMirror, SkSamplingOptions(SkFilterMode::kLinear), &place);
    }

    if (under && !m_ShaderReads) {
        paint.setShader(under);
        canvas->drawRRect(shape, paint);
    }

    if (!m_Shader || (m_ShaderReads && !under)) {
        return;
    }

    std::vector<uint8_t> uniforms = m_Uniforms;
    const SkRect &drawn = shape.rect();
    float corners[4];
    const float resolution[2] = { static_cast<float>(width), static_cast<float>(height) };
    const float extent[2]     = { drawn.width() / 2, drawn.height() / 2 };
    const SkRuntimeEffect::ChildPtr children[] = { under };

    auto give = [&](const char *name, const float *values, size_t size) {
        if (const SkRuntimeEffect::Uniform *uniform = m_Shader->findUniform(name)) {
            memcpy(&uniforms[uniform->offset], values, size);
        }
    };

    give("resolution", resolution, sizeof(resolution));

    if (m_IsLibrary) {
        give("extent", extent, sizeof(extent));

        for (int i = 0; i < 4; i++) {
            /* (the ones of an ellipse are a circle for it) */
            const SkVector radii = shape.radii(static_cast<SkRRect::Corner>(i));

            corners[i] = std::min(radii.fX, radii.fY);
        }

        give("corners", corners, sizeof(corners));
    }

    paint.setShader(m_Shader->makeShader(SkData::MakeWithCopy(uniforms.data(), uniforms.size()),
                                         SkSpan<const SkRuntimeEffect::ChildPtr>(children, m_ShaderReads ? 1 : 0)));
    canvas->drawRRect(shape, paint);
}

} // namespace Graphics
} // namespace Nidium
