/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_contextcache_h__
#define graphics_contextcache_h__

#include <memory>
#include <map>
#include <utility>
#include <vector>

#include "Graphics/SkiaGPU.h"



namespace Nidium {
namespace Graphics {

class CanvasSurface;

class SurfaceCache
{
public:
    SurfaceCache(){};
    ~SurfaceCache(){};

    /* The device was lost, |gr| is the one of the next one : the surfaces are made again */
    void recover(SkiaGPU *gr);

    void emptyCache() {
        m_Store.clear();
    }

    /*
        Release the surfaces that have no canvas anymore. They are kept for
        one more period, so that a canvas of the same size created in the
        meantime gets one of them.
        Called at each tick of the loop, does nothing most of the time.
    */
    void sweep(uint64_t nowMs);

    size_t count() const {
        return m_Counter;
    }

    void addToCache(int width, int height, std::shared_ptr<CanvasSurface> cs);
    std::shared_ptr<CanvasSurface> getCachedSurface(int width, int height);

private:
    std::map< std::pair<int /* width */, int /* height */>, std::vector< std::shared_ptr<CanvasSurface> > > m_Store;
    uint32_t m_Counter = 0;
    uint64_t m_LastSweep = 0;
};

}}

#endif
