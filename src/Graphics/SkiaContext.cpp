/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/SkiaContext.h"
#ifdef NIDIUM_GRAPHITE
#include "Graphics/GraphiteContext.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

#include <algorithm>
#include <string>
#include <unordered_map>

#ifdef _WIN32
#include <dwrite_2.h>
#include <wrl/client.h>
#endif

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

/*
    What nidium keeps to draw faster, when the application doesn't say (window.cacheBudget) : see
    SkiaContext::SetCacheBudget(). Less on a phone, where the memory of an application is counted.
*/
#if defined(__APPLE__) && TARGET_OS_IPHONE
#define NIDIUM_CACHE_BUDGET (96 * 1024 * 1024)
#else
#define NIDIUM_CACHE_BUDGET (256 * 1024 * 1024)
#endif
/* The pictures decoded by the CPU, before they are textures : never more than this of the budget */
#define NIDIUM_CACHE_DECODED_MAX (32 * 1024 * 1024)

/* Samples per pixel, for what is antialiased with multisampling */
#define NIDIUM_SKIA_MSAA_SAMPLES 8

/*
    Without multisampling, paths bigger than this area are drawn by the CPU (it's the
    limit used by AtlasPathRenderer). One takes ~0.2ms.
*/
#define NIDIUM_BIG_PATH_AREA (256 * 256)
#define NIDIUM_MAX_BIG_PATHS_PER_FRAME 10

/* The font of a canvas that asked for none */
#ifdef _WIN32
#define NIDIUM_DEFAULT_FONT "Segoe UI"
#else
#define NIDIUM_DEFAULT_FONT "sans-serif"
#endif

#if defined(__linux__) && !defined(UINT32_MAX)
#define UINT32_MAX 4294967295u
#endif

#include "include/core/SkBlurTypes.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkColorFilter.h"
#include "include/core/SkData.h"
#include "include/core/SkFontMetrics.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkGraphics.h"
#include "include/core/SkImage.h"
#include "include/core/SkMaskFilter.h"
#include "include/core/SkMatrix.h"
#include "include/core/SkRRect.h"
#include "include/core/SkTypeface.h"
#include "include/effects/SkDashPathEffect.h"
#include "include/effects/SkImageFilters.h"
#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrContextOptions.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/GrRecordingContext.h"
#include "include/gpu/ganesh/SkSurfaceGanesh.h"
#include "include/gpu/ganesh/gl/GrGLBackendSurface.h"
#include "include/gpu/ganesh/gl/GrGLDirectContext.h"
#include "include/gpu/ganesh/gl/GrGLInterface.h"
#include "include/utils/SkParse.h"
#ifdef NIDIUM_WINDOW_RENDERER
#include "Graphics/WindowRenderer.h"
#endif
#ifdef __APPLE__
#include "include/ports/SkFontMgr_mac_ct.h"
#elif defined(_WIN32)
#include "Core/Port.h"
#include "include/ports/SkTypeface_win.h"
#else
#include "include/ports/SkFontMgr_fontconfig.h"
#include "include/ports/SkFontScanner_FreeType.h"
#endif

#include "Interface/SystemInterface.h"

#include "Graphics/Image.h"
#include "Graphics/Gradient.h"
#include "Graphics/GLContext.h"
#include "Binding/JSDocument.h"
#include "Binding/JSCanvas2DContext.h"
#include "Core/Port.h"

using Nidium::Core::PtrAutoDelete;
using Nidium::Core::Path;
using Nidium::Interface::SystemInterface;
using Nidium::IO::Stream;
using Nidium::Binding::JSDocument;
using Nidium::Binding::JSCanvasPattern;
using Nidium::Frontend::Context;

