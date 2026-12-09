/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_metalcontext_h__
#define graphics_metalcontext_h__

#include <stdint.h>

#include <IOSurface/IOSurfaceRef.h>

#include "include/core/SkRefCnt.h"
#include "include/core/SkSurface.h"

struct SDL_Window;
struct GrContextOptions;
class GrDirectContext;
class GrBackendTexture;

namespace Nidium {
namespace Graphics {

/*
    What draws the window when nidium is built with NIDIUM_METAL : the Metal
    device, its command queue and the layer of the window. There is no OpenGL
    context in such a build.

    The file is Objective-C++, this header isn't : the objects of Metal are
    kept as plain pointers.
*/
class MetalContext
{
public:
    enum Format {
        kBGRA8_Format,
        kR8_Format,
        kRG8_Format,
    };

    /* Gives a Metal layer to |window|, created with SDL_WINDOW_METAL */
    static MetalContext *Create(SDL_Window *window);
    ~MetalContext();

    /* The context Skia draws with */
    sk_sp<GrDirectContext> createGrContext(const GrContextOptions &options);

    /*
        The next image of the window : a surface drawing in the texture of
        a drawable of the layer, without any copy. It replaces the previous
        one, whether it was presented or not. Null when the layer has none
        to give.
    */
    sk_sp<SkSurface> nextSurface(GrDirectContext *gr);

    /* The last one given */
    sk_sp<SkSurface> surface() const
    {
        return m_Surface;
    }

    /* Shows what was drawn in the last surface (once) */
    void present(GrDirectContext *gr);

    /*
        What the last surface has, presented or not : |width| x |height|
        RGBA pixels, from the top. What is out of the surface is left as it is.
    */
    bool readPixels(GrDirectContext *gr, uint8_t *pixels, int width, int height);

    /* Whether the images wait for the display to be shown */
    void setDisplaySync(bool enabled);

    /*
        A texture that is a plane of |surface| : the same memory, nothing is
        copied. The GrBackendTexture owns it.
    */
    static bool WrapIOSurface(IOSurfaceRef surface, int plane, Format format,
                              int width, int height, GrBackendTexture *out);

    /* The device : what ANGLE has to use to share textures with Skia */
    static uint64_t DeviceRegistryID();

    /*
        To order what Skia draws and what another user of the device (ANGLE,
        which has its own queue of commands) does with the result : Skia
        signals an event once |surface| is drawn. Event() is the event, an
        id<MTLSharedEvent>, and what is returned the value it then has (0 :
        nothing to wait for).
    */
    static void *Event();
    static uint64_t SignalWhenDrawn(GrDirectContext *gr, SkSurface *surface);

    /* The id<MTLTexture> |surface| draws in, null if it has none */
    static void *TextureOf(SkSurface *surface);

private:
    MetalContext() = default;

    /* SDL_MetalView, CAMetalLayer *, id<MTLDevice>, id<MTLCommandQueue>, id<CAMetalDrawable> */
    void *m_View     = nullptr;
    void *m_Layer    = nullptr;
    void *m_Device   = nullptr;
    void *m_Queue    = nullptr;
    void *m_Drawable = nullptr;

    sk_sp<SkSurface> m_Surface;
    bool m_Presented = true;
};

} // namespace Graphics
} // namespace Nidium

#endif
