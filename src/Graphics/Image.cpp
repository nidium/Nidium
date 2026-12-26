/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/Image.h"

#include <algorithm>
#include <cmath>
#include <list>
#include <mutex>

#include "include/core/SkColorSpace.h"
#include "include/core/SkBitmap.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkGraphics.h"
#include "include/core/SkImageGenerator.h"
#include "include/core/SkYUVAPixmaps.h"
#include "include/core/SkPictureRecorder.h"
#include "include/core/SkPixmap.h"
#include "include/core/SkStream.h"
#include "modules/svg/include/SkSVGDOM.h"
#include "modules/svg/include/SkSVGRenderContext.h"
#include "modules/svg/include/SkSVGSVG.h"
#include "include/encode/SkPngEncoder.h"
#ifdef __APPLE__
#include "include/ports/SkImageGeneratorCG.h"
#else
#include "src/codec/SkCodecImageGenerator.h"
#endif

#include "Core/Utils.h"
#include "Graphics/SkiaContext.h"
#include "Graphics/SkiaGPU.h"

namespace Nidium {
namespace Graphics {

// {{{ Pictures decoded ahead
/*
    A picture is decoded when it's first drawn, by the thread that draws : Skia asks the
    generator of the lazy image for its pixels, then makes a texture of them. A picture
    decoded ahead on a worker (Image::decodeAhead(), JSImage before its "load") waits here
    for that draw, which takes it (a copy instead of a decode) : what is drawn isn't kept
    here after, the texture is in the cache of the GPU.

    Keeping every picture decoded as long as its image lives wouldn't be
    bounded (gigabytes for a few dozen photos). Here the pictures that wait are bounded by the share of the budget of the
    pictures decoded by the CPU (window.cacheBudget, ApplyCacheBudget()) : over it the
    oldest goes, and is decoded when it's drawn, as without this. Skia's own cache of
    decoded pictures isn't where they wait : it's as small, and the pictures decoded since
    push out the ones not drawn yet.
*/
class DecodeAheadGenerator;

class DecodedAhead
{
public:
    static void Put(DecodeAheadGenerator *generator, SkBitmap bitmap)
    {
        std::lock_guard<std::mutex> lock(s_Lock);
        const size_t limit = SkGraphics::GetResourceCacheTotalByteLimit();
        const size_t bytes = bitmap.computeByteSize();

        ForgetLocked(generator);

        while (!s_Waiting.empty() && s_Bytes + bytes > limit) {
            s_Bytes -= s_Waiting.front().bitmap.computeByteSize();
            s_Waiting.pop_front();
        }

        if (bytes > limit) {
            return;
        }

        s_Waiting.push_back({ generator, std::move(bitmap) });
        s_Bytes += bytes;
    }

    /* The pixels decoded ahead for |generator|, which aren't here anymore : null if there are none */
    static SkBitmap Take(DecodeAheadGenerator *generator)
    {
        std::lock_guard<std::mutex> lock(s_Lock);

        for (auto it = s_Waiting.begin(); it != s_Waiting.end(); ++it) {
            if (it->generator == generator) {
                SkBitmap bitmap = std::move(it->bitmap);

                s_Bytes -= bitmap.computeByteSize();
                s_Waiting.erase(it);

                return bitmap;
            }
        }

        return SkBitmap();
    }

    static void Forget(DecodeAheadGenerator *generator)
    {
        std::lock_guard<std::mutex> lock(s_Lock);

        ForgetLocked(generator);
    }

    static size_t Bytes()
    {
        std::lock_guard<std::mutex> lock(s_Lock);

        return s_Bytes;
    }

private:
    struct Waiting
    {
        DecodeAheadGenerator *generator;
        SkBitmap bitmap;
    };

    static void ForgetLocked(DecodeAheadGenerator *generator)
    {
        for (auto it = s_Waiting.begin(); it != s_Waiting.end(); ++it) {
            if (it->generator == generator) {
                s_Bytes -= it->bitmap.computeByteSize();
                s_Waiting.erase(it);
                return;
            }
        }
    }

