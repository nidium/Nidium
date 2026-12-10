/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_metalcontext_h__
#define graphics_metalcontext_h__

#include <stdint.h>

#include <vector>

#include <IOSurface/IOSurfaceRef.h>

#include "include/core/SkRefCnt.h"
#include "include/core/SkRegion.h"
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

    The images of the window are IOSurfaces, drawn by Skia as textures of
    Metal and given one after the other to the layer as its content. The
    drawables of a CAMetalLayer aren't used : waiting for one blocks the
    thread (2.5 ms per frame on average at 120 Hz), and the loop of nidium
    is never blocked by the display. An IOSurface is drawn again once the
    window server doesn't use it anymore, which is asked, not waited for.

    The file is Objective-C++, this header isn't : the objects of Metal are
    kept as plain pointers.
*/
class MetalContext
{
public:
    enum Format {
        kBGRA8_Format,
        kRGBA8_Format,
        kRGBA16F_Format,
        kR8_Format,
        kRG8_Format,
        /* The planes of a video of more than 8 bits */
        kR16_Format,
        kRG16_Format,
    };

    /* Gives a Metal layer to |window|, created with SDL_WINDOW_METAL */
    static MetalContext *Create(SDL_Window *window);
    ~MetalContext();

    /* The context Skia draws with */
    sk_sp<GrDirectContext> createGrContext(const GrContextOptions &options);

    /*
        The next image of the window : a surface drawing in an IOSurface the
        window server doesn't use, of the size of the layer. It replaces the
        previous one, whether it was presented or not. Never waits.

        An image keeps what was drawn in it : it shows the window as it was
        the last time it was used, a few frames ago. |dirty| gets the part of
        it that changed since (see addDamage()), everything for a new image,
        and whoever asks for it has to draw that part : the image is then
        considered up to date.
    */
    sk_sp<SkSurface> nextSurface(GrDirectContext *gr, SkRegion *dirty = nullptr);

    /*
        What the frame about to be drawn changes, in pixels : every image has
        to get it. damageAll() when it can be anything.
    */
    void addDamage(const SkRegion &damage);
    void damageAll();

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

    /*
        A texture that is a plane of |surface| : the same memory, nothing is
        copied. The GrBackendTexture owns it. |opaque| : its alpha is read as
        one, whatever the surface has.
    */
    static bool WrapIOSurface(IOSurfaceRef surface, int plane, Format format,
                              int width, int height, GrBackendTexture *out,
                              bool opaque = false);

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

    /* An image of the window */
    struct Buffer
    {
        IOSurfaceRef m_IOSurface = nullptr;
        sk_sp<SkSurface> m_Surface;
        int m_Width  = 0;
        int m_Height = 0;
        /* When it was given to the layer : m_Presents at that time */
        uint64_t m_PresentedAt = 0;
        /*
            What changed in the window since this image was drawn : nothing
            of it is right if m_Stale
        */
        SkRegion m_Dirty;
        bool m_Stale = true;
    };

    bool createBuffer(GrDirectContext *gr, int width, int height, Buffer *out);
    void releaseBuffers();

    /* SDL_MetalView, CALayer * (the one of the view, then ours), id<MTLDevice>, id<MTLCommandQueue> */
    void *m_View    = nullptr;
    void *m_Host    = nullptr;
    void *m_Layer   = nullptr;
    void *m_Device  = nullptr;
    void *m_Queue   = nullptr;

    std::vector<Buffer> m_Buffers;
    /* The one of m_Surface, -1 if none */
    int m_Current = -1;
    uint64_t m_Presents = 0;

    sk_sp<SkSurface> m_Surface;
    bool m_Presented = true;
};

} // namespace Graphics
} // namespace Nidium

#endif
