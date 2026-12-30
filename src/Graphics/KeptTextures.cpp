/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/KeptTextures.h"
#include "Graphics/Hash.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "include/core/SkCanvas.h"
#include "include/core/SkPicture.h"
#include "include/core/SkSurface.h"

#include "Core/Utils.h"
#include "Graphics/BackgroundEffect.h"
#include "Graphics/BoxContext.h"
#include "Graphics/CanvasHandler.h"
#include "Graphics/SkiaContext.h"
#include "Graphics/SkiaGPU.h"

using Nidium::Core::Utils;

namespace Nidium {
namespace Graphics {

static constexpr uint64_t kMillisecond = 1000000;
/* It doesn't move anymore, nor is scaled, after this */
static constexpr uint64_t kSettled = 100 * kMillisecond;
/* Frames in a row that change it : it's drawn as usual until it's the same for a while */
static constexpr int kOften                 = 4;
static constexpr uint64_t kOftenAgo         = 300 * kMillisecond;
static constexpr uint64_t kSameChangeWithin = 10;
/* What has less canvases is as fast to draw as its texture */
static constexpr int kLeastCost = 8;
/* What filters what is under it counts for this number of canvases, and the ones a frame draws without a texture */
static constexpr int kEffectCost = 200, kDirectCost = 600, kSettleCost = 1500;
/* A texture that is less sharp than this shows, when there is something better to do */
static constexpr float kBlurred = 0.7f;
/* The pixels of a small texture */
static constexpr float kSmallPixels = 24 * 1024;
/* What every GPU can do, a side */
static constexpr float kMostSide = 8192;
/* The time and the windows of pixels a frame gives to the textures */
static constexpr uint64_t kMakeTime = 3 * kMillisecond;
/*
    Just after a move the next one may be about to come : the GPU takes two or three times
    as long as what is counted here, and the frame waits for it to be shown
*/
static constexpr uint64_t kMakeTimeMoved = kMillisecond,
                          kMovedLately   = 500 * kMillisecond;
static constexpr float kMakeWindows = 1.5f;
/* All of them : a few windows, within these */
static constexpr size_t kBudgetWindows = 8, kLeastBudget = 64 << 20,
                        kMostBudget = 256 << 20;

int KeptTextures::s_Count      = 0;
uint64_t KeptTextures::s_Frame = 1;

static bool Same(float a, float b)
{
    return std::fabs(a - b) <= 1e-4f * std::fabs(b);
}

KeptTextures::~KeptTextures()
{
    s_Count -= static_cast<int>(m_Kept.size());
}

bool KeptTextures::OnPixels(SkMatrix *pixels, const SkRect &box)
{
    if (!pixels->isScaleTranslate() || !(box.width() > 0)
        || !(box.height() > 0)) {
        return false;
    }

    /* The scale and the translation that put |from| and |to| on pixels */
    auto put = [](float from, float to, float *scale, float *by) {
        const float start = *scale * from + *by, end = *scale * to + *by;
        /* (what is in the middle always goes the same way) */
        const float first = floorf(start + 0.501f);
        float last        = floorf(end + 0.501f);

        if (!std::isfinite(start) || !std::isfinite(end) || *scale == 0) {
            return false;
        }

        if (last == first) {
            last += *scale > 0 ? 1 : -1;
        }

        if (std::fabs(first - start) < 1e-3f && std::fabs(last - end) < 1e-3f) {
            return false;
        }

        *scale = (last - first) / (to - from);
        *by    = first - *scale * from;

        return true;
    };

    float scaleX = pixels->getScaleX(), scaleY = pixels->getScaleY(),
          left = pixels->getTranslateX(), top = pixels->getTranslateY();
    const bool across = put(box.left(), box.right(), &scaleX, &left),
               down   = put(box.top(), box.bottom(), &scaleY, &top);

    if (!across && !down) {
        return false;
    }

    pixels->setScaleTranslate(scaleX, scaleY, left, top);

    return true;
}

void KeptTextures::add(CanvasHandler *canvas)
{
    m_Kept.push_back(std::make_unique<Kept>(canvas));
    canvas->m_Kept = m_Kept.back().get();
    s_Count++;
}

void KeptTextures::remove(CanvasHandler *canvas)
{
    Kept *kept = canvas->m_Kept;

    if (!kept) {
        return;
    }

    canvas->m_Kept = nullptr;
    this->drop(&kept->sharp);
    this->drop(&kept->small);
    std::erase(m_Shown, kept);
    std::erase_if(m_Kept,
                  [kept](const auto &one) { return one.get() == kept; });
    s_Count--;
}

void KeptTextures::forget()
{
    for (const auto &kept : m_Kept) {
        this->drop(&kept->sharp);
        this->drop(&kept->small);
        kept->touched = true;
    }
}

void KeptTextures::drop(KeptTexture *texture)
{
    m_Bytes -= texture->bytes;
    *texture = KeptTexture();
}

// {{{ What is in it
void KeptTextures::TouchKept(Kept *kept)
{
    kept->touched = true;

    if (kept->touchedFrame != s_Frame) {
        const uint64_t now = Utils::GetTick();

        kept->changes      = s_Frame - kept->touchedFrame <= kSameChangeWithin
                                     && now < kept->touchedAt + kOftenAgo
                                 ? kept->changes + 1
                                 : 1;
        kept->touchedFrame = s_Frame;
        kept->touchedAt    = now;
    }
}

void KeptTextures::Touch(CanvasHandler *canvas)
{
    for (; canvas; canvas = canvas->m_Parent) {
        if (canvas->m_Kept) {
            TouchKept(canvas->m_Kept);
        }
    }
}

bool KeptTextures::changesOften(const Kept *kept) const
{
    return kept->changes > kOften && m_Now < kept->touchedAt + kOftenAgo;
}

struct KeptTextures::Look
{
    uint64_t frame     = 0;
    int cost           = 0;
    bool foreign       = false;
    uint64_t signature = 1;
    bool saysDrag      = false;
    /* Drawn by OpenGL in the window, or not painted yet by the application */
    bool cannot = false;
    /* What is under it, in it, is read */
    bool reads = false;
};

void KeptTextures::LookIn(CanvasHandler *canvas, Look *look, bool itself)
{
    if (!(itself ? canvas->hasInk() : canvas->isDrawn())) {
        return;
    }

    /* Placed in the window, or a size drawTo() doesn't follow */
    if (!itself && canvas->m_CoordPosition == CanvasHandler::COORD_ABSOLUTE) {
        look->cannot = true;
        return;
    }

    if (canvas->m_Zoom != 1.0) {
        look->cannot = true;
        return;
    }

    if (const BackgroundEffect *effect = canvas->getBackgroundEffect()) {
        look->cost += kEffectCost;

        if (effect->readsBackdrop()) {
            /* The window, for the one that is kept */
            look->reads  = true;
            look->cannot = look->cannot || itself;
        }

        if (canvas->m_BackgroundEffect) {
            /* The application changes its uniforms */
            look->foreign   = true;
            look->signature = Mix(look->signature, effect->version());
        }
    }

    if (CanvasContext *context = canvas->m_Context) {
        look->cost++;

        if (!canvas->m_Box) {
            CanvasContext::Composed info;
            bool flat;
            uint64_t content = 0;

            look->foreign = true;
            context->markFrame(look->frame);

            if (canvas->m_NeedPaint) {
                /* The walk paints it */
                look->cannot = true;
                return;
            }

            if (sk_sp<SkPicture> picture
                = context->composePicture(1, &flat, true)) {
                content = picture->uniqueID();
            } else if (context->composeImage(&info)) {
                content = info.content;
            } else {
                content = info.empty ? 1 : 0;
            }

            look->cannot    = look->cannot || content == 0;
            look->signature = Mix(
                Mix(look->signature, reinterpret_cast<uintptr_t>(context)),
                content);
        }
    }

    look->saysDrag
        = look->saysDrag
          || (!itself
              && canvas->m_WindowDrag != CanvasHandler::kWindowDrag_Inherit);

    for (CanvasHandler *child = canvas->m_Children; child;
         child                = child->m_Next) {
        LookIn(child, look, false);
    }
}

void KeptTextures::look(Kept *kept)
{
    CanvasHandler *canvas = kept->canvas;
    Look look;

    look.frame = m_Current;
    LookIn(canvas, &look, true);

    const BoxStyle *style = canvas->boxStyle();

    kept->cost      = look.cost;
    kept->foreign   = look.foreign;
    kept->signature = look.signature;
    kept->layout    = LayoutOf(canvas);
    /* (what goes out of it can be dragged too) */
    kept->saysDrag = look.saysDrag || canvas->m_Overflow;
    /* What reads what is under it finds nothing else than the canvas itself, when that one is opaque */
    kept->refused  = look.cannot
                     || (look.reads
                         && (!style || (style->background >> 24) != 0xff
                             || canvas->m_Overflow));
    kept->tooSmall = !kept->refused && look.cost < kLeastCost;
    kept->refused  = kept->refused || kept->tooSmall;
}

/* Where the layout puts all it has, from its corner : where it is itself isn't in its textures */
uint64_t KeptTextures::LayoutOf(const CanvasHandler *canvas,
                                uint64_t hash,
                                bool itself)
{
    const float edges[] = { itself ? 0 : YGNodeLayoutGetLeft(canvas->m_YogaRef),
                            itself ? 0 : YGNodeLayoutGetTop(canvas->m_YogaRef),
                            YGNodeLayoutGetWidth(canvas->m_YogaRef),
                            YGNodeLayoutGetHeight(canvas->m_YogaRef) };
    uint64_t halves[2];

    static_assert(sizeof(edges) == sizeof(halves));
    memcpy(halves, edges, sizeof(edges));
    hash = Mix(Mix(hash, halves[0]), halves[1]);

    for (const CanvasHandler *child = canvas->m_Children; child;
         child                      = child->m_Next) {
        hash = LayoutOf(child, hash, false);
    }

    return hash;
}

bool KeptTextures::CheckLayout(Kept *kept)
{
    if (kept->touched || !YGNodeGetHasNewLayout(kept->canvas->m_YogaRef)) {
        return true;
    }

    /* Yoga says it for what is next to something that changed too, that has the layout it had */
    if (LayoutOf(kept->canvas) == kept->layout) {
        return true;
    }

    TouchKept(kept);

    return false;
}

/* Its textures show what it is now */
bool KeptTextures::fresh(Kept *kept)
{
    if (!kept->touched && CheckLayout(kept)) {
        YGNodeSetHasNewLayout(kept->canvas->m_YogaRef, false);
    }

    if (!kept->touched && kept->foreign) {
        const uint64_t before = kept->signature;

        this->look(kept);

        if (kept->signature != before) {
            TouchKept(kept);
        }
    }

    return !kept->touched;
}
// }}}

// {{{ The walk
void KeptTextures::startFrame(uint64_t walk, uint64_t frame, float ratio)
{
    s_Frame++;
    m_Frame   = walk;
    m_Current = frame;
    m_Now     = m_Kept.empty() ? 0 : Utils::GetTick();
    m_Ratio   = ratio;
    m_Settles = kSettleCost;
    m_Direct  = kDirectCost;
    m_Cost = m_Skipped = 0;
    m_Shown.clear();
}

const KeptTexture *KeptTextures::textureFor(Kept *kept,
                                            const SkMatrix &toWindow,
                                            float left,
                                            float top)
{
    /* NIDIUM_NO_KEPT_TEXTURE=1 draws them as the others (to compare) */
    static const bool never = getenv("NIDIUM_NO_KEPT_TEXTURE") != nullptr;
    const float scale = toWindow.hasPerspective() ? 0 : toWindow.getMaxScale();

    if (never || scale <= 0) {
        return nullptr;
    }

    const float wanted = scale * m_Ratio;
    const bool showed  = kept->seen != 0 && kept->seen + 1 >= m_Frame;
    /* One that comes in the window comes with the others that move, or is new */
    const bool moved = showed
                           ? kept->matrix != toWindow || kept->left != left
                                 || kept->top != top
                           : m_MovedFrame != 0 && m_MovedFrame + 1 >= m_Frame;

    if (!Same(kept->wanted, wanted)) {
        kept->wanted = wanted;

        if (showed) {
            m_ScaledAt = m_Now;
        }
    }

    if (moved || m_Resized) {
        kept->movedAt = m_Now;
        kept->moves   = true;
        m_MovedFrame  = m_Frame;
        m_MovedAt     = m_Now;
    }

    kept->seen   = m_Frame;
    kept->matrix = toWindow;
    kept->left   = left;
    kept->top    = top;
    m_Shown.push_back(kept);

    if (!kept->moves) {
        return nullptr;
    }

    if (m_Now >= kept->movedAt + kSettled) {
        /* As sharp as it can be again : a few at each frame, drawing hundreds of them is what takes long */
        if (m_Settles >= kept->cost || m_Settles == kSettleCost) {
            m_Settles -= std::min(m_Settles, std::max(kept->cost, 1));
            kept->moves = false;

            return nullptr;
        }
    }

    if (!this->fresh(kept) || kept->refused) {
        return nullptr;
    }

    const KeptTexture *best = nullptr;

    if (kept->small.image
        && (kept->small.scale >= wanted * 0.99f || !kept->sharp.image
            || kept->sharp.scale < kept->small.scale)) {
        best = &kept->small;
    } else if (kept->sharp.image) {
        best = &kept->sharp;
    }

    if (best && best->scale < wanted * kBlurred) {
        /* Too large for a texture, or what the frame has the time to draw */
        const float across = best->bounds.width() * wanted,
                    down   = best->bounds.height() * wanted;

        if (across * down > 2 * m_Window || across > kMostSide
            || down > kMostSide) {
            return nullptr;
        }

        if (m_Direct >= kept->cost) {
            m_Direct -= kept->cost;

            return nullptr;
        }
    }

    return best;
}
// }}}

// {{{ Making them
bool KeptTextures::makeRoom(size_t bytes, bool shown)
{
    while (m_Bytes + bytes > m_Budget) {
        /* The one that left the window first : what it shows at once is its small one */
        KeptTexture *oldest = nullptr;
        uint64_t seen       = m_Frame;

        for (int small = 0; small < (shown ? 2 : 1) && !oldest; small++) {
            for (const auto &kept : m_Kept) {
                KeptTexture *texture = small ? &kept->small : &kept->sharp;

                if (texture->image && kept->seen < seen) {
                    oldest = texture;
                    seen   = kept->seen;
                }
            }
        }

        if (!oldest) {
            return false;
        }

        this->drop(oldest);
    }

    return true;
}

/* What it has gets the size the layout gave, and what is in it is known. False when it has no texture */
bool KeptTextures::prepare(Kept *kept)
{
    CanvasHandler *canvas = kept->canvas;

    (void)this->fresh(kept);

    if (kept->touched) {
        this->drop(&kept->sharp);
        this->drop(&kept->small);

        if (this->changesOften(kept)) {
            if (kept->foreign) {
                /* Nothing else says that its canvases go on drawing */
                const uint64_t before = kept->signature;

                this->look(kept);

                if (kept->signature != before) {
                    TouchKept(kept);
                }
            }

            return false;
        }

        if (kept->seen != m_Frame) {
            /* The walk didn't go to it */
            canvas->takeLayout();
        }

        this->look(kept);
        kept->touched = false;
    }

    return !kept->refused;
}

bool KeptTextures::make(Kept *kept, KeptTexture *into, float scale)
{
    CanvasHandler *canvas = kept->canvas;
    SkRect ink;
    int budget = 4096;

    if (!canvas->m_Overflow) {
        const float around = canvas->reach();

        ink = SkRect::MakeWH(YGNodeLayoutGetWidth(canvas->m_YogaRef),
                             YGNodeLayoutGetHeight(canvas->m_YogaRef))
                  .makeOutset(around, around);
    } else if (!canvas->inkOf(&ink, &budget)) {
        kept->refused  = true;
        kept->tooSmall = false;
        return false;
    }

    if (!(ink.width() > 0) || !(ink.height() > 0)) {
        return false;
    }

    /* The sides of the canvas are on the pixels, as they will be in the window */
    SkMatrix toPixels = SkMatrix::Scale(scale, scale), toCanvas;

    OnPixels(&toPixels,
             SkRect::MakeWH(YGNodeLayoutGetWidth(canvas->m_YogaRef),
                            YGNodeLayoutGetHeight(canvas->m_YogaRef)));

    /* (without the pixel an error of rounding would add) */
    const SkIRect pixels
        = toPixels.mapRect(ink).makeInset(1e-3f, 1e-3f).roundOut();

    if (pixels.isEmpty() || !toPixels.invert(&toCanvas)) {
        return false;
    }

    if (pixels.width() > kMostSide || pixels.height() > kMostSide) {
        return false;
    }

    /* With its smaller levels, a third more */
    const size_t bytes = static_cast<size_t>(pixels.width()) * pixels.height()
                         * m_Info.bytesPerPixel() * 4 / 3;

    this->drop(into);

    if (!this->makeRoom(bytes, kept->seen == m_Frame)) {
        return false;
    }

    SkiaGPU *gpu             = SkiaContext::GetGrContext();
    sk_sp<SkSurface> surface = MakeGPUSurface(
        gpu,
        SkImageInfo::Make(pixels.size(), m_Info.colorType(),
                          kPremul_SkAlphaType, m_Info.refColorSpace()),
        false, false, nullptr, true);

    if (!surface) {
        return false;
    }

    SkCanvas *out = surface->getCanvas();

    out->clear(SK_ColorTRANSPARENT);
    out->translate(-pixels.left(), -pixels.top());
    out->concat(toPixels);

    if (into == &kept->small && kept->sharp.image
        && kept->sharp.scale > scale) {
        out->drawImageRect(
            kept->sharp.image, kept->sharp.bounds,
            SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear));
    } else {
        canvas->drawTo(out, surface.get(), scale, 1,
                       CanvasHandler::kDrawTo_Kept);
    }