    static std::mutex s_Lock;
    /* The oldest first */
    static std::list<Waiting> s_Waiting;
    static size_t s_Bytes;
};

std::mutex DecodedAhead::s_Lock;
std::list<DecodedAhead::Waiting> DecodedAhead::s_Waiting;
size_t DecodedAhead::s_Bytes = 0;

/* The generator of the platform (CoreGraphics, the codecs of Skia), and what was decoded ahead */
class DecodeAheadGenerator : public SkImageGenerator
{
public:
    explicit DecodeAheadGenerator(std::unique_ptr<SkImageGenerator> inner)
        : SkImageGenerator(inner->getInfo()), m_Inner(std::move(inner))
    {
    }

    ~DecodeAheadGenerator() override
    {
        DecodedAhead::Forget(this);
    }

    /* On a worker. False when it's not worth it, and when it fails : it's decoded when drawn */
    bool decodeAhead()
    {
        /*
            A JPEG of the codecs of Skia (Linux) gives its planes of YUV, which the GPU
            converts : what is drawn doesn't ask for its pixels
        */
        SkYUVAPixmapInfo yuva;

        if (m_Inner->queryYUVAInfo(SkYUVAPixmapInfo::SupportedDataTypes::All(),
                                   &yuva)) {
            return false;
        }

        if (fInfo.computeMinByteSize()
            > SkGraphics::GetResourceCacheTotalByteLimit()) {
            return false;
        }

        SkBitmap bitmap;

        if (!bitmap.tryAllocPixels(fInfo)) {
            return false;
        }

        {
            std::lock_guard<std::mutex> lock(m_DecodeLock);

            if (!m_Inner->getPixels(bitmap.pixmap())) {
                return false;
            }
        }

        bitmap.setImmutable();
        DecodedAhead::Put(this, std::move(bitmap));

        return true;
    }

protected:
    bool onGetPixels(const SkImageInfo &info,
                     void *pixels,
                     size_t rowBytes,
                     const Options &) override
    {
        SkBitmap ahead = DecodedAhead::Take(this);

        if (!ahead.isNull() && ahead.readPixels(info, pixels, rowBytes, 0, 0)) {
            return true;
        }

        std::lock_guard<std::mutex> lock(m_DecodeLock);

        return m_Inner->getPixels(info, pixels, rowBytes);
    }

    sk_sp<const SkData> onRefEncodedData() override
    {
        return m_Inner->refEncodedData();
    }

    bool onIsValid(SkRecorder *recorder) const override
    {
        return m_Inner->isValid(recorder);
    }

    bool onQueryYUVAInfo(const SkYUVAPixmapInfo::SupportedDataTypes &types,
                         SkYUVAPixmapInfo *info) const override
    {
        return m_Inner->queryYUVAInfo(types, info);
    }

