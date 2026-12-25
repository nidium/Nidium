/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_d3d11context_h__
#define graphics_d3d11context_h__

#include <stdint.h>

#include <memory>

#include "Graphics/WindowRenderer.h"

struct ID3D11Device;
struct ID3D11Texture2D;

namespace Nidium {
namespace Graphics {

/*
    The WindowRenderer of Windows : a Direct3D 11 device, that Graphite draws with through Dawn and that ANGLE
    has too, and the swap chain of the window.

    Skia draws in one texture, which always has the whole window : only what changed is drawn in it. What
    changed is then copied to the next image of the swap chain, which the compositor of Windows shows as it is
    (flip model). Dawn never sees the images of the swap chain : they can be resized while it has commands
    that wait, and what the window shows can be read back.

    The device has one queue of commands : what Skia, ANGLE and the copy do is executed in the order of the
    calls, there is nothing to wait for.
*/
class D3D11Context : public WindowRenderer
{
public:
    /* |window| : a HWND */
    static D3D11Context *Create(void *window);
    ~D3D11Context() override;

    /* See WindowRenderer */
    sk_sp<SkiaGPU> createGrContext(const GrContextOptions &options) override;
    sk_sp<SkSurface> nextSurface(SkiaGPU *gr, SkRegion *dirty = nullptr) override;
    void addDamage(const SkRegion &damage) override;
    void damageAll() override;
    void present(SkiaGPU *gr) override;
    bool presentPending() const override;
    bool readPixels(SkiaGPU *gr, uint8_t *pixels, int width, int height) override;

    bool isLost() override;
    bool recover() override;

    /* The device of the process, made the first time ; another one once it was lost. Null when there is none */
    static ID3D11Device *Device();
    /* Signaled when the device is lost (a HANDLE), another one with each device */
    static void *LostEvent();

    /*
        |texture|, of Device(), as one of Skia : the same memory, nothing is copied. To give to
        ReleaseTexture() once an image was made of it.
    */
    static bool WrapTexture(SkiaGPU *gpu, ID3D11Texture2D *texture, SkiaTexture *out);
    static void ReleaseTexture(const SkiaTexture &texture);

    /*
        A picture the GPU decoded (NV12, or P010 : 10 bits), the |slice| of |decoded|, as the two textures of
        its planes. The textures of a decoder can't be drawn : it's copied, by the GPU, to one of ours, that
        is used again once |*frame| was given to ReleaseVideoFrame(). |width| and |height| : what is visible.
    */
    static bool WrapVideoFrame(SkiaGPU *gpu, ID3D11Texture2D *decoded, int slice, int width, int height,
                               SkiaTexture planes[2], void **frame);
    static void ReleaseVideoFrame(void *frame);
    /*
        The device, to release, that several threads can use from now on. From any thread, null before the
        window has made it
    */
    static ID3D11Device *DeviceForDecoding();

    /*
        A surface of Skia whose texture is known, for who isn't Skia (ANGLE). |texture|, an ID3D11Texture2D,
        lives as long as the surface.
    */
    static sk_sp<SkSurface> MakeSharedSurface(SkiaGPU *gpu, int width, int height, void **texture);

    /*
        What Skia drew goes to the device : what is done after sees it. Never something to wait for
        (0, and no event), as it is with Metal
    */
    static uint64_t SignalWhenDrawn(SkiaGPU *gpu, SkSurface *surface);
    static void *Event()
    {
        return nullptr;
    }

private:
    struct Window;

    D3D11Context();

    bool createSwapChain(int width, int height);

    /* What is of Direct3D and DXGI */
    std::unique_ptr<Window> m_Window;
    sk_sp<SkSurface> m_Surface;
    /* What changed since the last surface was given. Nothing of it is right if m_Stale */
    SkRegion m_Dirty;
    bool m_Stale     = true;
    bool m_Presented = true;
    /* The last surface couldn't be shown yet */
    bool m_Pending = false;
    /* Utils::GetTick() : when the device was lost, and when another one was asked last */
    uint64_t m_LostSince = 0, m_LastTry = 0;
};

} // namespace Graphics
} // namespace Nidium

#endif
