/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/ANGLEContext.h"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreVideo/CoreVideo.h>
#include <IOSurface/IOSurface.h>

#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrDirectContext.h"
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

#include <angle_entry_points.h>

namespace Nidium {
namespace Graphics {

/* The context of ANGLE that is current (they are only used by the main thread) */
static ANGLEContext *g_Current = nullptr;

static EGLConfig g_Config = nullptr;
/* One sample per pixel, no depth nor stencil buffer */
static EGLConfig g_PlainConfig = nullptr;

static EGLDisplay Display()
{
    static EGLDisplay display = EGL_NO_DISPLAY;
    static bool tried         = false;

    if (tried) {
        return display;
    }

    tried = true;

#ifdef NIDIUM_METAL
    /* The device Skia draws with : textures are shared with it */
    uint64_t device = MetalContext::DeviceRegistryID();

    const EGLAttrib displayAttributes[] = {
        EGL_PLATFORM_ANGLE_TYPE_ANGLE, EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE,
        EGL_PLATFORM_ANGLE_DEVICE_ID_HIGH_ANGLE, static_cast<EGLAttrib>(device >> 32),
        EGL_PLATFORM_ANGLE_DEVICE_ID_LOW_ANGLE, static_cast<EGLAttrib>(device & 0xffffffff),
        EGL_NONE
    };
#else
    const EGLAttrib displayAttributes[] = {
        EGL_PLATFORM_ANGLE_TYPE_ANGLE, EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE,
        EGL_NONE
    };
#endif

    EGLDisplay dpy = EGL_GetPlatformDisplay(
        EGL_PLATFORM_ANGLE_ANGLE, reinterpret_cast<void *>(EGL_DEFAULT_DISPLAY),
        displayAttributes);

    if (dpy == EGL_NO_DISPLAY || !EGL_Initialize(dpy, nullptr, nullptr)) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't create a Metal display (EGL error 0x%x)",
                 EGL_GetError());
        return EGL_NO_DISPLAY;
    }

    /* What WebGL gives by default : antialiasing, depth and stencil */
    const EGLint configAttributes[] = {
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 8,
        EGL_SAMPLE_BUFFERS, 1, EGL_SAMPLES, 4,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
        EGL_NONE
    };

    EGLint count = 0;

    if (!EGL_ChooseConfig(dpy, configAttributes, &g_Config, 1, &count) || count < 1) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "No EGL config (EGL error 0x%x)", EGL_GetError());
        return EGL_NO_DISPLAY;
    }

    const EGLint plainAttributes[] = {
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 0, EGL_STENCIL_SIZE, 0,
        EGL_SAMPLE_BUFFERS, 0,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
        EGL_NONE
    };

    if (!EGL_ChooseConfig(dpy, plainAttributes, &g_PlainConfig, 1, &count) || count < 1) {
        g_PlainConfig = g_Config;
    }

    display = dpy;

    return display;
}

ANGLEContext *ANGLEContext::Create(int width, int height, bool plain)
{
    EGLDisplay display = Display();

    if (display == EGL_NO_DISPLAY) {
        return nullptr;
    }

    const EGLint contextAttributes[] = {
        EGL_CONTEXT_CLIENT_VERSION, 2,
        /* The validation and the behaviors of WebGL */
        EGL_CONTEXT_WEBGL_COMPATIBILITY_ANGLE, EGL_TRUE,
        EGL_CONTEXT_BIND_GENERATES_RESOURCE_CHROMIUM, EGL_FALSE,
        /* Buffers and textures start filled with zeros */
        EGL_ROBUST_RESOURCE_INITIALIZATION_ANGLE, EGL_TRUE,
        /* getExtension() doesn't exist yet : what the GPU has is enabled */
        EGL_EXTENSIONS_ENABLED_ANGLE, EGL_TRUE,
        EGL_NONE
    };

    EGLContext context = EGL_CreateContext(display, plain ? g_PlainConfig : g_Config,
                                           EGL_NO_CONTEXT, contextAttributes);

    if (context == EGL_NO_CONTEXT) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't create a context (EGL error 0x%x)",
                 EGL_GetError());
        return nullptr;
    }

    ANGLEContext *ctx = new ANGLEContext();

    ctx->m_Context = context;
    ctx->m_Plain   = plain;

    if (!ctx->createSurface(width, height)) {
        delete ctx;
        return nullptr;
    }

    return ctx;
}

