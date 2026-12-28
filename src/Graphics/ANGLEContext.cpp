/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/ANGLEContext.h"

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <CoreVideo/CoreVideo.h>
#include <IOSurface/IOSurfaceRef.h>
#elif defined(__linux__)
#include <vector>
#endif

#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/SkImageGanesh.h"

#include "Core/Utils.h"
/* The types and the constants of OpenGL */
#include "Graphics/GLHeader.h"
#include "Graphics/SkiaContext.h"

#ifdef NIDIUM_NO_OPENGL
#include "Graphics/NativeDevice.h"
#elif defined(__APPLE__)
#include <OpenGL/CGLIOSurface.h>
#include <OpenGL/OpenGL.h>

#include "include/gpu/ganesh/gl/GrGLBackendSurface.h"
#include "include/gpu/ganesh/gl/GrGLTypes.h"

#include "Graphics/GLContext.h"
#include "Graphics/GLState.h"
#elif defined(__linux__) && !defined(NIDIUM_VULKAN)
#include "include/gpu/ganesh/gl/GrGLBackendSurface.h"
#include "include/gpu/ganesh/gl/GrGLTypes.h"

#include "Interface/UIInterface.h"
#endif

#include <angle_entry_points.h>

#if defined(__linux__) && !defined(NIDIUM_VULKAN)
/* What patch/angle_linux_share.patch adds */
extern "C" void ANGLE_NidiumShareWith(void *display, void *context);
extern "C" GLuint ANGLE_NidiumTakeTexture(GLuint texture);
/* GL_EXT_texture_storage, which <angle_entry_points.h> doesn't have */
extern "C" void GL_TexStorage2DEXT(GLenum target, GLsizei levels, GLenum format, GLsizei width, GLsizei height);

namespace Nidium {
namespace Interface {
extern UIInterface *__NidiumUI;
}
}
#endif

#ifdef _WIN32
#include <d3d11.h>
#include <wrl/client.h>

/* Without its header (eglext_angle.h only names its type) */
extern "C" EGLDeviceEXT EGL_CreateDeviceANGLE(EGLint type, void *device, const EGLAttrib *attributes);
#endif

namespace Nidium {
namespace Graphics {

/* The context of ANGLE that is current (they are only used by the main thread) */
static ANGLEContext *g_Current = nullptr;

#if defined(__linux__) && !defined(NIDIUM_VULKAN)
bool ANGLEContext::s_HasDriver = false;
/* The display of ANGLE, once there is one */
static EGLDisplay g_Display = EGL_NO_DISPLAY;

void ANGLEContext::TakeDriver()
{
    if (!s_HasDriver) {
        /* SDL has none anymore, and knows it */
        Interface::__NidiumUI->makeGLCurrent(nullptr);
        s_HasDriver = true;
    }
}

void ANGLEContext::LeaveDriver()
{
    /* First : what ANGLE does here can't come back */
    s_HasDriver = false;
    g_Current   = nullptr;

    if (g_Display != EGL_NO_DISPLAY) {
        EGL_MakeCurrent(g_Display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }
}
#else
void ANGLEContext::TakeDriver()
{
}
#endif

static EGLDisplay Display()
{
    static EGLDisplay display  = EGL_NO_DISPLAY;
    static bool tried          = false;
    static uint32_t generation = 0;

    if (generation != SkiaContext::DeviceGeneration()) {
        /* The one of a device that was lost stays for the contexts it has */
        generation = SkiaContext::DeviceGeneration();
        display    = EGL_NO_DISPLAY;
        tried      = false;
    }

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
#elif defined(__APPLE__)
    const EGLAttrib displayAttributes[] = {
        EGL_PLATFORM_ANGLE_TYPE_ANGLE, EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE,
        EGL_NONE
    };
#elif defined(__linux__)
#ifndef NIDIUM_VULKAN
    void *nativeDisplay = nullptr, *nativeContext = nullptr;

    if (!Interface::__NidiumUI->getEGL(&nativeDisplay, &nativeContext)) {
        ndm_log(NDM_LOG_ERROR, "ANGLE", "The OpenGL context of the window isn't one of EGL : no WebGL");
        return EGL_NO_DISPLAY;
    }

    ANGLE_NidiumShareWith(nativeDisplay, nativeContext);
#endif
    /*
        The OpenGL ES of the system, through its EGL, without a window nor a display server. With
        OpenGL the display is the one of the window, whatever is asked here
    */
    const EGLAttrib displayAttributes[] = {
        EGL_PLATFORM_ANGLE_TYPE_ANGLE, EGL_PLATFORM_ANGLE_TYPE_OPENGLES_ANGLE,
        EGL_PLATFORM_ANGLE_NATIVE_PLATFORM_TYPE_ANGLE, EGL_PLATFORM_SURFACELESS_MESA,
        EGL_NONE
    };
#endif

#ifdef _WIN32
    /* The device Skia draws with : textures are shared with it */
    EGLDeviceEXT device = EGL_CreateDeviceANGLE(EGL_D3D11_DEVICE_ANGLE, D3D11Context::Device(), nullptr);
    EGLDisplay dpy      = device != EGL_NO_DEVICE_EXT
                              ? EGL_GetPlatformDisplay(EGL_PLATFORM_DEVICE_EXT, device, nullptr)
                              : EGL_NO_DISPLAY;
#else
    EGLDisplay dpy = EGL_GetPlatformDisplay(
        EGL_PLATFORM_ANGLE_ANGLE, reinterpret_cast<void *>(EGL_DEFAULT_DISPLAY),
        displayAttributes);
#endif

    if (dpy == EGL_NO_DISPLAY || !EGL_Initialize(dpy, nullptr, nullptr)) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't create a display (EGL error 0x%x)",
                 EGL_GetError());
        return EGL_NO_DISPLAY;
    }

