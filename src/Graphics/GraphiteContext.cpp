/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/GraphiteContext.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <condition_variable>
#include <deque>
#include <functional>
#include <list>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "Core/Thread.h"

#include "include/core/SkData.h"
#include "include/core/SkExecutor.h"
#include "include/gpu/graphite/ContextOptions.h"
#include "include/gpu/graphite/GraphiteTypes.h"
#include "include/gpu/graphite/Image.h"
#include "include/gpu/graphite/ImageProvider.h"
#include "include/gpu/graphite/PrecompileContext.h"
#include "include/gpu/graphite/Recording.h"
#include "include/gpu/graphite/Surface.h"
#include "include/gpu/graphite/YUVABackendTextures.h"
#ifdef __APPLE__
#include "include/gpu/graphite/mtl/MtlBackendContext.h"
#include "include/gpu/graphite/mtl/MtlGraphiteTypes_cpp.h"
#endif
#ifdef NIDIUM_DAWN
#include "include/gpu/graphite/dawn/DawnBackendContext.h"

#include "Graphics/DawnDevice.h"
#endif

#include "Core/Utils.h"
#include "Graphics/SkiaGPU.h"

namespace Nidium {
namespace Graphics {

namespace graphite = skgpu::graphite;

/*
    The textures of the pictures. Ganesh keeps them by itself, Graphite asks for each picture that isn't a
    texture, each time it's drawn : without this one it would be uploaded at each frame. Over the budget,
    what was used the longest ago goes first.
*/
class GraphiteImages : public graphite::ImageProvider
{
public:
    sk_sp<SkImage> findOrCreate(graphite::Recorder *recorder, const SkImage *image,
                                SkImage::RequiredProperties properties) override
    {
        /* One with mipmaps does for who doesn't need them */
        for (int mipmapped = properties.fMipmapped ? 1 : 0; mipmapped < 2; mipmapped++) {
            auto found = m_ByKey.find(Key(image, mipmapped));

            if (found != m_ByKey.end()) {
                m_Entries.splice(m_Entries.begin(), m_Entries, found->second);

                return found->second->image;
            }
        }

        sk_sp<SkImage> texture = SkImages::TextureFromImage(recorder, image, properties);

        if (!texture) {
            return nullptr;
        }

        const uint64_t key = Key(image, properties.fMipmapped);

        m_Entries.push_front({ key, texture, texture->textureSize() });
        m_ByKey[key] = m_Entries.begin();
        m_Bytes += m_Entries.front().bytes;
        this->shrink();

        return texture;
    }

    void setLimit(size_t bytes)
    {
        m_Limit = bytes;
        this->shrink();
    }

    size_t bytes() const
    {
        return m_Bytes;
    }

    size_t count() const
    {
        return m_Entries.size();
    }

    void clear()
    {
        m_ByKey.clear();
        m_Entries.clear();
        m_Bytes = 0;
    }

private:
    struct Entry
    {
        uint64_t key;
        sk_sp<SkImage> image;
        size_t bytes;
    };

    static uint64_t Key(const SkImage *image, bool mipmapped)
    {
        return (static_cast<uint64_t>(image->uniqueID()) << 1) | (mipmapped ? 1 : 0);
    }

    void shrink()
    {
        /* The last one drawn stays, whatever its size */
        while (m_Bytes > m_Limit && m_Entries.size() > 1) {
            m_Bytes -= m_Entries.back().bytes;
            m_ByKey.erase(m_Entries.back().key);
            m_Entries.pop_back();
        }
    }

    std::list<Entry> m_Entries;
    std::unordered_map<uint64_t, std::list<Entry>::iterator> m_ByKey;
    size_t m_Bytes = 0;
    size_t m_Limit = 64 * 1024 * 1024;
};

/*
    The threads that compile the pipelines : a frame that needs several ones, or one that is long to compile,
    waits less. What a frame waits for (list 0) goes before what is compiled ahead.
*/
class GraphiteWorkers : public SkExecutor
{
public:
    explicit GraphiteWorkers(int count)
    {
        for (int i = 0; i < count; i++) {
            m_Threads.emplace_back([this] { this->run(); });
        }
    }

    ~GraphiteWorkers() override
    {
        {
            std::lock_guard<std::mutex> lock(m_Lock);
            m_Ended = true;
        }

        m_Wake.notify_all();

        for (std::thread &thread : m_Threads) {
            thread.join();
        }
    }