namespace Nidium {
namespace Graphics {

static void ApplyCacheBudget(SkiaGPU *gr);

/* The first one with a mode is the name globalCompositeOperation gives back */
static const struct
{
    const char *str;
    SkBlendMode mode;
} nidium_blend_mode[] = { { "source-over", SkBlendMode::kSrcOver },
                          { "source-in", SkBlendMode::kSrcIn },
                          { "source-out", SkBlendMode::kSrcOut },
                          { "source-atop", SkBlendMode::kSrcATop },
                          { "destination-over", SkBlendMode::kDstOver },
                          { "destination-in", SkBlendMode::kDstIn },
                          { "destination-out", SkBlendMode::kDstOut },
                          { "destination-atop", SkBlendMode::kDstATop },
                          { "lighter", SkBlendMode::kPlus },
                          { "copy", SkBlendMode::kSrc },
                          { "xor", SkBlendMode::kXor },
                          { "multiply", SkBlendMode::kMultiply },
                          { "screen", SkBlendMode::kScreen },
                          { "overlay", SkBlendMode::kOverlay },
                          { "darken", SkBlendMode::kDarken },
                          { "darker", SkBlendMode::kDarken },
                          { "lighten", SkBlendMode::kLighten },
                          { "color-dodge", SkBlendMode::kColorDodge },
                          { "color-burn", SkBlendMode::kColorBurn },
                          { "hard-light", SkBlendMode::kHardLight },
                          { "soft-light", SkBlendMode::kSoftLight },
                          { "difference", SkBlendMode::kDifference },
                          { "exclusion", SkBlendMode::kExclusion },
                          { "hue", SkBlendMode::kHue },
                          { "saturation", SkBlendMode::kSaturation },
                          { "color", SkBlendMode::kColor },
                          { "luminosity", SkBlendMode::kLuminosity } };

// {{{ Static funcs and macros
/* Current SkPaint (change during a this::save()/restore()) */
#define PAINT (&m_State->m_Paint)
#define PAINT_STROKE (&m_State->m_PaintStroke)
#define FONT (&m_State->m_Font)

static inline double calcHue(double temp1, double temp2, double hueVal)
{
    if (hueVal < 0.0)
        hueVal++;
    else if (hueVal > 1.0)
        hueVal--;

    if (hueVal * 6.0 < 1.0) return temp1 + (temp2 - temp1) * hueVal * 6.0;
    if (hueVal * 2.0 < 1.0) return temp2;
    if (hueVal * 3.0 < 2.0)
        return temp1 + (temp2 - temp1) * (2.0 / 3.0 - hueVal) * 6.0;

    return temp1;
}

/* Convert the blur of a shadow to the standard deviation expected by Skia */
static inline SkScalar BlurToSigma(double blur)
{
    return blur > 0 ? 0.57735f * blur + 0.5f : 0;
}

static inline bool isBreakable(const unsigned char c)
{
    return (c == ' ' || c == '.' || c == ',' || c == '-' /*|| c == 0xAD*/);
}

/* The ratio a context has when none is given : the one of the display */
static float RatioOr(float ratio)
{
    return ratio > 0 ? ratio : SystemInterface::GetInstance()->backingStorePixelRatio();
}

SkiaContext::SkiaContext(std::shared_ptr<CanvasSurface> surface, float ratio)
    : m_InFramebuffer(false), m_State(new struct _State),
      m_CSurface(surface), m_Ratio(ratio), m_FontSkew(-0.25)
{
    this->init();

    surface.get()->attachToSkiaContext(this);
}

SkiaContext::SkiaContext(SkISize size, float ratio)
    : m_InFramebuffer(false), m_State(new struct _State),
      m_RecordSize(size), m_Ratio(ratio), m_FontSkew(-0.25)
{
    this->beginRecording(nullptr);
    this->init();
}

void SkiaContext::init()
{
    scale(m_Ratio, m_Ratio);

    initPaints();

    this->setSmooth(true);
}

// {{{ Recording
/*
    A record that is given to the compositor too many times without having
    been cleared is the one of a canvas drawn bit by bit : it needs a surface.
*/
#define NIDIUM_MAX_RECORD_APPENDS 4

/*
    A record is kept drawn in a texture when what it draws costs this much
    (see willDraw() : a path or a shadow is enough) and when it was composed
    this number of frames without any change.
*/
#define NIDIUM_RECORD_CACHE_COST 8
#define NIDIUM_RECORD_CACHE_FRAMES 3
/*
    Its texture is given back when it wasn't composed for this number of
    frames : a long list that scrolls keeps the textures of the rows in
    sight, as the surfaces (CanvasSurface::canBeClaimed()).
*/
#define NIDIUM_RECORD_CACHE_KEEP_FRAMES 3
#define NIDIUM_RECORD_COST_SHADOW 8

SkiaContext *SkiaContext::CreateRecording(int width, int height, float ratio)
{
    ratio = RatioOr(ratio);

    return new SkiaContext(SkISize::Make(ceilf(nidium_max(width, 1) * ratio),
                                         ceilf(nidium_max(height, 1) * ratio)), ratio);
}

void SkiaContext::beginRecording(sk_sp<SkPicture> content, float scale)
{
    m_Recorder     = std::make_unique<SkPictureRecorder>();
    m_RecordCanvas = m_Recorder->beginRecording(SkRect::Make(m_RecordSize));

    if (content) {
        const SkMatrix matrix = SkMatrix::Scale(scale, scale);

        m_RecordCanvas->drawPicture(content, scale == 1 ? nullptr : &matrix, nullptr);
    }
}

void SkiaContext::restoreCanvasState(SkCanvas *canvas, const SkM44 &matrix)
{
    std::vector<struct _State *> states;

    for (struct _State *state = m_State; state; state = state->next) {
        states.push_back(state);
    }

    /* From the first state to the current one */
    for (auto it = states.rbegin(); it != states.rend(); ++it) {
        struct _State *state = *it;

        /* The clips are in the coordinates of the surface */
        canvas->resetMatrix();
        for (size_t i = state->m_InheritedClips; i < state->m_Clips.size(); i++) {
            canvas->clipPath(state->m_Clips[i], true);
        }

        if (state != m_State) {
            /* restore() will give this matrix back */
            canvas->setMatrix(state->m_SavedMatrix);
            canvas->save();
        }
    }

    canvas->setMatrix(matrix);
}

sk_sp<SkPicture> SkiaContext::picture()
{
    if (!m_Recorder) {
        return nullptr;
    }

    if (m_RecordDirty || !m_Record.picture) {
        if (m_Record.picture && ++m_RecordAppends > NIDIUM_MAX_RECORD_APPENDS) {
            this->useSurface();

            return nullptr;
        }

        SkM44 matrix = m_RecordCanvas->getLocalToDevice();

        /*
            A record can't be read while it's written : this one ends, and
            the next one starts with it.
        */
        const sk_sp<SkPicture> before = m_Record.picture;

        m_Record.picture = m_Recorder->finishRecordingAsPicture();
        m_RecordDirty    = false;

        m_Record.changed(before.get());

        this->beginRecording(m_Record.picture);
        this->restoreCanvasState(m_RecordCanvas, matrix);
    }

    return m_Record.picture;
}

CanvasRecord SkiaContext::takeRecord()
{
    CanvasRecord record;

    if (m_Recorder) {
        std::swap(record, m_Record);

        const sk_sp<SkPicture> before = record.picture;

        record.picture = m_Recorder->finishRecordingAsPicture();
        record.changed(before.get());

        m_RecordCanvas = nullptr;
        m_Recorder.reset();
    }

    return record;
}

/*
    The records drawn in a texture, by picture : a record is copied (a box
    takes the one of its context), the texture goes with its picture. Never
    destroyed : the process ends without running destructors, Skia first.
*/
struct RecordImage
{
    sk_sp<SkImage> image;
    /* The last frame it was composed, see CanvasRecord::Sweep() */
    uint64_t used;
};

static std::unordered_map<uint32_t, RecordImage> &RecordImages()
{
    static auto *images = new std::unordered_map<uint32_t, RecordImage>();

    return *images;
}

static uint64_t g_RecordFrame = 0;
/* The pixels a texture can have : two windows, as what moves as a whole (Context::canKeep()) */
static float g_MostRecordPixels = 0;
/* What every GPU can do, a side */
static constexpr float kMostRecordSide = 8192;

sk_sp<SkImage> CanvasRecord::image() const
{
    if (!picture) {
        return nullptr;
    }

    auto found = RecordImages().find(picture->uniqueID());

    if (found == RecordImages().end()) {
        return nullptr;
    }

    found->second.used = g_RecordFrame;

    return found->second.image;
}

void CanvasRecord::changed(const SkPicture *before)
{
    if (before && before != picture.get()) {
        RecordImages().erase(before->uniqueID());
    }

    frames = 0;
}

void CanvasRecord::Sweep(int width, int height)
{
    auto &images = RecordImages();

    g_RecordFrame++;
    g_MostRecordPixels = 2.f * width * height;

    for (auto it = images.begin(); it != images.end();) {
        if (it->second.used + NIDIUM_RECORD_CACHE_KEEP_FRAMES < g_RecordFrame) {
            /* Back to Skia, for the next texture of that size */
            it = images.erase(it);
        } else {
            ++it;
        }
    }
}

sk_sp<SkImage> CanvasRecord::cache(bool translucent)
{
    if (!picture) {
        return nullptr;
    }

    if (sk_sp<SkImage> kept = this->image()) {
        return kept;
    }

    /* Still for a few frames (and it stays so when its texture was given back) */
    if (frames < NIDIUM_RECORD_CACHE_FRAMES) {
        frames++;

        return nullptr;
    }

    /* Translucent, it's drawn in a layer at each frame unless it's one shape */
    if (cost < NIDIUM_RECORD_CACHE_COST && !(translucent && this->needsLayer())) {
        return nullptr;
    }

    SkiaGPU *gr = SkiaContext::GetGrContext();
    /* The size of the surface the canvas would have */
    const SkRect bounds = picture->cullRect();

    /* Most of a very large one is out of the window : drawing it costs what shows of it */
    if (!gr || bounds.width() * bounds.height() > g_MostRecordPixels || bounds.width() > kMostRecordSide
        || bounds.height() > kMostRecordSide) {
        return nullptr;
    }

    /* The image keeps the texture, which goes back to Skia with it */
    sk_sp<SkSurface> surface = MakeGPUSurface(
        gr, SkImageInfo::MakeN32Premul(static_cast<int>(bounds.width()), static_cast<int>(bounds.height())), true, false);

    if (!surface) {
        return nullptr;
    }

    surface->getCanvas()->clear(0x00000000);
    surface->getCanvas()->drawPicture(picture);

    sk_sp<SkImage> image = ImageOfSurface(surface.get());

    RecordImages()[picture->uniqueID()] = RecordImage{ image, g_RecordFrame };

    return image;
}

bool SkiaContext::useSurface()
{
    if (!m_Recorder) {
        return true;
    }

    SkiaGPU *gr = GetGrContext();
    std::shared_ptr<CanvasSurface> surface;

    if (gr) {
        surface = CanvasSurface::Create(m_RecordSize.width(), m_RecordSize.height(), gr);
    }

    if (!surface) {
        ndm_logf(NDM_LOG_ERROR, "SkiaContext", "Failed to create a surface of %dx%d",
                 m_RecordSize.width(), m_RecordSize.height());
        return false;
    }

    SkM44 matrix             = m_RecordCanvas->getLocalToDevice();
    sk_sp<SkPicture> content = m_Recorder->finishRecordingAsPicture();

    m_RecordCanvas = nullptr;
    m_Recorder.reset();
    const sk_sp<SkPicture> before = m_Record.picture;

    m_Record.picture.reset();
    m_Record.changed(before.get());
    m_RecordDirty = false;

    m_CSurface       = surface;
    surface->attachToSkiaContext(this);

    SkCanvas *canvas = getCanvas();

    canvas->clear(0x00000000);
    canvas->drawPicture(content);

    this->restoreCanvasState(canvas, matrix);

    return true;
}

void SkiaContext::clear(uint32_t color)
{
    if (m_Recorder) {
        if (this->hasClip()) {
            /* Only a part is cleared */
            this->useSurface();
        } else {
            /* What was drawn is forgotten */
            SkM44 matrix = m_RecordCanvas->getLocalToDevice();

            this->beginRecording(nullptr);
            this->restoreCanvasState(m_RecordCanvas, matrix);

            const sk_sp<SkPicture> before = m_Record.picture;

            m_Record        = CanvasRecord();
            m_RecordAppends = 0;
            m_Record.changed(before.get());
            m_RecordDirty   = true;

            if (color == 0x00000000) {
                return;
            }
        }
    }

    getCanvas()->clear(color);
}
// }}}

SkColor
makeRGBAFromHSLA(double hue, double saturation, double lightness, double alpha)
{
    const double scaleFactor = nextafter(256.0, 0.0);

    if (!saturation) {
        int greyValue = static_cast<int>(lightness * scaleFactor);
        return SkColorSetARGB(static_cast<int>(alpha * scaleFactor), greyValue,
                              greyValue, greyValue);
    }

    double temp2 = lightness < 0.5
                       ? lightness * (1.0 + saturation)
                       : lightness + saturation - lightness * saturation;
    double temp1 = 2.0 * lightness - temp2;

    return SkColorSetARGB(
        static_cast<int>(alpha * scaleFactor),
        static_cast<int>(calcHue(temp1, temp2, hue + 1.0 / 3.0) * scaleFactor),
        static_cast<int>(calcHue(temp1, temp2, hue) * scaleFactor),
        static_cast<int>(calcHue(temp1, temp2, hue - 1.0 / 3.0) * scaleFactor));
}

/*
    The arguments of a color function of CSS : up to 4 numbers, separated
    by commas, spaces or a slash, each one a percentage or not (a unit is
    skipped : hues are degrees). 0 when it can't be read.
*/
static int ParseColorArgs(const char *str, double values[4], bool percent[4])
{
    const char *p = strchr(str, '(');
    int count     = 0;

    if (!p) {
        return 0;
    }

    for (p++; *p && *p != ')';) {
        if (*p == ' ' || *p == '\t' || *p == ',' || *p == '/') {
            p++;
            continue;
        }

        char *end;
        double value = strtod(p, &end);

        if (end == p || count == 4 || !std::isfinite(value)) {
            return 0;
        }

        p              = end;
        percent[count] = (*p == '%');

        if (*p == '%') {
            p++;
        } else {
            while (isalpha(static_cast<unsigned char>(*p))) {
                p++;
            }
        }

        values[count++] = value;
    }

    return count;
}

static double ColorAlpha(int count, const double values[4], const bool percent[4])
{
    if (count < 4) {
        return 1.;
    }

    /* (The macro takes a value, not an expression) */
    double alpha = percent[3] ? values[3] / 100. : values[3];

    return nidium_clamp(alpha, 0., 1.);
}

static int HexDigit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;

    return -1;
}

/*
    A color of CSS : #rgb, #rgba, #rrggbb, #rrggbbaa, rgb() and hsl() (with
    commas or spaces, an alpha that is a number or a percentage ; the
    saturation and the lightness are percentages, with the sign or
    without), the names, "transparent". Black when it can't be read, and
    transparent black for a function that can't.
*/
uint32_t SkiaContext::ParseColor(const char *str)
{
    SkColor color = SK_ColorBLACK;
    double values[4];
    bool percent[4];

    while (*str == ' ' || *str == '\t') {
        str++;
    }

    if (str[0] == '#') {
        int digits[8];
        int count = 0;

        for (const char *p = str + 1; *p && *p != ' '; p++, count++) {
            if (count == 8 || (digits[count] = HexDigit(*p)) < 0) {
                return color;
            }
        }

        switch (count) {
            case 3:
            case 4:
                return SkColorSetARGB(count == 4 ? digits[3] * 17 : 255, digits[0] * 17,
                                      digits[1] * 17, digits[2] * 17);
            case 6:
            case 8:
                return SkColorSetARGB(count == 8 ? digits[6] * 16 + digits[7] : 255,
                                      digits[0] * 16 + digits[1], digits[2] * 16 + digits[3],
                                      digits[4] * 16 + digits[5]);
            default:
                return color;
        }
    }

    if (strncasecmp(str, "rgb", 3) == 0) {
        int count = ParseColorArgs(str, values, percent);

        if (count < 3) {
            return 0;
        }

        auto channel = [&](int i) {
            double value = percent[i] ? values[i] * 2.55 : values[i];

            return static_cast<int>(lround(nidium_clamp(value, 0., 255.)));
        };

        return SkColorSetARGB(static_cast<int>(lround(ColorAlpha(count, values, percent) * 255.)),
                              channel(0), channel(1), channel(2));
    }

    if (strncasecmp(str, "hsl", 3) == 0) {
        int count = ParseColorArgs(str, values, percent);

        if (count < 3) {
            ndm_log(NDM_LOG_WARN, "Canvas", "Couldn't parse color");
            return 0;
        }

        double hue        = fmod(values[0], 360.);
        double saturation = values[1] / 100., lightness = values[2] / 100.;

        return makeRGBAFromHSLA((hue < 0 ? hue + 360. : hue) / 360.,
                                nidium_clamp(saturation, 0., 1.),
                                nidium_clamp(lightness, 0., 1.),
                                ColorAlpha(count, values, percent));
    }

    if (strncasecmp(str, "transparent", 11) == 0) {
        return 0;
    }

    SkParse::FindColor(str, &color);

    return color;
}

SkFontMgr *SkiaContext::GetFontMgr()
{
#ifdef __APPLE__
    static sk_sp<SkFontMgr> fontMgr = SkFontMgr_New_CoreText(nullptr);
#elif defined(_WIN32)
    static sk_sp<SkFontMgr> fontMgr = SkFontMgr_New_DirectWrite();
#else
    static sk_sp<SkFontMgr> fontMgr
        = SkFontMgr_New_FontConfig(nullptr, SkFontScanner_Make_FreeType());
#endif

    return fontMgr.get();
}

#ifdef _WIN32
/* What the system has for text that is antialiased with grays : 1 unless the user changed it. Skia has 0.5 */
static float SystemTextContrast()
{
    Microsoft::WRL::ComPtr<IDWriteFactory> factory;
    Microsoft::WRL::ComPtr<IDWriteRenderingParams> params;
    Microsoft::WRL::ComPtr<IDWriteRenderingParams1> grays;

    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown **>(factory.GetAddressOf())))
        || FAILED(factory->CreateRenderingParams(&params)) || FAILED(params.As(&grays))) {
        return 1;
    }

    return std::clamp(grays->GetGrayscaleEnhancedContrast(), SkSurfaceProps::kMinContrastInclusive,
                      SkSurfaceProps::kMaxContrastInclusive);
}
#endif

