/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/Port.h"

#include <d3d11_4.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <algorithm>
#include <mutex>
#include <thread>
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
#include "Graphics/SkiaContext.h"
#include "Interface/FrameTrace.h"

using Microsoft::WRL::ComPtr;

/* Skia only declares them for itself (DawnGraphiteUtils.h) */
namespace skgpu::graphite::BackendTextures {
WGPUTexture GetDawnTexturePtr(const BackendTexture &);
}

namespace Nidium {
namespace Graphics {

/* One is shown, one waits for the next refresh, one is drawn in */
static const UINT kBuffers = 3;
/* A region of more pieces than this is copied as one : a call each costs more than the pixels */
static const int kMaxPieces = 32;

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
    dawn::native::d3d11::SharedTextureMemoryD3D11Texture2DDescriptor memory;

    memory.texture = texture;

    return gpu->dawn()->importTexture(reinterpret_cast<WGPUChainedStruct *>(&memory), usage);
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
    WGPUTexture imported = Import(gpu, texture, DawnDevice::kDrawnUsage);

    if (!imported) {
        return nullptr;
    }

    SkSurfaceProps props = TextSurfaceProps();
    sk_sp<SkSurface> surface
        = SkSurfaces::WrapBackendTexture(gpu->recorder(), skgpu::graphite::BackendTextures::MakeDawn(imported),
                                         kBGRA_8888_SkColorType, nullptr, &props);

    /* The surface has its reference */
    wgpuTextureRelease(imported);

    return surface;
}

// {{{ The device
/* What is of the device of the process */
struct CurrentDevice
{
    ComPtr<ID3D11Device> device;
    /* Signaled when it's removed */
    HANDLE lost  = nullptr;
    DWORD cookie = 0;
    /* The one of the processor : there was no other. Its factory tells when there is one */
    bool software = false;
    ComPtr<IDXGIFactory1> factory;
    bool tried = false;

    void closeEvent()
    {
        ComPtr<ID3D11Device4> removed;

        if (cookie && device && SUCCEEDED(device.As(&removed))) {
            removed->UnregisterDeviceRemoved(cookie);
        }

        if (lost) {
            CloseHandle(lost);
        }

        cookie = 0;
        lost   = nullptr;
    }
};

/* 1414 : Microsoft. What Windows gives while the driver of the GPU isn't there is software too */
static const UINT kSoftwareVendor = 0x1414;

static bool HasGPU(IDXGIFactory1 *factory)
{
    ComPtr<IDXGIAdapter1> adapter;
    DXGI_ADAPTER_DESC1 description;

    for (UINT i = 0; SUCCEEDED(factory->EnumAdapters1(i, &adapter)); i++) {
        if (SUCCEEDED(adapter->GetDesc1(&description)) && !(description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)
            && description.VendorId != kSoftwareVendor) {
            return true;
        }
    }

    return false;
}

static CurrentDevice &Current()
{
    /* Never destroyed : the process ends without running destructors */
    static CurrentDevice *current = new CurrentDevice();

    return *current;
}

/* For the threads that open a video, while the main one makes another device */
static std::mutex g_DeviceLock;

static bool MakeDevice(CurrentDevice *made, D3D_DRIVER_TYPE type)
{
    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0, D3D_FEATURE_LEVEL_11_1 };
    ComPtr<ID3D11DeviceContext> context;
    HRESULT result = D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
                                       sizeof(levels) / sizeof(levels[0]), D3D11_SDK_VERSION, &made->device, nullptr,
                                       &context);

    if (FAILED(result)) {
        LogError("No Direct3D 11 device", result);
        made->device.Reset();
        return false;
    }

    /* The threads that compile the pipelines use the device too */
    ComPtr<ID3D11Multithread> threads;
    ComPtr<ID3D11Device4> device;
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC description = {};

    if (SUCCEEDED(context.As(&threads))) {
        threads->SetMultithreadProtected(TRUE);
    }

    made->lost = CreateEventW(nullptr, TRUE, FALSE, nullptr);

    if (SUCCEEDED(made->device.As(&device))) {
        device->RegisterDeviceRemovedEvent(made->lost, &made->cookie);
    }

    /* NIDIUM_LOSE_GPU=<ms> : as if the first device was lost that long after it was made (the tests) */
    static const char *after = getenv("NIDIUM_LOSE_GPU");

    if (after) {
        std::thread([lost = made->lost, delay = static_cast<DWORD>(atoi(after))] {
            Sleep(delay);
            SetEvent(lost);
        }).detach();
        after = nullptr;
    }

    if (SUCCEEDED(made->device.As(&dxgi)) && SUCCEEDED(dxgi->GetAdapter(&adapter))
        && SUCCEEDED(adapter->GetDesc(&description))) {
        adapter->GetParent(IID_PPV_ARGS(&made->factory));
        ndm_logf(NDM_LOG_INFO, "D3D11Context", "Direct3D 11 device : %ls", description.Description);
    }

    made->software = type == D3D_DRIVER_TYPE_WARP || description.VendorId == kSoftwareVendor;

    return true;
}

