/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/Port.h"

#include <d3d11_4.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <vector>

#include <dawn/native/D3D11Backend.h>

#include "include/core/SkCanvas.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkSurfaceProps.h"
#include "include/gpu/graphite/BackendTexture.h"
#include "include/gpu/graphite/Surface.h"
#include "include/gpu/graphite/dawn/DawnGraphiteTypes.h"

#include "Core/Utils.h"
#include "Graphics/D3D11Context.h"
#include "Graphics/DawnDevice.h"
#include "Graphics/GraphiteContext.h"
#include "Interface/FrameTrace.h"

using Microsoft::WRL::ComPtr;

/* Skia only declares them for itself (DawnGraphiteUtils.h) */
namespace skgpu::graphite::BackendTextures {
WGPUTexture GetDawnTexturePtr(const BackendTexture &);
WGPUTextureView GetDawnTextureViewPtr(const BackendTexture &);
}

namespace Nidium {
namespace Graphics {

/* One is shown, one waits for the next refresh, one is drawn in */
static const UINT kBuffers = 3;
/* A region of more pieces than this is copied as one : a call each costs more than the pixels */
static const int kMaxPieces = 32;

static const WGPUTextureUsage kDrawnUsage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding
                                            | WGPUTextureUsage_CopySrc | WGPUTextureUsage_CopyDst;

struct D3D11Context::Window
{
    HWND handle = nullptr;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain3> chain;
    /* Signaled when the swap chain takes another image */
    HANDLE ready = nullptr;
    /* It was, and no image was given since */
    bool isReady = false;
    int width = 0, height = 0;

    /* What Skia draws in */
    ComPtr<ID3D11Texture2D> texture;
    int textureWidth = 0, textureHeight = 0;

    /* What each image of the swap chain doesn't have yet, and what the window doesn't show yet */
    SkRegion missing[kBuffers];
    SkRegion unseen;

    ~Window()
    {
        if (ready) {
            CloseHandle(ready);
        }
    }

    void changed(const SkRegion &region)
    {
        for (SkRegion &buffer : missing) {
            buffer.op(region, SkRegion::kUnion_Op);
        }

        unseen.op(region, SkRegion::kUnion_Op);
    }
};

static void LogError(const char *what, HRESULT error)
{
    ndm_logf(NDM_LOG_ERROR, "D3D11Context", "%s (0x%08lx)", what, static_cast<unsigned long>(error));
}

/* The pieces of |region|, or the smallest rectangle that has it when there are too many */
static std::vector<RECT> Pieces(const SkRegion &region)
{
    std::vector<RECT> pieces;

    if (region.computeRegionComplexity() > kMaxPieces) {
        const SkIRect &all = region.getBounds();

        pieces.push_back({ all.fLeft, all.fTop, all.fRight, all.fBottom });

        return pieces;
    }

    for (SkRegion::Iterator it(region); !it.done(); it.next()) {
        const SkIRect &rect = it.rect();

        pieces.push_back({ rect.fLeft, rect.fTop, rect.fRight, rect.fBottom });
    }

    return pieces;
}

/*
    |texture| as one of Dawn (to release), null when it can't be. Its access is never given back : on one device
    the commands are executed in the order they are made, whoever makes them.
*/
static WGPUTexture Import(SkiaGPU *gpu, ID3D11Texture2D *texture, WGPUTextureUsage usage)
{
    dawn::native::d3d11::SharedTextureMemoryD3D11Texture2DDescriptor direct;
    WGPUSharedTextureMemoryDescriptor descriptor       = WGPU_SHARED_TEXTURE_MEMORY_DESCRIPTOR_INIT;
    WGPUSharedTextureMemoryBeginAccessDescriptor begin = WGPU_SHARED_TEXTURE_MEMORY_BEGIN_ACCESS_DESCRIPTOR_INIT;
    WGPUTextureDescriptor shape                        = WGPU_TEXTURE_DESCRIPTOR_INIT;
    WGPUSharedTextureMemoryProperties properties       = WGPU_SHARED_TEXTURE_MEMORY_PROPERTIES_INIT;

    direct.texture         = texture;
    descriptor.nextInChain = reinterpret_cast<WGPUChainedStruct *>(&direct);
    begin.initialized      = true;

    WGPUSharedTextureMemory memory = wgpuDeviceImportSharedTextureMemory(gpu->dawn()->device(), &descriptor);

    if (!memory) {
        return nullptr;
    }

    WGPUTexture imported = nullptr;

    if (wgpuSharedTextureMemoryGetProperties(memory, &properties) == WGPUStatus_Success) {
        shape.usage  = usage;
        shape.size   = properties.size;
        shape.format = properties.format;
        imported     = wgpuSharedTextureMemoryCreateTexture(memory, &shape);

        if (imported && wgpuSharedTextureMemoryBeginAccess(memory, imported, &begin) != WGPUStatus_Success) {
            wgpuTextureRelease(imported);
            imported = nullptr;
        }
    }

    /* The texture keeps what it needs of it */
    wgpuSharedTextureMemoryRelease(memory);

    return imported;
}

static ComPtr<ID3D11Texture2D> MakeTexture(int width, int height)
{
    ComPtr<ID3D11Texture2D> texture;
    ID3D11Device *device = D3D11Context::Device();
    CD3D11_TEXTURE2D_DESC shape(DXGI_FORMAT_B8G8R8A8_UNORM, width, height, 1, 1,
                                D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);

    HRESULT result = device ? device->CreateTexture2D(&shape, nullptr, &texture) : E_FAIL;

    if (FAILED(result)) {
        LogError("Can't create a texture", result);
        return nullptr;
    }

    return texture;
}

/* A surface of Skia that draws in |texture|, which it keeps */
static sk_sp<SkSurface> MakeSurface(SkiaGPU *gpu, ID3D11Texture2D *texture)
{
    WGPUTexture imported = Import(gpu, texture, kDrawnUsage);

    if (!imported) {
        return nullptr;
    }

    SkSurfaceProps props(0, kUnknown_SkPixelGeometry);
    sk_sp<SkSurface> surface
        = SkSurfaces::WrapBackendTexture(gpu->recorder(), skgpu::graphite::BackendTextures::MakeDawn(imported),
                                         kBGRA_8888_SkColorType, nullptr, &props);

    /* The surface has its reference */
    wgpuTextureRelease(imported);

    return surface;
}

// {{{ D3D11Context
ID3D11Device *D3D11Context::Device()
{
    static ComPtr<ID3D11Device> device;
    static bool tried = false;

    if (tried) {
        return device.Get();
    }

    tried = true;

    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0, D3D_FEATURE_LEVEL_11_1 };
    HRESULT result                   = E_FAIL;