ANGLEContext::~ANGLEContext()
{
    EGLDisplay display = Display();

#ifdef NIDIUM_METAL
    if (m_WrappedImage && this->makeCurrent()) {
        GL_DeleteTextures(1, &m_WrappedTexture);
        EGL_DestroyImage(display, static_cast<EGLImage>(m_WrappedImage));
    }
#endif

    this->destroySurface();

    if (m_Context) {
        EGL_DestroyContext(display, static_cast<EGLContext>(m_Context));
    }
}

bool ANGLEContext::createSurface(int width, int height)
{
    EGLDisplay display = Display();

    width  = nidium_max(width, 1);
    height = nidium_max(height, 1);

    int32_t bytesPerElement = 4;
    uint32_t pixelFormat    = kCVPixelFormatType_32BGRA;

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

    m_IOSurface = IOSurfaceCreate(properties);

    CFRelease(properties);
    for (CFNumberRef value : values) {
        CFRelease(value);
    }

    if (!m_IOSurface) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't create an IOSurface of %dx%d", width, height);
        return false;
    }

    EGLConfig config = m_Plain ? g_PlainConfig : g_Config;
    EGLint target    = EGL_TEXTURE_2D;
    EGL_GetConfigAttrib(display, config, EGL_BIND_TO_TEXTURE_TARGET_ANGLE, &target);

    const EGLint surfaceAttributes[] = {
        EGL_WIDTH, width,
        EGL_HEIGHT, height,
        EGL_IOSURFACE_PLANE_ANGLE, 0,
        EGL_TEXTURE_TARGET, target,
        EGL_TEXTURE_INTERNAL_FORMAT_ANGLE, 0x80E1 /* GL_BGRA_EXT */,
        EGL_TEXTURE_FORMAT, EGL_TEXTURE_RGBA,
        EGL_TEXTURE_TYPE_ANGLE, 0x1401 /* GL_UNSIGNED_BYTE */,
        EGL_NONE
    };

    EGLSurface surface = EGL_CreatePbufferFromClientBuffer(
        display, EGL_IOSURFACE_ANGLE, m_IOSurface, config, surfaceAttributes);

    if (surface == EGL_NO_SURFACE) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't create a surface of %dx%d (EGL error 0x%x)",
                 width, height, EGL_GetError());
        CFRelease(m_IOSurface);
        m_IOSurface = nullptr;

        return false;
    }

    m_Surface = surface;
    m_Width   = width;
    m_Height  = height;

    return true;
}

void ANGLEContext::destroySurface()
{
    EGLDisplay display = Display();

    if (g_Current == this) {
        EGL_MakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        g_Current = nullptr;
    }

    m_Image.reset();

#ifndef NIDIUM_METAL
    if (m_Texture) {
        NIDIUM_GL_CALL_MAIN(DeleteTextures(1, &m_Texture));
        m_Texture = 0;

        if (GrDirectContext *direct = SkiaContext::GetGrContext()) {
            direct->resetContext(kTextureBinding_GrGLBackendState);
        }
    }
#endif

    if (m_Surface) {
        EGL_DestroySurface(display, static_cast<EGLSurface>(m_Surface));
        m_Surface = nullptr;
    }

    if (m_IOSurface) {
        CFRelease(m_IOSurface);
        m_IOSurface = nullptr;
    }
}

bool ANGLEContext::makeCurrent()
{
    if (g_Current == this) {
        return true;
    }

    if (!m_Surface
        || !EGL_MakeCurrent(Display(), static_cast<EGLSurface>(m_Surface),
                            static_cast<EGLSurface>(m_Surface),
                            static_cast<EGLContext>(m_Context))) {
        return false;
    }

    g_Current = this;

    return true;
}

bool ANGLEContext::setSize(int width, int height)
{
    this->destroySurface();

    return this->createSurface(width, height) && this->makeCurrent();
}

void ANGLEContext::flush()
{
    if (!this->makeCurrent()) {
        return;
    }

    GL_Flush();
    EGL_WaitUntilWorkScheduledANGLE(Display());
}

