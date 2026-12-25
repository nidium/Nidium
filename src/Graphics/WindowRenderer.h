/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_windowrenderer_h__
#define graphics_windowrenderer_h__

#include <stdint.h>

#include "include/core/SkRefCnt.h"
#include "include/core/SkRegion.h"
#include "include/core/SkSurface.h"

#include "Graphics/SkiaGPU.h"

struct GrContextOptions;

namespace Nidium {
namespace Graphics {

/*
    What draws the window when it isn't OpenGL : the device Skia draws with,
    and the images of the window, drawn one after the other. A build has one
    (MetalContext) or draws with OpenGL, it's chosen when nidium is built.

    NIDIUM_WINDOW_RENDERER is defined when there is one : there is then no
    OpenGL context, the GLState of the contexts is null and nothing may call
    OpenGL. What is under NIDIUM_METAL is about Metal itself.
*/
class WindowRenderer
{
public:
    virtual ~WindowRenderer() = default;

    /* The context Skia draws with */
    virtual sk_sp<SkiaGPU> createGrContext(const GrContextOptions &options) = 0;

    /*
        The next image of the window : a surface drawing in an image that
        isn't displayed anymore, of the size of the window. It replaces the
        previous one, whether it was presented or not. Never waits.

        An image keeps what was drawn in it : it shows the window as it was
        the last time it was used, a few frames ago. |dirty| gets the part of
        it that changed since (see addDamage()), everything for a new image,
        and whoever asks for it has to draw that part : the image is then
        considered up to date.
    */
    virtual sk_sp<SkSurface> nextSurface(SkiaGPU *gr, SkRegion *dirty = nullptr) = 0;

    /*
        What the frame about to be drawn changes, in pixels : every image has
        to get it. damageAll() when it can be anything.
    */
    virtual void addDamage(const SkRegion &damage) = 0;
    virtual void damageAll() = 0;

    /* Shows what was drawn in the last surface (once) */
    virtual void present(SkiaGPU *gr) = 0;

    /*
        present() couldn't show the last surface (the window isn't displayed,
        the display didn't give an image back) : to call again, it's shown
        as soon as it can be
    */
    virtual bool presentPending() const
    {
        return false;
    }

    /*
        The device it draws with is gone (Windows : its driver was updated, or was restarted because it hung) :
        nothing it made is of any use. recover() makes another one, and what is of the window ; false when there is
        none yet : to call again. Everything else is for SkiaContext::ReplaceGrContext() and who calls it.
    */
    virtual bool isLost()
    {
        return false;
    }

    virtual bool recover()
    {
        return false;
    }

    /*
        What the last surface has, presented or not : |width| x |height|
        RGBA pixels, from the top. What is out of the surface is left as it is.
    */
    virtual bool readPixels(SkiaGPU *gr, uint8_t *pixels, int width, int height) = 0;
};

} // namespace Graphics
} // namespace Nidium

#endif