    /* The GPU of the main display, then the one of the processor (a virtual machine) */
    for (D3D_DRIVER_TYPE type : { D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP }) {
        ComPtr<ID3D11DeviceContext> context;

        result = D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
                                   sizeof(levels) / sizeof(levels[0]), D3D11_SDK_VERSION, &device, nullptr, &context);

        if (FAILED(result)) {
            device.Reset();
            continue;
        }

        /* The threads that compile the pipelines use the device too */
        ComPtr<ID3D11Multithread> threads;

        if (SUCCEEDED(context.As(&threads))) {
            threads->SetMultithreadProtected(TRUE);
        }

        ComPtr<IDXGIDevice> dxgi;
        ComPtr<IDXGIAdapter> adapter;
        DXGI_ADAPTER_DESC description;

        if (SUCCEEDED(device.As(&dxgi)) && SUCCEEDED(dxgi->GetAdapter(&adapter))
            && SUCCEEDED(adapter->GetDesc(&description))) {
            ndm_logf(NDM_LOG_INFO, "D3D11Context", "Direct3D 11 device : %ls", description.Description);
        }

        return device.Get();
    }

    LogError("No Direct3D 11 device", result);

    return nullptr;
}

D3D11Context::D3D11Context() : m_Window(std::make_unique<Window>())
{
}

D3D11Context::~D3D11Context() = default;

D3D11Context *D3D11Context::Create(void *window)
{
    ID3D11Device *device = Device();

    if (!device || !window) {
        return nullptr;
    }

    std::unique_ptr<D3D11Context> self(new D3D11Context());
    RECT size = {};

    self->m_Window->handle = static_cast<HWND>(window);
    device->GetImmediateContext(&self->m_Window->context);
    GetClientRect(self->m_Window->handle, &size);

    if (!self->createSwapChain(nidium_max(static_cast<int>(size.right), 1), nidium_max(static_cast<int>(size.bottom), 1))) {
        return nullptr;
    }

    return self.release();
}

