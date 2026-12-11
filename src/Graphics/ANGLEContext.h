/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_anglecontext_h__
#define graphics_anglecontext_h__

#include "include/core/SkImage.h"
#include "include/core/SkRefCnt.h"

#include "Graphics/IOSurfaceImage.h"

typedef struct __IOSurface *IOSurfaceRef;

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
    };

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
        what is drawn (after flush()), until setSize().
    */
    sk_sp<SkImage> image();

#ifdef NIDIUM_METAL
    /*
        A texture of the context (the current one) that is |texture|, an
        id<MTLTexture> of the device of nidium : the same memory. The last one
        is kept, 0 if it can't be done.
    */
    uint32_t wrapMetalTexture(void *texture);

    /*
        What the context (the current one) draws from now on is executed by
        the GPU once |event|, an id<MTLSharedEvent>, has reached |value|
    */
    void waitEvent(void *event, uint64_t value);
#endif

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

    void *m_Context = nullptr; /* EGLContext */
    void *m_Surface = nullptr; /* EGLSurface */
    void *m_Config  = nullptr; /* EGLConfig */
    Attributes m_Attributes;
    IOSurfaceRef m_IOSurface = nullptr;

    int m_Width  = 0;
    int m_Height = 0;

    /* The IOSurface for Skia */
    IOSurfaceImage m_Image;

    /* wrapMetalTexture() : the id<MTLTexture>, its EGLImage and its texture */
    void *m_Wrapped         = nullptr;
    void *m_WrappedImage    = nullptr;
    uint32_t m_WrappedTexture = 0;
};

} // namespace Graphics
} // namespace Nidium

#endif