SkSurfaceProps TextSurfaceProps(uint32_t flags)
{
#ifdef _WIN32
    static const float contrast = SystemTextContrast();

    /* Not the gamma of the system : with the one of Skia the text is as in the browsers (notes/skia.md) */
    return SkSurfaceProps(flags, kUnknown_SkPixelGeometry, contrast, SK_GAMMA_EXPONENT);
#else
    return SkSurfaceProps(flags, kUnknown_SkPixelGeometry);
#endif
}

sk_sp<SkTypeface> SkiaContext::CreateTypeface(const void *data, size_t len)
{
    return GetFontMgr()->makeFromData(SkData::MakeWithCopy(data, len));
}

void SkiaContext::initPaints()
{
    static sk_sp<SkTypeface> defaultTypeface
        = GetFontMgr()->legacyMakeTypeface(NIDIUM_DEFAULT_FONT, SkFontStyle());

    for (SkPaint *paint : { PAINT, PAINT_STROKE }) {
        paint->setColor(SK_ColorBLACK);
        paint->setAntiAlias(true);
        paint->setDither(true);
    }

    PAINT->setStyle(SkPaint::kFill_Style);
    PAINT_STROKE->setStyle(SkPaint::kStroke_Style);

    FONT->setTypeface(defaultTypeface);
    FONT->setEdging(SkFont::Edging::kAntiAlias);
    FONT->setSubpixel(true);
    FONT->setForceAutoHinting(true);
#ifdef __APPLE__
    /* CoreText doesn't hint. For Skia anything else than kNone means bolder glyphs */
    FONT->setHinting(SkFontHinting::kNone);
#elif defined(_WIN32)
    /* DirectWrite aligns the glyphs with the lines of pixels, and leaves their width */
    FONT->setHinting(SkFontHinting::kSlight);
#else
    FONT->setHinting(SkFontHinting::kFull);
#endif

    this->setLineWidth(1);
    this->setMiterLimit(10);
}

SkiaContext *SkiaContext::CreateWithTextureBackend(Frontend::Context *fctx,
                                                    int width, int height,
                                                    float ratio)
{
    ratio = RatioOr(ratio);

    SkiaGPU *gr = GetGrContext(fctx);

    if (!gr) {
        ndm_log(NDM_LOG_ERROR, "SkiaContext", "Can't resolve GrContext");
        return nullptr;
    }

    std::shared_ptr<CanvasSurface> cs = CanvasSurface::Create(ceilf(width * ratio), ceilf(height * ratio), gr);

    if (!cs) {
        ndm_logf(NDM_LOG_ERROR, "SkiaContext", "Faield to create CanvasSurface -> CanvasSurface::Create(%f, %f)", ceilf(width * ratio), ceilf(height * ratio));
        return nullptr;
    }

    SkiaContext *skcontext = new SkiaContext(cs, ratio);

    /* New canvas are transparent */
    skcontext->getCanvas()->clear(0x00000000);


    return skcontext;
}

sk_sp<SkSurface> SkiaContext::CreateGLSurface(int width, int height,
    Frontend::Context *fctx, int fbo)
{
    SkiaGPU *gr = GetGrContext(fctx);

    if (!gr) {
        ndm_log(NDM_LOG_ERROR, "SkiaContext", "Can't resolve GrContext");
        return nullptr;
    }

#ifdef NIDIUM_WINDOW_RENDERER
    /* The next image of the window, which has its size */
    Graphics::WindowRenderer *renderer = Interface::__NidiumUI->getWindowRenderer();

    return renderer ? renderer->nextSurface(gr) : nullptr;
#else
    GrGLFramebufferInfo info;

    info.fFBOID  = fbo;
    info.fFormat = GL_RGBA8;

    return SkSurfaces::WrapBackendRenderTarget(
        gr, GrBackendRenderTargets::MakeGL(width, height, 0, 0, info),
        kBottomLeft_GrSurfaceOrigin, kRGBA_8888_SkColorType, nullptr, nullptr);
#endif
}

#ifdef NIDIUM_WINDOW_RENDERER
bool SkiaContext::useNextWindowSurface(SkRegion *dirty)
{
    if (!m_InFramebuffer || !m_CSurface) {
        return false;
    }

    SkiaGPU *gr                = GetGrContext();
    Graphics::WindowRenderer *renderer = Interface::__NidiumUI->getWindowRenderer();
    sk_sp<SkSurface> surface           = (gr && renderer) ? renderer->nextSurface(gr, dirty) : nullptr;

    if (!surface) {
        return false;
    }

    m_CSurface->setSurface(surface);

    return true;
}
#endif

SkiaContext *SkiaContext::CreateWithFBOBackend(Frontend::Context *fctx,
                                               int width, int height, uint32_t fbo)
{
    float ratio = Interface::SystemInterface::GetInstance()->backingStorePixelRatio();

    sk_sp<SkSurface> surface = CreateGLSurface(ceilf(width * ratio), ceilf(height * ratio), fctx, fbo);

    if (!surface) {
        ndm_log(NDM_LOG_ERROR, "SkiaContext", "Can't create surface");
        return nullptr;
    }

    std::shared_ptr<CanvasSurface> cs = CanvasSurface::Wrap(width, height, surface);

    SkiaContext *skcontext = new SkiaContext(cs, ratio);

    /* Base FBO is white */
    skcontext->getCanvas()->clear(0xffffffff);
    skcontext->m_InFramebuffer = true;

    return skcontext;
}

sk_sp<SkiaGPU> SkiaContext::CreateGrContext(Frontend::Context *fctx)
{
    GrContextOptions options;

    options.fInternalMultisampleCount = NIDIUM_SKIA_MSAA_SAMPLES;

#ifdef NIDIUM_WINDOW_RENDERER
    Graphics::WindowRenderer *renderer = fctx->getUI() ? fctx->getUI()->getWindowRenderer() : nullptr;

    sk_sp<SkiaGPU> context = renderer ? renderer->createGrContext(options) : nullptr;
#else
    /* The context of the window, as the GLState of the application has it, but it outlives the application */
    static GLContext *window
        = new GLContext(fctx->getUI(), fctx->getUI()->getGLContext(), false);

    sk_sp<SkiaGPU> context
        = GrDirectContexts::MakeGL(window->iface(), options);
#endif

    if (context) {
        ApplyCacheBudget(context.get());
    }

    return context;
}

uint32_t SkiaContext::getOpenGLTextureId()
{
#ifdef NIDIUM_WINDOW_RENDERER
    return 0;
#endif
    GrGLTextureInfo info;
    GrBackendTexture texture = SkSurfaces::GetBackendTexture(
        getSurface().get(), SkSurfaces::BackendHandleAccess::kFlushRead);

    if (!texture.isValid() || !GrBackendTextures::GetGLTextureInfo(texture, &info)) {
        return 0;
    }

    return info.fID;
}

SkiaGPU *SkiaContext::GetGrContext(Frontend::Context *fctx)
{
    Frontend::LocalContext *lc = Frontend::LocalContext::Get();
    SkiaGPU *gr        = lc->getGrContext();

    if (!gr && fctx != nullptr) {
        /* Lives as long as the process, like the main GL context */
        gr = CreateGrContext(fctx).release();
        lc->setGrContext(gr);
    }

    return gr;
}

static uint32_t g_DeviceGeneration = 0;

uint32_t SkiaContext::DeviceGeneration()
{
    return g_DeviceGeneration;
}

#ifdef NIDIUM_GRAPHITE
SkiaGPU *SkiaContext::ReplaceGrContext(Frontend::Context *fctx)
{
    Frontend::LocalContext *lc = Frontend::LocalContext::Get();

    g_DeviceGeneration++;
    RecordImages().clear();

    if (SkiaGPU *lost = lc->getGrContext()) {
        /* Its reference stays, see abandon() */
        lost->abandon();
        lc->setGrContext(nullptr);
    }

    return GetGrContext(fctx);
}
#endif

void SkiaContext::surfaceReplaced(const SkM44 &matrix)
{
    this->restoreCanvasState(this->getCanvas(), matrix);

    if (m_Attached2DContext) {
        m_Attached2DContext->contextIsRestored();
    }
}

void SkiaContext::recordAgain(sk_sp<SkPicture> content, const SkM44 &matrix, float scale)
{
    this->beginRecording(content, scale);
    this->restoreCanvasState(m_RecordCanvas, matrix);

    const sk_sp<SkPicture> before = m_Record.picture;

    m_Record.picture.reset();
    m_Record.changed(before.get());
    m_RecordDirty = true;
}

void SkiaContext::setPixelRatio(float ratio)
{
    if (ratio <= 0 || ratio == m_Ratio) {
        return;
    }

    const float by       = ratio / m_Ratio;
    const SkM44 scale    = SkM44::Scale(by, by);
    const SkMatrix bigger = SkMatrix::Scale(by, by);
    const SkM44 matrix   = scale * getCanvas()->getLocalToDevice();

    m_Ratio = ratio;

    /* What is in the coordinates of the surface */
    for (struct _State *state = m_State; state; state = state->next) {
        for (SkPath &clip : state->m_Clips) {
            clip = clip.makeTransform(bigger);
        }

        state->m_SavedMatrix = scale * state->m_SavedMatrix;
    }

    if (m_CurrentPath) {
        m_CurrentPath->transform(bigger);
        m_Shape.verbs = 0;
    }

    if (m_Recorder) {
        sk_sp<SkPicture> content = m_Recorder->finishRecordingAsPicture();

        m_RecordSize = SkISize::Make(ceilf(m_RecordSize.width() * by), ceilf(m_RecordSize.height() * by));
        this->recordAgain(content, matrix, by);
    } else if (m_InFramebuffer) {
        /* The next image of the window takes its matrix from this one */
        getCanvas()->setMatrix(matrix);
    } else if (m_CSurface && m_CSurface->rescale(by)) {
        this->restoreCanvasState(getCanvas(), matrix);
    }
}

