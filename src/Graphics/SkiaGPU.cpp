/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/SkiaGPU.h"

/* The implementation of Ganesh. The one of Graphite is in GraphiteContext.cpp */
#include "include/core/SkColorSpace.h"
#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/GrYUVABackendTextures.h"
#include "include/gpu/ganesh/SkImageGanesh.h"
#include "include/gpu/ganesh/SkSurfaceGanesh.h"

namespace Nidium {
namespace Graphics {

sk_sp<SkSurface> MakeGPUSurface(SkiaGPU *gpu,
                                const SkImageInfo &info,
                                bool budgeted,
                                bool bottomUp,
                                const SkSurfaceProps *props,
                                bool mipmapped)
{
    return SkSurfaces::RenderTarget(
        gpu, budgeted ? skgpu::Budgeted::kYes : skgpu::Budgeted::kNo, info, 0,
        bottomUp ? kBottomLeft_GrSurfaceOrigin : kTopLeft_GrSurfaceOrigin,
        props, mipmapped);
}

sk_sp<SkImage> ImageOfSurface(SkSurface *surface)
{
    return surface->makeImageSnapshot();
}

sk_sp<SkImage> CopyOfSurface(SkSurface *surface, const SkIRect *part)
{
    return part ? surface->makeImageSnapshot(*part) : surface->makeImageSnapshot();
}

sk_sp<SkImage> WrapGPUTexture(SkiaGPU *gpu, const SkiaTexture &texture, bool bottomUp, SkColorType colorType,
                              SkAlphaType alpha)
{
    return SkImages::BorrowTextureFrom(gpu, texture, bottomUp ? kBottomLeft_GrSurfaceOrigin : kTopLeft_GrSurfaceOrigin,
                                       colorType, alpha, nullptr);
}

sk_sp<SkImage> ImageFromYUVA(SkiaGPU *gpu, const SkYUVAPixmaps &pixmaps)
{
    return SkImages::TextureFromYUVAPixmaps(gpu, pixmaps);
}

sk_sp<SkImage> ImageFromYUVA(SkiaGPU *gpu, const SkYUVAInfo &info, const SkiaTexture textures[],
                             void (*release)(void *), void *arg)
{
    return SkImages::TextureFromYUVATextures(gpu, GrYUVABackendTextures(info, textures, kTopLeft_GrSurfaceOrigin),
                                             nullptr, release, arg);
}

void SubmitToGPU(SkiaGPU *, SkSurface *surface)
{
    if (surface) {
        skgpu::ganesh::FlushAndSubmit(surface);
    }
}

bool ReadGPUPixels(SkiaGPU *, SkSurface *surface, const SkImageInfo &info, void *pixels, size_t rowBytes, int x, int y)
{
    return surface->readPixels(info, pixels, rowBytes, x, y);
}

bool ReadGPUPixels(SkiaGPU *gpu, const SkImage *image, const SkImageInfo &info, void *pixels, size_t rowBytes, int x,
                   int y)
{
    return image->readPixels(gpu, info, pixels, rowBytes, x, y);
}

} // namespace Graphics
} // namespace Nidium
