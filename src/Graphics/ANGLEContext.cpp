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

    display = dpy;

    return display;
}

/*
    The config that has what the attributes ask for, and nothing more : ANGLE
    has the eight of them (a depth buffer of 24 bits or none, a stencil buffer
    of 8 bits or none, 4 samples or one), all with 8 bits of alpha (a surface
    without alpha is a format of its IOSurface, see createSurface()).
*/
static EGLConfig ConfigFor(EGLDisplay display, const ANGLEContext::Attributes &attributes)
{
    static EGLConfig configs[8];
    static bool tried[8];

    int index = (attributes.depth ? 1 : 0) | (attributes.stencil ? 2 : 0) | (attributes.antialias ? 4 : 0);

    if (tried[index]) {
        return configs[index];
    }

    tried[index] = true;

    const EGLint depth = attributes.depth ? 24 : 0, stencil = attributes.stencil ? 8 : 0,
                 samples = attributes.antialias ? 4 : 0;
    const EGLint wanted[] = {
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, depth, EGL_STENCIL_SIZE, stencil,
        EGL_SAMPLE_BUFFERS, samples ? 1 : 0, EGL_SAMPLES, samples,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
        EGL_NONE
    };

    /* These are minimums : the ones that have more come too */
    EGLConfig found[64];
    EGLint count = 0;

    if (!EGL_ChooseConfig(display, wanted, found, 64, &count) || count < 1) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "No EGL config (EGL error 0x%x)", EGL_GetError());
        return nullptr;
    }

    configs[index] = found[0];

    for (EGLint i = 0; i < count; i++) {
        EGLint hasDepth = 0, hasStencil = 0, hasSamples = 0;

        EGL_GetConfigAttrib(display, found[i], EGL_DEPTH_SIZE, &hasDepth);
        EGL_GetConfigAttrib(display, found[i], EGL_STENCIL_SIZE, &hasStencil);
        EGL_GetConfigAttrib(display, found[i], EGL_SAMPLES, &hasSamples);

        if ((hasDepth > 0) == (depth > 0) && (hasStencil > 0) == (stencil > 0)
            && (hasSamples > 1) == (samples > 1)) {
            configs[index] = found[i];
            break;
        }
    }

    return configs[index];
}

ANGLEContext *ANGLEContext::Create(int width, int height, bool plain)
{
    Attributes attributes;

    if (plain) {
        attributes.depth     = false;
        attributes.stencil   = false;
        attributes.antialias = false;
        attributes.webgl     = false;
    }

    return Create(width, height, attributes);
}