void SkiaContext::resetGrBackendContext(uint32_t flag)
{
#ifndef NIDIUM_GRAPHITE
    GetGrContext()->resetContext(flag ? flag : kAll_GrBackendState);
#endif
}

bool SkiaContext::setSize(float width, float height)
{
    if (isnan(width) || isnan(height)) {
        ndm_logf(NDM_LOG_ERROR, "Canvas", "(BIND_GL) Can't create new surface of size %fx%f", width, height);
        return false;
    }
    float ratio = m_Ratio;

    width = nidium_max(width, 1);
    height = nidium_max(height, 1);

    /* A size on the pixels (CanvasHandler::HasFractionalPixels()) isn't exactly a whole number of them */
    int rwidth = ceilf(width * ratio - 0.001f);
    int rheight = ceilf(height * ratio - 0.001f);

    if (m_Recorder) {
        SkISize size = SkISize::Make(rwidth, rheight);

        if (size != m_RecordSize) {
            /* A new record of this size, with what was drawn */
            SkM44 matrix             = m_RecordCanvas->getLocalToDevice();
            sk_sp<SkPicture> content = m_Recorder->finishRecordingAsPicture();

            m_RecordSize = size;

            this->recordAgain(content, matrix);
        }

        return true;
    }

    sk_sp<SkSurface> newSurface;

    if (m_InFramebuffer) {
#ifdef NIDIUM_WINDOW_RENDERER
        /* The surface is an image of the window, which has its size */
        this->useNextWindowSurface();
#else
        newSurface = CreateGLSurface(rwidth, rheight, nullptr);
        m_CSurface.get()->replaceSurface(newSurface, width, height);
#endif

    } else {
        const SkM44 matrix = getCanvas()->getLocalToDevice();

        if (m_CSurface->resize(rwidth, rheight)) {
            /* Its clips and what save() kept too */
            this->restoreCanvasState(getCanvas(), matrix);
        }
    }

    return true;
}


void SkiaContext::clearRect(double x, double y, double width, double height)
{
    SkRect r;
    SkPaint clearPaint;

    r.setXYWH(SkDoubleToScalar(x), SkDoubleToScalar(y), SkDoubleToScalar(width),
              SkDoubleToScalar(height));

    clearPaint.setStyle(SkPaint::kFill_Style);
    clearPaint.setARGB(0, 0, 0, 0);
    clearPaint.setBlendMode(SkBlendMode::kClear);

    if (m_Recorder) {
        SkMatrix matrix = getMatrix();

        /* The whole canvas is the same as clear(), a part needs pixels */
        if (!this->hasClip() && matrix.rectStaysRect()
            && matrix.mapRect(r).contains(SkRect::Make(m_RecordSize))) {
            this->clear(0x00000000);
            return;
        }

        this->useSurface();
    }

    getCanvas()->drawRect(r, clearPaint);
}

SkMatrix SkiaContext::getMatrix() const
{
    return getCanvas()->getLocalToDeviceAs3x3();
}

template <typename F>
void SkiaContext::drawWithShadow(const SkPaint &paint, F draw)
{
    const Shadow_t &shadow = m_State->m_Shadow;
    SkCanvas *canvas       = getCanvas();

    this->willDraw();

    if (shadow.m_Blur > 0 && SkColorGetA(shadow.m_Color) != 0) {
        SkPaint shadowPaint(paint);

        this->willDraw(NIDIUM_RECORD_COST_SHADOW);

        shadowPaint.setColor(shadow.m_Color);
        shadowPaint.setAlphaf(shadowPaint.getAlphaf() * paint.getAlphaf());
        shadowPaint.setShader(nullptr);
        shadowPaint.setMaskFilter(SkMaskFilter::MakeBlur(
            kNormal_SkBlurStyle, BlurToSigma(shadow.m_Blur * m_Ratio), false));

        canvas->save();
        /*
            Neither the offset nor the blur are affected by the transformation
            of the application : they are units of the canvas, here in pixels
        */
        canvas->setMatrix(getMatrix().postTranslate(shadow.m_X * m_Ratio, shadow.m_Y * m_Ratio));
        draw(canvas, shadowPaint);
        canvas->restore();
    }

    draw(canvas, paint);
}

void SkiaContext::beginPath()
{
    m_CurrentPath = std::make_unique<SkPathBuilder>();
    m_Shape.verbs = 0;
}

/* |rrect| is what was just added to a path that had nothing */
void SkiaContext::setShape(const SkRRect &rrect)
{
    m_Shape.rrect = rrect;
    m_Shape.verbs = static_cast<int>(m_CurrentPath->verbs().size());
}

SkPath SkiaContext::getPath(bool stroked) const
{
    const SkSpan<const SkPathVerb> verbs = m_CurrentPath->verbs();
    const int more                       = static_cast<int>(verbs.size()) - m_Shape.verbs;

    /* Closed again after a circle : nothing, but a dot at its start when it's stroked with caps */
    if (m_Shape.verbs > 0
        && (more == 0 || (more == 1 && !stroked && verbs.back() == SkPathVerb::kClose))) {
        return SkPath::RRect(m_Shape.rrect);
    }

    return m_CurrentPath->snapshot();
}

void SkiaContext::moveTo(double x, double y)
{
    if (!m_CurrentPath) {
        beginPath();
    }

    m_CurrentPath->moveTo(getMatrix().mapPoint(SkPoint::Make(x, y)));
}

void SkiaContext::lineTo(double x, double y)
{
    if (!m_CurrentPath) {
        beginPath();
    }

    SkPoint pt = getMatrix().mapPoint(SkPoint::Make(x, y));

    if (!m_CurrentPath->countPoints()) {
        m_CurrentPath->moveTo(pt);
    } else {
        m_CurrentPath->lineTo(pt);
    }
}

void SkiaContext::mark(uint64_t frame)
{
    if (!m_CSurface) {
        return;
    }

    m_CSurface->mark(frame);

    this->updateMultisampling();
}

void SkiaContext::updateMultisampling()
{
    int bigPaths = m_BigPaths;
    m_BigPaths   = 0;

#ifdef NIDIUM_GRAPHITE
    /* Graphite draws the big paths with the GPU, whatever the surface */
    return;
#endif

    if (bigPaths < NIDIUM_MAX_BIG_PATHS_PER_FRAME || m_CSurface->hasMultisampling()
        || m_InFramebuffer) {
        return;
    }

    /* The clip and the saved states would be lost : wait for a frame without any */
    SkCanvas *canvas = getCanvas();

    if (m_State->next || canvas->getSaveCount() > 1 || !canvas->isClipRect()
        || canvas->getDeviceClipBounds() != SkIRect::MakeSize(canvas->getBaseLayerSize())) {
        return;
    }

    m_CSurface->setMultisampling(true);
}

void SkiaContext::drawCurrentPath(const SkPaint &paint, bool shadow, bool stroked)
{
    SkCanvas *canvas = getCanvas();
    /* The dashes start where the path does */
    SkPath path      = paint.getPathEffect() ? m_CurrentPath->snapshot() : this->getPath(stroked);
    SkPaint devicePaint(paint);
    SkMatrix inverse;

    /*
        A stroke has the transform of the time it's drawn (its width, its
        dashes), not the one its points were added with : the path goes
        back to the units of the context, and is drawn with its matrix.
    */
    if (stroked && !getMatrix().invert(&inverse)) {
        /* A scale of 0 : nothing is drawn */
        return;
    }

    /* Simple shapes have their own shaders, the others are drawn by the CPU */
    const bool simple = path.isRect(nullptr) || path.isOval(nullptr) || path.isRRect(nullptr);

    this->willDraw(simple ? 1 : CanvasRecord::kPathCost);

    SkRect bounds = path.getBounds();
    if (bounds.width() * bounds.height() > NIDIUM_BIG_PATH_AREA && !simple) {
        m_BigPaths++;
    }

    if (stroked) {
        path = path.makeTransform(inverse);
    } else if (paint.getShader()) {
        devicePaint.setShader(paint.getShader()->makeWithLocalMatrix(getMatrix()));
    }

    auto draw = [&path](SkCanvas *canvas, const SkPaint &paint) {
        SkRect rect;
        SkRRect rrect;

        /* A blur is a formula for these ones, and a layer that is blurred for a path, whatever it is */
        if (paint.getMaskFilter() && path.isRRect(&rrect)) {
            canvas->drawRRect(rrect, paint);
        } else if (paint.getMaskFilter() && path.isOval(&rect)) {
            canvas->drawOval(rect, paint);
        } else if (paint.getMaskFilter() && path.isRect(&rect)) {
            canvas->drawRect(rect, paint);
        } else {
            canvas->drawPath(path, paint);
        }
    };

    canvas->save();

    if (!stroked) {
        /* The matrix was already applied point by point */
        canvas->resetMatrix();
    }

    if (shadow) {
        drawWithShadow(devicePaint, draw);
    } else {
        draw(canvas, devicePaint);
    }

    canvas->restore();
}

void SkiaContext::fill()
{
    if (!m_CurrentPath) {
        return;
    }

    drawCurrentPath(*PAINT, true);
}

void SkiaContext::stroke()
{
    if (!m_CurrentPath) {
        return;
    }

    drawCurrentPath(*PAINT_STROKE, false, true);
}

void SkiaContext::closePath()
{
    if (!m_CurrentPath) {
        return;
    }

    m_CurrentPath->close();
}

void SkiaContext::clip()
{
    if (!m_CurrentPath) {
        return;
    }

    SkCanvas *canvas = getCanvas();
    SkM44 matrix     = canvas->getLocalToDevice();

    SkPath path      = this->getPath();

    /* The matrix was already applied point by point. Don't use save(), it has the clip */
    canvas->resetMatrix();
    canvas->clipPath(path, true);
    canvas->setMatrix(matrix);

    m_State->m_Clips.push_back(std::move(path));
}

void SkiaContext::rect(double x, double y, double width, double height)
{
    if (!m_CurrentPath) {
        beginPath();
    }

    const SkMatrix matrix = getMatrix();
    const SkRect rect     = SkRect::MakeXYWH(x, y, width, height);
    const bool alone      = m_CurrentPath->verbs().empty();

    m_CurrentPath->addPath(SkPath::Rect(rect), matrix);

    if (alone && matrix.rectStaysRect()) {
        this->setShape(SkRRect::MakeRect(matrix.mapRect(rect)));
    }
}

