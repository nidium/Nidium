/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/VideoFrameImage.h"

#include "include/core/SkColorSpace.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkPixmap.h"
#include "include/core/SkYUVAInfo.h"
#include "include/core/SkYUVAPixmaps.h"
#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/GrRecordingContext.h"
#include "include/gpu/ganesh/GrYUVABackendTextures.h"
#include "include/gpu/ganesh/SkImageGanesh.h"

extern "C" {
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
#include <libavutil/pixfmt.h>
}

#if defined(NIDIUM_METAL)
#include <CoreVideo/CoreVideo.h>

#include "Graphics/MetalContext.h"
#elif defined(__APPLE__)
/* First : it silences the deprecation of OpenGL */
#include "Graphics/GLHeader.h"

#include <CoreVideo/CoreVideo.h>
#include <OpenGL/CGLIOSurface.h>
#include <OpenGL/OpenGL.h>

#include "include/gpu/ganesh/gl/GrGLBackendSurface.h"
#include "include/gpu/ganesh/gl/GrGLTypes.h"

#include "Frontend/Context.h"
#include "Graphics/GLContext.h"
#include "Graphics/GLState.h"
#include "Interface/UIInterface.h"
#endif

namespace Nidium {
namespace Graphics {

/*
    The matrix converting the frame to RGB. Files that don't say which one
    they use follow the usual rule : BT.709 for HD, BT.601 below.
*/
static SkYUVColorSpace FrameColorSpace(const AVFrame *frame, bool full)
{
    switch (frame->colorspace) {
        case AVCOL_SPC_BT709:
            return full ? kRec709_Full_SkYUVColorSpace
                        : kRec709_Limited_SkYUVColorSpace;
        case AVCOL_SPC_BT470BG:
        case AVCOL_SPC_SMPTE170M:
            return full ? kJPEG_Full_SkYUVColorSpace
                        : kRec601_Limited_SkYUVColorSpace;
        case AVCOL_SPC_BT2020_NCL:
            return full ? kBT2020_8bit_Full_SkYUVColorSpace
                        : kBT2020_8bit_Limited_SkYUVColorSpace;
        case AVCOL_SPC_SMPTE240M:
            return full ? kSMPTE240_Full_SkYUVColorSpace
                        : kSMPTE240_Limited_SkYUVColorSpace;
        case AVCOL_SPC_FCC:
            return full ? kFCC_Full_SkYUVColorSpace
                        : kFCC_Limited_SkYUVColorSpace;
        default:
            if (frame->height > 576) {
                return full ? kRec709_Full_SkYUVColorSpace
                            : kRec709_Limited_SkYUVColorSpace;
            }

            return full ? kJPEG_Full_SkYUVColorSpace
                        : kRec601_Limited_SkYUVColorSpace;
    }
}

/* The planes of a frame in memory, uploaded as textures */
static sk_sp<SkImage> ImageFromPlanes(GrRecordingContext *context, const AVFrame *frame)
{
    SkYUVAInfo::PlaneConfig planes = SkYUVAInfo::PlaneConfig::kY_U_V;
    SkYUVAInfo::Subsampling subsampling;
    bool full = frame->color_range == AVCOL_RANGE_JPEG;

    switch (frame->format) {
        case AV_PIX_FMT_RGBA:
            return SkImages::RasterFromPixmapCopy(
                SkPixmap(SkImageInfo::Make(frame->width, frame->height,
                                           kRGBA_8888_SkColorType,
                                           kUnpremul_SkAlphaType),
                         frame->data[0], frame->linesize[0]));
        case AV_PIX_FMT_YUVJ420P:
            full = true;
            [[fallthrough]];
        case AV_PIX_FMT_YUV420P:
            subsampling = SkYUVAInfo::Subsampling::k420;
            break;
        case AV_PIX_FMT_YUVJ422P:
            full = true;
            [[fallthrough]];
        case AV_PIX_FMT_YUV422P:
            subsampling = SkYUVAInfo::Subsampling::k422;
            break;
        case AV_PIX_FMT_YUVJ444P:
            full = true;
            [[fallthrough]];
        case AV_PIX_FMT_YUV444P:
            subsampling = SkYUVAInfo::Subsampling::k444;
            break;
        case AV_PIX_FMT_NV12:
            planes      = SkYUVAInfo::PlaneConfig::kY_UV;
            subsampling = SkYUVAInfo::Subsampling::k420;
            break;
        default:
            /* See Video::IsDrawableFormat() */
            return nullptr;
    }

    SkYUVAInfo info({ frame->width, frame->height }, planes, subsampling,
                    FrameColorSpace(frame, full));
    size_t rowBytes[SkYUVAInfo::kMaxPlanes] = {};
    int numPlanes = info.numPlanes();

    for (int i = 0; i < numPlanes; i++) {
        if (frame->linesize[i] <= 0 || !frame->data[i]) {
            return nullptr;
        }
        rowBytes[i] = frame->linesize[i];
    }

    SkYUVAPixmapInfo pixmapInfo(info, SkYUVAPixmapInfo::DataType::kUnorm8, rowBytes);
    if (!pixmapInfo.isValid()) {
        return nullptr;
    }

    SkPixmap pixmaps[SkYUVAInfo::kMaxPlanes];

    for (int i = 0; i < numPlanes; i++) {
        pixmaps[i].reset(pixmapInfo.planeInfo(i), frame->data[i], frame->linesize[i]);
    }

    return SkImages::TextureFromYUVAPixmaps(
        context, SkYUVAPixmaps::FromExternalPixmaps(info, pixmaps));
}

#ifdef __APPLE__
namespace {
struct SurfaceTextures
{
#ifndef NIDIUM_METAL
    GLuint m_Textures[2] = { 0, 0 };
#endif
    CVPixelBufferRef m_Buffer = nullptr;

