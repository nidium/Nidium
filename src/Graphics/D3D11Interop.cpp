/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/Port.h"

#include <d3d11_4.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include "Core/Utils.h"
#include "Graphics/D3D11Context.h"
#include "Graphics/D3D11Interop.h"

using Microsoft::WRL::ComPtr;

namespace Nidium {
namespace Graphics {

struct D3D11Interop::Fences
{
    ComPtr<ID3D11Device5> device;
    ComPtr<ID3D11DeviceContext4> context;

    /* The one of the other device, and what it was opened from */
    ComPtr<ID3D11Fence> theirs;
    void *opened = nullptr;

    ComPtr<ID3D11Fence> ours;
    HANDLE shared  = nullptr;
    uint64_t value = 0;
    bool tried     = false;
};

static void LogError(const char *what, HRESULT error)
{
    ndm_logf(NDM_LOG_ERROR, "D3D11Interop", "%s (0x%08lx)", what, static_cast<unsigned long>(error));
}

D3D11Interop::D3D11Interop() : m_Fences(std::make_unique<Fences>())
{
    ID3D11Device *device = D3D11Context::Device();
    ComPtr<ID3D11DeviceContext> context;

    if (!device || FAILED(device->QueryInterface(IID_PPV_ARGS(&m_Fences->device)))) {
        return;
    }

    device->GetImmediateContext(&context);
    context.As(&m_Fences->context);
}

D3D11Interop::~D3D11Interop()
{
    if (m_Fences->shared) {
        CloseHandle(m_Fences->shared);
    }
}

bool D3D11Interop::AdapterID(_LUID *id)
{
    ComPtr<IDXGIDevice> device;
    ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC description;

    if (!D3D11Context::Device() || FAILED(D3D11Context::Device()->QueryInterface(IID_PPV_ARGS(&device)))
        || FAILED(device->GetAdapter(&adapter)) || FAILED(adapter->GetDesc(&description))) {
        return false;
    }

    *id = description.AdapterLuid;

    return true;
}

void *D3D11Interop::Share(ID3D11Texture2D *texture)
{
    ComPtr<IDXGIResource1> resource;
    HANDLE handle  = nullptr;
    HRESULT result = texture ? texture->QueryInterface(IID_PPV_ARGS(&resource)) : E_POINTER;

    if (SUCCEEDED(result)) {
        result = resource->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr,
                                              &handle);
    }

    if (FAILED(result)) {
        LogError("Can't share a texture", result);
        return nullptr;
    }

    return handle;
}

bool D3D11Interop::wait(void *fence, uint64_t value)
{
    if (!m_Fences->context || !fence) {
        return false;
    }

    if (!m_Fences->theirs || m_Fences->opened != fence) {
        m_Fences->theirs.Reset();

        HRESULT result = m_Fences->device->OpenSharedFence(fence, IID_PPV_ARGS(&m_Fences->theirs));

        if (FAILED(result)) {
            LogError("Can't open the fence of another device", result);
            return false;
        }

        m_Fences->opened = fence;
    }

    return SUCCEEDED(m_Fences->context->Wait(m_Fences->theirs.Get(), value));
}

void *D3D11Interop::fence()
{
    Fences *fences = m_Fences.get();

    if (fences->tried || !fences->context) {
        return fences->shared;
    }

    fences->tried = true;

    HRESULT result = fences->device->CreateFence(0, D3D11_FENCE_FLAG_SHARED, IID_PPV_ARGS(&fences->ours));

    if (SUCCEEDED(result)) {
        result = fences->ours->CreateSharedHandle(nullptr, GENERIC_ALL, nullptr, &fences->shared);
    }

    if (FAILED(result)) {
        LogError("Can't share a fence", result);
        fences->shared = nullptr;
    }

    return fences->shared;
}

uint64_t D3D11Interop::signal()
{
    Fences *fences = m_Fences.get();

    if (!this->fence() || FAILED(fences->context->Signal(fences->ours.Get(), fences->value + 1))) {
        return 0;
    }

    /* What waits in the context would never reach it */
    fences->context->Flush();

    return ++fences->value;
}

} // namespace Graphics
} // namespace Nidium