void SkiaContext::roundRect(double x, double y, double width, double height, double radius)
{
    if (!m_CurrentPath) {
        beginPath();
    }

    radius = std::max(std::min({ radius, width / 2, height / 2 }), 0.0);

    const SkMatrix matrix = getMatrix();
    const SkRRect rrect   = SkRRect::MakeRectXY(SkRect::MakeXYWH(x, y, width, height), radius, radius);
    const bool alone      = m_CurrentPath->verbs().empty();

    m_CurrentPath->addPath(SkPath::RRect(rrect), matrix);

    if (std::optional<SkRRect> mapped = alone ? rrect.transform(matrix) : std::nullopt) {
        this->setShape(*mapped);
    }
}

void SkiaContext::drawBoxShadow(double x, double y, double width, double height, double radius,
                                double offsetX, double offsetY, double blur, double spread,
                                uint32_t color, bool inset)
{
    SkRect box = SkRect::MakeXYWH(x, y, width, height);
    SkRRect shape = SkRRect::MakeRectXY(box, radius, radius);
    SkPaint paint;

    paint.setAntiAlias(true);
    paint.setColor(color);

    if (blur > 0) {
        /* The blur radius of CSS is twice the standard deviation */
        paint.setMaskFilter(SkMaskFilter::MakeBlur(kNormal_SkBlurStyle, blur / 2));
    }

    this->willDraw(blur > 0 ? NIDIUM_RECORD_COST_SHADOW : 1);

    SkCanvas *canvas = getCanvas();

    canvas->save();

    if (inset) {
        /* What is between the box and a hole of its shape, seen through the box */
        SkRRect hole = shape;
        SkScalar reach = blur * 2 + fabs(offsetX) + fabs(offsetY) + fabs(spread) + 1;

        hole.inset(spread, spread);
        hole.offset(offsetX, offsetY);

        canvas->clipRRect(shape, SkClipOp::kIntersect, true);
        canvas->drawDRRect(SkRRect::MakeRect(box.makeOutset(reach, reach)), hole, paint);
    } else {
        /* The shape, bigger and moved, seen around the box */
        SkRRect shadow = shape;

        shadow.outset(spread, spread);
        shadow.offset(offsetX, offsetY);

        canvas->clipRRect(shape, SkClipOp::kDifference, true);
        canvas->drawRRect(shadow, paint);
    }

    canvas->restore();
}

void SkiaContext::drawBoxBorders(double x, double y, double width, double height, double radius,
                                 const double widths[4], const uint32_t colors[4])
{
    const SkScalar top = std::max(widths[0], 0.0), right = std::max(widths[1], 0.0);
    const SkScalar bottom = std::max(widths[2], 0.0), left = std::max(widths[3], 0.0);
    const SkRect box   = SkRect::MakeXYWH(x, y, width, height);
    const SkRect inner = SkRect::MakeLTRB(box.fLeft + left, box.fTop + top,
                                          std::max(box.fRight - right, box.fLeft + left),
                                          std::max(box.fBottom - bottom, box.fTop + top));
    const SkScalar r = std::max(radius, 0.0);
    /* What is left of each corner inside the borders : top left, top right, bottom right, bottom left */
    SkVector radii[4] = { { r - left, r - top }, { r - right, r - top }, { r - right, r - bottom }, { r - left, r - bottom } };

    for (SkVector &corner : radii) {
        if (corner.fX <= 0 || corner.fY <= 0) {
            corner.set(0, 0);
        }
    }

    SkRRect outside = SkRRect::MakeRectXY(box, r, r), inside;

    inside.setRectRadii(inner, radii);

    SkPaint paint;
    paint.setAntiAlias(true);

    const bool same = colors[0] == colors[1] && colors[0] == colors[2] && colors[0] == colors[3];

    /* Before the canvas is asked for : it may be another one after */
    this->willDraw(r > 0 || !same ? CanvasRecord::kPathCost : 1, same);

    SkCanvas *canvas = getCanvas();

    if (same) {
        paint.setColor(colors[0]);
        canvas->drawDRRect(outside, inside, paint);
        return;
    }

    /*
        Where the sides of a corner meet inside the box : on the line from the corner of the box
        to the one of the inside, far enough to be past the curve of the inside
    */
    auto meet = [&](int corner, SkScalar horizontal, SkScalar vertical, SkScalar dx, SkScalar dy) {
        SkPoint at = { dx > 0 ? inner.fLeft : inner.fRight, dy > 0 ? inner.fTop : inner.fBottom };
        const SkVector curve = inside.radii(static_cast<SkRRect::Corner>(corner));

        if (curve.fX > 0 && curve.fY > 0 && (horizontal > 0 || vertical > 0)) {
            const SkScalar length = 1 / (horizontal / curve.fX + vertical / curve.fY);

            at.offset(dx * horizontal * length, dy * vertical * length);
        }

        return at;
    };

    const SkPoint in[4]  = { meet(SkRRect::kUpperLeft_Corner, left, top, 1, 1), meet(SkRRect::kUpperRight_Corner, right, top, -1, 1),
                             meet(SkRRect::kLowerRight_Corner, right, bottom, -1, -1),
                             meet(SkRRect::kLowerLeft_Corner, left, bottom, 1, -1) };
    const SkPoint out[4] = { { box.fLeft, box.fTop }, { box.fRight, box.fTop }, { box.fRight, box.fBottom }, { box.fLeft, box.fBottom } };
    bool opaque = true;

    for (int side = 0; side < 4; side++) {
        opaque = opaque && (widths[side] <= 0 || SkColorGetA(colors[side]) == 255);
    }

    canvas->save();
    /* Between the two shapes */
    canvas->clipRRect(outside, SkClipOp::kIntersect, true);
    canvas->clipRRect(inside, SkClipOp::kDifference, true);

    /* Sides that are all opaque touch without a seam ; next to nothing, their end is smooth */
    paint.setAntiAlias(!opaque);

    for (int side = 0; side < 4; side++) {
        if (widths[side] <= 0 || SkColorGetA(colors[side]) == 0) {
            continue;
        }

        const int next = (side + 1) % 4;
        const SkPoint points[4] = { out[side], out[next], in[next], in[side] };

        paint.setColor(colors[side]);
        canvas->drawPath(SkPath::Polygon(points, true), paint);
    }

    canvas->restore();
}

void SkiaContext::arc(
    double x, double y, double r, double startAngle, double endAngle, int CCW)
{
    if (!m_CurrentPath || (!startAngle && !endAngle) || !r) {
        return;
    }

    SkRect oval    = SkRect::MakeLTRB(x - r, y - r, x + r, y + r);
    SkScalar start = 180 * startAngle / SK_ScalarPI;
    SkScalar sweep = 180 * (endAngle - startAngle) / SK_ScalarPI;
    SkPathBuilder arc;

    if (sweep >= 360 || sweep <= -360) {
        // Move to the start position (0 sweep means we add a single point).
        arc.arcTo(oval, start, 0, false);
        // Draw the circle.
        arc.addOval(oval);
        // Force a moveTo the end position.
        arc.arcTo(oval, start + sweep, 0, true);
    } else {
        if (CCW && sweep > 0) {
            sweep -= 360;
        } else if (!CCW && sweep < 0) {
            sweep += 360;
        }
        arc.arcTo(oval, start, sweep, false);
    }

    /* kExtend : the current point, if any, is joined to the start of the arc */
    const SkMatrix matrix = getMatrix();
    const bool alone      = m_CurrentPath->verbs().empty();

    m_CurrentPath->addPath(arc.detach(), matrix, SkPath::kExtend_AddPathMode);

    /* A circle, which one that is turned is too */
    if (alone && r > 0 && (sweep >= 360 || sweep <= -360) && matrix.isSimilarity()) {
        const SkPoint center  = matrix.mapPoint(SkPoint::Make(x, y));
        const SkScalar radius = matrix.mapRadius(r);

        this->setShape(SkRRect::MakeOval(SkRect::MakeLTRB(center.fX - radius, center.fY - radius,
                                                          center.fX + radius, center.fY + radius)));
    }
}

void SkiaContext::arcTo(double x1, double y1, double x2, double y2, double r)
{
    if (!r) {
        return;
    }
    if (!m_CurrentPath) {
        beginPath();
    }

    SkMatrix matrix               = getMatrix();
    std::optional<SkMatrix> toUser = matrix.invert();
    SkPoint p1                    = SkPoint::Make(x1, y1);

    if (!toUser) {
        return;
    }

    /* The radius is in user coordinates, so build the arc there */
    std::optional<SkPoint> last = m_CurrentPath->getLastPt();
    SkPathBuilder arc;

    arc.moveTo(last ? toUser->mapPoint(*last) : p1);
    arc.arcTo(p1, SkPoint::Make(x2, y2), r);

    m_CurrentPath->addPath(arc.detach(), matrix, SkPath::kExtend_AddPathMode);
}

void SkiaContext::quadraticCurveTo(double cpx, double cpy, double x, double y)
{
    if (!m_CurrentPath) {
        return;
    }

    SkMatrix m = getMatrix();
    SkPoint cp = m.mapPoint(SkPoint::Make(cpx, cpy));

    if (!m_CurrentPath->countPoints()) {
        m_CurrentPath->moveTo(cp);
    }

    m_CurrentPath->quadTo(cp, m.mapPoint(SkPoint::Make(x, y)));
}

void SkiaContext::bezierCurveTo(
    double cpx, double cpy, double cpx2, double cpy2, double x, double y)
{
    if (!m_CurrentPath) {
        return;
    }

    SkMatrix m = getMatrix();
    SkPoint cp = m.mapPoint(SkPoint::Make(cpx, cpy));

    if (!m_CurrentPath->countPoints()) {
        m_CurrentPath->moveTo(cp);
    }

    m_CurrentPath->cubicTo(cp, m.mapPoint(SkPoint::Make(cpx2, cpy2)),
                           m.mapPoint(SkPoint::Make(x, y)));
}

void SkiaContext::rotate(double angle)
{
    getCanvas()->rotate(SkDoubleToScalar(180 * angle / SK_ScalarPI));
}

void SkiaContext::scale(double x, double y)
{
    getCanvas()->scale(SkDoubleToScalar(x), SkDoubleToScalar(y));
}

void SkiaContext::translate(double x, double y)
{
    getCanvas()->translate(SkDoubleToScalar(x), SkDoubleToScalar(y));
}