    display = dpy;
#if defined(__linux__) && !defined(NIDIUM_VULKAN)
    g_Display = dpy;
#endif

    return display;
}

/*
    The config that has what the attributes ask for, and nothing more : ANGLE
    has the eight of them (a depth buffer of 24 bits or none, a stencil buffer
    of 8 bits or none, 4 samples or one), all with 8 bits of alpha (a surface
    without alpha is a format of its IOSurface, see createSurface()). On
    Linux they are the ones of the EGL of the system, and a surface without
    alpha has a config without, when there is one.
*/
static EGLConfig ConfigFor(EGLDisplay display, const ANGLEContext::Attributes &attributes)
{
    static EGLDisplay owner = EGL_NO_DISPLAY;
    static EGLConfig configs[16];
    static bool tried[16];

    if (owner != display) {
        owner = display;
        std::fill_n(configs, 16, nullptr);
        std::fill_n(tried, 16, false);
    }

#ifndef __linux__
    const bool alpha = true;
#else
    const bool alpha = attributes.alpha;
#endif
    int index = (attributes.depth ? 1 : 0) | (attributes.stencil ? 2 : 0) | (attributes.antialias ? 4 : 0)
                | (alpha ? 8 : 0);

    if (tried[index]) {
        return configs[index];
    }

    tried[index] = true;

    const EGLint depth = attributes.depth ? 24 : 0, stencil = attributes.stencil ? 8 : 0,
                 samples = attributes.antialias ? 4 : 0;
    const EGLint wanted[] = {
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, alpha ? 8 : 0,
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

    /*
        The one that has what is asked and nothing more. On Linux there can
        be none : Mesa has no stencil buffer without a depth buffer (they are
        one buffer), the context then has a depth buffer nobody asked for.
        Then the one that has the least more.
    */
    int least = -1;

    for (EGLint i = 0; i < count; i++) {
        EGLint hasDepth = 0, hasStencil = 0, hasSamples = 0, hasAlpha = 0, red = 0;

        EGL_GetConfigAttrib(display, found[i], EGL_RED_SIZE, &red);
        EGL_GetConfigAttrib(display, found[i], EGL_ALPHA_SIZE, &hasAlpha);
        EGL_GetConfigAttrib(display, found[i], EGL_DEPTH_SIZE, &hasDepth);
        EGL_GetConfigAttrib(display, found[i], EGL_STENCIL_SIZE, &hasStencil);
        EGL_GetConfigAttrib(display, found[i], EGL_SAMPLES, &hasSamples);

        if (red != 8 || (hasAlpha > 0) != alpha || (hasSamples > 1) != (samples > 1)) {
            continue;
        }

        int more = ((hasDepth > 0) != (depth > 0) ? 1 : 0) + ((hasStencil > 0) != (stencil > 0) ? 1 : 0);

        if (least == -1 || more < least) {
            least          = more;
            configs[index] = found[i];
        }
    }

    return configs[index];
}

int ANGLEContext::MaxSize()
{
#ifndef __linux__
    /* A texture of Metal, or of Direct3D 11 */
    return 16384;
#else
    static int size = 0;

    if (size == 0) {
        TakeDriver();

        EGLDisplay display    = Display();
        EGLConfig config      = display != EGL_NO_DISPLAY ? ConfigFor(display, Attributes()) : nullptr;
        EGLint width = 4096, height = 4096;

        if (config) {
            EGL_GetConfigAttrib(display, config, EGL_MAX_PBUFFER_WIDTH, &width);
            EGL_GetConfigAttrib(display, config, EGL_MAX_PBUFFER_HEIGHT, &height);
        }

#ifdef NIDIUM_VULKAN
        VulkanContext *vulkan = VulkanContext::Get();
        int image             = vulkan ? vulkan->maxImageSize() : 4096;
#else
        GrDirectContext *skia = SkiaContext::GetGrContext();
        int image             = skia ? skia->maxTextureSize() : 4096;
#endif
        int side = nidium_min(width, height);

        size = nidium_max(nidium_min(side, image), 64);
    }

    return size;
#endif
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
    TakeDriver();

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

    ctx->m_Display    = display;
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
    TakeDriver();

    EGLDisplay display = static_cast<EGLDisplay>(m_Display);

#ifdef NIDIUM_NO_OPENGL
    if (m_WrappedImage && this->makeCurrent()) {
        GL_DeleteTextures(1, &m_WrappedTexture);
        EGL_DestroyImage(display, static_cast<EGLImage>(m_WrappedImage));
    }
#endif

    this->destroySurface();

    if (m_Context) {
        /* Skia released the image above, and took the driver : the objects of the context would be deleted in its own */
        TakeDriver();
        EGL_DestroyContext(display, static_cast<EGLContext>(m_Context));
    }
}

bool ANGLEContext::isLost() const
{
    return m_Display != Display();
}

#ifdef _WIN32
/* 4 samples per pixel, for ANGLE to draw in. Null when it can't be made */
static ID3D11Texture2D *MakeSamples(int width, int height)
{
    ID3D11Device *device     = D3D11Context::Device();
    ID3D11Texture2D *texture = nullptr;
    CD3D11_TEXTURE2D_DESC shape(DXGI_FORMAT_B8G8R8A8_UNORM, width, height, 1, 1,
                                D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0, 4);

    return device && SUCCEEDED(device->CreateTexture2D(&shape, nullptr, &texture)) ? texture : nullptr;
}

/* What was drawn goes to the image. Nothing of the state of ANGLE is changed */
void ANGLEContext::resolve()
{
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;

    if (m_Samples && m_Images[0].handle()) {
        /* Theirs : it can be one that was lost */
        m_Samples->GetDevice(&device);
        device->GetImmediateContext(&context);
        context->ResolveSubresource(m_Images[0].handle(), 0, m_Samples, 0, DXGI_FORMAT_B8G8R8A8_UNORM);
    }
}
#endif

#ifndef __linux__
bool ANGLEContext::createSurface(int width, int height)
{
    EGLDisplay display = static_cast<EGLDisplay>(m_Display);
#ifdef _WIN32
    /* What has samples is copied to what is shown : it's the other buffer */
    int count = m_Attributes.preserve || m_Attributes.antialias ? 1 : 2;
#else
    int count = m_Attributes.preserve ? 1 : 2;
#endif

    width  = nidium_max(width, 1);
    height = nidium_max(height, 1);

    EGLConfig config = static_cast<EGLConfig>(m_Config);
#ifdef _WIN32
    const EGLenum kind = EGL_D3D_TEXTURE_ANGLE;
    /* The rest is the one of the texture. GL_RGB : its alpha is one and stays so, ANGLE never writes it */
    const EGLint surfaceAttributes[] = {
        EGL_TEXTURE_INTERNAL_FORMAT_ANGLE, m_Attributes.alpha ? 0x80E1 /* GL_BGRA_EXT */ : 0x1907 /* GL_RGB */,
        EGL_NONE
    };

    if (m_Attributes.antialias && !(m_Samples = MakeSamples(width, height))) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't create a texture of %dx%d with 4 samples", width, height);
        return false;
    }
#else
    const EGLenum kind = EGL_IOSURFACE_ANGLE;
    EGLint target      = EGL_TEXTURE_2D;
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
#endif

    for (int i = 0; i < count; i++) {
        if (!m_Images[i].create(width, height, SharedImage::kBGRA8_Format)) {
            ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't create a shared image of %dx%d", width, height);
            this->destroySurface();

            return false;
        }

        SharedImage::Handle buffer = m_Images[i].handle();
#ifdef _WIN32
        if (m_Samples) {
            buffer = m_Samples;
        }
#endif

        m_Surfaces[i] = EGL_CreatePbufferFromClientBuffer(display, kind, buffer, config, surfaceAttributes);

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
    EGLDisplay display = static_cast<EGLDisplay>(m_Display);

    if (g_Current == this) {
        EGL_MakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        g_Current = nullptr;
    }

    for (int i = 0; i < 2; i++) {
        if (m_Surfaces[i]) {
            EGL_DestroySurface(display, static_cast<EGLSurface>(m_Surfaces[i]));
            m_Surfaces[i] = nullptr;
        }

        m_Images[i].reset();
    }

#ifdef _WIN32
    if (m_Samples) {
        m_Samples->Release();
        m_Samples = nullptr;
    }
#endif
}

bool ANGLEContext::makeCurrent()
{
    if (g_Current == this) {
        return true;
    }

    EGLSurface surface = static_cast<EGLSurface>(m_Surfaces[m_Back]);

    if (!surface || !EGL_MakeCurrent(static_cast<EGLDisplay>(m_Display), surface, surface, static_cast<EGLContext>(m_Context))) {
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

#ifdef _WIN32
    /*
        The commands of ANGLE and the ones of Skia are in one queue, in the order they are made : Skia has nothing
        to wait for. The flush is for the application : a sync object or a query is never done without it
    */
    if (m_Attributes.preserve) {
        this->resolve();
    }

    GL_Flush();
#else
    GL_Flush();
    EGL_WaitUntilWorkScheduledANGLE(static_cast<EGLDisplay>(m_Display));
#endif
}

bool ANGLEContext::present()
{
#ifdef _WIN32
    if (m_Samples && !m_Attributes.preserve && this->makeCurrent()) {
        this->resolve();
        this->flush();

        return true;
    }
#endif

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
#ifdef _WIN32
    const bool opaque = !m_Attributes.alpha;
#else
    /* The alpha of the surface is one without alpha */
    const bool opaque = false;
#endif

    /* The first row of the surface is the bottom of what GL drew */
    return m_Images[m_Front].image(true, opaque, 0,
                                   m_Attributes.alpha && !m_Attributes.premultipliedAlpha);
}

#else
#ifdef NIDIUM_VULKAN
/* DRM_FORMAT_ABGR8888 and DRM_FORMAT_XBGR8888 : the bytes are R, G, B, then A or nothing */
static const EGLint kFourCCWithAlpha = 0x34324241, kFourCCWithoutAlpha = 0x34324258;

bool ANGLEContext::createImage(int alpha)
{
    EGLDisplay display    = static_cast<EGLDisplay>(m_Display);
    VulkanContext *vulkan = VulkanContext::Get();
    const int width = m_Width, height = m_Height;

    if (!vulkan || !vulkan->hasSharedImages() || !SkiaContext::GetGrContext()) {
        ndm_log(NDM_LOG_ERROR, "ANGLE", "The device of the window can't share an image");
        return false;
    }

    /* What is shown : an image of Vulkan, in a layout of memory the OpenGL ES of the system can draw in */
    EGLint count = 0;

    const EGLint fourcc = alpha > 0 ? kFourCCWithAlpha : kFourCCWithoutAlpha;

    /* ANGLE only knows the formats once it was asked for them, and answers for those */
    static bool formats = false;

    if (!formats) {
        EGLint ignored = 0;

        EGL_QueryDmaBufFormatsEXT(display, 0, nullptr, &ignored);
        formats = true;
    }

    EGL_QueryDmaBufModifiersEXT(display, fourcc, 0, nullptr, nullptr, &count);

    std::vector<EGLuint64KHR> modifiers(nidium_max(count, 1));
    std::vector<EGLBoolean> external(nidium_max(count, 1));
    std::vector<uint64_t> usable;

    if (count > 0 && EGL_QueryDmaBufModifiersEXT(display, fourcc, count, modifiers.data(), external.data(), &count)) {
        for (EGLint i = 0; i < count; i++) {
            /* The others are only read, as an external texture */
            if (!external[i]) {
                usable.push_back(modifiers[i]);
            }
        }
    }

    if (!vulkan->createSharedImage(width, height, usable, &m_Shared)) {
        return false;
    }

    const EGLAttrib imageAttributes[] = {
        EGL_WIDTH, width,
        EGL_HEIGHT, height,
        EGL_LINUX_DRM_FOURCC_EXT, fourcc,
        EGL_DMA_BUF_PLANE0_FD_EXT, m_Shared.m_Fd,
        EGL_DMA_BUF_PLANE0_OFFSET_EXT, static_cast<EGLAttrib>(m_Shared.m_Offset),
        EGL_DMA_BUF_PLANE0_PITCH_EXT, static_cast<EGLAttrib>(m_Shared.m_Pitch),
        EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, static_cast<EGLAttrib>(m_Shared.m_Modifier & 0xffffffff),
        EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT, static_cast<EGLAttrib>(m_Shared.m_Modifier >> 32),
        EGL_NONE
    };

    EGLImage image = EGL_CreateImage(display, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, nullptr, imageAttributes);

    /* EGL has its own descriptor of it */
    close(m_Shared.m_Fd);
    m_Shared.m_Fd = -1;

    if (image == EGL_NO_IMAGE) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't use a shared image of %dx%d (EGL error 0x%x)", width, height,
                 EGL_GetError());
        return false;
    }

    m_SharedImage = image;
    GL_EGLImageTargetTexture2DOES(GL_TEXTURE_2D, image);

    return true;
}
#else
bool ANGLEContext::createImage(int alpha)
{
    /* The format of the framebuffer 0 : samples are only resolved to the same one */
    m_TextureAlpha = alpha > 0;

    /* Neither the buffer nor the rows the application unpacks its pixels from count here */
    GL_TexStorage2DEXT(GL_TEXTURE_2D, 1, m_TextureAlpha ? GL_RGBA8 : GL_RGB8, m_Width, m_Height);

    GLint immutable = 0;

    GL_GetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_IMMUTABLE_FORMAT, &immutable);

