/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// SkPngEncoder implemented with CoreGraphics rather than libpng
#include <TargetConditionals.h>
#if TARGET_OS_OSX
#include <ApplicationServices/ApplicationServices.h>
#else
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#endif

#include "include/core/SkBitmap.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkData.h"
#include "include/core/SkImage.h"
#include "include/core/SkPixmap.h"
#include "include/core/SkStream.h"
#include "include/encode/SkPngEncoder.h"
#include "include/private/SkTemplates.h"

namespace {

template <typename T>
using AutoCF = std::unique_ptr<std::remove_pointer_t<T>, SkFunctionObject<CFRelease>>;

} // namespace

namespace SkPngEncoder {

sk_sp<SkData> Encode(const SkPixmap &src, const Options &)
{
    if (src.width() <= 0 || src.height() <= 0) {
        return nullptr;
    }

    // PNG isn't premultiplied
    SkImageInfo info = SkImageInfo::Make(src.dimensions(), kRGBA_8888_SkColorType,
        src.isOpaque() ? kOpaque_SkAlphaType : kUnpremul_SkAlphaType, src.refColorSpace());
    SkBitmap pixels;

    if (!pixels.tryAllocPixels(info) || !src.readPixels(pixels.pixmap())) {
        return nullptr;
    }

    AutoCF<CGColorSpaceRef> colorSpace(CGColorSpaceCreateWithName(kCGColorSpaceSRGB));
    AutoCF<CGDataProviderRef> provider(CGDataProviderCreateWithData(
        nullptr, pixels.getPixels(), pixels.computeByteSize(), nullptr));
    AutoCF<CFMutableDataRef> out(CFDataCreateMutable(kCFAllocatorDefault, 0));

    if (!colorSpace || !provider || !out) {
        return nullptr;
    }

    CGBitmapInfo bitmapInfo = static_cast<CGBitmapInfo>(kCGBitmapByteOrder32Big)
        | static_cast<CGBitmapInfo>(src.isOpaque() ? kCGImageAlphaNoneSkipLast
                                                   : kCGImageAlphaLast);
    AutoCF<CGImageRef> image(CGImageCreate(info.width(), info.height(), 8, 32,
        pixels.rowBytes(), colorSpace.get(), bitmapInfo, provider.get(), nullptr, false,
        kCGRenderingIntentDefault));
    AutoCF<CGImageDestinationRef> destination(
        CGImageDestinationCreateWithData(out.get(), CFSTR("public.png"), 1, nullptr));

    if (!image || !destination) {
        return nullptr;
    }

    CGImageDestinationAddImage(destination.get(), image.get(), nullptr);

    if (!CGImageDestinationFinalize(destination.get())) {
        return nullptr;
    }

    return SkData::MakeWithCopy(CFDataGetBytePtr(out.get()), CFDataGetLength(out.get()));
}

bool Encode(SkWStream *dst, const SkPixmap &src, const Options &options)
{
    sk_sp<SkData> data = Encode(src, options);

    return data && dst->write(data->data(), data->size());
}

sk_sp<SkData> Encode(GrDirectContext *ctx, const SkImage *img, const Options &options)
{
    SkBitmap pixels;

    if (!img || !pixels.tryAllocPixels(img->imageInfo().makeColorType(kRGBA_8888_SkColorType))
        || !img->readPixels(ctx, pixels.pixmap(), 0, 0)) {
        return nullptr;
    }

    return Encode(pixels.pixmap(), options);
}

} // namespace SkPngEncoder