void SkiaContext::save()
{
    m_State->m_SavedMatrix = getCanvas()->getLocalToDevice();

    struct _State *nstate = new struct _State(*m_State);

    nstate->m_InheritedClips = nstate->m_Clips.size();
    nstate->next             = m_State;
    m_State                  = nstate;

    getCanvas()->save();
}

void SkiaContext::restore()
{
    if (!m_State->next) {
        ndm_logf(NDM_LOG_ERROR, "SkiaContext", "restore() without matching save()");

        /* Nothing of this context to give back : what is under belongs to the surface */
        return;
    }

    struct _State *dstate = m_State->next;

    delete m_State;

    m_State = dstate;

    getCanvas()->restore();
}

void SkiaContext::skew(double x, double y)
{
    getCanvas()->skew(SkDoubleToScalar(x), SkDoubleToScalar(y));
}

bool SkiaContext::SkPathContainsPoint(double x, double y)
{
    return m_CurrentPath && m_CurrentPath->snapshot().contains(x, y);
}

void SkiaContext::itransform(double scalex,
                             double skewy,
                             double skewx,
                             double scaley,
                             double translatex,
                             double translatey)
{
    SkMatrix m = SkMatrix::MakeAll(scalex, skewx, translatex, skewy, scaley,
                                   translatey, 0, 0, 1);
    std::optional<SkMatrix> im = m.invert();

    if (im) {
        getCanvas()->concat(*im);
    } else {
        ndm_log(NDM_LOG_ERROR, "Canvas", "Can't revert Matrix");
    }
}

void SkiaContext::transform(double scalex,
                            double skewy,
                            double skewx,
                            double scaley,
                            double translatex,
                            double translatey,
                            int set)
{
    float ratio = 1.0f;
    if (set) {
        ratio = m_Ratio;
    }

    SkMatrix m = SkMatrix::MakeAll(
        scalex * ratio, skewx * ratio, translatex * ratio,
        skewy * ratio, scaley * ratio, translatey * ratio,
        0, 0, 1);

    if (set) {
        getCanvas()->setMatrix(m);
    } else {
        getCanvas()->concat(m);
    }
}

int SkiaContext::readPixels(
    int top, int left, int width, int height, uint8_t *pixels)
{
    const SkImageInfo &info = SkImageInfo::Make(
        width, height, kRGBA_8888_SkColorType, kUnpremul_SkAlphaType);

    if (m_Recorder) {
        /* There are no pixels to read without surface */
        this->useSurface();
    }

    if (!ReadGPUPixels(GetGrContext(), getSurface().get(), info, pixels, width * 4, left, top)) {
        ndm_log(NDM_LOG_DEBUG, "Canvas", "Failed to read pixels");
        return 0;
    }

    return 1;
}
// }}}

// {{{ Some Getters
void SkiaContext::GetStringColor(uint32_t color, char *out)
{
    /*
        Mimic Chrome and Firefox :

        Whenver we have some alpha, a literal rgba() string is
        returned instead of a literal #RRGGBB
    */
    if (SkColorGetA(color) != 0xff) {

        sprintf(out, "rgba(%d, %d, %d, %.2f)", SkColorGetR(color),
                SkColorGetG(color), SkColorGetB(color),
                SkColorGetA(color) / 255.f);
    } else {
        sprintf(out, "#%.2x%.2x%.2x", SkColorGetR(color), SkColorGetG(color),
                SkColorGetB(color));
    }
}

int SkiaContext::getWidth()
{
    return getCanvas()->getBaseLayerSize().fWidth;
}

int SkiaContext::getHeight()
{
    return getCanvas()->getBaseLayerSize().fHeight;
}

uint32_t SkiaContext::getFillColor() const
{
    return PAINT->getColor();
}

uint32_t SkiaContext::getStrokeColor() const
{
    return PAINT_STROKE->getColor();
}

int SkiaContext::getSmooth() const
{
    return m_State->m_Smooth;
}

double SkiaContext::getGlobalAlpha() const
{
    return (double)m_State->m_GlobalAlpha / (double)255;
}

double SkiaContext::getLineWidth() const
{
    return SkScalarToDouble(PAINT_STROKE->getStrokeWidth());
}

const char *SkiaContext::getTextAlign() const
{
    switch (m_State->m_TextAlign) {
        case TEXT_ALIGN_CENTER:
            return "center";
        case TEXT_ALIGN_RIGHT:
            return "right";
        default:
            return "left";
    }
}

const char *SkiaContext::getTextBaseline() const
{
    switch (m_State->m_Baseline) {
        case BASELINE_TOP:
            return "top";
        case BASELINE_MIDDLE:
            return "middle";
        case BASELINE_BOTTOM:
            return "bottom";
        default:
            return "alphabetic";
    }
}

void SkiaContext::setMiterLimit(double size)
{
    PAINT_STROKE->setStrokeMiter(SkDoubleToScalar(size));
}

/* The paint of the strokes is saved with the state, and its dashes with it */
static void ApplyLineDash(struct _State *state)
{
    const std::vector<SkScalar> &dash = state->m_LineDash;

    state->m_PaintStroke.setPathEffect(
        dash.empty() ? nullptr
                     : SkDashPathEffect::Make(SkSpan<const SkScalar>(dash.data(), dash.size()),
                                              state->m_LineDashOffset));
}

void SkiaContext::setLineDash(const std::vector<SkScalar> &dash)
{
    m_State->m_LineDash = dash;

    ApplyLineDash(m_State);
}

const std::vector<SkScalar> &SkiaContext::getLineDash() const
{
    return m_State->m_LineDash;
}

void SkiaContext::setLineDashOffset(double offset)
{
    m_State->m_LineDashOffset = SkDoubleToScalar(offset);

    ApplyLineDash(m_State);
}

double SkiaContext::getLineDashOffset() const
{
    return SkScalarToDouble(m_State->m_LineDashOffset);
}

double SkiaContext::getMiterLimit() const
{
    return SkScalarToDouble(PAINT_STROKE->getStrokeMiter());
}

/*
    composite :
    http://code.google.com/p/webkit-mirror/source/browse/Source/WebCore/platform/graphics/skia/SkiaUtils.cpp
*/
void SkiaContext::getPathBounds(double *left,
                                double *right,
                                double *top,
                                double *bottom)
{
    if (!m_CurrentPath) {
        return;
    }
    SkRect bounds = m_CurrentPath->snapshot().getBounds();

    *left   = SkScalarToDouble(bounds.fLeft);
    *right  = SkScalarToDouble(bounds.fRight);
    *top    = SkScalarToDouble(bounds.fTop);
    *bottom = SkScalarToDouble(bounds.fBottom);
}

const char *SkiaContext::getLineCap() const
{
    switch (PAINT_STROKE->getStrokeCap()) {
        case SkPaint::kRound_Cap:
            return "round";
        case SkPaint::kSquare_Cap:
            return "square";
        case SkPaint::kButt_Cap:
        default:
            return "butt";
    }
}

const char *SkiaContext::getLineJoin() const
{
    switch (PAINT_STROKE->getStrokeJoin()) {
        case SkPaint::kRound_Join:
            return "round";
        case SkPaint::kBevel_Join:
            return "bevel";
        case SkPaint::kMiter_Join:
        default:
            return "miter";
    }
}


// }}}
// {{{ Draw
void SkiaContext::drawRect(
    double x, double y, double width, double height, int stroke)
{
    drawRect(x, y, width, height, 0, 0, stroke);
}

void SkiaContext::drawLine(double x1, double y1, double x2, double y2)
{
    this->willDraw();

    getCanvas()->drawLine(SkDoubleToScalar(x1), SkDoubleToScalar(y1),
                       SkDoubleToScalar(x2), SkDoubleToScalar(y2),
                       *PAINT_STROKE);
}

void SkiaContext::drawRect(double x,
                           double y,
                           double width,
                           double height,
                           double rx,
                           double ry,
                           int stroke)
{
    SkRect r  = SkRect::MakeXYWH(x, y, width, height);
    auto draw = [&](SkCanvas *canvas, const SkPaint &paint) {
        if (rx > 0 && ry > 0) {
            canvas->drawRoundRect(r, rx, ry, paint);
        } else {
            canvas->drawRect(r, paint);
        }
    };

    if (stroke) {
        this->willDraw();
        draw(getCanvas(), *PAINT_STROKE);
    } else {
        drawWithShadow(*PAINT, draw);
    }
}

SkSamplingOptions SkiaContext::getSampling() const
{
    switch (m_State->m_Smooth) {
        case 0:
            return SkSamplingOptions(SkFilterMode::kNearest);
        case 1:
            return SkSamplingOptions(SkFilterMode::kLinear);
        case 2:
            return SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear);
        default:
            return SkSamplingOptions(SkCubicResampler::Mitchell());
    }
}

template <typename F>
void SkiaContext::drawImageWithShadow(Image *image, F draw)
{
    const Shadow_t &shadow = m_State->m_Shadow;
    SkCanvas *canvas       = getCanvas();
    SkPaint paint(*PAINT);

    if (!image->m_Image) {
        return;
    }

    /* A document of SVG is paths : what the record costs to draw again, see CanvasRecord::cache() */
    this->willDraw(image->m_Picture ? CanvasRecord::kPathCost : 1);

    /* DrawImage must not takes the paint alpha, nor its gradient or pattern */
    paint.setColor(SK_ColorBLACK);
    paint.setShader(nullptr);
    /* For the gradients. It would only change the pixels of a picture, with shaders of its own to compile */
    paint.setDither(false);

    if (shadow.m_Blur > 0 && SkColorGetA(shadow.m_Color) != 0) {
        /* The shadow follows the transparency of the image */
        SkMatrix matrix = getMatrix();
        /* In pixels, as for a shape (drawWithShadow()) */
        SkScalar sigma = BlurToSigma(shadow.m_Blur * m_Ratio);
        SkPaint layerPaint(paint);

        layerPaint.setImageFilter(SkImageFilters::DropShadowOnly(
            shadow.m_X * m_Ratio, shadow.m_Y * m_Ratio, sigma, sigma, shadow.m_Color, nullptr));

        canvas->save();
        canvas->resetMatrix();
        canvas->saveLayer(nullptr, &layerPaint);
        canvas->setMatrix(matrix);
        draw(canvas, SkPaint());
        canvas->restore();
        canvas->restore();
    }

    draw(canvas, paint);
}

