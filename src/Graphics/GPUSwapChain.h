/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_gpuswapchain_h__
#define graphics_gpuswapchain_h__

#include <stdint.h>

#include <vector>

#include <dawn/webgpu.h>

#include "Graphics/SharedImage.h"
#ifdef _WIN32
#include "Graphics/D3D11Interop.h"
#endif

namespace Nidium {
namespace Graphics {

/*
    The images of a canvas that WebGPU draws : shared images that a device of
    Dawn has as textures (its "shared texture memory") and Skia as images,
    two used in turn. The application draws in a texture of the one that
    isn't displayed (acquire()), then present() makes it the image of the
    canvas, and the texture can't be used anymore : the next one is the other
    surface, cleared.

    Dawn and Skia have each their queue of commands. What orders them is
    what orders any two users of an IOSurface : the commands of who reads
    are scheduled after the ones of who wrote, so present() waits until
    Dawn's are (it doesn't wait until they are executed).

    On Windows Dawn has a Direct3D 12 device and Skia a Direct3D 11 one, of the same GPU : each tells its fence
    when it's done with a surface, and the GPU makes the other one wait for it (D3D11Interop).
*/
class GPUSwapChain
{
public:
    struct Config
    {
        WGPUInstance instance = nullptr;
        WGPUDevice device     = nullptr;
        /* bgra8unorm, rgba8unorm or rgba16float */
        WGPUTextureFormat format = WGPUTextureFormat_BGRA8Unorm;
        WGPUTextureUsage usage   = WGPUTextureUsage_RenderAttachment;
        std::vector<WGPUTextureFormat> viewFormats;
        /* The alpha of what is drawn is ignored */
        bool opaque = true;
        int width   = 1;
        int height  = 1;
    };

    /* What a device needs to have for this, when its adapter does */
    static const WGPUFeatureName kFeatures[2];
    static bool IsSupportedFormat(WGPUTextureFormat format);

    /* Takes a reference of the device */
    explicit GPUSwapChain(const Config &config);
    ~GPUSwapChain();

    const Config &config() const
    {
        return m_Config;
    }

    /*
        The texture to draw the next image in, the same one until present().
        It belongs to the swap chain (take a reference to keep it). An error
        texture of Dawn when it can't be made (a device that is lost, a size
        or a usage it refuses) : what is done with it is an error of the device.
    */
    WGPUTexture acquire();

    /* The texture acquire() gave, if any */
    WGPUTexture current() const
    {
        return m_Texture;
    }

    /*
        What was drawn in the texture becomes the image, and the texture is
        destroyed. False when there is nothing new to show.
    */
    bool present();

    /* What was presented last, null before */
    sk_sp<SkImage> image();

    /* Changes with each image */
    uint64_t version() const
    {
        return m_Version;
    }

private:
    struct Buffer
    {
        WGPUSharedTextureMemory memory = nullptr;
        SharedImage image;
    };

    bool prepare(Buffer &buffer);
    void drop(Buffer &buffer);
    SharedImage::Format imageFormat() const;

    Config m_Config;
    Buffer m_Buffers[2];
#ifdef _WIN32
    std::unique_ptr<D3D11Interop> m_Interop = std::make_unique<D3D11Interop>();
    /* The device of Skia these images are shared with, SkiaContext::DeviceGeneration() */
    uint32_t m_Generation = 0;
    /* The fence of m_Interop, for the device */
    WGPUSharedFence m_Fence = nullptr;
#endif
    /* The one that is displayed, -1 : none */
    int m_Front = -1;
    /* The one the texture is of */
    int m_Back = 0;
    WGPUTexture m_Texture = nullptr;
    /* Its access was given */
    bool m_Accessed    = false;
    uint64_t m_Version = 0;
};

} // namespace Graphics
} // namespace Nidium

#endif