ID3D11Device *D3D11Context::Device()
{
    CurrentDevice &current = Current();

    if (!current.tried) {
        current.tried = true;

        /* The GPU of the main display, then the one of the processor (a virtual machine) */
        if (!MakeDevice(&current, D3D_DRIVER_TYPE_HARDWARE)) {
            MakeDevice(&current, D3D_DRIVER_TYPE_WARP);
        }
    }

    return current.device.Get();
}

void *D3D11Context::LostEvent()
{
    return Current().lost;
}
// }}}

// {{{ D3D11Context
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

bool D3D11Context::isLost()
{
    CurrentDevice &current = Current();

    if (m_LostSince) {
        return true;
    }

    /* The driver came back since : what is drawn by the processor goes to the GPU again */
    bool replaced = false;

    if (current.software && current.factory && !current.factory->IsCurrent()) {
        /* (or only a display came or went) */
        ComPtr<IDXGIFactory1> factory;

        if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
            replaced        = HasGPU(factory.Get());
            current.factory = std::move(factory);
        }
    }

    if (!replaced && WaitForSingleObject(current.lost, 0) != WAIT_OBJECT_0) {
        return false;
    }

    LogError("The GPU is gone, everything is made again with what there is now",
             current.device->GetDeviceRemovedReason());
    m_LostSince = Core::Utils::GetTick();

    return true;
}

/* How long a driver that is replaced is waited for, before the processor draws */
static const uint64_t kDriverTimeout = 5000 * 1000000ULL;
static const uint64_t kRetryPeriod   = 250 * 1000000ULL;

bool D3D11Context::recover()
{
    const uint64_t now = Core::Utils::GetTick();
    /* (the processor drew already : there is no driver to wait for) */
    const bool late = Current().software || now - m_LostSince > kDriverTimeout;
    CurrentDevice made;

    if (m_LastTry && now - m_LastTry < kRetryPeriod) {
        return false;
    }

    m_LastTry = now;

    if (!MakeDevice(&made, D3D_DRIVER_TYPE_HARDWARE) || (made.software && !late)) {
        if (!late || (!made.device && !MakeDevice(&made, D3D_DRIVER_TYPE_WARP))) {
            made.closeEvent();
            return false;
        }
    }

    /* A window has one swap chain : nothing may be left of the previous one, which goes when its commands do */
    HWND handle = m_Window->handle;

    m_Window->chain.Reset();
    m_Window->context->ClearState();
    m_Window->context->Flush();
    m_Surface.reset();

    m_Window         = std::make_unique<Window>();
    m_Window->handle = handle;

    Current().closeEvent();
    made.tried = true;

    {
        std::lock_guard<std::mutex> lock(g_DeviceLock);

        Current() = std::move(made);
    }

    Current().device->GetImmediateContext(&m_Window->context);

    RECT size = {};

    GetClientRect(handle, &size);
    this->damageAll();
    m_Presented = true;
    m_Pending   = false;

    if (!this->createSwapChain(nidium_max(static_cast<int>(size.right), 1), nidium_max(static_cast<int>(size.bottom), 1))) {
        return false;
    }

    m_LostSince = m_LastTry = 0;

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
    m_Damage.add(damage);
}