/*
    The picture of a document of SVG, |src| of it in |dst| : drawn again at
    this size, not stretched as the pixels of a bitmap. The paint is the one
    of drawImage() : its opacity, what follows it (a filter, a blend mode).
*/
static void DrawImagePicture(SkCanvas *canvas,
                             Image *image,
                             const SkRect &src,
                             const SkRect &dst,
                             const SkPaint &paint)
{
    if (src.isEmpty() || dst.isEmpty()) {
        return;
    }

    const bool plain = paint.getAlphaf() == 1 && !paint.getImageFilter()
                       && !paint.getColorFilter() && !paint.getMaskFilter()
                       && paint.isSrcOver();

    if (plain) {
        canvas->save();
    } else {
        canvas->saveLayer(&dst, &paint);
    }

    canvas->clipRect(dst);
    canvas->concat(SkMatrix::RectToRect(src, dst));
    canvas->drawPicture(image->m_Picture);
    canvas->restore();
}

void SkiaContext::drawImage(Image *image, double x, double y)
{
    drawImageWithShadow(image, [&](SkCanvas *canvas, const SkPaint &paint) {
        if (image->m_Picture) {
            const SkRect bounds = SkRect::MakeIWH(image->m_Image->width(),
                                                  image->m_Image->height());

            DrawImagePicture(canvas, image, bounds, bounds.makeOffset(x, y),
                             paint);
            return;
        }

        canvas->drawImage(image->m_Image, x, y, getSampling(), &paint);
    });
}

void SkiaContext::drawImage(
    Image *image, double x, double y, double width, double height)
{
    SkRect dst = SkRect::MakeXYWH(x, y, width, height);

    drawImageWithShadow(image, [&](SkCanvas *canvas, const SkPaint &paint) {
        if (image->m_Picture) {
            DrawImagePicture(canvas, image,
                             SkRect::MakeIWH(image->m_Image->width(),
                                             image->m_Image->height()),
                             dst, paint);
            return;
        }

        canvas->drawImageRect(image->m_Image, dst, getSampling(), &paint);
    });
}

void SkiaContext::drawImage(Image *image,
                            double sx,
                            double sy,
                            double swidth,
                            double sheight,
                            double dx,
                            double dy,
                            double dwidth,
                            double dheight)
{
    SkRect src = SkRect::MakeXYWH(sx, sy, swidth, sheight);
    SkRect dst = SkRect::MakeXYWH(dx, dy, dwidth, dheight);

    drawImageWithShadow(image, [&](SkCanvas *canvas, const SkPaint &paint) {
        if (image->m_Picture) {
            DrawImagePicture(canvas, image, src, dst, paint);
            return;
        }

        canvas->drawImageRect(image->m_Image, src, dst, getSampling(), &paint,
                              SkCanvas::kStrict_SrcRectConstraint);
    });
}

void SkiaContext::drawPixels(
    uint8_t *pixels, int width, int height, int x, int y)
{
    if (m_Recorder) {
        /* The pixels replace what was drawn */
        this->useSurface();
    }

    getCanvas()->writePixels(SkImageInfo::Make(width, height, kRGBA_8888_SkColorType,
                                       kUnpremul_SkAlphaType), pixels, width * 4, x, y);
}

void SkiaContext::flush()
{
    if (m_Recorder) {
        /* Nothing is drawn until the record is */
        return;
    }

    SubmitToGPU(GetGrContext(), getSurface().get());
}
// }}}

// {{{ Some Setters
void SkiaContext::setGlobalAlpha(double value)
{
    if (value < 0) return;

    m_State->m_GlobalAlpha = value >= 1 ? 255 : value * 255;

    sk_sp<SkColorFilter> filter = SkColorFilters::Blend(
        SkColorSetARGB(m_State->m_GlobalAlpha, 255, 255, 255),
        SkBlendMode::kModulate);

    PAINT->setColorFilter(filter);
    PAINT_STROKE->setColorFilter(filter);
}

void SkiaContext::setFontSize(double size)
{
    FONT->setSize(SkDoubleToScalar(size));
}

void SkiaContext::setFontStyle(const char *style)
{
    FONT->setEmbolden(strcasestr(style, "bold") != nullptr);
    FONT->setSkewX(strcasestr(style, "italic") ? m_FontSkew : 0);
}

#if defined(__APPLE__) || defined(_WIN32)
/*
    A font of another system (Consolas, DejaVu Sans Mono) : CoreText gives
    Helvetica for what it doesn't have, where the columns of a code aren't
    aligned anymore. fontconfig finds one of the same kind by itself.
*/
static bool IsMonospaceName(const char *name)
{
    return strcasestr(name, "mono") || strcasestr(name, "consol") || strcasestr(name, "code") || strcasestr(name, "menlo")
           || strcasestr(name, "monaco");
}
#endif

void SkiaContext::setFontType(const char *str, JSDocument *doc)
{
    sk_sp<SkTypeface> tf;

    if (doc) {
        tf = doc->getFont(str);
    }

    if (!tf) {
        /*
            Asking the system for a font by its name takes 0.1 ms on macOS,
            and applications set the font before each text they draw.
            (Contexts are only used by the main thread.)
        */
        static std::unordered_map<std::string, sk_sp<SkTypeface>> systemFonts;

        auto found = systemFonts.find(str);

        if (found != systemFonts.end()) {
            tf = found->second;
        } else {
            const char *name = str;

#ifdef _WIN32
            /* DirectWrite doesn't know the generic names, and gives any font for what it doesn't have */
            if (strcasecmp(str, "sans-serif") == 0 || strcasecmp(str, "system-ui") == 0) {
                name = NIDIUM_DEFAULT_FONT;
            } else if (strcasecmp(str, "serif") == 0) {
                name = "Times New Roman";
            } else if (IsMonospaceName(str) && !GetFontMgr()->matchFamilyStyle(str, SkFontStyle())) {
                name = "Consolas";
            }
#elif defined(__APPLE__)
            if (IsMonospaceName(str) && !GetFontMgr()->matchFamilyStyle(str, SkFontStyle())) {
                name = "Menlo";
            }
#endif
            /* Returns the default font when there is no font of this name */
            tf = GetFontMgr()->legacyMakeTypeface(name, SkFontStyle());

            if (systemFonts.size() >= 256) {
                systemFonts.clear();
            }

            systemFonts.emplace(str, tf);
        }
    }

    if (tf) {
        FONT->setTypeface(tf);
    }
}

bool SkiaContext::setFontFile(const char *str)
{
    char *data;
    size_t len;

    Path fontPath(str);
    Stream *stream;

    if ((stream = fontPath.CreateStream(true)) == NULL) {
        return false;
    }

    PtrAutoDelete<Stream *> npad(stream);

    if (!stream->getContentSync(&data, &len)) {
        return false;
    }

    sk_sp<SkTypeface> tf = CreateTypeface(data, len);
    free(data);

    if (!tf) {
        return false;
    }

    FONT->setTypeface(tf);

    return true;
}

void SkiaContext::setFillColor(JSCanvasPattern *pattern)
{
    if (pattern->m_JsImg->getImage()->m_Image != NULL) {
        sk_sp<SkShader> shader;

        bool repeat_x = false, repeat_y = false;

        switch (pattern->m_Mode) {
            case JSCanvasPattern::PATTERN_REPEAT_MIRROR:
            case JSCanvasPattern::PATTERN_REPEAT:
                repeat_x = repeat_y = true;
                break;
            case JSCanvasPattern::PATTERN_REPEAT_X:
                repeat_x = true;
                break;
            case JSCanvasPattern::PATTERN_REPEAT_Y:
                repeat_y = true;
                break;
            default:
                break;
        }

        sk_sp<SkImage> image = pattern->m_JsImg->getImage()->m_Image;

        if (repeat_x && repeat_y) {
            SkTileMode tileMode
                = pattern->m_Mode == JSCanvasPattern::PATTERN_REPEAT_MIRROR
                      ? SkTileMode::kMirror
                      : SkTileMode::kRepeat;

            shader = image->makeShader(tileMode, tileMode, getSampling());
        } else {
            /* Nothing is drawn outside of the image when it isn't repeated */
            shader = image->makeShader(
                repeat_x ? SkTileMode::kRepeat : SkTileMode::kDecal,
                repeat_y ? SkTileMode::kRepeat : SkTileMode::kDecal, getSampling());
        }

        PAINT->setColor(SK_ColorBLACK);
        PAINT->setShader(shader);
    }
}

void SkiaContext::setFillColor(Gradient *gradient)
{
    sk_sp<SkShader> shader;

    if ((shader = gradient->build()) == NULL) {
        /* Make paint invalid (no future draw) */
        // paint->setShader(NULL);
        ndm_logf(NDM_LOG_ERROR, "SkiaContext", "Invalid gradient");
        return;
    }
    PAINT->setColor(SK_ColorBLACK);
    PAINT->setShader(shader);
    // ndm_printf("Add gradient : %p (%d)", shader, shader->getRefCnt());
}

void SkiaContext::setFillColor(const char *str)
{
    SkColor color = ParseColor(str);

    PAINT->setShader(nullptr);
    PAINT->setColor(color);
}

void SkiaContext::setFillColor(uint32_t color)
{
    PAINT->setShader(nullptr);
    PAINT->setColor(color);
}

void SkiaContext::setStrokeColor(const char *str)
{
    SkColor color = ParseColor(str);

    PAINT_STROKE->setShader(nullptr);
    PAINT_STROKE->setColor(color);
}

void SkiaContext::setStrokeColor(Gradient *gradient)
{
    sk_sp<SkShader> shader;

    if ((shader = gradient->build()) == NULL) {
        return;
    }
    PAINT_STROKE->setColor(SK_ColorBLACK);
    PAINT_STROKE->setShader(shader);
}


void SkiaContext::setStrokeColor(uint32_t color)
{

    PAINT_STROKE->setShader(nullptr);
    PAINT_STROKE->setColor(color);
}

void SkiaContext::setShadowOffsetX(double x)
{
    m_State->m_Shadow.m_X = x;
}

void SkiaContext::setShadowOffsetY(double y)
{
    m_State->m_Shadow.m_Y = y;
}

void SkiaContext::setShadowBlur(double blur)
{
    m_State->m_Shadow.m_Blur = blur;
}

void SkiaContext::setShadowColor(const char *str)
{
    m_State->m_Shadow.m_Color = ParseColor(str);
}

/*
    Quality of the images when they are scaled :
        0 : none (nearest pixel)
        1 : low (bilinear)
        2 : medium (bilinear + mipmaps)
        3 : high (bicubic)
*/
void SkiaContext::setSmooth(bool val, int quality)
{
    m_State->m_Smooth = val ? nidium_max(0, nidium_min(quality, 3)) : 0;
}

void SkiaContext::setGlobalComposite(const char *str)
{
    for (const auto &blend : nidium_blend_mode) {
        if (strcasecmp(blend.str, str) == 0) {
            if (m_Recorder && blend.mode != SkBlendMode::kSrcOver) {
                /* What is drawn changes what was : not the window under it */
                this->useSurface();
            }

            PAINT->setBlendMode(blend.mode);
            PAINT_STROKE->setBlendMode(blend.mode);
            break;
        }
    }
}

