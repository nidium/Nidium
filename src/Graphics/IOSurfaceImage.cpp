/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/IOSurfaceImage.h"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreVideo/CoreVideo.h>
#include <IOSurface/IOSurfaceRef.h>

#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkPixmap.h"
#include "include/gpu/ganesh/SkImageGanesh.h"

#include "Core/Utils.h"
/* The types and the constants of OpenGL */
#include "Graphics/GLHeader.h"
#include "Graphics/SkiaContext.h"

#ifdef NIDIUM_METAL
#include "Graphics/MetalContext.h"
#else
#include <OpenGL/CGLIOSurface.h>
#include <OpenGL/OpenGL.h>

#include "include/gpu/ganesh/gl/GrGLBackendSurface.h"
#include "include/gpu/ganesh/gl/GrGLTypes.h"

#include "Graphics/GLContext.h"
#include "Graphics/GLState.h"
#endif

namespace Nidium {
namespace Graphics {

IOSurfaceRef IOSurfaceImage::CreateSurface(int width, int height, Format format)
{
    int32_t bytesPerElement = 4;
    uint32_t pixelFormat    = kCVPixelFormatType_32BGRA;

    switch (format) {
        case kBGRA8_Format:
            break;
        case kRGBA8_Format:
            pixelFormat = kCVPixelFormatType_32RGBA;
            break;
        case kRGBA16F_Format:
            pixelFormat     = kCVPixelFormatType_64RGBAHalf;
            bytesPerElement = 8;
            break;
    }

    width  = nidium_max(width, 1);
    height = nidium_max(height, 1);

    CFNumberRef values[] = {
        CFNumberCreate(nullptr, kCFNumberIntType, &width),
        CFNumberCreate(nullptr, kCFNumberIntType, &height),
        CFNumberCreate(nullptr, kCFNumberSInt32Type, &bytesPerElement),
        CFNumberCreate(nullptr, kCFNumberSInt32Type, &pixelFormat),
    };
    const void *keys[] = { kIOSurfaceWidth, kIOSurfaceHeight,
                           kIOSurfaceBytesPerElement, kIOSurfacePixelFormat };

    CFDictionaryRef properties = CFDictionaryCreate(
        nullptr, keys, reinterpret_cast<const void **>(values), 4,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);

    IOSurfaceRef surface = IOSurfaceCreate(properties);

    CFRelease(properties);
    for (CFNumberRef value : values) {
        CFRelease(value);
    }

    return surface;
}

void IOSurfaceImage::reset()
{
    m_Image.reset();
    m_Copied = false;

#ifndef NIDIUM_METAL
    if (m_Texture) {
        NIDIUM_GL_CALL_MAIN(DeleteTextures(1, &m_Texture));
        m_Texture = 0;

        if (GrDirectContext *direct = SkiaContext::GetGrContext()) {
            direct->resetContext(kTextureBinding_GrGLBackendState);
        }
    }
#endif
}

/*
    The pixels of the surface, read by the CPU and given to Skia as any
    picture : for what the GPU can't share. Waits until what draws in the
    surface is done.
*/
sk_sp<SkImage> IOSurfaceImage::copy(IOSurfaceRef surface, int width, int height, Format format,
                                    bool opaque, uint64_t version, bool straight)
{
    if (m_Image && version == m_Version) {
        return m_Image;
    }

    m_Image.reset();
    m_Version = version;

    if (!surface
        || IOSurfaceLock(surface, kIOSurfaceLockReadOnly, nullptr)
               != KERN_SUCCESS) {
        return nullptr;
    }

    /* The types without alpha read one for it */
    SkColorType colorType = kBGRA_8888_SkColorType;

    if (format == kRGBA8_Format) {
        colorType = opaque ? kRGB_888x_SkColorType : kRGBA_8888_SkColorType;
    } else if (format == kRGBA16F_Format) {
        colorType = opaque ? kRGB_F16F16F16x_SkColorType : kRGBA_F16_SkColorType;
    }

    SkImageInfo info = SkImageInfo::Make(
        width, height, colorType,
        opaque ? kOpaque_SkAlphaType : (straight ? kUnpremul_SkAlphaType : kPremul_SkAlphaType));

    m_Image = SkImages::RasterFromPixmapCopy(
        SkPixmap(info, IOSurfaceGetBaseAddress(surface), IOSurfaceGetBytesPerRow(surface)));

    IOSurfaceUnlock(surface, kIOSurfaceLockReadOnly, nullptr);

    return m_Image;
}

sk_sp<SkImage> IOSurfaceImage::get(IOSurfaceRef surface, int width, int height, Format format,
                                   bool bottomUp, bool opaque, uint64_t version, bool straight)
{
    if (m_Copied) {
        return this->copy(surface, width, height, format, opaque, version, straight);
    }

    if (m_Image) {
        return m_Image;
    }

    GrDirectContext *direct = SkiaContext::GetGrContext();

    if (!direct || !surface) {
        return nullptr;
    }

    GrSurfaceOrigin origin = bottomUp ? kBottomLeft_GrSurfaceOrigin : kTopLeft_GrSurfaceOrigin;
    SkAlphaType alpha      = opaque ? kOpaque_SkAlphaType : (straight ? kUnpremul_SkAlphaType : kPremul_SkAlphaType);
    GrBackendTexture texture;

#ifdef NIDIUM_METAL
    /* A texture of Metal that is the IOSurface */
    MetalContext::Format metalFormat = MetalContext::kBGRA8_Format;
    SkColorType colorType            = kBGRA_8888_SkColorType;

    if (format == kRGBA8_Format) {
        metalFormat = MetalContext::kRGBA8_Format;
        colorType   = kRGBA_8888_SkColorType;
    } else if (format == kRGBA16F_Format) {
        metalFormat = MetalContext::kRGBA16F_Format;
        colorType   = kRGBA_F16_SkColorType;
    }

    if (!MetalContext::WrapIOSurface(surface, 0, metalFormat, width, height, &texture, opaque)) {
        return nullptr;
    }
#else
    /* OpenGL sees an IOSurface as a rectangle texture, in the order it asks for */
    GLenum glFormat = GL_BGRA, glType = GL_UNSIGNED_INT_8_8_8_8_REV, skFormat = GL_RGBA8;
    SkColorType colorType = kRGBA_8888_SkColorType;

    if (format == kRGBA8_Format) {
        glFormat = GL_RGBA;
    } else if (format == kRGBA16F_Format) {
        glFormat  = GL_RGBA;
        glType    = GL_HALF_FLOAT;
        skFormat  = GL_RGBA16F;
        colorType = kRGBA_F16_SkColorType;
    }

    if (opaque) {
        if (format == kRGBA16F_Format) {
            /* Skia has no type without alpha for 16 bits floats with OpenGL : copied */
            m_Copied = true;

            return this->copy(surface, width, height, format, opaque, version, straight);
        }

        /* Skia reads one for its alpha (it sets the swizzle of the textures itself) */
        colorType = kRGB_888x_SkColorType;
    }

    NIDIUM_GL_CALL_MAIN(GenTextures(1, &m_Texture));
    NIDIUM_GL_CALL_MAIN(BindTexture(GL_TEXTURE_RECTANGLE, m_Texture));

    bool ok = CGLTexImageIOSurface2D(CGLGetCurrentContext(), GL_TEXTURE_RECTANGLE, GL_RGBA,
                                     width, height, glFormat, glType, surface, 0)
              == kCGLNoError;

    NIDIUM_GL_CALL_MAIN(BindTexture(GL_TEXTURE_RECTANGLE, 0));
    /* Skia tracks what is bound */
    direct->resetContext(kTextureBinding_GrGLBackendState);

    if (!ok) {
        /* What OpenGL refuses : the surfaces whose bytes are RGBA, in any order it's asked for */
        NIDIUM_GL_CALL_MAIN(DeleteTextures(1, &m_Texture));
        m_Texture = 0;
        m_Copied  = true;

        return this->copy(surface, width, height, format, opaque, version, straight);
    }

    GrGLTextureInfo info;
    info.fTarget = GL_TEXTURE_RECTANGLE;
    info.fID     = m_Texture;
    info.fFormat = skFormat;

    texture = GrBackendTextures::MakeGL(width, height, skgpu::Mipmapped::kNo, info);
#endif

    m_Image = SkImages::BorrowTextureFrom(direct, texture, origin, colorType, alpha, nullptr);

    return m_Image;
}

} // namespace Graphics
} // namespace Nidium
