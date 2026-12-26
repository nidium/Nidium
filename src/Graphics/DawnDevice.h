/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_dawndevice_h__
#define graphics_dawndevice_h__

#include <memory>

#include <dawn/webgpu.h>

namespace Nidium {
namespace Graphics {

/*
    The device of Dawn that Graphite draws with in a build with NIDIUM_DAWN : its own, the ones an
    application asks for (WebGPU) are others, of another instance.

    The threads that compile the pipelines use it too, so it's a device that can be used from several ones
    (ImplicitDeviceSynchronization).
*/
class DawnDevice
{
public:
    /*
        Null when there is no GPU for |backend|, or when it lacks something Graphite can't do without. |options| :
        what goes with the request of the adapter (on Windows, the Direct3D device to draw with)
    */
    static std::unique_ptr<DawnDevice> Create(WGPUBackendType backend, WGPUChainedStruct *options = nullptr);
    ~DawnDevice();

    DawnDevice(const DawnDevice &) = delete;
    DawnDevice &operator=(const DawnDevice &) = delete;

    WGPUInstance instance() const
    {
        return m_Instance;
    }

    WGPUDevice device() const
    {
        return m_Device;
    }

    bool has(WGPUFeatureName feature) const;

    /* What Skia draws in, and reads */
    static constexpr WGPUTextureUsage kDrawnUsage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding
                                                    | WGPUTextureUsage_CopySrc | WGPUTextureUsage_CopyDst;
    /*
        A texture of the system (|memory| says which) as one of Dawn, to release : the same memory. Null when it
        can't be. Its access is never given back.
    */
    WGPUTexture importTexture(WGPUChainedStruct *memory, WGPUTextureUsage usage) const;

private:
    DawnDevice() = default;

    WGPUInstance m_Instance = nullptr;
    WGPUDevice m_Device     = nullptr;
};

} // namespace Graphics
} // namespace Nidium

#endif
