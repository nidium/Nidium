/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifdef _WIN32
#include "Core/Port.h"

#include <windows.h>
#endif

#include "Graphics/GPUSwapChain.h"

#include "Core/Utils.h"
#include "Graphics/SkiaContext.h"

namespace Nidium {
namespace Graphics {

#ifdef _WIN32
const WGPUFeatureName GPUSwapChain::kFeatures[2]
    = { WGPUFeatureName_SharedTextureMemoryDXGISharedHandle, WGPUFeatureName_SharedFenceDXGISharedHandle };
#else
/* How long present() waits for the commands of Dawn to be scheduled : it takes microseconds */
static const uint64_t kScheduleTimeoutNS = 500 * 1000 * 1000ull;

const WGPUFeatureName GPUSwapChain::kFeatures[2]
    = { WGPUFeatureName_SharedTextureMemoryIOSurface, WGPUFeatureName_SharedFenceMTLSharedEvent };
#endif

bool GPUSwapChain::IsSupportedFormat(WGPUTextureFormat format)
{
    return format == WGPUTextureFormat_BGRA8Unorm || format == WGPUTextureFormat_RGBA8Unorm
           || format == WGPUTextureFormat_RGBA16Float;
}

GPUSwapChain::GPUSwapChain(const Config &config) : m_Config(config)
{
    m_Config.width  = nidium_max(m_Config.width, 1);
    m_Config.height = nidium_max(m_Config.height, 1);

    wgpuDeviceAddRef(m_Config.device);
#ifdef _WIN32
    m_Generation = SkiaContext::DeviceGeneration();
#endif
}

GPUSwapChain::~GPUSwapChain()
{
    if (m_Texture) {
        if (m_Accessed) {
            WGPUSharedTextureMemoryEndAccessState state = WGPU_SHARED_TEXTURE_MEMORY_END_ACCESS_STATE_INIT;

            if (wgpuSharedTextureMemoryEndAccess(m_Buffers[m_Back].memory, m_Texture, &state)
                == WGPUStatus_Success) {
                wgpuSharedTextureMemoryEndAccessStateFreeMembers(state);
            }
        }

        wgpuTextureDestroy(m_Texture);
        wgpuTextureRelease(m_Texture);
    }

    for (Buffer &buffer : m_Buffers) {
        this->drop(buffer);
    }

#ifdef _WIN32
    if (m_Fence) {
        wgpuSharedFenceRelease(m_Fence);
    }
#endif

    wgpuDeviceRelease(m_Config.device);
}

SharedImage::Format GPUSwapChain::imageFormat() const
{
    switch (m_Config.format) {
        case WGPUTextureFormat_RGBA8Unorm:
            return SharedImage::kRGBA8_Format;
        case WGPUTextureFormat_RGBA16Float:
            return SharedImage::kRGBA16F_Format;
        default:
            return SharedImage::kBGRA8_Format;
    }
}

void GPUSwapChain::drop(Buffer &buffer)
{
    if (buffer.memory) {
        wgpuSharedTextureMemoryRelease(buffer.memory);
        buffer.memory = nullptr;
    }

    buffer.image.reset();
}

/* The surface of a buffer, and what makes it memory of the device */
bool GPUSwapChain::prepare(Buffer &buffer)
{
    if (buffer.memory) {
        return true;
    }

    const bool storage = (m_Config.usage & WGPUTextureUsage_StorageBinding) != 0;
    const int flags    = SharedImage::kOtherDevice_Flag | (storage ? SharedImage::kStorage_Flag : 0);

    if (!buffer.image.handle()
        && !buffer.image.create(m_Config.width, m_Config.height, this->imageFormat(), flags)) {
        return false;
    }

#ifdef _WIN32
    WGPUSharedTextureMemoryDXGISharedHandleDescriptor surface
        = WGPU_SHARED_TEXTURE_MEMORY_DXGI_SHARED_HANDLE_DESCRIPTOR_INIT;
    WGPUSharedTextureMemoryDescriptor descriptor = WGPU_SHARED_TEXTURE_MEMORY_DESCRIPTOR_INIT;

    if (!(surface.handle = D3D11Interop::Share(buffer.image.handle()))) {
        return false;
    }

    descriptor.nextInChain = &surface.chain;
    buffer.memory          = wgpuDeviceImportSharedTextureMemory(m_Config.device, &descriptor);
    CloseHandle(surface.handle);
#else
    WGPUSharedTextureMemoryIOSurfaceDescriptor surface
        = WGPU_SHARED_TEXTURE_MEMORY_IO_SURFACE_DESCRIPTOR_INIT;
    WGPUSharedTextureMemoryDescriptor descriptor = WGPU_SHARED_TEXTURE_MEMORY_DESCRIPTOR_INIT;

    surface.ioSurface           = buffer.image.handle();
    surface.allowStorageBinding = storage;
    descriptor.nextInChain      = &surface.chain;

    /* An error object when the device can't (it doesn't have the feature, it's lost) */
    buffer.memory = wgpuDeviceImportSharedTextureMemory(m_Config.device, &descriptor);
#endif

    return buffer.memory != nullptr;
}

WGPUTexture GPUSwapChain::acquire()
{
    if (m_Texture) {
        return m_Texture;
    }

#ifdef _WIN32
    if (m_Generation != SkiaContext::DeviceGeneration()) {
        /* The device of Skia was lost, this one wasn't (another GPU) : the images are shared with the next one */
        for (Buffer &buffer : m_Buffers) {
            this->drop(buffer);
        }

        if (m_Fence) {
            wgpuSharedFenceRelease(m_Fence);
            m_Fence = nullptr;
        }

        m_Interop    = std::make_unique<D3D11Interop>();
        m_Generation = SkiaContext::DeviceGeneration();
        m_Front      = -1;
    }
#endif

    m_Back = m_Front == 0 ? 1 : 0;

    Buffer &buffer = m_Buffers[m_Back];

    WGPUTextureDescriptor descriptor = WGPU_TEXTURE_DESCRIPTOR_INIT;

    descriptor.usage           = m_Config.usage;
    descriptor.dimension       = WGPUTextureDimension_2D;
    descriptor.size            = { static_cast<uint32_t>(m_Config.width),
                                   static_cast<uint32_t>(m_Config.height), 1 };
    descriptor.format          = m_Config.format;
    descriptor.viewFormatCount = m_Config.viewFormats.size();
    descriptor.viewFormats     = m_Config.viewFormats.data();

    m_Accessed = false;

    if (!this->prepare(buffer)) {
        /* No memory for it : a texture that is an error, as the device would give */
        descriptor.usage = WGPUTextureUsage_None;
        m_Texture        = wgpuDeviceCreateTexture(m_Config.device, &descriptor);

        return m_Texture;
    }

    m_Texture = wgpuSharedTextureMemoryCreateTexture(buffer.memory, &descriptor);

    if (!m_Texture) {
        return nullptr;
    }

    /*
        Not initialized : Dawn clears it before its first use, unless that
        use is a pass that clears it. Nothing to wait for : Skia read this
        surface two images ago.
    */
    WGPUSharedTextureMemoryBeginAccessDescriptor begin
        = WGPU_SHARED_TEXTURE_MEMORY_BEGIN_ACCESS_DESCRIPTOR_INIT;

    begin.concurrentRead = false;
    begin.initialized    = false;

#ifdef _WIN32
    /* The two queues have no order : Dawn waits until Skia is done with what it was asked */
    uint64_t value = 0;

    if (!m_Fence && m_Interop->fence()) {
        WGPUSharedFenceDXGISharedHandleDescriptor shared = WGPU_SHARED_FENCE_DXGI_SHARED_HANDLE_DESCRIPTOR_INIT;
        WGPUSharedFenceDescriptor fence                  = WGPU_SHARED_FENCE_DESCRIPTOR_INIT;

        shared.handle     = m_Interop->fence();
        fence.nextInChain = &shared.chain;
        m_Fence           = wgpuDeviceImportSharedFence(m_Config.device, &fence);
    }

    if (m_Fence && (value = m_Interop->signal())) {
        begin.fenceCount          = 1;
        begin.fences              = &m_Fence;
        begin.signaledValueCount = 1;
        begin.signaledValues      = &value;
    }
#endif

    m_Accessed
        = wgpuSharedTextureMemoryBeginAccess(buffer.memory, m_Texture, &begin) == WGPUStatus_Success;

    return m_Texture;
}

bool GPUSwapChain::present()
{
    if (!m_Texture) {
        return false;
    }

    Buffer &buffer = m_Buffers[m_Back];
    bool drawn = false, ended = false;

    if (m_Accessed) {
        WGPUSharedTextureMemoryEndAccessState state = WGPU_SHARED_TEXTURE_MEMORY_END_ACCESS_STATE_INIT;
#ifndef _WIN32
        WGPUSharedTextureMemoryMetalEndAccessState metal
            = WGPU_SHARED_TEXTURE_MEMORY_METAL_END_ACCESS_STATE_INIT;

        state.nextInChain = &metal.chain;
#endif

        /* Submits what uses the texture */
        if (wgpuSharedTextureMemoryEndAccess(buffer.memory, m_Texture, &state) == WGPUStatus_Success) {
            ended = true;
            drawn = state.initialized;

#ifdef _WIN32
            for (size_t i = 0; i < state.fenceCount; i++) {
                WGPUSharedFenceDXGISharedHandleExportInfo shared = WGPU_SHARED_FENCE_DXGI_SHARED_HANDLE_EXPORT_INFO_INIT;
                WGPUSharedFenceExportInfo info                   = WGPU_SHARED_FENCE_EXPORT_INFO_INIT;

                info.nextInChain = &shared.chain;
                wgpuSharedFenceExportInfo(state.fences[i], &info);
                m_Interop->wait(shared.handle, state.signaledValues[i]);
            }
#else
            if (drawn && metal.commandsScheduledFuture.id != 0) {
                WGPUFutureWaitInfo wait = WGPU_FUTURE_WAIT_INFO_INIT;

                wait.future = metal.commandsScheduledFuture;
                wgpuInstanceWaitAny(m_Config.instance, 1, &wait, kScheduleTimeoutNS);
            }
#endif

            wgpuSharedTextureMemoryEndAccessStateFreeMembers(state);
        }
    }

    wgpuTextureDestroy(m_Texture);
    wgpuTextureRelease(m_Texture);

    m_Texture  = nullptr;
    m_Accessed = false;

    if (!ended) {
        /* A device that is lost, a texture that is an error : the image stays what it was */
        return false;
    }

    if (!drawn) {
        /* Nothing was drawn : transparent black, not what the image had two images ago */
        buffer.image.clear();
    }

    m_Front = m_Back;
    m_Version++;

    return true;
}

sk_sp<SkImage> GPUSwapChain::image()
{
    if (m_Front < 0) {
        return nullptr;
    }

    Buffer &buffer = m_Buffers[m_Front];

    /* The first row of a texture of WebGPU is the top one */
    return buffer.image.image(false, m_Config.opaque, m_Version);
}

} // namespace Graphics
} // namespace Nidium