const char *SkiaContext::getGlobalComposite() const
{
    const SkBlendMode mode = PAINT->getBlendMode_or(SkBlendMode::kSrcOver);

    for (const auto &blend : nidium_blend_mode) {
        if (blend.mode == mode) {
            return blend.str;
        }
    }

    return nidium_blend_mode[0].str;
}

void SkiaContext::setLineWidth(double size)
{
    PAINT_STROKE->setStrokeWidth(SkDoubleToScalar(size));
}

void SkiaContext::setLineCap(const char *capStyle)
{
    if (strcasecmp(capStyle, "round") == 0) {
        PAINT_STROKE->setStrokeCap(SkPaint::kRound_Cap);
    } else if (strcasecmp(capStyle, "square") == 0) {
        PAINT_STROKE->setStrokeCap(SkPaint::kSquare_Cap);
    } else {
        PAINT_STROKE->setStrokeCap(SkPaint::kButt_Cap);
    }
}

void SkiaContext::setLineJoin(const char *joinStyle)
{
    if (strcasecmp(joinStyle, "round") == 0) {
        PAINT_STROKE->setStrokeJoin(SkPaint::kRound_Join);
    } else if (strcasecmp(joinStyle, "bevel") == 0) {
        PAINT_STROKE->setStrokeJoin(SkPaint::kBevel_Join);
    } else {
        PAINT_STROKE->setStrokeJoin(SkPaint::kMiter_Join);
    }
}

// }}}

// {{{ Text
void SkiaContext::drawText(const char *text, double x, double y, bool stroke)
{
    SkFontMetrics metrics;
    FONT->getMetrics(&metrics);

    size_t len  = strlen(text);
    SkScalar sx = SkDoubleToScalar(x), sy = SkDoubleToScalar(y);

    switch (m_State->m_Baseline) {
        case BASELINE_TOP:
            sy -= metrics.fTop;
            break;
        case BASELINE_BOTTOM:
            sy -= metrics.fBottom;
            break;
        case BASELINE_MIDDLE:
            /* TODO: remove hack */
            sy += ((metrics.fXHeight) / 2)
                  + ((metrics.fXHeight) / 2) * 13. / 100.;
            break;
        default:
            break;
    }

    switch (m_State->m_TextAlign) {
        case TEXT_ALIGN_CENTER:
            sx -= measureText(text, len) / 2;
            break;
        case TEXT_ALIGN_RIGHT:
            sx -= measureText(text, len);
            break;
        default:
            break;
    }

    auto draw = [&](SkCanvas *canvas, const SkPaint &paint) {
        canvas->drawSimpleText(text, len, SkTextEncoding::kUTF8, sx, sy, *FONT, paint);
    };

    if (stroke) {
        this->willDraw();
        draw(getCanvas(), *PAINT_STROKE);
    } else {
        drawWithShadow(*PAINT, draw);
    }
}

void SkiaContext::textBaseline(const char *mode)
{
    if (strcasecmp("top", mode) == 0) {
        m_State->m_Baseline = BASELINE_TOP;
    } else if (strcasecmp("hanging", mode) == 0) {
        m_State->m_Baseline = BASELINE_ALPHABETIC;
    } else if (strcasecmp("middle", mode) == 0) {
        m_State->m_Baseline = BASELINE_MIDDLE;
    } else if (strcasecmp("ideographic", mode) == 0) {
        m_State->m_Baseline = BASELINE_ALPHABETIC;
    } else if (strcasecmp("bottom", mode) == 0) {
        m_State->m_Baseline = BASELINE_BOTTOM;
    } else {
        m_State->m_Baseline = BASELINE_ALPHABETIC;
    }
}

void SkiaContext::textAlign(const char *mode)
{
    if (strcasecmp("left", mode) == 0 || strcasecmp("start", mode) == 0) {
        m_State->m_TextAlign = TEXT_ALIGN_LEFT;
    } else if (strcasecmp("center", mode) == 0) {
        m_State->m_TextAlign = TEXT_ALIGN_CENTER;
    } else if (strcasecmp("right", mode) == 0 || strcasecmp("end", mode) == 0) {
        m_State->m_TextAlign = TEXT_ALIGN_RIGHT;
    }
}

void SkiaContext::drawTextf(int x, int y, const char text[], ...)
{
    static const size_t BUFFER_SIZE = 4096;

    char buffer[BUFFER_SIZE];
    va_list args;
    va_start(args, text);
    vsnprintf(buffer, BUFFER_SIZE, text, args);
    va_end(args);

    drawText(buffer, x, y);
}

double SkiaContext::breakText(const char *str,
                              size_t len,
                              struct _Line lines[],
                              double maxWidth,
                              int *length)
{
    size_t i;

    /* Width of the glyph that starts at each byte, 0 for the next bytes of a character */
    std::vector<SkScalar> widths(len, 0);
    size_t count = FONT->countText(str, len, SkTextEncoding::kUTF8);
    /* There can't be more glyphs than bytes, unless |str| isn't valid UTF-8 */
    std::vector<SkGlyphID> glyphs(count <= len ? count : 0);
    std::vector<SkScalar> glyphsWidths(glyphs.size());

    FONT->textToGlyphs(str, len, SkTextEncoding::kUTF8, glyphs);
    FONT->getWidths(glyphs, glyphsWidths);

    for (size_t byte = 0, glyph = 0; byte < len && glyph < glyphs.size(); byte++) {
        if ((str[byte] & 0xC0) != 0x80) {
            widths[byte] = glyphsWidths[glyph++];
        }
    }

    /*
        Greedy : a word that doesn't fit on the line goes to the next one,
        which starts at the last place the line could be broken (after a
        space, a dot, a comma, a dash). A word longer than a line stays alone
        on its line.
    */
    int curLine        = 0;
    size_t lineStart   = 0;
    SkScalar lineWidth = 0;
    /* Where the current line can be broken (0 : nowhere yet), and its width there */
    size_t lastBreak      = 0;
    SkScalar widthAtBreak = 0;

    lines[0].m_Line = str;
    lines[0].m_Len  = 0;

    for (i = 0; i < len; i++) {
        bool breakable = isBreakable((unsigned char)str[i]);

        if (!breakable && lastBreak > lineStart
            && lineWidth + widths[i] > maxWidth) {
            size_t next = lastBreak;

            lineWidth -= widthAtBreak;

            /* The spaces after the break end the line instead of starting the next one */
            while (next < i && str[next] == ' ') {
                lineWidth -= widths[next];
                next++;
            }

            lines[curLine].m_Len = next - lineStart;
            curLine++;

            lineStart             = next;
            lines[curLine].m_Line = &str[next];
            lines[curLine].m_Len  = 0;
            lastBreak             = 0;
        }

        lineWidth += widths[i];

        if (breakable && i + 1 < len) {
            lastBreak    = i + 1;
            widthAtBreak = lineWidth;
        }
    }

    lines[curLine].m_Len = len - lineStart;
    if (length) {
        *length = curLine + 1;
    }
    return (curLine + 1) * FONT->getSpacing();
}

double SkiaContext::measureText(const char *str, size_t length)
{
    return FONT->measureText(str, length, SkTextEncoding::kUTF8);
}

// {{{ The budget of the caches
/* 0 : not asked yet */
static size_t g_CacheBudget = 0;

/*
    The budget is shared by the two caches of Skia : the pictures decoded by the CPU (a quarter of it, 32 MB
    at most), and what the GPU has (textures, buffers) for the rest
*/
static void ApplyCacheBudget(SkiaGPU *gr)
{
    const size_t budget = SkiaContext::GetCacheBudget();
    const size_t decoded
        = nidium_min(budget / 4, static_cast<size_t>(NIDIUM_CACHE_DECODED_MAX));

    SkGraphics::SetResourceCacheTotalByteLimit(decoded);
    gr->setResourceCacheLimit(budget - decoded);
}

size_t SkiaContext::GetCacheBudget()
{
    if (g_CacheBudget == 0) {
        /* NIDIUM_CACHE_BUDGET=<megabytes> : to try an application with another one */
        const char *asked      = getenv("NIDIUM_CACHE_BUDGET");
        const double megabytes = asked ? atof(asked) : 0;

        g_CacheBudget = megabytes > 0
                            ? static_cast<size_t>(megabytes * 1024 * 1024)
                            : NIDIUM_CACHE_BUDGET;
    }

    return g_CacheBudget;
}

void SkiaContext::SetCacheBudget(size_t bytes)
{
    /* Less than what a frame of a window draws with would be drawn slower, not with less memory */
    g_CacheBudget = nidium_max(bytes, static_cast<size_t>(8 * 1024 * 1024));

    /*
        Skia keeps what it made to draw (the textures of the pictures, of the texts, of the records
        kept as images, what the canvases gave back) as long as it has room : over the budget, what
        was used the longest ago goes first. A smaller budget is applied at once.
    */
    if (SkiaGPU *gr = GetGrContext()) {
        ApplyCacheBudget(gr);
    }
}

size_t SkiaContext::GetCacheUsage()
{
    size_t bytes = 0;

    if (SkiaGPU *gr = GetGrContext()) {
        gr->getResourceCacheUsage(nullptr, &bytes);
    }

#ifdef NIDIUM_GRAPHITE
    /* It only counts what it made for itself */
    for (const auto &one : RecordImages()) {
        bytes += one.second.image ? static_cast<size_t>(one.second.image->width()) * one.second.image->height() * 4 : 0;
    }
#endif

    /* The pictures decoded ahead, before they are drawn, too */
    return bytes + SkGraphics::GetResourceCacheTotalBytesUsed()
           + Image::DecodedAheadBytes();
}
// }}}

bool SkiaContext::canGiveSurface() const
{
    CanvasHandler *handler
        = m_Attached2DContext ? m_Attached2DContext->getHandler() : nullptr;

    return handler && handler->canGiveSurface();
}

void SkiaContext::surfaceIsGone()
{
    if (m_Attached2DContext) {
        m_Attached2DContext->contextIsGone();
    }
}


SkiaContext::~SkiaContext()
{
    if (m_CSurface != nullptr) {
        /* The surface stays in the cache, but not with that much memory */
        m_CSurface->setMultisampling(false);
#ifndef NIDIUM_GRAPHITE
        /* (Graphite would send all that waits to the GPU, for each canvas that goes) */
        this->flush();
#endif
        m_CSurface.get()->dettachSkiaContext(this);
    }

    while (m_State) {
        struct _State *next = m_State->next;

        delete m_State;

        m_State = next;
    }
}

} // namespace Graphics
} // namespace Nidium
