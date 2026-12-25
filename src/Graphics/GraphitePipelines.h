/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_graphitepipelines_h__
#define graphics_graphitepipelines_h__

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "include/core/SkData.h"
#include "include/core/SkRefCnt.h"
#include "include/gpu/graphite/ContextOptions.h"

namespace skgpu::graphite {
class Context;
class PrecompileContext;
}

namespace Nidium {
namespace Graphics {

/*
    The pipelines Graphite draws with, compiled before they are needed, by another thread : the ones of what about
    any application shows (boxes, texts, pictures, gradients, shadows, paths), when the context starts.

    NIDIUM_GRAPHITE_PIPELINES=<file> : also the ones an earlier run needed, and the ones this one needs besides are
    added to the file. A record is the size of its key (4 bytes) and the key, which only the same version of Skia
    reads. NIDIUM_NO_PRECOMPILE=1 : none.
*/
class GraphitePipelines
{
public:
    GraphitePipelines();
    ~GraphitePipelines();

    /* Before the context is made */
    void prepare(skgpu::graphite::ContextOptions *options);
    void start(skgpu::graphite::Context *context);

private:
    /* From any thread */
    static void Used(void *arg, skgpu::graphite::ContextOptions::PipelineCacheOp op, const std::string &label,
                     uint32_t hash, bool fromPrecompile, sk_sp<SkData> key);
    void compileCommon(skgpu::graphite::PrecompileContext *compiler) const;

    std::string m_Path;
    std::mutex m_Lock;
    std::vector<sk_sp<SkData>> m_Keys;
    std::thread m_Thread;
    std::atomic<bool> m_Ended = false;
};

} // namespace Graphics
} // namespace Nidium

#endif