    if (!immutable) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't create a texture of %dx%d (GL error 0x%x)", m_Width, m_Height,
                 GL_GetError());
        return false;
    }

    return true;
}
#endif

bool ANGLEContext::createSurface(int width, int height)
{
    EGLDisplay display = static_cast<EGLDisplay>(m_Display);
    EGLConfig config   = static_cast<EGLConfig>(m_Config);

    width  = nidium_max(width, 1);
    height = nidium_max(height, 1);

    TakeDriver();

    /* What is drawn in : the framebuffer 0 of the context */
    const EGLint surfaceAttributes[] = { EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE };

    m_Surfaces[0] = EGL_CreatePbufferSurface(display, config, surfaceAttributes);

    if (m_Surfaces[0] == EGL_NO_SURFACE) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't create a surface of %dx%d (EGL error 0x%x)", width, height,
                 EGL_GetError());
        m_Surfaces[0] = nullptr;
        return false;
    }

    m_Back   = 0;
    m_Front  = 0;
    m_Width  = width;
    m_Height = height;

    g_Current = nullptr;

    if (!this->makeCurrent()) {
        this->destroySurface();
        return false;
    }

    if (!m_Prepared) {
        /* A context of WebGL starts without extensions : the ones resolve() uses, which WebGL doesn't have */
#ifdef NIDIUM_VULKAN
        GL_RequestExtensionANGLE("GL_OES_EGL_image");
#else
        GL_RequestExtensionANGLE("GL_EXT_texture_storage");
#endif
        GL_RequestExtensionANGLE("GL_ANGLE_framebuffer_blit");

        m_Prepared = true;
    }

    EGLint alpha = 0;

    EGL_GetConfigAttrib(display, config, EGL_ALPHA_SIZE, &alpha);

    /* The state belongs to the application : what is bound is bound again */
    GLint texture = 0, draw = 0, read = 0;

    GL_GetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    GL_GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    GL_GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);

    GL_GenTextures(1, &m_Texture);
    GL_BindTexture(GL_TEXTURE_2D, m_Texture);

    bool made = this->createImage(alpha);

    GL_BindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));

    if (!made) {
        this->destroySurface();
        return false;
    }

    GL_GenFramebuffers(1, &m_Framebuffer);
    GL_BindFramebuffer(GL_FRAMEBUFFER, m_Framebuffer);
    GL_FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_Texture, 0);

    bool complete = GL_CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;

    GL_BindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw));
    GL_BindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read));

    if (!complete) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't draw in a shared image of %dx%d", width, height);
        this->destroySurface();
        return false;
    }

    return true;
}