sk_sp<SkImage> ANGLEContext::image()
{
    GrDirectContext *direct = SkiaContext::GetGrContext();

    if (!direct || !m_IOSurface) {
        return nullptr;
    }

    if (m_Image) {
        return m_Image;
    }

#ifdef NIDIUM_METAL
    /* A texture of Metal that is the IOSurface : it follows what is drawn in it */
    GrBackendTexture texture;

    if (!MetalContext::WrapIOSurface(m_IOSurface, 0, MetalContext::kBGRA8_Format,
                                     m_Width, m_Height, &texture)) {
        return nullptr;
    }

    /* The first row of the surface is the bottom one */
    m_Image = SkImages::BorrowTextureFrom(direct, texture, kBottomLeft_GrSurfaceOrigin,
                                          kBGRA_8888_SkColorType, kPremul_SkAlphaType,
                                          nullptr);

    return m_Image;
#else
    /*
        OpenGL sees an IOSurface as a rectangle texture, which follows what
        is drawn in it
    */
    NIDIUM_GL_CALL_MAIN(GenTextures(1, &m_Texture));
    NIDIUM_GL_CALL_MAIN(BindTexture(GL_TEXTURE_RECTANGLE, m_Texture));

    bool ok = CGLTexImageIOSurface2D(CGLGetCurrentContext(), GL_TEXTURE_RECTANGLE,
                                     GL_RGBA, m_Width, m_Height, GL_BGRA,
                                     GL_UNSIGNED_INT_8_8_8_8_REV, m_IOSurface, 0)
              == kCGLNoError;

    NIDIUM_GL_CALL_MAIN(BindTexture(GL_TEXTURE_RECTANGLE, 0));
    /* Skia tracks what is bound */
    direct->resetContext(kTextureBinding_GrGLBackendState);

    if (!ok) {
        NIDIUM_GL_CALL_MAIN(DeleteTextures(1, &m_Texture));
        m_Texture = 0;

        return nullptr;
    }

    GrGLTextureInfo info;
    info.fTarget = GL_TEXTURE_RECTANGLE;
    info.fID     = m_Texture;
    info.fFormat = GL_RGBA8;

    GrBackendTexture texture
        = GrBackendTextures::MakeGL(m_Width, m_Height, skgpu::Mipmapped::kNo, info);

    /* The first row of the IOSurface is the bottom of what GL drew */
    m_Image = SkImages::BorrowTextureFrom(direct, texture, kBottomLeft_GrSurfaceOrigin,
                                          kRGBA_8888_SkColorType, kPremul_SkAlphaType,
                                          nullptr);

    return m_Image;
#endif
}

#ifdef NIDIUM_METAL
uint32_t ANGLEContext::wrapMetalTexture(void *texture)
{
    EGLDisplay display = Display();

    if (texture == m_Wrapped && m_WrappedTexture) {
        return m_WrappedTexture;
    }

    if (m_WrappedImage) {
        GL_DeleteTextures(1, &m_WrappedTexture);
        EGL_DestroyImage(display, static_cast<EGLImage>(m_WrappedImage));

        m_WrappedImage   = nullptr;
        m_WrappedTexture = 0;
        m_Wrapped        = nullptr;
    }

    if (!texture) {
        return 0;
    }

    EGLImage image = EGL_CreateImage(display, EGL_NO_CONTEXT, EGL_METAL_TEXTURE_ANGLE,
                                     static_cast<EGLClientBuffer>(texture), nullptr);

    if (image == EGL_NO_IMAGE) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't use a texture of Metal (EGL error 0x%x)",
                 EGL_GetError());
        return 0;
    }

    GL_GenTextures(1, &m_WrappedTexture);
    GL_BindTexture(GL_TEXTURE_2D, m_WrappedTexture);
    GL_EGLImageTargetTexture2DOES(GL_TEXTURE_2D, image);

    m_WrappedImage = image;
    m_Wrapped      = texture;

    return m_WrappedTexture;
}

void ANGLEContext::waitEvent(void *event, uint64_t value)
{
    EGLDisplay display = Display();

    const EGLAttrib attributes[] = {
        EGL_SYNC_METAL_SHARED_EVENT_OBJECT_ANGLE, reinterpret_cast<EGLAttrib>(event),
        EGL_SYNC_METAL_SHARED_EVENT_SIGNAL_VALUE_HI_ANGLE, static_cast<EGLAttrib>(value >> 32),
        EGL_SYNC_METAL_SHARED_EVENT_SIGNAL_VALUE_LO_ANGLE,
        static_cast<EGLAttrib>(value & 0xffffffff),
        /* Nothing to signal : the event is the one of Skia */
        EGL_SYNC_CONDITION, EGL_SYNC_METAL_SHARED_EVENT_SIGNALED_ANGLE,
        EGL_NONE
    };

    EGLSync sync = EGL_CreateSync(display, EGL_SYNC_METAL_SHARED_EVENT_ANGLE, attributes);

    if (sync == EGL_NO_SYNC) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't wait for an event (EGL error 0x%x)",
                 EGL_GetError());
        return;
    }

    /* Encoded in the commands of the context : the CPU doesn't wait */
    EGL_WaitSync(display, sync, 0);
    EGL_DestroySync(display, sync);
}
#endif

} // namespace Graphics
} // namespace Nidium
