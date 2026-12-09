/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_anglecontext_h__
#define graphics_anglecontext_h__

#include "include/core/SkImage.h"
#include "include/core/SkRefCnt.h"

typedef struct __IOSurface *IOSurfaceRef;

namespace Nidium {
namespace Graphics {

/*
    A GLES 2.0 context of ANGLE, with the validation of WebGL, that draws with
    Metal in an IOSurface (its framebuffer 0 : 4 samples per pixel, resolved in
    the IOSurface, a depth and a stencil buffer).

    It has nothing to do with the OpenGL of the system : the current context
    of ANGLE is its own, and its functions are the GL_Xxx() ones
    (<angle_entry_points.h>). The IOSurface is what the two share : image()
    is what was drawn, for the compositor.
*/
class ANGLEContext
{
public:
    /* The size is in pixels. Null if the context can't be created */
    static ANGLEContext *Create(int width, int height);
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

    int width() const
    {
        return m_Width;
    }

    int height() const
    {
        return m_Height;
    }

private:
    ANGLEContext() = default;

    bool createSurface(int width, int height);
    void destroySurface();

    void *m_Context = nullptr; /* EGLContext */
    void *m_Surface = nullptr; /* EGLSurface */
    IOSurfaceRef m_IOSurface = nullptr;

    int m_Width  = 0;
    int m_Height = 0;

    /* The IOSurface for the OpenGL context of Skia */
    uint32_t m_Texture = 0;
    sk_sp<SkImage> m_Image;
};

} // namespace Graphics
} // namespace Nidium

#endif
