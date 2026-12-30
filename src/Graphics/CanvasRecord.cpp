/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/SkiaContext.h"

#include <unordered_map>

#include "include/core/SkCanvas.h"
#include "include/core/SkImage.h"
#include "include/core/SkPicture.h"
#include "include/core/SkSurface.h"

namespace Nidium {
namespace Graphics {

/*
    A record is kept drawn in a texture when what it draws costs this much
    (see willDraw() : a path or a shadow is enough) and when it was composed
    this number of frames without any change.
*/
#define NIDIUM_RECORD_CACHE_COST 8
#define NIDIUM_RECORD_CACHE_FRAMES 3
/*
    Its texture is given back when it wasn't composed for this number of
    frames : a long list that scrolls keeps the textures of the rows in
    sight, as the surfaces (CanvasSurface::canBeClaimed()).
*/
#define NIDIUM_RECORD_CACHE_KEEP_FRAMES 3

/*
    The records drawn in a texture, by picture : a record is copied (a box
    takes the one of its context), the texture goes with its picture. Never
    destroyed : the process ends without running destructors, Skia first.
*/
struct RecordImage
{
    sk_sp<SkImage> image;
    /* The last frame it was composed, see CanvasRecord::Sweep() */
    uint64_t used;
};

static std::unordered_map<uint32_t, RecordImage> &RecordImages()
{
    static auto *images = new std::unordered_map<uint32_t, RecordImage>();

    return *images;
}

static uint64_t g_RecordFrame = 0;
/* The textures that this frame used, and whether a record is counting the frames before it has one (Waits()) */
static size_t g_UsedImages = 0;
/* The memory all of them have */
static size_t g_ImageBytes = 0;
static bool g_Counting     = false;
/* The pixels a texture can have : two windows, as what moves as a whole (Context::canKeep()) */
static float g_MostRecordPixels = 0;
/* What every GPU can do, a side */
static constexpr float kMostRecordSide = 8192;

static size_t BytesOf(const RecordImage &one)
{
    return one.image ? one.image->imageInfo().computeMinByteSize() : 0;
}

/* Back to Skia, for the next texture of that size */
static auto Forget(std::unordered_map<uint32_t, RecordImage>::iterator one)
{
    g_UsedImages -= one->second.used == g_RecordFrame ? 1 : 0;
    g_ImageBytes -= BytesOf(one->second);

    return RecordImages().erase(one);
}

sk_sp<SkImage> CanvasRecord::image() const
{
    if (!picture) {
        return nullptr;
    }

    auto found = RecordImages().find(picture->uniqueID());

    if (found == RecordImages().end()) {
        return nullptr;
    }

    if (found->second.used != g_RecordFrame) {
        found->second.used = g_RecordFrame;
        g_UsedImages++;
    }

    return found->second.image;
}

void CanvasRecord::changed(const SkPicture *before)
{
    if (before && before != picture.get()) {
        auto found = RecordImages().find(before->uniqueID());

        if (found != RecordImages().end()) {
            Forget(found);
        }
    }

    frames = 0;
}

void CanvasRecord::Sweep(int width, int height)
{
    auto &images = RecordImages();

    g_RecordFrame++;
    g_UsedImages       = 0;
    g_Counting         = false;
    g_MostRecordPixels = 2.f * width * height;

    for (auto it = images.begin(); it != images.end();) {
        if (it->second.used + NIDIUM_RECORD_CACHE_KEEP_FRAMES < g_RecordFrame) {
            it = Forget(it);
        } else {
            ++it;
        }
    }
}

bool CanvasRecord::Waits()
{
    return g_Counting || g_UsedImages < RecordImages().size();
}

bool CanvasRecord::isCostly(bool translucent) const
{
    /* Translucent, it's drawn in a layer at each frame unless it's one shape */
    return cost >= NIDIUM_RECORD_CACHE_COST
           || (translucent && this->needsLayer());
}

sk_sp<SkImage> CanvasRecord::cache(bool translucent)
{
    if (!picture) {
        return nullptr;
    }

    const bool worth = this->isCostly(translucent);

    /* (nearly none is, and looking for an image costs more than that) */
    if (sk_sp<SkImage> kept = worth ? this->image() : nullptr) {
        return kept;
    }

    /* Still for a few frames (and it stays so when its texture was given back) */
    if (frames < NIDIUM_RECORD_CACHE_FRAMES) {
        frames++;
        g_Counting = g_Counting || worth;

        return nullptr;
    }

    if (!worth) {
        return nullptr;
    }

    SkiaGPU *gr = SkiaContext::GetGrContext();
    /* The size of the surface the canvas would have */
    const SkRect bounds = picture->cullRect();

    /* Most of a very large one is out of the window : drawing it costs what shows of it */
    if (!gr || bounds.width() * bounds.height() > g_MostRecordPixels || bounds.width() > kMostRecordSide
        || bounds.height() > kMostRecordSide) {
        return nullptr;
    }

    const SkImageInfo info = SkImageInfo::MakeN32Premul(
        static_cast<int>(bounds.width()), static_cast<int>(bounds.height()));

    /* The ones that show are held, so Skia can't drop them : over the budget, the others are drawn from their record */
    if (g_ImageBytes + info.computeMinByteSize()
        > SkiaContext::GetCacheBudget()) {
        return nullptr;
    }

    /* The image keeps the texture, which goes back to Skia with it */
    sk_sp<SkSurface> surface = MakeGPUSurface(gr, info, true, false);

    if (!surface) {
        return nullptr;
    }

    surface->getCanvas()->clear(0x00000000);
    surface->getCanvas()->drawPicture(picture);

    sk_sp<SkImage> image = ImageOfSurface(surface.get());

    const RecordImage made{ image, g_RecordFrame };

    RecordImages()[picture->uniqueID()] = made;
    g_UsedImages++;
    g_ImageBytes += BytesOf(made);

    return image;
}

void CanvasRecord::ForgetImages()
{
    RecordImages().clear();
    g_UsedImages = 0;
    g_ImageBytes = 0;
}

size_t CanvasRecord::ImageBytes()
{
    return g_ImageBytes;
}

} // namespace Graphics
} // namespace Nidium
