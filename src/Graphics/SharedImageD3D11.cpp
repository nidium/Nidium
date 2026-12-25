/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/Port.h"

#include <d3d11.h>
#include <wrl/client.h>

#include "Core/Utils.h"
#include "Graphics/D3D11Context.h"
#include "Graphics/SharedImage.h"
#include "Graphics/SkiaContext.h"

using Microsoft::WRL::ComPtr;

namespace Nidium {
namespace Graphics {

SharedImage::Handle SharedImage::CreateHandle(int width, int height, Format format, int flags)
{
    ID3D11Device *device     = D3D11Context::Device();
    ID3D11Texture2D *texture = nullptr;
    DXGI_FORMAT direct       = DXGI_FORMAT_B8G8R8A8_UNORM;

    if (format == kRGBA8_Format) {
        direct = DXGI_FORMAT_R8G8B8A8_UNORM;
    } else if (format == kRGBA16F_Format) {
        direct = DXGI_FORMAT_R16G16B16A16_FLOAT;
    }

    CD3D11_TEXTURE2D_DESC shape(direct, nidium_max(width, 1), nidium_max(height, 1), 1, 1,
                                D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);

    if (flags & kStorage_Flag) {
        shape.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;
    }

    if (flags & kOtherDevice_Flag) {
        shape.MiscFlags = D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
    }

    if (!device || FAILED(device->CreateTexture2D(&shape, nullptr, &texture))) {
        return nullptr;
    }

    return texture;
}

bool SharedImage::create(int width, int height, Format format, int flags)
{
    this->reset();

    m_Width  = nidium_max(width, 1);
    m_Height = nidium_max(height, 1);
    m_Format = format;
    m_Handle = CreateHandle(m_Width, m_Height, m_Format, flags);

    m_Generation = SkiaContext::DeviceGeneration();

    return m_Handle != nullptr;
}

void SharedImage::clear()
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11RenderTargetView> view;
    ComPtr<ID3D11DeviceContext> context;
    const float nothing[4] = { 0, 0, 0, 0 };

    if (!m_Handle) {
        return;
    }

    /* Its own : it can be one that was lost */
    m_Handle->GetDevice(&device);

    if (FAILED(device->CreateRenderTargetView(m_Handle, nullptr, &view))) {
        return;
    }

    device->GetImmediateContext(&context);
    context->ClearRenderTargetView(view.Get(), nothing);
}

void SharedImage::reset()
{
    m_Image.reset();

    if (m_Handle) {
        m_Handle->Release();
        m_Handle = nullptr;
    }
}

sk_sp<SkImage> SharedImage::image(bool bottomUp, bool opaque, uint64_t, bool straight)
{
    if (m_Generation != SkiaContext::DeviceGeneration()) {
        /* Of a device that was lost */
        m_Image.reset();

        return nullptr;
    }

    if (m_Image) {
        return m_Image;
    }

    SkiaGPU *gpu = SkiaContext::GetGrContext();
    SkiaTexture texture;

    if (!gpu || !m_Handle || !D3D11Context::WrapTexture(gpu, m_Handle, &texture)) {
        return nullptr;
    }

    /* Unknown : Skia reads its alpha as one (a view of a texture can't, with Direct3D 11) */
    SkAlphaType alpha  = opaque ? kUnknown_SkAlphaType : (straight ? kUnpremul_SkAlphaType : kPremul_SkAlphaType);
    SkColorType colors = kBGRA_8888_SkColorType;

    if (m_Format == kRGBA8_Format) {
        colors = kRGBA_8888_SkColorType;
    } else if (m_Format == kRGBA16F_Format) {
        colors = kRGBA_F16_SkColorType;
    }

    m_Image = WrapGPUTexture(gpu, texture, bottomUp, colors, alpha);
    /* The image has its reference */
    D3D11Context::ReleaseTexture(texture);

    return m_Image;
}

} // namespace Graphics
} // namespace Nidium