    void add(std::function<void()> work, int list) override
    {
        {
            std::lock_guard<std::mutex> lock(m_Lock);
            m_Work[list == 0 ? 0 : 1].push_back(std::move(work));
        }

        m_Wake.notify_one();
    }

    void add(std::function<void()> work) override
    {
        this->add(std::move(work), 0);
    }

private:
    void run()
    {
        Core::NameThread("GraphiteWorker");
        /* The thread that draws may wait for it */
        Core::PrioritizeThread();
        std::unique_lock<std::mutex> lock(m_Lock);

        while (true) {
            m_Wake.wait(lock, [this] { return m_Ended || !m_Work[0].empty() || !m_Work[1].empty(); });

            std::deque<std::function<void()>> &list = m_Work[0].empty() ? m_Work[1] : m_Work[0];

            if (list.empty()) {
                return;
            }

            std::function<void()> work = std::move(list.front());

            list.pop_front();
            lock.unlock();
            work();
            work = nullptr;
            lock.lock();
        }
    }

    std::mutex m_Lock;
    std::condition_variable m_Wake;
    std::deque<std::function<void()>> m_Work[2];
    std::vector<std::thread> m_Threads;
    bool m_Ended = false;
};

/*
    NIDIUM_GRAPHITE_PIPELINES=<file> : the pipelines an earlier run needed are compiled when this one starts,
    on another thread, and the ones it needs besides are added to the file. A record is the size of its key
    (4 bytes) and the key, which only the same version of Skia reads.
*/
class GraphitePipelines
{
public:
    explicit GraphitePipelines(const char *path) : m_Path(path)
    {
        if (FILE *file = fopen(path, "rb")) {
            uint32_t size = 0;

            while (fread(&size, sizeof(size), 1, file) == 1 && size > 0 && size < 1024 * 1024) {
                sk_sp<SkData> key = SkData::MakeUninitialized(size);

                if (fread(key->writable_data(), 1, size, file) != size) {
                    break;
                }

                m_Keys.push_back(std::move(key));
            }

            fclose(file);
        }
    }

    ~GraphitePipelines()
    {
        if (m_Thread.joinable()) {
            m_Thread.join();
        }
    }

    void precompile(graphite::Context *context)
    {
        if (m_Keys.empty()) {
            return;
        }

        m_Thread = std::thread([keys = m_Keys, compiler = context->makePrecompileContext()] {
            /* One of another version of Skia is refused. No log : it's for the threads of nidium */
            for (const sk_sp<SkData> &key : keys) {
                compiler->precompile(key);
            }
        });
    }

