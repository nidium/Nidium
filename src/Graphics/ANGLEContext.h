/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_anglecontext_h__
#define graphics_anglecontext_h__

#include "include/core/SkImage.h"
#include "include/core/SkRefCnt.h"

#ifndef __linux__
#include "Graphics/SharedImage.h"
#else
#include "Graphics/VulkanContext.h"
#endif

namespace Nidium {
namespace Graphics {

/*
    A GLES 2.0 context of ANGLE, with the validation of WebGL, that draws with
    Metal in an IOSurface (its framebuffer 0 : by default 4 samples per pixel,
    resolved in the IOSurface, a depth and a stencil buffer ; see Attributes).

    It has nothing to do with the OpenGL of the system : the current context
    of ANGLE is its own, and its functions are the GL_Xxx() ones
    (<angle_entry_points.h>). The IOSurface is what the two share : image()
    is what was drawn, for the compositor.

    On Windows it's the same with Direct3D 11 : ANGLE has the device of nidium,
    and a texture of it instead of the IOSurface. ANGLE doesn't resolve the
    samples of a texture it's given : with antialiasing it draws in one that has
    them, which nidium resolves in the image when it's shown (present(), or
    flush() when the drawing buffer is preserved).

    On Linux ANGLE draws with the OpenGL ES of the system, without a window
    (the "surfaceless" display of Mesa), and nidium with Vulkan : what the
    two share is an image of Vulkan exported as a dma-buf
    (VulkanContext::SharedImage). ANGLE can't have it as its framebuffer 0,
    which is a pbuffer (with the samples, the depth and the stencil) : what
    was drawn is copied to the image when it's shown (present(), or flush()
    when the drawing buffer is preserved), which is also what resolves the
    samples. One image is enough, the pbuffer is the buffer that is drawn in.
    Nothing waits : the kernel orders what the two APIs do with the memory.
*/
class ANGLEContext
{
public:
    /* What the framebuffer of a context has : the context attributes of WebGL */
    struct Attributes
    {
        /* Without it the alpha of what is drawn is one, whatever is written */
        bool alpha = true;
        bool depth = true;
        bool stencil = true;
        /* 4 samples per pixel */
        bool antialias = true;
        /* False : the colors of the surface aren't multiplied by their alpha (for who draws it) */
        bool premultipliedAlpha = true;
        /*
            False : a context for nidium itself (the shader of a 2D canvas),
            with every extension of the GPU. True : the ones that
            getExtension() of WebGL asks for.
        */
        bool webgl = true;
        /* The version of OpenGL ES : 2 (WebGL 1), 3 (WebGL 2) */
        int version = 2;
        /*
            False : two surfaces, the one that is drawn in and the one that is
            shown, exchanged by present() (a drawing buffer of WebGL that
            isn't preserved)
        */
        bool preserve = true;
    };

    /* The longest side a context can have : what the GPU draws in, and what Skia has as a texture */
    static int MaxSize();

    /* The size is in pixels. Null if the context can't be created. */
    static ANGLEContext *Create(int width, int height, const Attributes &attributes);

    /*
        |plain| : a framebuffer with one sample per pixel, without depth nor
        stencil buffer (the shader of a 2D canvas, which draws one quad)
    */
    static ANGLEContext *Create(int width, int height, bool plain = false);
    ~ANGLEContext();

    /* To call before any GL_Xxx() function */
    bool makeCurrent();

    /*
        A new IOSurface : what was drawn is lost, the objects and the state of
        the context are kept
    */
    bool setSize(int width, int height);

    /*
        Sends what was drawn to the GPU, and waits until it's scheduled :
        what reads the IOSurface after that sees it
    */
    void flush();

    /*
        The IOSurface as an image of the Skia context of nidium. It follows
        what is drawn (after flush()), until setSize() ; with two surfaces
        it's what was drawn when present() was called, and nothing before.
    */
    sk_sp<SkImage> image();

    /*
        With two surfaces (see Attributes::preserve) : what was drawn becomes
        what is shown, and the context (made current) draws in the other
        surface, which has what was shown before : to clear. False, and
        nothing changes, with one surface.
    */
    bool present();

#ifdef NIDIUM_NO_OPENGL
    /*
        A texture of the context (the current one) that is |texture|, an
        id<MTLTexture> or an ID3D11Texture2D of the device of nidium : the same
        memory. The last one is kept, 0 if it can't be done.
    */
    uint32_t wrapTexture(void *texture);

    /*
        What the context (the current one) draws from now on is executed by
        the GPU once |event|, an id<MTLSharedEvent>, has reached |value|.
        Nothing to do with Direct3D 11, whose device has one queue of commands
    */
    void waitEvent(void *event, uint64_t value);
#endif

    /* The GPU it draws with is gone (SkiaContext::ReplaceGrContext()) : only good to be destroyed */
    bool isLost() const;

    int width() const
    {
        return m_Width;
    }

    int height() const
    {
        return m_Height;
    }

    const Attributes &attributes() const
    {
        return m_Attributes;
    }

private:
    ANGLEContext() = default;

    bool createSurface(int width, int height);
    void destroySurface();

    void *m_Display = nullptr; /* EGLDisplay */
    void *m_Context = nullptr; /* EGLContext */
    void *m_Config  = nullptr; /* EGLConfig */
    Attributes m_Attributes;

    /* One surface, or two : the one that is drawn in (m_Back) and the one that is shown (m_Front) */
    void *m_Surfaces[2] = { nullptr, nullptr }; /* EGLSurface */
    int m_Back  = 0;
    int m_Front = 0;

    int m_Width  = 0;
    int m_Height = 0;

#ifndef __linux__
    /* What the surfaces draw in, and Skia shows */
    SharedImage m_Images[2];
#ifdef _WIN32
    /* With antialiasing, what the only surface draws in : an ID3D11Texture2D */
    ID3D11Texture2D *m_Samples = nullptr;

    void resolve();
#endif
#else
    /* The image that is shown : ours until Skia has it (m_Image), then its own */
    VulkanContext::SharedImage m_Shared;
    sk_sp<SkImage> m_Image;
    /* The same memory for ANGLE : an EGLImage, the texture that is it, a framebuffer to draw in it */
    void *m_SharedImage    = nullptr;
    uint32_t m_Texture     = 0;
    uint32_t m_Framebuffer = 0;
    /* The extensions resolve() needs were asked */
    bool m_Prepared = false;

    /* Copies what was drawn to the image. The context is current, its state is left as it is */
    void resolve();
#endif

    /* wrapTexture() : the texture of the device, its EGLImage and its texture */
    void *m_Wrapped         = nullptr;
    void *m_WrappedImage    = nullptr;
    uint32_t m_WrappedTexture = 0;
};

} // namespace Graphics
} // namespace Nidium

#endif
