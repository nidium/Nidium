/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_graphitecontext_h__
#define graphics_graphitecontext_h__

#include <stddef.h>
#include <stdint.h>

#include <memory>

#include "include/core/SkRefCnt.h"
#include "include/gpu/graphite/Context.h"
#include "include/gpu/graphite/ContextOptions.h"
#include "include/gpu/graphite/Recorder.h"

namespace Nidium {
namespace Graphics {

class DawnDevice;
class GraphiteImages;
class GraphiteWorkers;
class GraphitePipelines;

/*
    The context of Skia in a build with NIDIUM_GRAPHITE (see SkiaGPU.h) : the one of Graphite, and its
    recorder. What the canvases draw is recorded, in the order it's drawn, and submit() sends it to the GPU.

    The methods GrDirectContext has too have its names, for what doesn't have to know which one it has.
*/
class GraphiteContext : public SkRefCnt
{
public:
    /* |device|, |queue| : an id<MTLDevice> and an id<MTLCommandQueue>, retained */
    static sk_sp<GraphiteContext> CreateMetal(const void *device, const void *queue);
#ifdef NIDIUM_DAWN
    static sk_sp<GraphiteContext> CreateDawn(std::unique_ptr<DawnDevice> dawn);

    DawnDevice *dawn() const
    {
        return m_Dawn.get();
    }
#endif
    ~GraphiteContext() override;

    skgpu::graphite::Context *context() const
    {
        return m_Context.get();
    }

    skgpu::graphite::Recorder *recorder() const
    {
        return m_Recorder.get();
    }

    /* The id<MTLCommandQueue> it draws with, null with Dawn */
    const void *queue() const
    {
        return m_Queue;
    }

    /* What was drawn since the last time goes to the GPU. |wait| : until it's done */
    bool submit(bool wait = false);

    /*
        Its device is lost : what still draws on its surfaces draws nothing. It's never destroyed after that, the
        images that are left have what it is.
    */
    void abandon();

    void setResourceCacheLimit(size_t bytes);
    void getResourceCacheUsage(int *count, size_t *bytes) const;
    void freeGpuResources();

private:
    GraphiteContext();

    /* What is the same whatever Graphite draws with : before its context is made, then after */
    void prepare(skgpu::graphite::ContextOptions *options);
    bool start(std::unique_ptr<skgpu::graphite::Context> context);

#ifdef NIDIUM_DAWN
    /* Goes last */
    std::unique_ptr<DawnDevice> m_Dawn;
#endif
    /* Graphite has its reference */
    const void *m_Queue = nullptr;
    /* Compiles the pipelines a frame needs at the same time. Before the context, which uses it until its end */
    std::unique_ptr<GraphiteWorkers> m_Workers;
    std::unique_ptr<GraphitePipelines> m_Pipelines;
    std::unique_ptr<skgpu::graphite::Context> m_Context;
    sk_sp<GraphiteImages> m_Images;
    std::unique_ptr<skgpu::graphite::Recorder> m_Recorder;
};

} // namespace Graphics
} // namespace Nidium

#endif
