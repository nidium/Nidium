/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/VideoFrameImage.h"

#include "include/core/SkColorFilter.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkData.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkPixmap.h"
#include "include/core/SkYUVAInfo.h"
#include "include/core/SkYUVAPixmaps.h"
#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/effects/SkRuntimeEffect.h"

#include <algorithm>
#include <cmath>

extern "C" {
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
#include <libavutil/mastering_display_metadata.h>
#include <libavutil/pixfmt.h>
}

#ifdef _WIN32
#include "Graphics/D3D11Context.h"
#elif defined(NIDIUM_METAL)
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

    |deep| : samples of more than 8 bits, given as 16 bits ones (10 bits in
    the high bits). Black and white of the limited range are then at 64 and
    940 of 1023, which is 16 and 235 of 255 within 0.3% : only BT.2020,
    what such files usually are, has its own numbers in Skia.
*/
static SkYUVColorSpace FrameColorSpace(const AVFrame *frame, bool full, bool deep = false)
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
            if (deep) {
                return full ? kBT2020_10bit_Full_SkYUVColorSpace
                            : kBT2020_10bit_Limited_SkYUVColorSpace;
            }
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
static sk_sp<SkImage> ImageFromPlanes(SkiaGPU *gpu, const AVFrame *frame)
{
    SkYUVAInfo::PlaneConfig planes = SkYUVAInfo::PlaneConfig::kY_U_V;
    SkYUVAInfo::Subsampling subsampling;
    bool full = frame->color_range == AVCOL_RANGE_JPEG;
    /* 16 bits per sample, see Video::convertFrame() */
    bool deep = false;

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
        case AV_PIX_FMT_YUV420P16LE:
            deep        = true;
            subsampling = SkYUVAInfo::Subsampling::k420;
            break;
        case AV_PIX_FMT_YUV422P16LE:
            deep        = true;
            subsampling = SkYUVAInfo::Subsampling::k422;
            break;
        case AV_PIX_FMT_YUV444P16LE:
            deep        = true;
            subsampling = SkYUVAInfo::Subsampling::k444;
            break;
        case AV_PIX_FMT_P010LE:
        case AV_PIX_FMT_P016LE:
            /* The samples are in the high bits */
            deep        = true;
            planes      = SkYUVAInfo::PlaneConfig::kY_UV;
            subsampling = SkYUVAInfo::Subsampling::k420;
            break;
        default:
            /* See Video::IsDrawableFormat() */
            return nullptr;
    }

    SkYUVAInfo info({ frame->width, frame->height }, planes, subsampling,
                    FrameColorSpace(frame, full, deep));
    size_t rowBytes[SkYUVAInfo::kMaxPlanes] = {};
    int numPlanes = info.numPlanes();

    for (int i = 0; i < numPlanes; i++) {
        if (frame->linesize[i] <= 0 || !frame->data[i]) {
            return nullptr;
        }
        rowBytes[i] = frame->linesize[i];
    }

    SkYUVAPixmapInfo pixmapInfo(info,
                                deep ? SkYUVAPixmapInfo::DataType::kUnorm16
                                     : SkYUVAPixmapInfo::DataType::kUnorm8,
                                rowBytes);
    if (!pixmapInfo.isValid()) {
        return nullptr;
    }

    SkPixmap pixmaps[SkYUVAInfo::kMaxPlanes];

    for (int i = 0; i < numPlanes; i++) {
        pixmaps[i].reset(pixmapInfo.planeInfo(i), frame->data[i], frame->linesize[i]);
    }

    return ImageFromYUVA(gpu, SkYUVAPixmaps::FromExternalPixmaps(info, pixmaps));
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
    The planes of a video of 10 bits have 16 bits per sample, the 10 in the
    high ones : textures of 16 bits read them as they are.