void D3D11Context::damageAll()
{
    m_Damage.addAll();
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

    if (!dirty) {
        /* The caller can draw anything */
        this->damageAll();
    }

    const SkRegion changed = m_Damage.get(width, height);

    if (dirty) {
        *dirty = changed;
        m_Damage.clear();
    }

    window->changed(changed);
    m_Presented = m_Submitted = false;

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

    /* (once, however long the window takes) */
    if (!m_Submitted) {
        m_Submitted = true;
        gr->submit();
    }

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
        /* DXGI_ERROR_DEVICE_REMOVED, DXGI_ERROR_DEVICE_RESET : see isLost() */
        LogError("Can't show an image", result);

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

bool D3D11Context::WrapTexture(SkiaGPU *gpu, ID3D11Texture2D *texture, SkiaTexture *out)
{
    namespace graphite = skgpu::graphite;

    if (!gpu || !texture) {
        return false;
    }

    WGPUTexture imported = Import(gpu, texture, WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopySrc);

    if (!imported) {
        return false;
    }

    *out = graphite::BackendTextures::MakeDawn(imported);

    return out->isValid();
}

void D3D11Context::ReleaseTexture(const SkiaTexture &texture)
{
    if (!texture.isValid()) {
        return;
    }

    wgpuTextureRelease(skgpu::graphite::BackendTextures::GetDawnTexturePtr(texture));
}

// {{{ Videos
namespace {
/* A texture that has a picture of a video. The main thread uses them */
struct VideoFrame
{
    ComPtr<ID3D11Texture2D> texture;
    WGPUTexture imported = nullptr;
    DXGI_FORMAT format;
    int width, height;
    uint32_t generation;

    ~VideoFrame()
    {
        if (imported) {
            wgpuTextureRelease(imported);
        }
    }
};

/* The ones nothing draws, for the next pictures : a few, the last ones used */
std::vector<std::unique_ptr<VideoFrame>> g_FreeVideoFrames;
constexpr size_t kMostFreeVideoFrames = 4;
} // namespace

ID3D11Device *D3D11Context::DeviceForDecoding()
{
    std::lock_guard<std::mutex> lock(g_DeviceLock);
    ID3D11Device *device = Current().device.Get();

    /* (several threads can use it : MakeDevice()) */
    if (device) {
        device->AddRef();
    }

    return device;
}

bool D3D11Context::WrapVideoFrame(SkiaGPU *gpu, ID3D11Texture2D *decoded, int slice, int width, int height,
                                  SkiaTexture planes[2], void **out)
{
    namespace graphite = skgpu::graphite;

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    D3D11_TEXTURE2D_DESC desc;

    if (!gpu || !decoded) {
        return false;
    }

    decoded->GetDevice(&device);
    decoded->GetDesc(&desc);

    const bool deep = desc.Format == DXGI_FORMAT_P010;

    /* (a picture that was decoded before the device was lost) */
    if (device.Get() != Device() || (desc.Format != DXGI_FORMAT_NV12 && !deep)
        || !gpu->dawn()->has(deep ? WGPUFeatureName_MultiPlanarFormatP010 : WGPUFeatureName_DawnMultiPlanarFormats)) {
        return false;
    }

    /* The sizes of these formats are even */
    width  = nidium_min((width + 1) & ~1, static_cast<int>(desc.Width));
    height = nidium_min((height + 1) & ~1, static_cast<int>(desc.Height));

    const uint32_t generation = SkiaContext::DeviceGeneration();
    std::unique_ptr<VideoFrame> frame;

    /* (the ones of a device that was lost) */
    std::erase_if(g_FreeVideoFrames, [&](const auto &free) { return free->generation != generation; });

    /* Several videos can play, of several sizes */
    const auto found = std::find_if(g_FreeVideoFrames.begin(), g_FreeVideoFrames.end(), [&](const auto &free) {
        return free->format == desc.Format && free->width == width && free->height == height;
    });

    if (found != g_FreeVideoFrames.end()) {
        frame = std::move(*found);
        g_FreeVideoFrames.erase(found);
    }

    if (!frame) {
        CD3D11_TEXTURE2D_DESC shape(desc.Format, width, height, 1, 1, D3D11_BIND_SHADER_RESOURCE);

        frame             = std::make_unique<VideoFrame>();
        frame->format     = desc.Format;
        frame->width      = width;
        frame->height     = height;
        frame->generation = generation;

        if (FAILED(device->CreateTexture2D(&shape, nullptr, &frame->texture))) {
            return false;
        }

        frame->imported = Import(gpu, frame->texture.Get(), WGPUTextureUsage_TextureBinding);

        if (!frame->imported) {
            return false;
        }
    }

    const D3D11_BOX visible = { 0, 0, 0, static_cast<UINT>(width), static_cast<UINT>(height), 1 };

    device->GetImmediateContext(&context);
    context->CopySubresourceRegion(frame->texture.Get(), 0, 0, 0, 0, decoded, slice, &visible);

    const wgpu::TextureFormat format
        = deep ? wgpu::TextureFormat::R10X6BG10X6Biplanar420Unorm : wgpu::TextureFormat::R8BG8Biplanar420Unorm;

    planes[0] = graphite::BackendTextures::MakeDawn(
        { width, height },
        graphite::DawnTextureInfo(graphite::SampleCount::k1, skgpu::Mipmapped::kNo, format,
                                  deep ? wgpu::TextureFormat::R16Unorm : wgpu::TextureFormat::R8Unorm,
                                  wgpu::TextureUsage::TextureBinding, wgpu::TextureAspect::Plane0Only, 0),
        frame->imported);
    planes[1] = graphite::BackendTextures::MakeDawn(
        { width / 2, height / 2 },
        graphite::DawnTextureInfo(graphite::SampleCount::k1, skgpu::Mipmapped::kNo, format,
                                  deep ? wgpu::TextureFormat::RG16Unorm : wgpu::TextureFormat::RG8Unorm,
                                  wgpu::TextureUsage::TextureBinding, wgpu::TextureAspect::Plane1Only, 0),
        frame->imported);

    *out = frame.release();

    return planes[0].isValid() && planes[1].isValid();
}

void D3D11Context::ReleaseVideoFrame(void *arg)
{
    std::unique_ptr<VideoFrame> frame(static_cast<VideoFrame *>(arg));

    if (!frame || frame->generation != SkiaContext::DeviceGeneration()) {
        return;
    }

    /* The one that waits for the longest goes : what played with it may be over */
    if (g_FreeVideoFrames.size() == kMostFreeVideoFrames) {
        g_FreeVideoFrames.erase(g_FreeVideoFrames.begin());
    }

    g_FreeVideoFrames.push_back(std::move(frame));
}
// }}}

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
