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

#include "Graphics/WindowRenderer.h"

namespace Nidium {
namespace Graphics {

/*
    The WindowRenderer of a build with NIDIUM_METAL : the Metal device, its
    command queue and the layer of the window.

    The images of the window are IOSurfaces, drawn by Skia as textures of
    Metal and given one after the other to the layer as its content. The
    drawables of a CAMetalLayer aren't used : waiting for one blocks the
    thread (2.5 ms per frame on average at 120 Hz), and the loop of nidium
    is never blocked by the display. An IOSurface is drawn again once the
    window server doesn't use it anymore, which is asked, not waited for.

    With NIDIUM_DAWN Graphite draws through Dawn, on the same device but with a
    queue of its own : the IOSurfaces are given to Dawn as shared textures, and
    what reads them after waits until its commands are scheduled.

    The file is Objective-C++, this header isn't : the objects of Metal are
    kept as plain pointers.
*/
class MetalContext : public WindowRenderer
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

    /*
        Draws in a layer of its own, added to |host| (a CALayer : the one of
        the view of the window, whose bounds and contentsScale are the size of
        the window). |view| : that view (an NSView, to know whether the user
        resizes the window), null where there's no such thing.
    */
    static MetalContext *Create(void *host, void *view);
    /* The window has another view (a scene of iOS that was connected again) : the layer moves into it */
    void setHost(void *host, void *view);
    ~MetalContext() override;

    /* See WindowRenderer */
    sk_sp<SkiaGPU> createGrContext(const GrContextOptions &options) override;
    sk_sp<SkSurface> nextSurface(SkiaGPU *gr, SkRegion *dirty = nullptr) override;
    void addDamage(const SkRegion &damage) override;
    void damageAll() override;
    void present(SkiaGPU *gr) override;
    bool readPixels(SkiaGPU *gr, uint8_t *pixels, int width, int height) override;

    /*
        A texture that is a plane of |surface| : the same memory, nothing is
        copied. The SkiaTexture owns it (with Graphite it can't : ReleaseTexture(),
        once an image was made of it). |opaque| : its alpha is read as one,
        whatever the surface has.
    */
    static bool WrapIOSurface(SkiaGPU *gpu, IOSurfaceRef surface, int plane, Format format,
                              int width, int height, SkiaTexture *out,
                              bool opaque = false);

#ifdef NIDIUM_GRAPHITE
    static void ReleaseTexture(const SkiaTexture &texture);

    /*
        A surface of Skia whose texture is known, for who isn't Skia (ANGLE) : Graphite doesn't give the
        one of its own surfaces. |texture| lives as long as the surface.
    */
    static sk_sp<SkSurface> MakeSharedSurface(SkiaGPU *gpu, int width, int height, void **texture);
#endif

    /* What Metal has allocated for the process, in bytes : textures and buffers, not what the driver keeps */
    static uint64_t AllocatedSize();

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
    static uint64_t SignalWhenDrawn(SkiaGPU *gr, SkSurface *surface);

#ifndef NIDIUM_GRAPHITE
    /* The id<MTLTexture> |surface| draws in, null if it has none */
    static void *TextureOf(SkSurface *surface);
#endif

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

    bool createBuffer(SkiaGPU *gr, int width, int height, Buffer *out);
    void releaseBuffers();

    /* NSView *, CALayer * (the one of the view, then ours), id<MTLDevice>, id<MTLCommandQueue> */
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
