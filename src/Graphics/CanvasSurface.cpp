/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

#include "Graphics/CanvasSurface.h"
#include "Graphics/SurfaceCache.h"
#include "Graphics/SkiaContext.h"
#include "Frontend/Context.h"

#include "include/core/SkSurfaceProps.h"

#define CANVAS_FRAME_THRESHOLD 3

namespace Nidium {
namespace Graphics {

static sk_sp<SkSurface> CreateSurface(SkiaGPU *gr, int width, int height,
    bool multisampling)
{
    /* "Dynamic" : the memory is only allocated if something needs it */
    SkSurfaceProps props = TextSurfaceProps(multisampling ? SkSurfaceProps::kDynamicMSAA_Flag : 0);

    /* The vertices of the compositor expect textures with the OpenGL origin */
    return MakeGPUSurface(gr, SkImageInfo::MakeN32Premul(width, height), false, true, &props);
}

std::shared_ptr<CanvasSurface> CanvasSurface::Create(int width,
    int height, SkiaGPU *gr)
{
    Frontend::Context *nctx = Frontend::Context::GetObject<Frontend::Context>();

    /* Check for reusable surface */
    auto cached = nctx->m_ContextCache.getCachedSurface(width, height);
    if (cached) {
        cached.get()->reset();
        //printf("[Cached] Returned a cached surface %dx%d %p\n", width, height, cached.get());
        return cached;
    }

    sk_sp<SkSurface> surface = CreateSurface(gr, width, height, false);

    if (!surface) {
        return nullptr;
    }

    auto cs = std::make_shared<CanvasSurface>(width, height, surface);

    nctx->m_ContextCache.addToCache(width, height, cs);

    return cs;
}

void CanvasSurface::Guard(SkSurface *surface)
{
    SkCanvas *canvas = surface ? surface->getCanvas() : nullptr;

    if (canvas && canvas->getSaveCount() == 1) {
        canvas->save();
    }
}

bool CanvasSurface::resize(int width, int height)
{
    sk_sp<SkSurface> newSurface = m_SkiaSurface->makeSurface(SkImageInfo::MakeN32Premul(width, height));

    if (!newSurface) {
        return false;
    }

    //printf("Resize surface from %dx%d to %dx%d\n", m_Width, m_Height, width, height);

    // TODO: replace surface in cache

    replaceSurface(newSurface, width, height);

    return true;
}

bool CanvasSurface::rescale(float by)
{
    const int width = ceilf(m_SkiaSurface->width() * by), height = ceilf(m_SkiaSurface->height() * by);
    sk_sp<SkSurface> surface = m_SkiaSurface->makeSurface(SkImageInfo::MakeN32Premul(width, height));

    if (!surface) {
        return false;
    }

    SkCanvas *canvas = surface->getCanvas();

    canvas->clear(0x00000000);
    canvas->scale(by, by);
    m_SkiaSurface->draw(canvas, 0, 0, SkSamplingOptions(SkFilterMode::kLinear), nullptr);
    canvas->resetMatrix();
    Guard(surface.get());

    m_SkiaSurface = surface;
    m_Width       = width;
    m_Height      = height;

    return true;
}

bool CanvasSurface::setMultisampling(bool enabled)
{
    if (enabled == m_Multisampling) {
        return true;
    }

#ifdef NIDIUM_GRAPHITE
    /* Graphite chooses for each path, whatever the surface asks for */
    m_Multisampling = enabled;

    return true;
#endif

    sk_sp<SkSurface> newSurface = CreateSurface(
        SkiaContext::GetGrContext(), m_Width, m_Height, enabled);

    if (!newSurface) {
        return false;
    }

    replaceSurface(newSurface, m_Width, m_Height);
    m_Multisampling = enabled;

    return true;
}

void CanvasSurface::replaceSurface(sk_sp<SkSurface> newSurface, int width,
    int height, bool addToCache) {

    m_Width  = width;
    m_Height = height;

    newSurface->getCanvas()->clear(0x00000000);

    // Blit the old surface into the new one
    m_SkiaSurface->draw(newSurface->getCanvas(), 0, 0);

    Guard(newSurface.get());

    // Keep the old matrix in place
    newSurface->getCanvas()->setMatrix(m_SkiaSurface->getCanvas()->getLocalToDevice());

    m_SkiaSurface = newSurface;

    if (addToCache) {
        Frontend::Context *nctx = Frontend::Context::GetObject<Frontend::Context>();
    }
}

void CanvasSurface::setSurface(sk_sp<SkSurface> newSurface)
{
    /* The images of the window come back : they keep theirs */
    Guard(newSurface.get());

    if (m_SkiaSurface) {
        newSurface->getCanvas()->setMatrix(m_SkiaSurface->getCanvas()->getLocalToDevice());
    }

    m_SkiaSurface = newSurface;
}

bool CanvasSurface::canBeClaimed(int width, int height)
{
    if (m_Width == width && m_Height == height) {
        Frontend::Context *nctx = Frontend::Context::GetObject<Frontend::Context>();

        /* A canvas that was drawn once keeps its surface : nothing would draw it again */
        if (m_CurrentSkiaContext && !m_CurrentSkiaContext->canGiveSurface()) {
            return false;
        }

        return m_LastMarkedFrame > 0 && (m_LastMarkedFrame + CANVAS_FRAME_THRESHOLD) < nctx->getCurrentFrame();
    }

    return false;
}

void CanvasSurface::touch()
{
    Frontend::Context *nctx = Frontend::Context::GetObject<Frontend::Context>();
    m_LastMarkedFrame = nctx->getCurrentFrame();
}

void CanvasSurface::reset()
{
    if (!m_SkiaSurface) {
        return;
    }

    SkCanvas *canvas = m_SkiaSurface.get()->getCanvas();

    /*
        Drops what the previous canvas left, its clips included : all of it is
        above the save() of Guard(), which is done again for the next one
    */
    canvas->restoreToCount(1);
    canvas->save();
    canvas->resetMatrix();
    canvas->clear(0x00000000);
}

CanvasSurface *CanvasSurface::reclaim()
{
    /* Mark it to the current frame so it can't be reclaimed right away */
    this->touch();

    if (m_CurrentSkiaContext) {
        SkiaContext *tmp = m_CurrentSkiaContext;
        m_CurrentSkiaContext = nullptr;
        /* Tell the old SkiaContext that its surface is gone */
        tmp->surfaceIsGone();
    }

    return this;
}

bool CanvasSurface::recover(SkiaGPU *gr)
{
    if (m_CurrentSkiaContext && m_CurrentSkiaContext->canGiveSurface()) {
        /* Its canvas can paint again : what it does when its surface goes to another one */
        this->reclaim();
    }

    const SkM44 matrix       = m_SkiaSurface->getCanvas()->getLocalToDevice();
    sk_sp<SkSurface> surface = CreateSurface(gr, m_Width, m_Height, m_Multisampling);

    if (!surface) {
        return false;
    }

    surface->getCanvas()->clear(0x00000000);
    Guard(surface.get());
    m_SkiaSurface = surface;

    if (m_CurrentSkiaContext) {
        m_CurrentSkiaContext->surfaceReplaced(matrix);
    }

    return true;
}

}}