    /* Called by Skia once the GPU doesn't use the textures anymore */
    static void Release(void *arg)
    {
        SurfaceTextures *self = static_cast<SurfaceTextures *>(arg);

#ifndef NIDIUM_METAL
        if (self->m_Textures[0] || self->m_Textures[1]) {
            NIDIUM_GL_CALL_MAIN(DeleteTextures(2, self->m_Textures));
        }
#endif
        /* VideoToolbox can now decode another frame in it */
        CVPixelBufferRelease(self->m_Buffer);

        delete self;
    }
};
} // namespace

/*
    A frame decoded by VideoToolbox is an IOSurface with two planes (Y, then
    CbCr) : each one becomes a texture referring to the memory of the surface,
    without any copy (a texture of Metal, or a rectangle texture of OpenGL).
*/
static sk_sp<SkImage> ImageFromSurface(GrRecordingContext *context, const AVFrame *frame)
{
    CVPixelBufferRef buffer = reinterpret_cast<CVPixelBufferRef>(frame->data[3]);
    IOSurfaceRef surface    = buffer ? CVPixelBufferGetIOSurface(buffer) : nullptr;
    GrDirectContext *direct = context ? context->asDirectContext() : nullptr;
    bool full;

    if (!surface || !direct || CVPixelBufferGetPlaneCount(buffer) != 2) {
        return nullptr;
    }

    switch (CVPixelBufferGetPixelFormatType(buffer)) {
        case kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange:
            full = false;
            break;
        case kCVPixelFormatType_420YpCbCr8BiPlanarFullRange:
            full = true;
            break;
        default:
            return nullptr;
    }

    SurfaceTextures *textures = new SurfaceTextures();
    textures->m_Buffer        = CVPixelBufferRetain(buffer);

    GrBackendTexture backendTextures[SkYUVAInfo::kMaxPlanes];
    bool ok = true;

#ifdef NIDIUM_METAL
    for (int i = 0; i < 2 && ok; i++) {
        ok = MetalContext::WrapIOSurface(
            surface, i, i == 0 ? MetalContext::kR8_Format : MetalContext::kRG8_Format,
            static_cast<int>(CVPixelBufferGetWidthOfPlane(buffer, i)),
            static_cast<int>(CVPixelBufferGetHeightOfPlane(buffer, i)),
            &backendTextures[i]);
    }
#else
    NIDIUM_GL_CALL_MAIN(GenTextures(2, textures->m_Textures));

    for (int i = 0; i < 2 && ok; i++) {
        GLsizei width   = static_cast<GLsizei>(CVPixelBufferGetWidthOfPlane(buffer, i));
        GLsizei height  = static_cast<GLsizei>(CVPixelBufferGetHeightOfPlane(buffer, i));
        GLenum internal = i == 0 ? GL_R8 : GL_RG8;

        NIDIUM_GL_CALL_MAIN(BindTexture(GL_TEXTURE_RECTANGLE, textures->m_Textures[i]));

        ok = CGLTexImageIOSurface2D(CGLGetCurrentContext(), GL_TEXTURE_RECTANGLE,
                                    internal, width, height,
                                    i == 0 ? GL_RED : GL_RG, GL_UNSIGNED_BYTE,
                                    surface, i) == kCGLNoError;

        GrGLTextureInfo info;
        info.fTarget = GL_TEXTURE_RECTANGLE;
        info.fID     = textures->m_Textures[i];
        info.fFormat = internal;

        backendTextures[i]
            = GrBackendTextures::MakeGL(width, height, skgpu::Mipmapped::kNo, info);
    }

    NIDIUM_GL_CALL_MAIN(BindTexture(GL_TEXTURE_RECTANGLE, 0));
    /* Skia tracks what is bound */
    direct->resetContext(kTextureBinding_GrGLBackendState);
#endif

    if (!ok) {
        SurfaceTextures::Release(textures);
        return nullptr;
    }

    /* The visible size : the planes can be padded */
    SkYUVAInfo info({ frame->width, frame->height }, SkYUVAInfo::PlaneConfig::kY_UV,
                    SkYUVAInfo::Subsampling::k420, FrameColorSpace(frame, full));

    /* Calls Release() in every case */
    return SkImages::TextureFromYUVATextures(
        context, GrYUVABackendTextures(info, backendTextures, kTopLeft_GrSurfaceOrigin),
        nullptr, SurfaceTextures::Release, textures);
}
#endif

sk_sp<SkImage> VideoFrameImage(GrRecordingContext *context, const AVFrame *frame)
{
    if (!frame) {
        return nullptr;
    }

#ifdef __APPLE__
    if (frame->format == AV_PIX_FMT_VIDEOTOOLBOX) {
        sk_sp<SkImage> image = ImageFromSurface(context, frame);
        if (image) {
            return image;
        }

        /* Not expected, see Video::processFrame() : copy it to memory */
        AVFrame *copy = av_frame_alloc();

        if (copy && av_hwframe_transfer_data(copy, frame, 0) == 0) {
            copy->colorspace  = frame->colorspace;
            copy->color_range = frame->color_range;

            image = ImageFromPlanes(context, copy);
        }

        av_frame_free(&copy);

        return image;
    }
#endif

    return ImageFromPlanes(context, frame);
}

} // namespace Graphics
} // namespace Nidium
