/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/GPUSwapChain.h"

#include <string.h>

#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>

#include "Core/Utils.h"

namespace Nidium {
namespace Graphics {

/* How long present() waits for the commands of Dawn to be scheduled : it takes microseconds */
static const uint64_t kScheduleTimeoutNS = 500 * 1000 * 1000ull;

const WGPUFeatureName GPUSwapChain::kFeatures[2]
    = { WGPUFeatureName_SharedTextureMemoryIOSurface, WGPUFeatureName_SharedFenceMTLSharedEvent };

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

    wgpuDeviceRelease(m_Config.device);
}

IOSurfaceImage::Format GPUSwapChain::surfaceFormat() const
{
    switch (m_Config.format) {
        case WGPUTextureFormat_RGBA8Unorm:
            return IOSurfaceImage::kRGBA8_Format;
        case WGPUTextureFormat_RGBA16Float:
            return IOSurfaceImage::kRGBA16F_Format;
        default:
            return IOSurfaceImage::kBGRA8_Format;
    }
}

void GPUSwapChain::drop(Buffer &buffer)
{
    buffer.image.reset();

    if (buffer.memory) {
        wgpuSharedTextureMemoryRelease(buffer.memory);
        buffer.memory = nullptr;
    }

    if (buffer.surface) {
        CFRelease(buffer.surface);
        buffer.surface = nullptr;
    }
}

/* The surface of a buffer, and what makes it memory of the device */
bool GPUSwapChain::prepare(Buffer &buffer)
{
    if (buffer.memory) {
        return true;
    }

    if (!buffer.surface) {
        buffer.surface
            = IOSurfaceImage::CreateSurface(m_Config.width, m_Config.height, this->surfaceFormat());

        if (!buffer.surface) {
            return false;
        }
    }

    WGPUSharedTextureMemoryIOSurfaceDescriptor surface
        = WGPU_SHARED_TEXTURE_MEMORY_IO_SURFACE_DESCRIPTOR_INIT;
    WGPUSharedTextureMemoryDescriptor descriptor = WGPU_SHARED_TEXTURE_MEMORY_DESCRIPTOR_INIT;

    surface.ioSurface           = buffer.surface;
    surface.allowStorageBinding = (m_Config.usage & WGPUTextureUsage_StorageBinding) != 0;
    descriptor.nextInChain      = &surface.chain;

    /* An error object when the device can't (it doesn't have the feature, it's lost) */
    buffer.memory = wgpuDeviceImportSharedTextureMemory(m_Config.device, &descriptor);

    return buffer.memory != nullptr;
}

WGPUTexture GPUSwapChain::acquire()
{
    if (m_Texture) {
        return m_Texture;
    }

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
        WGPUSharedTextureMemoryMetalEndAccessState metal
            = WGPU_SHARED_TEXTURE_MEMORY_METAL_END_ACCESS_STATE_INIT;

        state.nextInChain = &metal.chain;

        /* Submits what uses the texture */
        if (wgpuSharedTextureMemoryEndAccess(buffer.memory, m_Texture, &state) == WGPUStatus_Success) {
            ended = true;
            drawn = state.initialized;

            if (drawn && metal.commandsScheduledFuture.id != 0) {
                WGPUFutureWaitInfo wait = WGPU_FUTURE_WAIT_INFO_INIT;

                wait.future = metal.commandsScheduledFuture;
                wgpuInstanceWaitAny(m_Config.instance, 1, &wait, kScheduleTimeoutNS);
            }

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

    if (!drawn && buffer.surface) {
        /* Nothing was drawn : transparent black, not what the surface had two images ago */
        if (IOSurfaceLock(buffer.surface, 0, nullptr) == kIOReturnSuccess) {
            memset(IOSurfaceGetBaseAddress(buffer.surface), 0, IOSurfaceGetAllocSize(buffer.surface));
            IOSurfaceUnlock(buffer.surface, 0, nullptr);
        }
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
    return buffer.image.get(buffer.surface, m_Config.width, m_Config.height, this->surfaceFormat(),
                            false, m_Config.opaque, m_Version);
}

} // namespace Graphics
} // namespace Nidium