ANGLEContext *ANGLEContext::Create(int width, int height, const Attributes &attributes)
{
    EGLDisplay display = Display();

    if (display == EGL_NO_DISPLAY) {
        return nullptr;
    }

    EGLConfig config = ConfigFor(display, attributes);

    if (!config) {
        return nullptr;
    }

    const EGLint contextAttributes[] = {
        EGL_CONTEXT_CLIENT_VERSION, attributes.version,
        /* The validation and the behaviors of WebGL */
        EGL_CONTEXT_WEBGL_COMPATIBILITY_ANGLE, EGL_TRUE,
        EGL_CONTEXT_BIND_GENERATES_RESOURCE_CHROMIUM, EGL_FALSE,
        /* Buffers and textures start filled with zeros */
        EGL_ROBUST_RESOURCE_INITIALIZATION_ANGLE, EGL_TRUE,
        /* WebGL enables the extensions that getExtension() is asked for ; a shader layer has what the GPU has */
        EGL_EXTENSIONS_ENABLED_ANGLE, attributes.webgl ? EGL_FALSE : EGL_TRUE,
        EGL_NONE
    };

    EGLContext context = EGL_CreateContext(display, config, EGL_NO_CONTEXT, contextAttributes);

    if (context == EGL_NO_CONTEXT) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't create a context (EGL error 0x%x)",
                 EGL_GetError());
        return nullptr;
    }

    ANGLEContext *ctx = new ANGLEContext();

    ctx->m_Context    = context;
    ctx->m_Config     = config;
    ctx->m_Attributes = attributes;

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
    int count          = m_Attributes.preserve ? 1 : 2;

    width  = nidium_max(width, 1);
    height = nidium_max(height, 1);

    EGLConfig config = static_cast<EGLConfig>(m_Config);
    EGLint target    = EGL_TEXTURE_2D;
    EGL_GetConfigAttrib(display, config, EGL_BIND_TO_TEXTURE_TARGET_ANGLE, &target);

    const EGLint surfaceAttributes[] = {
        EGL_WIDTH, width,
        EGL_HEIGHT, height,
        EGL_IOSURFACE_PLANE_ANGLE, 0,
        EGL_TEXTURE_TARGET, target,
        /*
            GL_RGB : a surface whose alpha is one and stays so, whatever is
            drawn (ANGLE never writes it). Its memory is the same.
        */
        EGL_TEXTURE_INTERNAL_FORMAT_ANGLE, m_Attributes.alpha ? 0x80E1 /* GL_BGRA_EXT */ : 0x1907 /* GL_RGB */,
        EGL_TEXTURE_FORMAT, EGL_TEXTURE_RGBA,
        EGL_TEXTURE_TYPE_ANGLE, 0x1401 /* GL_UNSIGNED_BYTE */,
        EGL_NONE
    };

    for (int i = 0; i < count; i++) {
        m_IOSurfaces[i] = IOSurfaceImage::CreateSurface(width, height, IOSurfaceImage::kBGRA8_Format);

        if (!m_IOSurfaces[i]) {
            ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't create an IOSurface of %dx%d", width, height);
            this->destroySurface();

            return false;
        }

        m_Surfaces[i] = EGL_CreatePbufferFromClientBuffer(display, EGL_IOSURFACE_ANGLE, m_IOSurfaces[i], config,
                                                          surfaceAttributes);

        if (m_Surfaces[i] == EGL_NO_SURFACE) {
            ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't create a surface of %dx%d (EGL error 0x%x)",
                     width, height, EGL_GetError());
            m_Surfaces[i] = nullptr;
            this->destroySurface();

            return false;
        }
    }

    m_Back   = 0;
    m_Front  = 0;
    m_Width  = width;
    m_Height = height;

    return true;
}

void ANGLEContext::destroySurface()
{
    EGLDisplay display = Display();

    if (g_Current == this) {
        EGL_MakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        g_Current = nullptr;
    }

    for (int i = 0; i < 2; i++) {
        m_Images[i].reset();

        if (m_Surfaces[i]) {
            EGL_DestroySurface(display, static_cast<EGLSurface>(m_Surfaces[i]));
            m_Surfaces[i] = nullptr;
        }

        if (m_IOSurfaces[i]) {
            CFRelease(m_IOSurfaces[i]);
            m_IOSurfaces[i] = nullptr;
        }
    }
}

bool ANGLEContext::makeCurrent()
{
    if (g_Current == this) {
        return true;
    }

    EGLSurface surface = static_cast<EGLSurface>(m_Surfaces[m_Back]);

    if (!surface || !EGL_MakeCurrent(Display(), surface, surface, static_cast<EGLContext>(m_Context))) {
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

bool ANGLEContext::present()
{
    if (!m_Surfaces[1]) {
        return false;
    }

    /* What was drawn is on its way before the surface is somebody else's to read */
    this->flush();

    m_Front = m_Back;
    m_Back  = 1 - m_Back;

    if (g_Current == this) {
        g_Current = nullptr;
    }

    return this->makeCurrent();
}

sk_sp<SkImage> ANGLEContext::image()
{
    /* The first row of the surface is the bottom of what GL drew */
    return m_Images[m_Front].get(m_IOSurfaces[m_Front], m_Width, m_Height, IOSurfaceImage::kBGRA8_Format, true,
                                 false, 0, m_Attributes.alpha && !m_Attributes.premultipliedAlpha);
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