    /* From any thread */
    static void Used(void *arg, graphite::ContextOptions::PipelineCacheOp op, const std::string &, uint32_t,
                     bool fromPrecompile, sk_sp<SkData> key)
    {
        GraphitePipelines *self = static_cast<GraphitePipelines *>(arg);

        if (op != graphite::ContextOptions::PipelineCacheOp::kAddingPipeline || fromPrecompile || !key) {
            return;
        }

        std::lock_guard<std::mutex> lock(self->m_Lock);

        for (const sk_sp<SkData> &known : self->m_Keys) {
            if (known->equals(key.get())) {
                return;
            }
        }

        if (FILE *file = fopen(self->m_Path.c_str(), "ab")) {
            const uint32_t size = static_cast<uint32_t>(key->size());

            fwrite(&size, sizeof(size), 1, file);
            fwrite(key->data(), 1, size, file);
            fclose(file);
        }

        self->m_Keys.push_back(std::move(key));
    }

private:
    std::string m_Path;
    std::mutex m_Lock;
    std::vector<sk_sp<SkData>> m_Keys;
    std::thread m_Thread;
};

// {{{ GraphiteContext
GraphiteContext::GraphiteContext() = default;

void GraphiteContext::prepare(graphite::ContextOptions *options)
{
    /* NIDIUM_GRAPHITE_THREADS=0 : the pipelines are compiled one after the other, by the thread that draws */
    const char *asked = getenv("NIDIUM_GRAPHITE_THREADS");
    const int threads = asked ? atoi(asked) : 4;

    if (threads > 0) {
        m_Workers          = std::make_unique<GraphiteWorkers>(threads);
        options->fExecutor = m_Workers.get();
    }

    if (const char *path = getenv("NIDIUM_GRAPHITE_PIPELINES")) {
        m_Pipelines                       = std::make_unique<GraphitePipelines>(path);
        options->fPipelineCallbackContext = m_Pipelines.get();
        options->fPipelineCachingCallback = GraphitePipelines::Used;
    }

    /* There is one recorder, and what it records is sent in order */
    options->fRequireOrderedRecordings = true;
    /*
        The edges of the paths : 4 samples per pixel by default, 5 levels, which shows on an icon. As many as with
        Ganesh, for nothing measurable. fMinimumPathSizeForMSAA draws the small paths with the CPU, smoother, in an
        atlas : twice the time and twice the memory when they change at each frame.
    */
    options->fInternalMultisampleCount = graphite::SampleCount::k8;
    /* The names of the textures and of the passes, for a debugger of Metal */
    options->fSetBackendLabels = getenv("NIDIUM_GRAPHITE_LABELS") != nullptr;
}

bool GraphiteContext::start(std::unique_ptr<graphite::Context> context)
{
    graphite::RecorderOptions options;

    m_Context = std::move(context);

    if (!m_Context) {
        ndm_log(NDM_LOG_ERROR, "GraphiteContext", "Graphite can't draw with this device");
        return false;
    }

    if (m_Pipelines) {
        m_Pipelines->precompile(m_Context.get());
    }

    m_Images               = sk_make_sp<GraphiteImages>();
    options.fImageProvider = m_Images;
    m_Recorder             = m_Context->makeRecorder(options);

    return m_Recorder != nullptr;
}

#ifdef __APPLE__
sk_sp<GraphiteContext> GraphiteContext::CreateMetal(const void *device, const void *queue)
{
    sk_sp<GraphiteContext> self(new GraphiteContext());
    graphite::MtlBackendContext backend;
    graphite::ContextOptions options;

    self->prepare(&options);
    self->m_Queue = queue;
    backend.fDevice.retain(device);
    backend.fQueue.retain(queue);

    return self->start(graphite::ContextFactory::MakeMetal(backend, options)) ? self : nullptr;
}
#endif

#ifdef NIDIUM_DAWN
sk_sp<GraphiteContext> GraphiteContext::CreateDawn(std::unique_ptr<DawnDevice> dawn)
{
    sk_sp<GraphiteContext> self(new GraphiteContext());
    graphite::DawnBackendContext backend;
    graphite::ContextOptions options;

    self->prepare(&options);
    /* What WebGPU has : 1 or 4 */
    options.fInternalMultisampleCount = graphite::SampleCount::k4;

    self->m_Dawn      = std::move(dawn);
    backend.fInstance = wgpu::Instance(self->m_Dawn->instance());
    backend.fDevice   = wgpu::Device(self->m_Dawn->device());
    backend.fQueue    = backend.fDevice.GetQueue();

    return self->start(graphite::ContextFactory::MakeDawn(backend, options)) ? self : nullptr;
}
#endif

GraphiteContext::~GraphiteContext()
{
    if (m_Images) {
        m_Images->clear();
    }

    m_Recorder.reset();
    m_Context.reset();
}

bool GraphiteContext::submit(bool wait)
{
    std::unique_ptr<graphite::Recording> recording = m_Recorder->snap();
    bool ok = recording != nullptr;

    if (recording) {
        graphite::InsertRecordingInfo info;

        info.fRecording = recording.get();

        graphite::InsertStatus status = m_Context->insertRecording(info);

        if (!status) {
            ndm_logf(NDM_LOG_ERROR, "GraphiteContext", "What was drawn is lost (error %d) : %s",
                     static_cast<int>(static_cast<graphite::InsertStatus::V>(status)), status.message().c_str());
            ok = false;
        }
    }

    return m_Context->submit(wait ? graphite::SyncToCpu::kYes : graphite::SyncToCpu::kNo) && ok;
}

void GraphiteContext::setResourceCacheLimit(size_t bytes)
{
    /* The pictures get half of it. What they don't use isn't given to the rest : simple, for a trial */
    m_Images->setLimit(bytes / 2);
    m_Recorder->setMaxBudgetedBytes(bytes / 2);
}

void GraphiteContext::getResourceCacheUsage(int *count, size_t *bytes) const
{
    if (count) {
        *count = static_cast<int>(m_Images->count());
    }

    if (bytes) {
        *bytes = m_Images->bytes() + m_Recorder->currentBudgetedBytes() + m_Context->currentBudgetedBytes();
    }
}

void GraphiteContext::freeGpuResources()
{
    m_Images->clear();
    this->submit();
    m_Recorder->freeGpuResources();
    m_Context->freeGpuResources();
}
// }}}

// {{{ SkiaGPU.h
sk_sp<SkSurface> MakeGPUSurface(SkiaGPU *gpu, const SkImageInfo &info, bool, bool, const SkSurfaceProps *props)
{
    return SkSurfaces::RenderTarget(gpu->recorder(), info, skgpu::Mipmapped::kNo, props);
}

sk_sp<SkImage> ImageOfSurface(SkSurface *surface)
{
    return SkSurfaces::AsImage(sk_ref_sp(surface));
}

sk_sp<SkImage> WrapGPUTexture(SkiaGPU *gpu, const SkiaTexture &texture, bool bottomUp, SkColorType, SkAlphaType alpha)
{
    return SkImages::WrapTexture(gpu->recorder(), texture, alpha, nullptr,
                                 bottomUp ? skgpu::Origin::kBottomLeft : skgpu::Origin::kTopLeft);
}

sk_sp<SkImage> ImageFromYUVA(SkiaGPU *gpu, const SkYUVAPixmaps &pixmaps)
{
    return SkImages::TextureFromYUVAPixmaps(gpu->recorder(), pixmaps);
}

sk_sp<SkImage> ImageFromYUVA(SkiaGPU *gpu, const SkYUVAInfo &info, const SkiaTexture textures[],
                             void (*release)(void *), void *arg)
{
    graphite::YUVABackendTextures planes(info, SkSpan<const SkiaTexture>(textures, info.numPlanes()));

    return SkImages::TextureFromYUVATextures(gpu->recorder(), planes, nullptr, release, arg);
}

void SubmitToGPU(SkiaGPU *gpu, SkSurface *)
{
    gpu->submit();
}

/* Graphite only reads later, and gives the pixels to a callback : the GPU is waited for here */
template <typename Source>
static bool Read(SkiaGPU *gpu, const Source *source, const SkImageInfo &info, void *pixels, size_t rowBytes, int x,
                 int y)
{
    struct Answer
    {
        std::unique_ptr<const SkImage::AsyncReadResult> pixels;
    } answer;
    SkIRect area = SkIRect::MakeXYWH(x, y, info.width(), info.height());

    if (!gpu || !area.intersect(SkIRect::MakeWH(source->width(), source->height()))) {
        return false;
    }

    /* What was drawn until now is what is read */
    if (!gpu->submit()) {
        return false;
    }

    gpu->context()->asyncRescaleAndReadPixels(
        source, info.makeDimensions(area.size()), area, SkImage::RescaleGamma::kSrc, SkImage::RescaleMode::kNearest,
        [](SkImage::ReadPixelsContext arg, std::unique_ptr<const SkImage::AsyncReadResult> result) {
            static_cast<Answer *>(arg)->pixels = std::move(result);
        },
        &answer);
    gpu->context()->submit(graphite::SyncToCpu::kYes);

    if (!answer.pixels) {
        return false;
    }

    const size_t row    = static_cast<size_t>(area.width()) * info.bytesPerPixel();
    const uint8_t *from = static_cast<const uint8_t *>(answer.pixels->data(0));
    uint8_t *to         = static_cast<uint8_t *>(pixels) + static_cast<size_t>(area.top() - y) * rowBytes
                  + static_cast<size_t>(area.left() - x) * info.bytesPerPixel();

    for (int i = 0; i < area.height(); i++) {
        memcpy(to + i * rowBytes, from + i * answer.pixels->rowBytes(0), row);
    }

    return true;
}

bool ReadGPUPixels(SkiaGPU *gpu, SkSurface *surface, const SkImageInfo &info, void *pixels, size_t rowBytes, int x,
                   int y)
{
    return Read(gpu, surface, info, pixels, rowBytes, x, y);
}

bool ReadGPUPixels(SkiaGPU *gpu, const SkImage *image, const SkImageInfo &info, void *pixels, size_t rowBytes, int x,
                   int y)
{
    if (!image->isTextureBacked()) {
        return image->readPixels(static_cast<GrDirectContext *>(nullptr), info, pixels, rowBytes, x, y);
    }

    return Read(gpu, image, info, pixels, rowBytes, x, y);
}
// }}}

} // namespace Graphics
} // namespace Nidium