void ANGLEContext::destroySurface()
{
    EGLDisplay display = static_cast<EGLDisplay>(m_Display);

    TakeDriver();

    if ((m_Texture || m_Framebuffer) && this->makeCurrent()) {
        GL_DeleteFramebuffers(1, &m_Framebuffer);
        GL_DeleteTextures(1, &m_Texture);
    }

    m_Framebuffer = 0;
    m_Texture     = 0;

    if (g_Current == this) {
        EGL_MakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        g_Current = nullptr;
    }

#ifdef NIDIUM_VULKAN
    if (m_SharedImage) {
        EGL_DestroyImage(display, static_cast<EGLImage>(m_SharedImage));
        m_SharedImage = nullptr;
    }
#endif

    if (m_Surfaces[0]) {
        EGL_DestroySurface(display, static_cast<EGLSurface>(m_Surfaces[0]));
        m_Surfaces[0] = nullptr;
    }

    /* Skia releases the image it was given, once what it draws with it is done */
    m_Image.reset();

#ifdef NIDIUM_VULKAN
    if (m_Shared.m_Image != VK_NULL_HANDLE) {
        if (VulkanContext *vulkan = VulkanContext::Get()) {
            vulkan->destroySharedImage(&m_Shared);
        }

        m_Shared = VulkanContext::SharedImage();
    }
#endif
}