    into->image = ImageOfSurface(surface.get());
    into->scale = scale;
    into->bounds = toCanvas.mapRect(SkRect::Make(pixels));
    into->bytes = bytes;
    m_Bytes += bytes;
    m_Made++;
    m_Last = std::move(surface);

    return true;
}

bool KeptTextures::finishFrame(const SkImageInfo &info)
{
    m_Resized = false;

    if (m_Kept.empty()) {
        return false;
    }

    m_Info   = info;
    m_Window = static_cast<float>(info.width()) * info.height();
    m_Budget = std::clamp(static_cast<size_t>(m_Window) * info.bytesPerPixel()
                              * kBudgetWindows,
                          kLeastBudget, kMostBudget);

    const uint64_t start = Utils::GetTick();
    float room           = kMakeWindows * m_Window;
    /* Something waits for another frame */
    bool more = false, moves = false, changes = false;
    int made = 0;
    const uint64_t time
        = m_Now < m_MovedAt + kMovedLately ? kMakeTimeMoved : kMakeTime;
    /* They would be of a scale that is gone at the next frame, for the ones that come in the window too */
    const bool settled = m_Now >= m_ScaledAt + kSettled;

    /* (while it moves, one can take what is left of the frame) */
    auto enough = [&]() {
        return made > 0
               && (m_MovedFrame == m_Frame || room <= 0
                   || Utils::GetTick() - start > time);
    };

    auto areaOf = [](const Kept *kept) {
        const float around = kept->canvas->reach() * 2;

        return (YGNodeLayoutGetWidth(kept->canvas->m_YogaRef) + around)
               * (YGNodeLayoutGetHeight(kept->canvas->m_YogaRef) + around);
    };

    auto makeOne = [&](Kept *kept, KeptTexture *into, float scale) {
        if (!this->make(kept, into, scale)) {
            /* It can't have one : nothing to wait for */
            return false;
        }

        room -= areaOf(kept) * scale * scale;
        made++;

        return true;
    };

    auto smallScale = [&](const Kept *kept) {
        return std::min(sqrtf(kSmallPixels / std::max(areaOf(kept), 1.f)),
                        2 * m_Ratio);
    };

    for (Kept *kept : m_Shown) {
        moves = moves || kept->moves;

        if (enough()) {
            more = true;
            break;
        }

        if (!this->prepare(kept)) {
            /* Its texture is for when it stops */
            changes = changes || (kept->touched && this->changesOften(kept));
            continue;
        }

        const float area = areaOf(kept), small = smallScale(kept);

        if (small < kept->wanted * 0.99f
            && !Same(kept->sharp.scale, kept->wanted)) {
            const bool fits
                = area * kept->wanted * kept->wanted <= 2 * m_Window;

            if (fits && settled) {
                (void)makeOne(kept, &kept->sharp, kept->wanted);
            } else if (fits) {
                more = true;
            } else if (settled) {
                /* It's drawn as it is */
                this->drop(&kept->sharp);
            }
        }

        if (!kept->small.image) {
            (void)makeOne(kept, &kept->small, small);
        }
    }

    if (!moves && !more) {
        /* The ones that are out of the window, from the closest : what a fast move shows first */
        std::vector<std::pair<float, Kept *>> away;
        size_t held = 0;

        for (const auto &one : m_Kept) {
            Kept *kept = one.get();
            float distance;

            held += kept->small.bytes;

            if (kept->seen != m_Frame && (!kept->small.image || kept->touched)
                && !(kept->refused && !kept->touched)
                && !this->changesOften(kept)
                && kept->canvas->distanceToWindow(&distance)) {
                away.push_back({ distance, kept });
            }
        }

        std::sort(away.begin(), away.end());

        for (const auto &[distance, kept] : away) {
            if (held >= m_Budget / 2) {
                break;
            }

            if (enough()) {
                more = true;
                break;
            }

            if (this->prepare(kept) && !kept->small.image
                && makeOne(kept, &kept->small, smallScale(kept))) {
                held += kept->small.bytes;
            }
        }
    }

    if (m_Last) {
        /* Not with the next frame, that may be in a hurry */
        SubmitToGPU(SkiaContext::GetGrContext(), m_Last.get());
        m_Last.reset();
    }

    return more || moves || changes;
}
// }}}

} // namespace Graphics
} // namespace Nidium
