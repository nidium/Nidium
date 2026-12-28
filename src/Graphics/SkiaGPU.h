/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_skiagpu_h__
#define graphics_skiagpu_h__

#include <stddef.h>

#include "include/core/SkImage.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkRefCnt.h"
#include "include/core/SkSurface.h"
#include "include/core/SkSurfaceProps.h"
#include "include/core/SkYUVAInfo.h"
#include "include/core/SkYUVAPixmaps.h"

/*
    What draws for Skia : Ganesh, or Graphite in a build with NIDIUM_GRAPHITE. Drawing on a canvas is
    the same with both. What isn't is here : making a surface, wrapping a texture, sending the commands
    to the GPU and reading pixels back.

    SkiaGPU is the context, one per process, and SkiaTexture a texture somebody else made.
*/
#ifdef NIDIUM_GRAPHITE
#include "include/gpu/graphite/BackendTexture.h"

namespace Nidium {
namespace Graphics {
class GraphiteContext;
}
}
using SkiaGPU     = Nidium::Graphics::GraphiteContext;
using SkiaTexture = skgpu::graphite::BackendTexture;
#else
class GrBackendTexture;
class GrDirectContext;

using SkiaGPU     = GrDirectContext;
using SkiaTexture = GrBackendTexture;
#endif

namespace Nidium {
namespace Graphics {

/*
    A surface with a texture of its own. |budgeted| : its memory counts in the budget of the caches.
    |bottomUp| : the first row of the texture is the bottom of the picture, as OpenGL has it. Graphite
    only has the other way.
*/
/*
    What a surface text is drawn in has to be made with : |flags| (SkSurfaceProps), and the contrast of the text,
    which is the one of the system on Windows.
*/
SkSurfaceProps TextSurfaceProps(uint32_t flags = 0);

/* |props| : TextSurfaceProps() when there are none. |mipmapped| : it's shown smaller, Skia makes the levels itself */
sk_sp<SkSurface> MakeGPUSurface(SkiaGPU *gpu,
                                const SkImageInfo &info,
                                bool budgeted,
                                bool bottomUp,
                                const SkSurfaceProps *props = nullptr,
                                bool mipmapped              = false);

/*
    What was drawn on |surface|, for a surface nothing draws on while the image is used : never a copy.
    (With Ganesh makeImageSnapshot() only copies when something is drawn afterwards, with Graphite it
    always does.)
*/
sk_sp<SkImage> ImageOfSurface(SkSurface *surface);

/*
    The same, of a surface that is drawn on afterwards : of |part| of it, or of all of it. With Graphite nothing calls
    makeImageSnapshot() on a surface that ImageOfSurface() is given too : Skia refuses that the two are mixed.
*/
sk_sp<SkImage> CopyOfSurface(SkSurface *surface, const SkIRect *part = nullptr);

/* The texture isn't copied, and has to live as long as the image */
sk_sp<SkImage> WrapGPUTexture(SkiaGPU *gpu, const SkiaTexture &texture, bool bottomUp, SkColorType colorType,
                              SkAlphaType alpha);

/* The planes of a video, in memory (uploaded), or in textures. |release| is called in every case */
sk_sp<SkImage> ImageFromYUVA(SkiaGPU *gpu, const SkYUVAPixmaps &pixmaps);
sk_sp<SkImage> ImageFromYUVA(SkiaGPU *gpu, const SkYUVAInfo &info, const SkiaTexture textures[],
                             void (*release)(void *), void *arg);

/* What was drawn goes to the GPU. Nothing is waited for */
void SubmitToGPU(SkiaGPU *gpu, SkSurface *surface);

/*
    The pixels that start at |x|, |y|, once the GPU is done with them. What is out of the picture is left
    as it is, and it's false when all of it is.
*/
bool ReadGPUPixels(SkiaGPU *gpu, SkSurface *surface, const SkImageInfo &info, void *pixels, size_t rowBytes,
                   int x, int y);
bool ReadGPUPixels(SkiaGPU *gpu, const SkImage *image, const SkImageInfo &info, void *pixels, size_t rowBytes,
                   int x, int y);

} // namespace Graphics
} // namespace Nidium

#endif
