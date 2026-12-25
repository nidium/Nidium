/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/SurfaceCache.h"
#include "Graphics/CanvasSurface.h"
#include "Binding/JSCanvas2DContext.h"

namespace Nidium {
namespace Graphics {

void SurfaceCache::addToCache(int width, int height, std::shared_ptr<CanvasSurface> cs)
{
    auto &store = m_Store[std::make_pair(width, height)];

    store.push_back(cs);

    m_Counter++;

    //printf("[%dx%d] Element added to cache %ld (total %d)\n", width, height, store.size(), m_Counter);
}

std::shared_ptr<CanvasSurface> SurfaceCache::getCachedSurface(int width, int height)
{
    auto &store = m_Store[std::make_pair(width, height)];

    for (auto &surface : store) {
        CanvasSurface *cs = surface.get();

        /* Only the cache has it : its canvas was destroyed */
        bool unused = surface.use_count() == 1 && cs->width() == width
                      && cs->height() == height;

        if (unused || cs->canBeClaimed(width, height)) {
            cs->reclaim();
            cs->m_UnusedAtLastSweep = false;

            return surface;
        }
    }

    return nullptr;
}

#define NIDIUM_SURFACE_SWEEP_PERIOD_MS 1000

void SurfaceCache::sweep(uint64_t nowMs)
{
    if (nowMs - m_LastSweep < NIDIUM_SURFACE_SWEEP_PERIOD_MS) {
        return;
    }

    m_LastSweep = nowMs;

    for (auto it = m_Store.begin(); it != m_Store.end();) {
        auto &store = it->second;

        for (auto surface = store.begin(); surface != store.end();) {
            if (surface->use_count() > 1) {
                (*surface)->m_UnusedAtLastSweep = false;
                ++surface;
            } else if (!(*surface)->m_UnusedAtLastSweep) {
                (*surface)->m_UnusedAtLastSweep = true;
                ++surface;
            } else {
                /* Unused for a whole period : the memory of the GPU is released */
                surface = store.erase(surface);
                m_Counter--;
            }
        }

        if (store.empty()) {
            it = m_Store.erase(it);
        } else {
            ++it;
        }
    }
}

void SurfaceCache::recover(SkiaGPU *gr)
{
    std::vector<std::shared_ptr<CanvasSurface>> used;

    for (auto &store : m_Store) {
        std::erase_if(store.second, [&](const std::shared_ptr<CanvasSurface> &surface) {
            const bool unused = surface.use_count() == 1;

            m_Counter -= unused ? 1 : 0;

            return unused;
        });
        used.insert(used.end(), store.second.begin(), store.second.end());
    }

    /* Tells the canvases, whose listeners can make others */
    for (auto &surface : used) {
        surface->recover(gr);
    }
}

}}
