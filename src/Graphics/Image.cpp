/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/Image.h"

#include <algorithm>

#include "include/core/SkPixmap.h"
#include "include/encode/SkPngEncoder.h"
#ifdef __APPLE__
#include "include/ports/SkImageGeneratorCG.h"
#endif

#include "Core/Utils.h"
#include "Graphics/SkiaContext.h"

namespace Nidium {
namespace Graphics {

Image *Image::CreateFromEncoded(void *data, size_t len)
{
    sk_sp<SkData> skdata = SkData::MakeWithCopy(data, len);

#ifdef __APPLE__
    /* Skia is built without image codecs, see cmake/skia/CMakeLists.txt */
    std::unique_ptr<SkImageGenerator> generator
        = SkImageGeneratorCG::MakeFromEncodedCG(skdata);

    return generator ? CreateFromSkImage(
                           SkImages::DeferredFromGenerator(std::move(generator)))
                     : nullptr;
#else
    return CreateFromSkImage(SkImages::DeferredFromEncodedData(skdata));
#endif
}

Image *Image::CreateFromRGBA(const void *data, int width, int height)
{
    SkPixmap pixmap(SkImageInfo::Make(width, height, kRGBA_8888_SkColorType,
                                      kUnpremul_SkAlphaType),
                    data, width * 4);

    return CreateFromSkImage(SkImages::RasterFromPixmapCopy(pixmap));
}

Image *Image::CreateFromSurface(sk_sp<SkSurface> surface)
{
    return CreateFromSkImage(surface->makeImageSnapshot());
}

Image *Image::CreateFromSkImage(sk_sp<SkImage> skimage)
{
    if (!skimage) {
        return nullptr;
    }

    Image *img = new Image();

    img->m_Image = skimage;

    return img;
}

size_t Image::getSize() const
{
    return static_cast<size_t>(m_Image->width()) * m_Image->height() * 4;
}

sk_sp<SkData> Image::getPNG()
{
    return SkPngEncoder::Encode(SkiaContext::GetGrContext(), m_Image.get(), {});
}

int Image::getWidth()
{
    return m_Image->width();
}

int Image::getHeight()
{
    return m_Image->height();
}

bool Image::readPixels(unsigned char *buf, bool flipY, bool premultiply)
{
    if (!m_Image) {
        return false;
    }

    size_t rowBytes = m_Image->width() * 4;
    int height      = m_Image->height();

    if (!m_Image->readPixels(
            SkiaContext::GetGrContext(),
            SkImageInfo::Make(m_Image->width(), height, kRGBA_8888_SkColorType,
                              premultiply ? kPremul_SkAlphaType
                                          : kUnpremul_SkAlphaType),
            buf, rowBytes, 0, 0)) {
        return false;
    }

    if (flipY) {
        for (int top = 0, bottom = height - 1; top < bottom; top++, bottom--) {
            std::swap_ranges(buf + top * rowBytes, buf + (top + 1) * rowBytes,
                             buf + bottom * rowBytes);
        }
    }

    return true;
}

} // namespace Graphics
} // namespace Nidium