bool D3D11Context::createSwapChain(int width, int height)
{
    ComPtr<IDXGIDevice> device;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    ComPtr<IDXGISwapChain1> chain;
    HRESULT result = Device()->QueryInterface(IID_PPV_ARGS(&device));

    if (SUCCEEDED(result)) {
        result = device->GetAdapter(&adapter);
    }

    if (SUCCEEDED(result)) {
        result = adapter->GetParent(IID_PPV_ARGS(&factory));
    }

    if (SUCCEEDED(result)) {
        DXGI_SWAP_CHAIN_DESC1 shape = {};

        shape.Width            = width;
        shape.Height           = height;
        shape.Format           = DXGI_FORMAT_B8G8R8A8_UNORM;
        shape.SampleDesc.Count = 1;
        shape.BufferUsage      = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        shape.BufferCount      = kBuffers;
        /* While the window is resized its last image isn't stretched */
        shape.Scaling = DXGI_SCALING_NONE;
        /* An image keeps what it had the last time : only what changed since is copied */
        shape.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        shape.AlphaMode  = DXGI_ALPHA_MODE_IGNORE;
        shape.Flags      = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;

        result = factory->CreateSwapChainForHwnd(Device(), m_Window->handle, &shape, nullptr, nullptr, &chain);
    }

    if (SUCCEEDED(result)) {
        result = chain.As(&m_Window->chain);
    }

    if (FAILED(result)) {
        LogError("Can't create the swap chain of the window", result);
        return false;
    }

    /* The full screen is the one of the window (SDL) */
    factory->MakeWindowAssociation(m_Window->handle, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
    m_Window->chain->SetMaximumFrameLatency(1);
    m_Window->ready  = m_Window->chain->GetFrameLatencyWaitableObject();
    m_Window->width  = width;
    m_Window->height = height;

    return true;
}

sk_sp<SkiaGPU> D3D11Context::createGrContext(const GrContextOptions &)
{
    dawn::native::d3d11::RequestAdapterOptionsD3D11Device options;

    options.device = Device();

    std::unique_ptr<DawnDevice> dawn
        = DawnDevice::Create(WGPUBackendType_D3D11, reinterpret_cast<WGPUChainedStruct *>(&options));

    return dawn ? GraphiteContext::CreateDawn(std::move(dawn)) : nullptr;
}

void D3D11Context::addDamage(const SkRegion &damage)
{
    if (!m_Stale) {
        m_Dirty.op(damage, SkRegion::kUnion_Op);
    }
}

void D3D11Context::damageAll()
{
    m_Stale = true;
    m_Dirty.setEmpty();
}

sk_sp<SkSurface> D3D11Context::nextSurface(SkiaGPU *gr, SkRegion *dirty)
{
    if (!gr) {
        return nullptr;
    }

    Window *window = m_Window.get();
    RECT size      = {};

    GetClientRect(window->handle, &size);

    int width  = static_cast<int>(size.right);
    int height = static_cast<int>(size.bottom);

    /* A window in the task bar has no size : it keeps the one it had */
    if ((width < 1 || height < 1) && m_Surface) {
        width  = window->textureWidth;
        height = window->textureHeight;
    }

    width  = nidium_max(width, 1);
    height = nidium_max(height, 1);

    if (!m_Surface || width != window->textureWidth || height != window->textureHeight) {
        ComPtr<ID3D11Texture2D> texture = MakeTexture(width, height);
        sk_sp<SkSurface> surface        = texture ? MakeSurface(gr, texture.Get()) : nullptr;

        if (!surface) {
            return nullptr;
        }

        m_Surface             = std::move(surface);
        window->texture       = std::move(texture);
        window->textureWidth  = width;
        window->textureHeight = height;
        this->damageAll();
    }

    const SkIRect all = SkIRect::MakeWH(width, height);
    SkRegion changed(all);

    if (dirty) {
        if (!m_Stale) {
            changed = m_Dirty;
            changed.op(all, SkRegion::kIntersect_Op);
        }

        *dirty  = changed;
        m_Stale = false;
    } else {
        /* The caller can draw anything */
        m_Stale = true;
    }

    m_Dirty.setEmpty();
    window->changed(changed);
    m_Presented = false;

    return m_Surface;
}

bool D3D11Context::presentPending() const
{
    return m_Pending;
}

void D3D11Context::present(SkiaGPU *gr)
{
    Window *window = m_Window.get();

    if (!m_Surface || m_Presented || !gr) {
        return;
    }

    gr->submit();

    /* Never waited for : an image that doesn't go now goes at the next tick (presentPending()) */
    if (!window->isReady && WaitForSingleObject(window->ready, 0) != WAIT_OBJECT_0) {
        m_Pending = true;
        return;
    }

    window->isReady = true;
    m_Pending       = false;
    m_Presented     = true;

    const SkIRect all = SkIRect::MakeWH(window->textureWidth, window->textureHeight);

    if (window->width != all.width() || window->height != all.height()) {
        HRESULT result = window->chain->ResizeBuffers(0, all.width(), all.height(), DXGI_FORMAT_UNKNOWN,
                                                      DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT);

        if (FAILED(result)) {
            LogError("Can't resize the images of the window", result);
            return;
        }

        window->width  = all.width();
        window->height = all.height();
        window->changed(SkRegion(all));
    }

    ComPtr<ID3D11Texture2D> image;
    HRESULT result = window->chain->GetBuffer(0, IID_PPV_ARGS(&image));

    if (FAILED(result)) {
        LogError("No image of the window", result);
        return;
    }

    SkRegion &missing = window->missing[window->chain->GetCurrentBackBufferIndex() % kBuffers];

    missing.op(all, SkRegion::kIntersect_Op);
    window->unseen.op(all, SkRegion::kIntersect_Op);

    for (const RECT &piece : Pieces(missing)) {
        const D3D11_BOX box = { static_cast<UINT>(piece.left),  static_cast<UINT>(piece.top),    0,
                                static_cast<UINT>(piece.right), static_cast<UINT>(piece.bottom), 1 };

        window->context->CopySubresourceRegion(image.Get(), 0, box.left, box.top, 0, window->texture.Get(), 0, &box);
    }

    missing.setEmpty();

    std::vector<RECT> pieces           = Pieces(window->unseen);
    DXGI_PRESENT_PARAMETERS parameters = {};

    /* None : all of it */
    parameters.DirtyRectsCount = static_cast<UINT>(pieces.size());
    parameters.pDirtyRects     = pieces.empty() ? nullptr : pieces.data();

    result = window->chain->Present1(1, 0, &parameters);
    window->unseen.setEmpty();
    window->isReady = false;

    if (FAILED(result)) {
        LogError("Can't show an image", result);

        if (result == DXGI_ERROR_DEVICE_REMOVED) {
            LogError("The GPU is gone", Device()->GetDeviceRemovedReason());
        }

        return;
    }

    Interface::FrameTrace::Count(Interface::FrameTrace::Presents);
}

bool D3D11Context::readPixels(SkiaGPU *gr, uint8_t *pixels, int width, int height)
{
    if (!m_Surface || !gr || width <= 0 || height <= 0) {
        return false;
    }

    return ReadGPUPixels(gr, m_Surface.get(),
                         SkImageInfo::Make(width, height, kRGBA_8888_SkColorType, kPremul_SkAlphaType), pixels,
                         static_cast<size_t>(width) * 4, 0, 0);
}

bool D3D11Context::WrapTexture(SkiaGPU *gpu, ID3D11Texture2D *texture, bool opaque, SkiaTexture *out)
{
    namespace graphite = skgpu::graphite;

    if (!gpu || !texture) {
        return false;
    }

    WGPUTexture imported = Import(gpu, texture, WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopySrc);

    if (!imported) {
        return false;
    }

    if (!opaque) {
        *out = graphite::BackendTextures::MakeDawn(imported);

        return out->isValid();
    }

    /* A view of the texture, that gives one for its alpha. It keeps the texture */
    WGPUTextureComponentSwizzleDescriptor swizzle = WGPU_TEXTURE_COMPONENT_SWIZZLE_DESCRIPTOR_INIT;
    WGPUTextureViewDescriptor descriptor          = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;

    swizzle.swizzle.a      = WGPUComponentSwizzle_One;
    descriptor.nextInChain = &swizzle.chain;

    WGPUTextureView view = wgpuTextureCreateView(imported, &descriptor);

    if (view) {
        const SkISize size = { static_cast<int>(wgpuTextureGetWidth(imported)),
                               static_cast<int>(wgpuTextureGetHeight(imported)) };

        *out = graphite::BackendTextures::MakeDawn(size, graphite::DawnTextureInfo(imported), view);
    }

    wgpuTextureRelease(imported);

    return view && out->isValid();
}

void D3D11Context::ReleaseTexture(const SkiaTexture &texture)
{
    if (!texture.isValid()) {
        return;
    }

    if (WGPUTextureView view = skgpu::graphite::BackendTextures::GetDawnTextureViewPtr(texture)) {
        wgpuTextureViewRelease(view);
    } else {
        wgpuTextureRelease(skgpu::graphite::BackendTextures::GetDawnTexturePtr(texture));
    }
}

sk_sp<SkSurface> D3D11Context::MakeSharedSurface(SkiaGPU *gpu, int width, int height, void **out)
{
    ComPtr<ID3D11Texture2D> texture = MakeTexture(width, height);
    sk_sp<SkSurface> surface        = texture ? MakeSurface(gpu, texture.Get()) : nullptr;

    *out = surface ? texture.Get() : nullptr;

    return surface;
}

uint64_t D3D11Context::SignalWhenDrawn(SkiaGPU *gpu, SkSurface *)
{
    if (gpu) {
        gpu->submit();
    }

    return 0;
}
// }}}

} // namespace Graphics
} // namespace Nidium