*/
static sk_sp<SkImage> ImageFromSurface(SkiaGPU *gpu, const AVFrame *frame)
{
    CVPixelBufferRef buffer = reinterpret_cast<CVPixelBufferRef>(frame->data[3]);
    IOSurfaceRef surface    = buffer ? CVPixelBufferGetIOSurface(buffer) : nullptr;
    bool full, deep = false;

    if (!surface || !gpu || CVPixelBufferGetPlaneCount(buffer) != 2) {
        return nullptr;
    }

    switch (CVPixelBufferGetPixelFormatType(buffer)) {
        case kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange:
            full = false;
            break;
        case kCVPixelFormatType_420YpCbCr8BiPlanarFullRange:
            full = true;
            break;
        case kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange:
            full = false;
            deep = true;
            break;
        case kCVPixelFormatType_420YpCbCr10BiPlanarFullRange:
            full = true;
            deep = true;
            break;
        default:
            return nullptr;
    }

    SurfaceTextures *textures = new SurfaceTextures();
    textures->m_Buffer        = CVPixelBufferRetain(buffer);

    SkiaTexture backendTextures[SkYUVAInfo::kMaxPlanes];
    bool ok = true;

#ifdef NIDIUM_METAL
    for (int i = 0; i < 2 && ok; i++) {
        ok = MetalContext::WrapIOSurface(
            gpu, surface, i,
            i == 0 ? (deep ? MetalContext::kR16_Format : MetalContext::kR8_Format)
                   : (deep ? MetalContext::kRG16_Format : MetalContext::kRG8_Format),
            static_cast<int>(CVPixelBufferGetWidthOfPlane(buffer, i)),
            static_cast<int>(CVPixelBufferGetHeightOfPlane(buffer, i)),
            &backendTextures[i]);
    }
#else
    NIDIUM_GL_CALL_MAIN(GenTextures(2, textures->m_Textures));

    for (int i = 0; i < 2 && ok; i++) {
        GLsizei width   = static_cast<GLsizei>(CVPixelBufferGetWidthOfPlane(buffer, i));
        GLsizei height  = static_cast<GLsizei>(CVPixelBufferGetHeightOfPlane(buffer, i));
        GLenum internal = i == 0 ? (deep ? GL_R16 : GL_R8) : (deep ? GL_RG16 : GL_RG8);

        NIDIUM_GL_CALL_MAIN(BindTexture(GL_TEXTURE_RECTANGLE, textures->m_Textures[i]));

        ok = CGLTexImageIOSurface2D(CGLGetCurrentContext(), GL_TEXTURE_RECTANGLE,
                                    internal, width, height,
                                    i == 0 ? GL_RED : GL_RG,
                                    deep ? GL_UNSIGNED_SHORT : GL_UNSIGNED_BYTE,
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
    gpu->resetContext(kTextureBinding_GrGLBackendState);
#endif

    if (!ok) {
        SurfaceTextures::Release(textures);
        return nullptr;
    }

    /* The visible size : the planes can be padded */
    SkYUVAInfo info({ frame->width, frame->height }, SkYUVAInfo::PlaneConfig::kY_UV,
                    SkYUVAInfo::Subsampling::k420, FrameColorSpace(frame, full, deep));

    /* Calls Release() in every case */
    sk_sp<SkImage> image = ImageFromYUVA(gpu, info, backendTextures, SurfaceTextures::Release, textures);

#ifdef NIDIUM_GRAPHITE
    /* The image has its references */
    MetalContext::ReleaseTexture(backendTextures[0]);
    MetalContext::ReleaseTexture(backendTextures[1]);
#endif

    return image;
}
#endif

#ifdef _WIN32
/* A frame decoded by the GPU : two planes in a texture of Direct3D 11, which is copied, see D3D11Context */
static sk_sp<SkImage> ImageFromSurface(SkiaGPU *gpu, const AVFrame *frame)
{
    ID3D11Texture2D *texture = reinterpret_cast<ID3D11Texture2D *>(frame->data[0]);
    const bool full          = frame->color_range == AVCOL_RANGE_JPEG;
    const int slice          = static_cast<int>(reinterpret_cast<intptr_t>(frame->data[1]));
    SkiaTexture planes[SkYUVAInfo::kMaxPlanes];
    void *copy = nullptr;
    bool deep  = false;

    if (frame->hw_frames_ctx) {
        deep = reinterpret_cast<AVHWFramesContext *>(frame->hw_frames_ctx->data)->sw_format == AV_PIX_FMT_P010LE;
    }

    if (!D3D11Context::WrapVideoFrame(gpu, texture, slice, frame->width, frame->height, planes, &copy)) {
        D3D11Context::ReleaseVideoFrame(copy);
        return nullptr;
    }

    SkYUVAInfo info({ frame->width, frame->height }, SkYUVAInfo::PlaneConfig::kY_UV,
                    SkYUVAInfo::Subsampling::k420, FrameColorSpace(frame, full, deep));

    /* Calls ReleaseVideoFrame() in every case */
    return ImageFromYUVA(gpu, info, planes, D3D11Context::ReleaseVideoFrame, copy);
}
#endif

/* The format of what the hardware decodes, for ImageFromSurface() */
#ifdef __APPLE__
#define NIDIUM_HARDWARE_FORMAT AV_PIX_FMT_VIDEOTOOLBOX
#elif defined(_WIN32)
#define NIDIUM_HARDWARE_FORMAT AV_PIX_FMT_D3D11
#endif

sk_sp<SkImage> VideoFrameImage(SkiaGPU *gpu, const AVFrame *frame)
{
    if (!frame) {
        return nullptr;
    }

#ifdef NIDIUM_HARDWARE_FORMAT
    if (frame->format == NIDIUM_HARDWARE_FORMAT) {
        sk_sp<SkImage> image = ImageFromSurface(gpu, frame);
        if (image) {
            return image;
        }

        /* Not expected, see Video::processFrame() : copy it to memory */
        AVFrame *copy = av_frame_alloc();

        if (copy && av_hwframe_transfer_data(copy, frame, 0) == 0) {
            copy->colorspace  = frame->colorspace;
            copy->color_range = frame->color_range;
            copy->color_trc   = frame->color_trc;

            image = ImageFromPlanes(gpu, copy);
        }

        av_frame_free(&copy);

        return image;
    }
#endif

    return ImageFromPlanes(gpu, frame);
}

/*
    HDR (PQ, the transfer function of HDR10 and Dolby Vision) drawn for a
    display that isn't : the values of the frame are light, up to 10 000
    nits, in the colors of BT.2020, and drawn as they are they give a gray
    and pale picture.

    - What is brighter than the display is brought back in its range with
      the curve of BT.2390 : nothing changes below a knee (92 nits for a
      file that goes up to 1000), and what is above shares what is left up
      to the white of the display. It's applied to the brightest of the three
      components, in the scale of PQ, and the others follow : colors keep
      their hue.
    - White of the display is 203 nits, where BT.2408 puts the white of a
      HDR picture.
    - Then the colors of BT.2020 become the ones of BT.709 (what can't be
      shown is clipped), encoded for the display a video that isn't HDR is
      made for (BT.1886, a gamma of 2.4) : the result is what such a video
      has, and is drawn as one.
*/
static const char *const kPQToSDR = R"(
    uniform float srcPeak;
    uniform float dstPeak;

    float pqToLinear(float e) {
        float p = pow(max(e, 0.0), 1.0 / 78.84375);
        return pow(max(p - 0.8359375, 0.0) / (18.8515625 - 18.6875 * p), 1.0 / 0.1593017578125);
    }

    half4 main(half4 color) {
        float3 e = float3(color.rgb);
        float3 lin = float3(pqToLinear(e.r), pqToLinear(e.g), pqToLinear(e.b));
        float top = max(e.r, max(e.g, e.b));

        if (top > 0.0001) {
            float maxLum = dstPeak / srcPeak;
            float knee = 1.5 * maxLum - 0.5;
            float e1 = min(top / srcPeak, 1.0);
            float e2 = e1;

            if (e1 > knee) {
                float t = (e1 - knee) / (1.0 - knee);
                float t2 = t * t;
                float t3 = t2 * t;

                e2 = (2.0 * t3 - 3.0 * t2 + 1.0) * knee + (t3 - 2.0 * t2 + t) * (1.0 - knee)
                     + (3.0 * t2 - 2.0 * t3) * maxLum;
            }

            lin *= pqToLinear(e2 * srcPeak) / max(pqToLinear(top), 1e-9);
        }

        /* 1 is the white of the display */
        lin *= 10000.0 / 203.0;

        float3 rgb = float3(
            1.660491 * lin.r - 0.587641 * lin.g - 0.072850 * lin.b,
            -0.124550 * lin.r + 1.132900 * lin.g - 0.008349 * lin.b,
            -0.018151 * lin.r - 0.100579 * lin.g + 1.118730 * lin.b);

        rgb = pow(clamp(rgb, float3(0.0), float3(1.0)), float3(1.0 / 2.4));

        return half4(half3(rgb), color.a);
    }
)";

/* The value of PQ for a light in nits */
static float PQFromNits(double nits)
{
    double y = std::pow(nits / 10000.0, 0.1593017578125);

    return static_cast<float>(
        std::pow((0.8359375 + 18.8515625 * y) / (1.0 + 18.6875 * y), 78.84375));
}

sk_sp<SkColorFilter> VideoFrameColorFilter(const AVFrame *frame)
{
    if (!frame || frame->color_trc != AVCOL_TRC_SMPTE2084) {
        return nullptr;
    }

    static sk_sp<SkRuntimeEffect> effect
        = SkRuntimeEffect::MakeForColorFilter(SkString(kPQToSDR)).effect;
    /* Usually the same for a whole file */
    static sk_sp<SkColorFilter> filter;
    static int filterPeak = 0;

    if (!effect) {
        return nullptr;
    }

    /*
        The brightest the file has : what it says of its content, or of the
        display it was made on, and 1000 nits (most of them) when it says
        nothing.
    */
    double nits = 0;
    const AVFrameSideData *side
        = av_frame_get_side_data(frame, AV_FRAME_DATA_CONTENT_LIGHT_LEVEL);

    if (side) {
        nits = reinterpret_cast<const AVContentLightMetadata *>(side->data)->MaxCLL;
    }

    if (nits <= 0
        && (side = av_frame_get_side_data(frame, AV_FRAME_DATA_MASTERING_DISPLAY_METADATA))) {
        const AVMasteringDisplayMetadata *display
            = reinterpret_cast<const AVMasteringDisplayMetadata *>(side->data);

        if (display->has_luminance) {
            nits = av_q2d(display->max_luminance);
        }
    }

    if (nits <= 0) {
        nits = 1000;
    }

    int peak = static_cast<int>(std::clamp(nits, 203.0, 10000.0));

    if (!filter || peak != filterPeak) {
        float uniforms[2] = { PQFromNits(peak), PQFromNits(203) };

        filter     = effect->makeColorFilter(SkData::MakeWithCopy(uniforms, sizeof(uniforms)));
        filterPeak = peak;
    }

    return filter;
}

} // namespace Graphics
} // namespace Nidium