    bool onGetYUVAPlanes(const SkYUVAPixmaps &planes) override
    {
        std::lock_guard<std::mutex> lock(m_DecodeLock);

        return m_Inner->getYUVAPlanes(planes);
    }

private:
    std::unique_ptr<SkImageGenerator> m_Inner;
    /* The generators of the platform are used by one thread at a time */
    std::mutex m_DecodeLock;
};

bool Image::decodeAhead()
{
    return m_DecodeAhead && m_DecodeAhead->decodeAhead();
}

size_t Image::DecodedAheadBytes()
{
    return DecodedAhead::Bytes();
}
// }}}

/* A document of XML : what no format of bitmap starts with */
static bool LooksLikeXML(const void *data, size_t len)
{
    const unsigned char *bytes = static_cast<const unsigned char *>(data);
    size_t i                   = 0;

    /* The byte order mark of UTF-8 */
    if (len >= 3 && bytes[0] == 0xef && bytes[1] == 0xbb && bytes[2] == 0xbf) {
        i = 3;
    }

    while (i < len
           && (bytes[i] == ' ' || bytes[i] == '\t' || bytes[i] == '\r'
               || bytes[i] == '\n')) {
        i++;
    }

    return i < len && bytes[i] == '<';
}

Image *Image::CreateFromSVG(const void *data, size_t len)
{
    SkMemoryStream stream(data, len);
    sk_sp<SkSVGDOM> dom
        = SkSVGDOM::Builder()
              .setFontManager(sk_ref_sp(SkiaContext::GetFontMgr()))
              .make(stream);

    if (!dom || !dom->getRoot()) {
        return nullptr;
    }

    /*
        The size the document says it has : its width and its height, the
        one of its viewBox without them (or when they are percentages), and
        the one of HTML without anything
    */
    SkSize size
        = dom->getRoot()->intrinsicSize(SkSVGLengthContext(SkSize::Make(0, 0)));

    if (size.width() <= 0 || size.height() <= 0) {
        const auto &viewBox = dom->getRoot()->getViewBox();

        size = viewBox.has_value() && viewBox->width() > 0
                       && viewBox->height() > 0
                   ? SkSize::Make(viewBox->width(), viewBox->height())
                   : SkSize::Make(300, 150);
    }

    SkPictureRecorder recorder;

    dom->setContainerSize(size);
    dom->render(recorder.beginRecording(SkRect::MakeSize(size)));

    sk_sp<SkPicture> picture = recorder.finishRecordingAsPicture();

    if (!picture) {
        return nullptr;
    }

    Image *img = CreateFromSkImage(SkImages::DeferredFromPicture(
        picture,
        SkISize::Make(std::ceil(size.width()), std::ceil(size.height())),
        nullptr, nullptr, SkImages::BitDepth::kU8, SkColorSpace::MakeSRGB()));

    if (img) {
        img->m_Picture = std::move(picture);
    }

    return img;
}

Image *Image::CreateFromEncoded(void *data, size_t len)
{
    if (LooksLikeXML(data, len)) {
        return CreateFromSVG(data, len);
    }

    sk_sp<SkData> skdata = SkData::MakeWithCopy(data, len);

#ifdef __APPLE__
    /* Skia is built without image codecs, see cmake/skia/CMakeLists.txt */
    std::unique_ptr<SkImageGenerator> inner
        = SkImageGeneratorCG::MakeFromEncodedCG(skdata);
#else
    std::unique_ptr<SkImageGenerator> inner
        = SkCodecImageGenerator::MakeFromEncodedCodec(skdata);
#endif

    if (!inner) {
        return nullptr;
    }

    auto generator = std::make_unique<DecodeAheadGenerator>(std::move(inner));
    DecodeAheadGenerator *ahead = generator.get();
    Image *img                  = CreateFromSkImage(
        SkImages::DeferredFromGenerator(std::move(generator)));

    if (img) {
        /* Owned by the lazy image (m_Image), which this Image keeps */
        img->m_DecodeAhead = ahead;
    }

    return img;
}

Image *Image::CreateFromSurface(sk_sp<SkSurface> surface)
{
    return CreateFromSkImage(CopyOfSurface(surface.get()));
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
#ifdef NIDIUM_GRAPHITE
    if (m_Image->isTextureBacked()) {
        SkBitmap pixels;

        if (!pixels.tryAllocPixels(m_Image->imageInfo())
            || !ReadGPUPixels(SkiaContext::GetGrContext(), m_Image.get(), pixels.info(), pixels.getPixels(),
                              pixels.rowBytes(), 0, 0)) {
            return nullptr;
        }

        return SkPngEncoder::Encode(nullptr, pixels.asImage().get(), {});
    }

    return SkPngEncoder::Encode(nullptr, m_Image.get(), {});
#else
    return SkPngEncoder::Encode(SkiaContext::GetGrContext(), m_Image.get(), {});
#endif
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

    if (!ReadGPUPixels(
            SkiaContext::GetGrContext(), m_Image.get(),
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