bool ANGLEContext::makeCurrent()
{
    if (g_Current == this) {
        return true;
    }

    TakeDriver();

    EGLSurface surface = static_cast<EGLSurface>(m_Surfaces[0]);

    if (!surface || !EGL_MakeCurrent(static_cast<EGLDisplay>(m_Display), surface, surface, static_cast<EGLContext>(m_Context))) {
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

void ANGLEContext::resolve()
{
    if (!m_Framebuffer) {
        return;
    }

    /* What a copy depends on : the two framebuffers and the scissor, which belong to the application */
    GLint draw = 0, read = 0;
    GLboolean scissor = GL_IsEnabled(GL_SCISSOR_TEST);

    GL_GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    GL_GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);

    GL_BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    GL_BindFramebuffer(GL_DRAW_FRAMEBUFFER, m_Framebuffer);

    if (scissor) {
        GL_Disable(GL_SCISSOR_TEST);
    }

    /* The same rows : the first one of the image is the bottom of the picture, as OpenGL has it */
    GL_BlitFramebufferANGLE(0, 0, m_Width, m_Height, 0, 0, m_Width, m_Height, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    if (scissor) {
        GL_Enable(GL_SCISSOR_TEST);
    }

    GL_BindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw));
    GL_BindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read));
}

void ANGLEContext::flush()
{
    if (!this->makeCurrent()) {
        return;
    }

    /* A drawing buffer that is preserved is shown as it is, whenever it's asked */
    if (m_Attributes.preserve) {
        this->resolve();
    }

    /* Whoever reads the image after that sees it : the kernel makes them wait for what draws in its memory */
    GL_Flush();
}

