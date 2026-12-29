/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/Capture.h"

#include <algorithm>
#include <cmath>
#include <memory>

#ifdef __APPLE__
#include <TargetConditionals.h>
#if TARGET_OS_OSX
#include <ApplicationServices/ApplicationServices.h>
#else
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#endif
#else
#include "include/encode/SkJpegEncoder.h"
#endif

#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkImage.h"
#include "include/core/SkPicture.h"
#include "include/core/SkRRect.h"
#include "include/core/SkSurface.h"
#include "include/encode/SkPngEncoder.h"

#include "Graphics/BackgroundEffect.h"
#include "Graphics/BoxContext.h"
#include "Graphics/CanvasHandler.h"
#include "Graphics/KeptTextures.h"
#include "Graphics/SkiaContext.h"
#include "Graphics/SkiaGPU.h"

namespace Nidium {
namespace Graphics {

#ifdef __APPLE__
/* The Skia of macOS and iOS is built without libjpeg : CoreGraphics encodes, as it does the PNG */
static sk_sp<SkData> EncodeJPEG(const SkBitmap &pixels, float quality)
{
    sk_sp<SkData> data;
    CGColorSpaceRef colors     = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGDataProviderRef provider = CGDataProviderCreateWithData(nullptr, pixels.getPixels(), pixels.computeByteSize(), nullptr);
    CGImageRef image           = CGImageCreate(pixels.width(), pixels.height(), 8, 32, pixels.rowBytes(), colors,
                                               static_cast<CGBitmapInfo>(kCGBitmapByteOrder32Big)
                                                   | static_cast<CGBitmapInfo>(kCGImageAlphaNoneSkipLast),
                                               provider, nullptr, false, kCGRenderingIntentDefault);
    CFMutableDataRef out                 = CFDataCreateMutable(kCFAllocatorDefault, 0);
    CGImageDestinationRef destination    = CGImageDestinationCreateWithData(out, CFSTR("public.jpeg"), 1, nullptr);
    const CGFloat asked                  = quality;
    CFNumberRef number                   = CFNumberCreate(kCFAllocatorDefault, kCFNumberCGFloatType, &asked);
    const void *keys[]                   = { kCGImageDestinationLossyCompressionQuality };
    const void *values[]                 = { number };
    CFDictionaryRef options = CFDictionaryCreate(kCFAllocatorDefault, keys, values, 1, &kCFTypeDictionaryKeyCallBacks,
                                                 &kCFTypeDictionaryValueCallBacks);

    if (image && destination) {
        CGImageDestinationAddImage(destination, image, options);

        if (CGImageDestinationFinalize(destination)) {
            data = SkData::MakeWithCopy(CFDataGetBytePtr(out), CFDataGetLength(out));
        }
    }

    for (CFTypeRef ref : { static_cast<CFTypeRef>(options), static_cast<CFTypeRef>(number), static_cast<CFTypeRef>(destination),
                           static_cast<CFTypeRef>(out), static_cast<CFTypeRef>(image), static_cast<CFTypeRef>(provider),
                           static_cast<CFTypeRef>(colors) }) {
        if (ref) {
            CFRelease(ref);
        }
    }

    return data;
}
#else
static sk_sp<SkData> EncodeJPEG(const SkBitmap &pixels, float quality)
{
    SkJpegEncoder::Options options;

    options.fQuality = static_cast<int>(std::lround(quality * 100));

    return SkJpegEncoder::Encode(nullptr, pixels.asImage().get(), options);
}
#endif

/* Something in |canvas| reads what is under it : it can't be in a layer, as in the window (Context::frame()) */
static bool ReadsUnder(const CanvasHandler *canvas)
{
    if (const BackgroundEffect *effect = canvas->getBackgroundEffect(); effect && effect->readsBackdrop()) {
        return true;
    }

    for (const CanvasHandler *child = canvas->m_Children; child; child = child->m_Next) {
        if (child->isDrawn() && ReadsUnder(child)) {
            return true;
        }
    }

    return false;
}

/*
    As layerize() and Context::frame() do for the window, but one canvas after the other, on a |canvas| in points whose
    surface has |scale| pixels in each. A canvas the walk of the frames never went to (it's out of the window) gets the
    size of its layout and is painted here : it then has what the walk would have given it.

    What the two do the same way is in the functions they share (isDrawn(), takeSize(), imageRect()...) : a rule about how
    a canvas is drawn goes there. tests/dom/display compares the pixels of the two.
*/
void CanvasHandler::drawTo(SkCanvas *canvas,
                           SkSurface *surface,
                           float scale,
                           float opacity,
                           DrawTo which)
{
    const bool itself = which != kDrawTo_Inside;
    float width, height, left, top;

    /* What is placed in the window isn't a part of what it's in */
    if (!(itself ? this->hasInk() : this->isDrawn()) || (!itself && m_CoordPosition == COORD_ABSOLUTE)
        || !this->getDimensions(&width, &height, &left, &top)) {
        return;
    }

    this->takeSize(width, height);
    this->paintIfNeeded();

    /* A listener can have taken it away */
    if (!itself && !m_Parent) {
        return;
    }

    SkAutoCanvasRestore restore(canvas, true);

    if (!itself) {
        if (this->isTransformed()) {
            canvas->concat(this->transformMatrix(left, top, width, height));
        }

        canvas->translate(left, top);
    }

    if (SkMatrix pixels = canvas->getLocalToDeviceAs3x3();
        m_Kept
        && KeptTextures::OnPixels(&pixels, SkRect::MakeWH(width, height))) {
        canvas->setMatrix(pixels);
    }

    if (which != kDrawTo_Kept) {
        opacity *= p_Opacity;
    }

    if (opacity < 1 && !ReadsUnder(this)) {
        /* Of it and all it has, at once */
        canvas->saveLayerAlphaf(nullptr, opacity);
        opacity = 1;
    }

    SkPaint paint;

    /* The edges of an image that is turned, as in the window */
    paint.setAntiAlias(true);
    paint.setAlphaf(opacity);

    if (const BackgroundEffect *effect = this->getBackgroundEffect()) {
        const float spread    = static_cast<float>(effect->spread());
        const SkMatrix pixels = canvas->getLocalToDeviceAs3x3();
        SkIRect area = pixels.mapRect(SkRect::MakeWH(width, height).makeOutset(spread, spread)).roundOut();
        BackgroundEffect::Backdrop kept;
        sk_sp<SkImage> backdrop;

        const SkVector ofPoint = BackgroundEffect::Pixels(pixels);

        if (effect->readsBackdrop(ofPoint)
            && area.intersect(
                SkIRect::MakeWH(surface->width(), surface->height()))) {
            backdrop = effect->filter(surface, area, ofPoint, &kept);
        }

        effect->draw(canvas, width, height, this->getBackgroundRadius(), backdrop, area.topLeft(), pixels, opacity);
    }

    if (m_Context && !this->isCovered()) {
        const float ratio = m_Context->getPixelRatio();
        CanvasContext::Composed info;
        bool flat;

        SkAutoCanvasRestore own(canvas, true);

        if (const float corner = this->innerCorner(); corner > 0) {
            canvas->clipRRect(SkRRect::MakeRectXY(SkRect::MakeWH(width, height), corner, corner), true);
        }

        /* In its pixels, from the corner of its coating */
        canvas->translate(-p_Coating, -p_Coating);
        canvas->scale(1 / ratio, 1 / ratio);

        /* |larger| : never the image that is kept of a record, which has the pixels of the window */
        if (sk_sp<SkPicture> picture = m_Context->composePicture(1, &flat, true)) {
            if (!this->drawsInside(picture.get(), true)) {
                canvas->clipRect(picture->cullRect(), true);
            }

            canvas->drawPicture(picture, nullptr, opacity < 1 ? &paint : nullptr);
        } else if (sk_sp<SkImage> image = m_Context->composeImage(&info)) {
            canvas->drawImageRect(image, this->imageRect(image.get(), info.origin, ratio),
                                  SkSamplingOptions(SkFilterMode::kLinear), &paint);
        }
        /* (what is drawn with a program of OpenGL, preComposeOn(), only can be in the window) */
    }

    if (!m_Overflow) {
        const SkRect box     = SkRect::MakeWH(width, height);
        const SkMatrix pixels = canvas->getLocalToDeviceAs3x3();

        if (pixels.isScaleTranslate() && pixels.getScaleX() == scale && pixels.getScaleY() == scale) {
            /* Whole pixels when nothing around has a transform, as in the window */
            canvas->resetMatrix();
            canvas->clipRect(SkRect::Make(pixels.mapRect(box).round()));
            canvas->setMatrix(pixels);
        } else {
            canvas->clipRect(box, true);
        }
    }

    const float scrolledLeft = this->shownScroll(false), scrolledTop = this->shownScroll(true);

    for (CanvasHandler *child = m_Children; child; child = child->m_Next) {
        SkAutoCanvasRestore around(canvas, true);

        if (child->m_CoordPosition != COORD_FIXED) {
            canvas->translate(-scrolledLeft, -scrolledTop);
        }

        child->drawTo(canvas, surface, scale, opacity, kDrawTo_Inside);
    }
}

sk_sp<SkData> Capture::make(CanvasHandler *canvas, const char **error)
{
    float points[2];

    *error = "nothing is displayed";

    if (!canvas->getDimensions(&points[0], &points[1])) {
        return nullptr;
    }

    const double across = std::ceil(static_cast<double>(points[0]) * scale - 0.01),
                 down   = std::ceil(static_cast<double>(points[1]) * scale - 0.01);

    if (across < 1 || down < 1) {
        return nullptr;
    }

    if (across > kMaxSide || down > kMaxSide || across * down > kMaxPixels) {
        *error = "the image would be too large (16384 pixels a side, 64 million in all)";
        return nullptr;
    }

    width  = static_cast<int>(across);
    height = static_cast<int>(down);

    SkiaGPU *gpu             = SkiaContext::GetGrContext();
    sk_sp<SkSurface> surface = MakeGPUSurface(gpu, SkImageInfo::MakeN32Premul(width, height), false, false);
    SkBitmap pixels;

    *error = "the GPU couldn't draw it";

    if (!surface) {
        return nullptr;
    }

    surface->getCanvas()->clear(background);
    surface->getCanvas()->scale(scale, scale);
    canvas->drawTo(surface->getCanvas(), surface.get(), scale, 1,
                   CanvasHandler::kDrawTo_Captured);

    if (!pixels.tryAllocPixels(SkImageInfo::Make(width, height, kRGBA_8888_SkColorType, kPremul_SkAlphaType))
        || !ReadGPUPixels(gpu, surface.get(), pixels.info(), pixels.getPixels(), pixels.rowBytes(), 0, 0)) {
        return nullptr;
    }

    pixels.setImmutable();

    sk_sp<SkData> data = type == kJPEG ? EncodeJPEG(pixels, quality) : SkPngEncoder::Encode(nullptr, pixels.asImage().get(), {});

    *error = data ? nullptr : "it couldn't be encoded";

    return data;
}

} // namespace Graphics
} // namespace Nidium
