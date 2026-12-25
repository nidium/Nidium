/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_canvassurface_h__
#define graphics_canvassurface_h__

#include <memory>

#include "include/core/SkCanvas.h"
#include "include/core/SkSurface.h"

#include "Graphics/SkiaGPU.h"

namespace Nidium {
namespace Graphics {

class SkiaContext;

/*
    All size are expressed in device pixel
*/
class CanvasSurface
{
public:
    friend class SurfaceCache;

    static std::shared_ptr<CanvasSurface> Create(int width, int height, SkiaGPU *gr);

    static std::shared_ptr<CanvasSurface> Wrap(int width, int height, sk_sp<SkSurface> surface) {
        return std::make_shared<CanvasSurface>(width, height, surface);
    }

    CanvasSurface(int width, int height, sk_sp<SkSurface> surface) :
        m_SkiaSurface(surface), m_Width(width), m_Height(height)
    {
        Guard(surface.get());
    }

    /*
        What the context of a canvas does to the SkCanvas of its surface (its
        clips, the first ones included, which no save() precedes) is above a
        save() of the surface : reset() can then drop it for the next canvas.
        A clip can't be made bigger otherwise.
    */
    static void Guard(SkSurface *surface);

    bool resize(int width, int height);
    /* A surface |by| times bigger, with what was drawn scaled. The state of its canvas isn't kept */
    bool rescale(float by);
    void replaceSurface(sk_sp<SkSurface> newSurface, int width,
        int height, bool addToCache = false);

    /*
        Draw in |newSurface| from now on : nothing is copied, only the matrix
        is kept. For the window, which has a new surface at each frame (Metal).
    */
    void setSurface(sk_sp<SkSurface> newSurface);

    /*
        Let Skia use multisampling on this surface. Big paths are then drawn by the GPU
        rather than by the CPU (much faster), but that needs a lot of memory : ~40
        more bytes per pixel.

        The content is kept, not the clip nor what was saved with SkCanvas::save().
    */
    bool setMultisampling(bool enabled);

    bool hasMultisampling() const {
        return m_Multisampling;
    }

    /* Reset the state of the underlying SkCanvas object */
    void reset();

    /* Check whether this surface can be reused */
    bool canBeClaimed(int width, int height);

    sk_sp<SkSurface> getSkiaSurface() {
        return m_SkiaSurface;
    }

    int width() const {
        return m_Width;
    }

    int height() const {
        return m_Height;
    }

    void mark(uint64_t frame) {
        m_LastMarkedFrame = frame;
    }

    void attachToSkiaContext(SkiaContext *sc) {
        m_CurrentSkiaContext = sc;
    }

    void dettachSkiaContext(SkiaContext *onlyif) {
        if (m_CurrentSkiaContext == onlyif) {
            m_CurrentSkiaContext = nullptr;
        }
    }

    CanvasSurface *reclaim();

    /* Its device was lost : a new surface, empty, whose canvas is told */
    bool recover(SkiaGPU *gr);

private:
    void touch();

    uint64_t m_LastMarkedFrame = 0;
    /* See SurfaceCache::sweep() */
    bool m_UnusedAtLastSweep = false;
    sk_sp<SkSurface> m_SkiaSurface;
    int m_Width = 0, m_Height = 0;
    bool m_Multisampling = false;

    SkiaContext *m_CurrentSkiaContext = nullptr;
};

}}

#endif