bool ANGLEContext::present()
{
    if (m_Attributes.preserve || !this->makeCurrent()) {
        return false;
    }

    /* What was drawn is what is shown : the caller clears the buffer, which is still the one that is drawn in */
    this->resolve();
    GL_Flush();

    return true;
}

sk_sp<SkImage> ANGLEContext::image()
{
#ifdef NIDIUM_VULKAN
    if (!m_Image && m_Shared.m_Image != VK_NULL_HANDLE) {
        VulkanContext *vulkan = VulkanContext::Get();
        GrDirectContext *skia = SkiaContext::GetGrContext();

        if (vulkan && skia) {
            /* It's Skia's from now on, whether it took it or not */
            m_Image = vulkan->wrapSharedImage(skia, m_Shared, true, !m_Attributes.alpha,
                                              m_Attributes.alpha && !m_Attributes.premultipliedAlpha);
            m_Shared = VulkanContext::SharedImage();
        }
    }
#else
    GrDirectContext *skia = SkiaContext::GetGrContext();

    if (!m_Image && m_Texture && skia && this->makeCurrent()) {
        GrGLTextureInfo info;

        info.fTarget = GL_TEXTURE_2D;
        info.fID     = ANGLE_NidiumTakeTexture(m_Texture);
        info.fFormat = m_TextureAlpha ? GL_RGBA8 : GL_RGB8;

        if (info.fID == 0) {
            return nullptr;
        }

        /*
            It's Skia's from now on : deleted once nothing draws with it, by the context of the
            window. ANGLE only has a name of it, for resolve()
        */
        m_Image = SkImages::AdoptTextureFrom(
            skia, GrBackendTextures::MakeGL(m_Width, m_Height, skgpu::Mipmapped::kNo, info),
            kBottomLeft_GrSurfaceOrigin, m_Attributes.alpha ? kRGBA_8888_SkColorType : kRGB_888x_SkColorType,
            !m_Attributes.alpha ? kOpaque_SkAlphaType
                                : (m_Attributes.premultipliedAlpha ? kPremul_SkAlphaType : kUnpremul_SkAlphaType));

        if (!m_Image) {
            ndm_logf(NDM_LOG_ERROR, "ANGLE", "Skia refuses a texture of %dx%d", m_Width, m_Height);
        }
    }
#endif

    return m_Image;
}

#endif

#ifdef NIDIUM_NO_OPENGL
uint32_t ANGLEContext::wrapTexture(void *texture)
{
#ifdef _WIN32
    const EGLenum kind = EGL_D3D11_TEXTURE_ANGLE;
#else
    const EGLenum kind = EGL_METAL_TEXTURE_ANGLE;
#endif
    EGLDisplay display = static_cast<EGLDisplay>(m_Display);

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

    EGLImage image = EGL_CreateImage(display, EGL_NO_CONTEXT, kind,
                                     static_cast<EGLClientBuffer>(texture), nullptr);

    if (image == EGL_NO_IMAGE) {
        ndm_logf(NDM_LOG_ERROR, "ANGLE", "Can't use a texture of the device (EGL error 0x%x)",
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
#ifndef _WIN32
    EGLDisplay display = static_cast<EGLDisplay>(m_Display);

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
#endif
}
#endif

} // namespace Graphics
} // namespace Nidium
