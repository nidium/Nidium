/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    A frame of the window : the layout, the walk of the canvases, what each one shows, what changed since the last frame, and
    that part of the window drawn again. Context::frame(), at the end, has the steps in their order.
*/
#include "Frontend/Context.h"
#include "Binding/NativeProfile.h"
#ifdef NIDIUM_METAL
#include "Graphics/MetalContext.h"
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <optional>
#include <unordered_set>

#include "Binding/JSCanvas2DContext.h"
#include "Binding/JSWindow.h"
#include "Graphics/BoxContext.h"
#include "Graphics/CanvasHandler.h"
#include "Graphics/DisplayTree.h"
#include "Graphics/GLHeader.h"
#include "Graphics/Hash.h"
#include "Graphics/KeptTextures.h"
#include "Graphics/NodeMemory.h"
#include "Graphics/SkiaContext.h"
#include "Interface/SystemInterface.h"
#include "Interface/UIInterface.h"
#include "include/core/SkPicture.h"
#include "include/core/SkRRect.h"
#include "include/core/SkRegion.h"
#include "include/core/SkSurface.h"
#include "include/utils/SkPaintFilterCanvas.h"
#ifdef NIDIUM_WINDOW_RENDERER
#include "Graphics/WindowRenderer.h"
#endif

#ifdef __APPLE__
#include <mach/mach.h>
#endif

using Nidium::Core::Utils;

using namespace Nidium::Graphics;
using namespace Nidium::Binding;

namespace {

/*
    Draws on another canvas with paints that are more transparent : how a
    record that draws one shape gets the opacity of its canvas without
    being drawn in a layer first.
*/
class OpacityCanvas : public SkPaintFilterCanvas
{
public:
    explicit OpacityCanvas(SkCanvas *canvas) : SkPaintFilterCanvas(canvas)
    {
    }

    float m_Opacity = 1;

protected:
    bool onFilter(SkPaint &paint) const override
    {
        paint.setAlphaf(paint.getAlphaf() * m_Opacity);

        return true;
    }

    void onDrawPicture(const SkPicture *picture, const SkMatrix *matrix, const SkPaint *paint) override
    {
        if (!matrix && !paint) {
            /* A record inside the record (what was drawn before it was read) : not as a layer either */
            picture->playback(this);
        } else {
            SkPaintFilterCanvas::onDrawPicture(picture, matrix, paint);
        }
    }
};

using Nidium::Graphics::Mix;
using Nidium::Graphics::MixFloat;

/* From the pixels of what |matrix| starts from to the ones of where it goes : its lengths are in points */
SkMatrix InPixels(const SkMatrix &matrix, float ratio)
{
    SkMatrix pixels = matrix;

    pixels.setTranslateX(matrix.getTranslateX() * ratio);
    pixels.setTranslateY(matrix.getTranslateY() * ratio);

    return pixels;
}

/* As SkIRect::Intersects(), which is a call : asked for each canvas and each part of the window that is drawn */
inline bool Meet(const SkIRect &a, const SkIRect &b)
{
    return std::max(a.fLeft, b.fLeft) < std::min(a.fRight, b.fRight)
           && std::max(a.fTop, b.fTop) < std::min(a.fBottom, b.fBottom);
}

/* Does what is around |scope| cut something of |area|, which is in it (in pixels) */
bool ClippedAround(const Nidium::Graphics::TransformScope *scope, SkRect area, float ratio)
{
    if (scope && scope->straight) {
        return !scope->seen.contains(area);
    }

    for (; scope; scope = scope->outer) {
        area = InPixels(scope->own, ratio).mapRect(area);

        if (scope->clips
            && !SkRect::MakeLTRB(scope->clip.m_fLeft * ratio, scope->clip.m_fTop * ratio, scope->clip.m_fRight * ratio,
                                 scope->clip.m_fBottom * ratio).contains(area)) {
            return true;
        }
    }

    return false;
}

/* What clips a canvas in what moves as a whole, in pixels */
SkRect InsideClip(const Nidium::Graphics::Rect &inside, float ratio)
{
    return SkRect::MakeLTRB(inside.m_fLeft * ratio, inside.m_fTop * ratio, inside.m_fRight * ratio, inside.m_fBottom * ratio);
}

/* |area| of |scope|, in the pixels of what moves as a whole. False when nothing of it shows there */
bool InnerArea(const Nidium::Graphics::TransformScope *scope, float ratio, SkRect *area)
{
    for (; scope && scope->whole; scope = scope->outer) {
        *area = InPixels(scope->own, ratio).mapRect(*area);

        if (scope->clippedInside && !area->intersect(InsideClip(scope->inside, ratio))) {
            return false;
        }
    }

    return true;
}

/* As EnterScope(), on a |canvas| in the pixels of what moves as a whole : the transforms that are in it */
void EnterInner(SkCanvas *canvas, const Nidium::Graphics::TransformScope *scope, float ratio)
{
    if (!scope || !scope->whole) {
        return;
    }

    EnterInner(canvas, scope->outer, ratio);

    if (scope->clippedInside) {
        canvas->clipRect(InsideClip(scope->inside, ratio), true);
    }

    canvas->concat(InPixels(scope->own, ratio));
}

/* What follows is drawn in |scope|, on a |canvas| in the pixels of the window. |clips| : by what is around it */
void EnterScope(SkCanvas *canvas, const Nidium::Graphics::TransformScope *scope, float ratio, bool clips)
{
    if (!scope) {
        return;
    }

    const SkM44 window = canvas->getLocalToDevice();

    EnterScope(canvas, scope->outer, ratio, clips);

    if (clips && scope->clips) {
        const SkRect clip = SkRect::MakeLTRB(scope->clip.m_fLeft * ratio, scope->clip.m_fTop * ratio,
                                             scope->clip.m_fRight * ratio, scope->clip.m_fBottom * ratio);

        if (scope->outer) {
            canvas->clipRect(clip, true);
        } else {
            /* Whole pixels, as a scissor */
            canvas->clipRect(SkRect::Make(clip.round()));
        }
    }

    if (scope->onPixels) {
        /* Not what is around it, and back : it would be next to the pixels */
        canvas->setMatrix(window * SkM44(InPixels(scope->toWindow, ratio)));
    } else {
        canvas->concat(InPixels(scope->own, ratio));
    }
}

} // namespace

namespace Nidium {
namespace Frontend {

/*
    How many times the same picture is drawn before the frames are skipped.
    With OpenGL the window has two buffers that are swapped : both must have
    the picture (the back one is also what readScreenPixel() reads).
*/
#ifdef NIDIUM_WINDOW_RENDERER
#define NIDIUM_FRAMES_TO_FILL_WINDOW 1
#else
#define NIDIUM_FRAMES_TO_FILL_WINDOW 2
#endif

/*
    What each canvas displays, asked before anything is drawn on the
    window : a record (a canvas without surface), an image (its texture,
    not a copy), or nothing for the ones with their own OpenGL program
    (a shader, WebGL), which are drawn directly.
*/
struct Context::Composed
{
    sk_sp<SkPicture> picture;
    sk_sp<SkImage> image;
    /* An image : the part of it that is drawn, and where (pixels of the window) */
    SkRect src = SkRect::MakeEmpty(), dst = SkRect::MakeEmpty();
    /* Its clip, if it has one */
    SkRect clip = SkRect::MakeEmpty();
    /* In a transform : what of its clip, and of the ones around, cuts something of it. A turned clip costs a lot */
    bool clipped = false, clippedAround = false;
    /* A record whose drawing is all in its canvas : not clipped to it either */
    bool inside = false;
    /* The rounded box it fills, that cuts its corners. Empty for most */
    SkRRect rounded;
    /* The pixels of the window it can change */
    SkIRect bounds = SkIRect::MakeEmpty();
    /* Nothing of it is in its clip */
    bool hidden = false;
    /* An image that has more pixels than what it's drawn on, and the levels for that */
    bool smaller = false;
    /* A record that draws nothing over itself */
    bool flat = false;
    /* A context that has nothing to show yet */
    bool empty = false;
    /* What is drawn behind it and around its box (pixels of the window), which can be out of its clip */
    const BackgroundEffect *effect = nullptr;
    SkRect box                     = SkRect::MakeEmpty();
    /* The pixels a point of its canvas has, for the effect */
    SkVector ofPoint = { 1, 1 };
    /* The pixels under it that the effect reads, empty when it reads none, and what they are made of (0 : unknown) */
    SkIRect backdrop = SkIRect::MakeEmpty();
    uint64_t under   = 0;
};

/*
    A part of the list of a frame : a canvas and all it has, found by a walk (CanvasHandler::InSection). The next frames have it as one
    item, already resolved, as long as nothing in it changed. It can have others in it.

    What a frame has to look at in the whole list isn't in one : the effects, that read what is under them, the canvases that
    are kept (KeptTextures) or that move as a whole, and the translucent ones that have others.
*/
struct FrameSection
{
    Graphics::CanvasHandler *canvas = nullptr;
    std::vector<ComposeContext> canvases;
    std::vector<Context::Composed> composed;
    std::vector<Context::Composition> composition;
    /* The sections that are items of it */
    Context::Sections sections;
    /* The canvases of the list, with the ones of the sections that are in it */
    size_t count   = 0;
    SkIRect bounds = SkIRect::MakeEmpty();
    /* What its canvases are drawn in */
    std::vector<std::shared_ptr<const Graphics::TransformScope>> scopes;
    /* {{{ What is asked at each frame : what its canvases display, and the sections in it where there is something to ask */
    std::vector<Context::AtRest::Asked> asked;
    std::vector<FrameSection *> askers;
    uint64_t askedAt             = 0;
    Context::SectionState answer = Context::kSection_Taken;
    /* }}} */
    /* The places it told (CanvasHandler::tellWindow()), and one that drags the window */
    SkRect told = SkRect::MakeEmpty();
    bool drags  = false;
    /* Resolved, and whether that has to be done again : a canvas can't tell what it shows, or will be known better */
    bool resolved = false, unknown = false, unsettled = false;
    /* {{{ While it's made */
    FrameSection *outer = nullptr;
    size_t groups = 0, units = 0;
    bool refused = false, never = false;
    /* What it has to be the same as (NIDIUM_VERIFY_REDRAW) */
    std::shared_ptr<FrameSection> like;
    /* }}} */

    bool asks() const
    {
        return !asked.empty() || !askers.empty();
    }
};

const Graphics::TransformScope *Context::addScope(
    const SkMatrix &own,
    const Graphics::TransformScope *outer,
    const Graphics::Rect *clip,
    bool whole,
    const Graphics::Rect *inside,
    const SkMatrix *onPixels)
{
    const auto made = std::make_shared<Graphics::TransformScope>();
    Graphics::TransformScope &scope = *made;

    m_Scopes.push_back(made);

    if (m_Open) {
        m_Open->scopes.push_back(made);
    }

    scope.own      = own;
    scope.toWindow = onPixels ? *onPixels
                     : outer  ? SkMatrix::Concat(outer->toWindow, own)
                              : own;
    scope.onPixels = onPixels != nullptr;
    scope.asked    = outer ? outer->asked : SkMatrix::I();

    if (!onPixels) {
        scope.asked.preConcat(own);
    }

    scope.outer    = outer;
    scope.around   = outer ? outer->shared_from_this() : nullptr;
    scope.clips    = clip != nullptr;
    scope.clip     = clip ? *clip : Graphics::Rect();
    scope.id       = outer ? outer->id : 1;

    for (int i = 0; i < 6; i++) {
        scope.id = MixFloat(scope.id, own.get(i));
    }

    if (clip) {
        for (double value : { clip->m_fLeft, clip->m_fTop, clip->m_fRight, clip->m_fBottom }) {
            scope.id = MixFloat(scope.id, static_cast<float>(value));
        }
    }

    if (whole) {
        scope.whole         = true;
        scope.clippedInside = inside != nullptr;
        scope.inside        = inside ? *inside : Graphics::Rect();
        scope.innerId       = outer && outer->whole ? outer->innerId : 1;

        for (int i = 0; i < 6; i++) {
            scope.innerId = MixFloat(scope.innerId, own.get(i));
        }

        if (inside) {
            for (double value : { inside->m_fLeft, inside->m_fTop, inside->m_fRight, inside->m_fBottom }) {
                scope.innerId = MixFloat(scope.innerId, static_cast<float>(value));
            }
        }
    }

    MeasureScope(scope, m_KeptTextures->ratio());

    return &scope;
}

/*
    The canvases it takes for a texture to cost less than drawing them again (what is translucent is in a layer without it), and the
    frames it's kept once nothing moves
*/
static constexpr size_t kMovingContent = 16, kFadingContent = 2;
static constexpr int kMovingStill = 4;
/* The changes in a row after which it isn't tried anymore */
static constexpr int kMovingChanges = 8;
/* The canvases of a translucent one that are compared, to do without a layer when none is over another */
static constexpr size_t kApart = 8;

bool Context::movesAsOne(const Graphics::CanvasHandler *canvas, bool moved, bool translucent, size_t content)
{
    /* NIDIUM_NO_MOVING_TEXTURE=1 draws all of it at each frame (to compare) */
    static const bool never = getenv("NIDIUM_NO_MOVING_TEXTURE") != nullptr;
    const bool starts       = moved && content >= (translucent ? kFadingContent : kMovingContent);

    if (never || (!starts && m_Moving.empty())) {
        return false;
    }

    auto found = m_Moving.find(canvas);

    if (found == m_Moving.end()) {
        if (!starts) {
            return false;
        }

        found = m_Moving.emplace(canvas, Moving()).first;
    }

    Moving &moving = found->second;

    /* Each walk has to see it until it's still */
    this->notInSection(false);
    moving.still = moved ? 0 : moving.still + 1;

    if (moving.still > kMovingStill) {
        /* It's drawn as sharp as it can be again */
        m_Moving.erase(found);

        return false;
    }

    moving.frame = m_FrameCount;

    return !moving.refused;
}

void Context::MeasureScope(Graphics::TransformScope &scope, float ratio)
{
    /* Without a clip : larger than any canvas */
    static constexpr float kAll = 1e9f;

    scope.pixels     = InPixels(scope.toWindow, ratio);
    scope.scale      = scope.toWindow.getMaxScale();
    scope.askedScale = scope.asked.getMaxScale();

    SkRect seen = scope.outer ? scope.outer->seen
                              : SkRect::MakeLTRB(-kAll, -kAll, kAll, kAll);

    scope.straight = (!scope.outer || scope.outer->straight)
                     && scope.own.isScaleTranslate();

    if (!scope.straight) {
        return;
    }

    if (scope.clips) {
        /* What fills what clips it isn't cut, whatever the roundings : a 64th of a pixel of the window is nothing */
        const float slack = scope.outer
                                ? 1 / (64 * std::max(scope.outer->scale, 1e-6f))
                                : 1.f / 64;
        const SkRect clip = SkRect::MakeLTRB(
            scope.clip.m_fLeft * ratio, scope.clip.m_fTop * ratio,
            scope.clip.m_fRight * ratio, scope.clip.m_fBottom * ratio);

        if (!seen.intersect(clip.makeOutset(slack, slack))) {
            seen.setEmpty();
        }
    }

    const std::optional<SkMatrix> back = InPixels(scope.own, ratio).invert();

    scope.straight = back.has_value();
    scope.seen     = back ? back->mapRect(seen) : SkRect::MakeEmpty();
}


int Context::addGroup(const Graphics::CanvasHandler *canvas, float opacity, int outer, size_t first)
{
    this->notInSection(true);
    m_Groups.push_back({ canvas, opacity, outer, first, first, true, SkRect::MakeEmpty() });

    return static_cast<int>(m_Groups.size()) - 1;
}

int Context::addUnit(const Graphics::CanvasHandler *canvas, const Graphics::TransformScope *scope, const Graphics::Rect *clip,
                     int group, int outer, size_t first)
{
    this->notInSection(false);
    m_Units.push_back({ &m_Moving[canvas], scope, clip != nullptr, clip ? *clip : Graphics::Rect(), group, outer, first, first, 0, 1 });

    return static_cast<int>(m_Units.size()) - 1;
}

void Context::endWhole(int group, int unit, size_t end)
{
    if (group >= 0) {
        m_Groups[group].end = end;
    }

    if (unit >= 0) {
        m_Units[unit].end = end;
    }
}

/* What is on a pixel but for the precision of the numbers (a place in points, with a scale of 175%) is on it */
static float OnPixel(float at)
{
    const float pixel = roundf(at);

    return fabsf(at - pixel) < 0.01f ? pixel : at;
}

/*
    A frame that changes little only draws the parts of the window that
    changed, each one apart. Over this number the closest ones are drawn
    as one part.
*/
#define NIDIUM_MAX_REDRAW_AREAS 8

#ifdef NIDIUM_WINDOW_RENDERER
/*
    Adds a part to |areas|. When there are too many, the two whose rectangle
    has the least of what isn't in them are one.
*/
static void AddRedrawArea(std::vector<SkIRect> &areas, const SkIRect &area)
{
    auto sizeOf = [](const SkIRect &rect) { return static_cast<int64_t>(rect.width()) * rect.height(); };

    areas.push_back(area);

    if (areas.size() <= NIDIUM_MAX_REDRAW_AREAS) {
        return;
    }

    size_t first = 0, second = 1;
    int64_t least = INT64_MAX;

    for (size_t i = 0; i < areas.size(); i++) {
        for (size_t j = i + 1; j < areas.size(); j++) {
            SkIRect both = areas[i];

            both.join(areas[j]);

            const int64_t more = sizeOf(both) - sizeOf(areas[i]) - sizeOf(areas[j]);

            if (more < least) {
                least  = more;
                first  = i;
                second = j;
            }
        }
    }

    areas[first].join(areas[second]);
    areas.erase(areas.begin() + second);
}
#endif
#/*
    NIDIUM_TRACE_MEMORY=1 : a line each second (of frames) with the memory the system counts to the
    process, and what the caches have of their budget (window.cacheBudget). To see what an application
    takes on a phone, where nothing else tells.
*/
static void TraceMemory()
{
    static const bool enabled = getenv("NIDIUM_TRACE_MEMORY") != nullptr;
    static uint64_t last      = 0;

    if (!enabled) {
        return;
    }

    const uint64_t now = Utils::GetTick(true);

    if (now - last < 1000) {
        return;
    }

    last = now;

    double footprint = 0;

#ifdef __APPLE__
    task_vm_info_data_t info;
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;

    if (task_info(mach_task_self(), TASK_VM_INFO,
                  reinterpret_cast<task_info_t>(&info), &count)
        == KERN_SUCCESS) {
        footprint = info.phys_footprint / 1048576.0;
    }
#endif

    fprintf(stderr,
            "[memory] %.0f MB for the process, caches %.0f of %.0f MB",
            footprint, SkiaContext::GetCacheUsage() / 1048576.0,
            SkiaContext::GetCacheBudget() / 1048576.0);
#ifdef NIDIUM_METAL
    fprintf(stderr, ", Metal %.0f MB", MetalContext::AllocatedSize() / 1048576.0);
#endif
    fputc('\n', stderr);
}

/*
    A frame while it's made : what the walk found, then what is worked out of it, step after step (see frame()). Its lists are kept
    from one to the next, hundreds of KB for a window that has a thousand boxes. It's taken out while it's used : a frame can come in
    another (a dialog that a listener opens).
*/
struct Context::Frame
{
    std::vector<ComposeContext> canvases;
    /* One for each of |canvases| */
    std::vector<Composed> composed;
    std::vector<Composition> composition;
    std::vector<SkCanvas::ImageSetEntry> images;

    Canvas2DContext *root = nullptr;
    float ratio           = 1;
    SkISize window        = SkISize::Make(0, 0);
    /* Every canvas tells whether its pixels changed */
    bool known = true, unknown = false;
    /* The parts of the window to draw : none means all of it */
    std::vector<SkIRect> areas;

    void clear()
    {
        canvases.clear();
        composed.clear();
        composition.clear();
        images.clear();
        areas.clear();
        known   = true;
        unknown = false;
    }
};

class Context::TakenFrame
{
public:
    explicit TakenFrame(std::shared_ptr<Frame> &from) : m_From(from), m_Frame(from ? std::move(from) : std::make_shared<Frame>())
    {
    }

    ~TakenFrame()
    {
        m_Frame->clear();
        m_From = std::move(m_Frame);
    }

    Frame &operator*() const
    {
        return *m_Frame;
    }

private:
    std::shared_ptr<Frame> &m_From;
    std::shared_ptr<Frame> m_Frame;
};

/* The opacity of what is in |group|, up to the one it has to be drawn in (or to |stop|) : the ones without a layer */
float Context::OpacityIn(const std::vector<Group> &groups, int group, int stop)
{
    float opacity = 1;

    for (; group != stop && group >= 0 && !groups[group].live; group = groups[group].outer) {
        opacity *= groups[group].opacity;
    }

    return opacity;
}

/* The layers of the translucent canvases that are open on a canvas, from |stop| (not a layer, the one it starts in) */
class Context::Layers
{
public:
    Layers(SkCanvas *canvas, const std::vector<Group> &groups, int stop) : m_Canvas(canvas), m_Groups(groups), m_Stop(stop)
    {
    }

    /* Is what is in |group| drawn in the layer that is open */
    bool isIn(int group) const
    {
        return this->closest(group) == (m_Open.empty() ? m_Stop : m_Open.back());
    }

    /* |inWindow| : the canvas has the pixels of the window, a layer only takes the ones of its group */
    void enter(int group, bool inWindow)
    {
        std::vector<int> missing;

        for (group = this->closest(group); group != m_Stop; group = this->closest(m_Groups[group].outer)) {
            const auto open = std::find(m_Open.begin(), m_Open.end(), group);

            if (open != m_Open.end()) {
                this->leave(open - m_Open.begin() + 1);
                break;
            }

            missing.push_back(group);
        }

        if (group == m_Stop) {
            this->leave();
        }

        for (auto next = missing.rbegin(); next != missing.rend(); ++next) {
            const Group &one = m_Groups[*next];

            m_Canvas->saveLayerAlphaf(inWindow ? &one.bounds : nullptr, one.opacity * OpacityIn(m_Groups, one.outer, m_Stop));
            m_Open.push_back(*next);
        }
    }

    /* But for the |count| first */
    void leave(size_t count = 0)
    {
        for (; m_Open.size() > count; m_Open.pop_back()) {
            m_Canvas->restore();
        }
    }

private:
    int closest(int group) const
    {
        while (group != m_Stop && group >= 0 && !m_Groups[group].live) {
            group = m_Groups[group].outer;
        }

        return group;
    }

    SkCanvas *m_Canvas;
    const std::vector<Group> &m_Groups;
    int m_Stop;
    /* From the outermost */
    std::vector<int> m_Open;
};

/*
    Nothing changed since the last walk, and the window shows what it found. The canvases a script draws in are asked for what they
    display, as frame() does (asked twice, they say the same) : they can't tell when it changes.
*/
bool Context::isAtRest(const SkISize &window)
{
    if (!m_AtRest.known || m_ForceDraw
        || m_AtRest.changes != CanvasHandler::Changes() || !m_Moving.empty()
        || m_DrawnTimes < NIDIUM_FRAMES_TO_FILL_WINDOW
        || window.width() != m_DrawnWidth || window.height() != m_DrawnHeight
        || m_AtRest.ratio
               != Interface::SystemInterface::GetInstance()
                      ->backingStorePixelRatio()) {
        return false;
    }

    for (const AtRest::Asked &one : m_AtRest.asked) {
        if (!this->showsTheSame(one, m_Drawn[one.index], false)) {
            return false;
        }
    }

    for (FrameSection *section : m_AtRest.sections) {
        if (this->askSection(section, false) != kSection_Taken) {
            return false;
        }
    }

    return true;
}

bool Context::showsTheSame(const AtRest::Asked &one,
                           const Composition &shown,
                           bool walks)
{
    CanvasContext *context = one.canvas->m_Context;

    if (context != one.context) {
        return false;
    }

    if (one.effect != 0) {
        const BackgroundEffect *effect = one.canvas->getBackgroundEffect();

        if (!effect || effect->version() != one.effect) {
            return false;
        }
    }

    if (!context || (one.canvas->isBox() && !(one.box && walks))) {
        return true;
    }

    CanvasContext::Composed info;
    bool flat;

    context->markFrame(this->getCurrentFrame());

    if (sk_sp<SkPicture> picture = context->composePicture(
            one.translucent ? 0.5 : 1, &flat, one.larger)) {
        if (!(shown.kind & Composition::kRecord)
            || shown.content != picture->uniqueID()) {
            return false;
        }
    } else if (sk_sp<SkImage> image = context->composeImage(&info)) {
        if (!(shown.kind & Composition::kImage) || shown.content != info.content
            || shown.width != image->width() || shown.height != image->height()
            || shown.x != info.origin.x() || shown.y != info.origin.y()) {
            return false;
        }
    } else if (!info.empty || !(shown.kind & Composition::kNothing)) {
        return false;
    }

    return true;
}

// {{{ The sections of the list
Context::SectionState Context::askSection(FrameSection *section, bool walks)
{
    if (walks && section->askedAt == m_WalkedFrames) {
        /* (a record is counted each time it's asked, see CanvasRecord::cache()) */
        return section->answer;
    }

    SectionState answer = kSection_Taken;

    /* All of them, what they display is marked as used */
    for (const AtRest::Asked &one : section->asked) {
        if (!this->showsTheSame(one, section->composition[one.index], walks)
            && answer != kSection_Drawn) {
            answer = one.box ? kSection_Other : kSection_Drawn;
        }
    }

    for (FrameSection *inner : section->askers) {
        const SectionState one = this->askSection(inner, walks);

        if (one != kSection_Taken && answer != kSection_Drawn) {
            answer = one;
        }
    }

    if (walks) {
        section->askedAt = m_WalkedFrames;
        section->answer  = answer;
    }

    return answer;
}

/* Over what drags the window, or under its buttons : the walk says what is there */
bool Context::isToldApart(const SkRect &told) const
{
    if (m_TrackDragRegions && !m_DragArea.isEmpty()
        && SkRect::Intersects(told.makeOutset(1, 1), m_DragArea)) {
        return true;
    }

    const float width = Graphics::BoxWindowButtons::kWidth
                        * Graphics::BoxWindowButtons::kCount;

    return m_ButtonsHandler
           && SkRect::Intersects(
               told, SkRect::MakeXYWH(m_UI->getWidth() - width, 0, width,
                                      Graphics::BoxWindowButtons::kHeight));
}

Context::SectionState Context::takeSection(
    const std::shared_ptr<FrameSection> &section,
    std::vector<ComposeContext> &list)
{
    /* NIDIUM_VERIFY_REDRAW=1 goes through all of them all the same */
    static const bool verify = getenv("NIDIUM_VERIFY_REDRAW") != nullptr;

    /* (one where nothing shows isn't in the list) */
    if ((!section->resolved && !IsNothing(*section)) || section->unsettled
        || section->unknown || section->drags
        || this->isToldApart(section->told)) {
        return kSection_Other;
    }

    if (const SectionState answer = this->askSection(section.get(), true);
        answer != kSection_Taken) {
        return answer;
    }

    if (verify) {
        return kSection_Verify;
    }

    this->addSection(section, list);
    m_Listed += section->count;

    return kSection_Taken;
}

void Context::addSection(const std::shared_ptr<FrameSection> &section,
                         std::vector<ComposeContext> &list)
{
    if (m_Open) {
        m_Open->told.join(section->told);
    }

    if (IsNothing(*section)) {
        return;
    }

    ComposeContext item = {};

    item.handler = section->canvas;
    item.opacity = 1;
    item.group   = -1;
    item.section = section.get();
    list.push_back(item);
    (m_Open ? m_Open->sections : m_WalkSections).push_back(section);
}

bool Context::IsNothing(const FrameSection &section)
{
    return section.canvases.empty();
}

/* The same canvases at the same place, before anything is resolved */
static bool SamePlaces(const FrameSection &a, const FrameSection &b)
{
    auto list = [](const auto &self, const FrameSection &section,
                   std::vector<const ComposeContext *> *out) -> void {
        for (const ComposeContext &one : section.canvases) {
            if (one.section) {
                self(self, *one.section, out);
            } else {
                out->push_back(&one);
            }
        }
    };
    std::vector<const ComposeContext *> before, after;

    list(list, a, &before);
    list(list, b, &after);

    return std::equal(before.begin(), before.end(), after.begin(), after.end(),
                      [](const ComposeContext *x, const ComposeContext *y) {
                          return x->handler == y->handler && x->left == y->left
                                 && x->top == y->top
                                 && x->opacity == y->opacity;
                      });
}

std::shared_ptr<FrameSection> Context::openSection(
    CanvasHandler *canvas,
    const Graphics::TransformScope *scope,
    const std::shared_ptr<FrameSection> &like,
    std::vector<ComposeContext> **list)
{
    auto section = std::make_shared<FrameSection>();

    section->canvas = canvas;
    section->count  = m_Listed;
    section->outer  = m_Open;
    section->groups = m_Groups.size();
    section->units  = m_Units.size();
    section->like   = like;

    if (scope) {
        section->scopes.push_back(scope->shared_from_this());
    }

    m_Open = section.get();
    *list  = &section->canvases;

    return section;
}

bool Context::closeSection(const std::shared_ptr<FrameSection> &section,
                           std::vector<ComposeContext> &list,
                           size_t least,
                           bool *never)
{
    section->count = m_Listed - section->count;
    m_Open         = section->outer;

    if (!section->refused && section->count >= least) {
        section->outer = nullptr;
        this->addSection(section, list);

        return true;
    }

    /* (a walk can go into what is out of the clip and find there what can't be in one, but not something else that shows) */
    if (section->like && !SamePlaces(*section->like, *section)) {
        m_RedrawMismatches++;
        fprintf(stderr,
                "[redraw] MISMATCH frame %llu: a section has other canvases, "
                "and nothing told it\n",
                static_cast<unsigned long long>(m_FrameCount));
    }

    const size_t from = list.size();

    Sections &sections = m_Open ? m_Open->sections : m_WalkSections;

    list.insert(list.end(), section->canvases.begin(), section->canvases.end());
    sections.insert(sections.end(), section->sections.begin(),
                    section->sections.end());

    for (size_t i = section->groups; i < m_Groups.size(); i++) {
        m_Groups[i].first += from;
        m_Groups[i].end += from;
    }

    for (size_t i = section->units; i < m_Units.size(); i++) {
        m_Units[i].first += from;
        m_Units[i].end += from;
    }

    if (m_Open) {
        m_Open->told.join(section->told);
        m_Open->drags   = m_Open->drags || section->drags;
        m_Open->refused = m_Open->refused || section->refused;
        m_Open->never   = m_Open->never || section->never;
        m_Open->scopes.insert(m_Open->scopes.end(), section->scopes.begin(),
                              section->scopes.end());
    }

    *never = section->never;

    return false;
}

void Context::notInSection(bool stays)
{
    if (m_Open) {
        m_Open->refused = true;
        m_Open->never   = m_Open->never || stays;
    }
}

void Context::foreignInSection(CanvasContext *context)
{
    bool flat;

    /* An image would be the one of a surface : who draws in it would have to copy it first */
    if (m_Open && !m_Open->refused
        && !context->composePicture(1, &flat, true)) {
        this->notInSection(true);
    }
}

void Context::tellSection(const Graphics::Rect &rect, bool drag)
{
    if (!m_Open) {
        return;
    }

    const SkRect area = SkRect::MakeLTRB(rect.m_fLeft, rect.m_fTop,
                                         rect.m_fRight, rect.m_fBottom);

    m_Open->told.join(area);
    m_Open->drags = m_Open->drags || drag;

    if (drag || this->isToldApart(area)) {
        this->notInSection(true);
    }
}
// }}}

/* The callbacks of the frame, then the layout, and the boxes of the display trees before and after it */
void Context::layOut()
{
    /* What the nodes weigh is told to V8 while nothing native holds one */
    NodeMemory::Report(v8::Isolate::GetCurrent());

    /* Before the callbacks: they see what was scrolled, and so does the layout */
    this->triggerEvents();
    this->bounce();

    /* Call requestAnimationFrame */
    this->callFrame();
    /* Then what has something to prepare for the layout (the boxes of a document) */
    m_JSWindow->callBeforeLayout();

    if (m_ButtonsHandler) {
        m_ButtonsHandler->bringToFront();
    }

    /* The boxes of the nodes that changed, natively (see Graphics::DisplayTree) */
    if (!m_DisplayTrees.empty()) {
        NIDIUM_PROFILE_SCOPE("display trees: boxes and text (flush)");

        for (size_t i = 0; i < m_DisplayTrees.size(); i++) {
            m_DisplayTrees[i]->flush();
        }
    }

    this->postDraw();

    /*
        Exec the pending events a second time in case
        there are resize in the requestAnimationFrame
    */
    m_RootHandler->computeLayoutPositions();

    /*
        What is placed from the result of the layout (the boxes inside the
        lines of a text) : laid out again, until nothing moves
    */
    for (int pass = 0; pass < 4; pass++) {
        bool again = m_JSWindow->callAfterLayout();

        for (size_t i = 0; i < m_DisplayTrees.size(); i++) {
            again = m_DisplayTrees[i]->place() || again;
        }

        if (!again) {
            break;
        }

        /* What was done after the layout can have changed the nodes of a tree (a box that is given a canvas) */
        for (size_t i = 0; i < m_DisplayTrees.size(); i++) {
            m_DisplayTrees[i]->flush();
        }

        m_RootHandler->computeLayoutPositions();
    }
}

/* Goes through the canvases : the list of the ones that show, their transforms, their groups, what drags the window */
void Context::walk(Frame &frame)
{
    LayerizeContext ctx;

    ctx.reset();

    /* Build the composition list, and the list of what shows for isWindowDragAt() */
    m_DragRegions.clear();
    m_DragArea = SkRect::MakeEmpty();
    m_Scopes.clear();
    m_Groups.clear();
    m_Units.clear();
    m_Placement++;
    m_Walking = true;
    m_Open    = nullptr;
    m_Listed  = 0;
    m_WalkSections.clear();
    CanvasHandler::StartWalk();
    m_UnderButtons = m_WindowBackground;
    m_KeptTextures->startFrame(
        m_WalkedFrames, this->getCurrentFrame(),
        frame.ratio);
    m_RootHandler->layerize(ctx, frame.canvases, getCurrentFrame());
    m_Walking = false;

    if (m_ButtonsHandler && m_ButtonsAutomatic) {
        const bool dark = SkColorGetR(m_UnderButtons) * 0.299 + SkColorGetG(m_UnderButtons) * 0.587
                              + SkColorGetB(m_UnderButtons) * 0.114 < 128;

        /* From the next frame on */
        if (dark != m_Buttons.dark) {
            m_Buttons.dark = dark;
            this->paintWindowButtons();
        }
    }
}

/* Where the effect of a canvas is drawn, and what it reads of the window */
void Context::ResolveEffect(const ComposeContext &com, const SkMatrix &toWindow, float ratio, const SkISize &windowSize,
                            Composed *item, Composition *key)
{
    const auto mix = Mix;
    const auto mixFloat = MixFloat;
    const BackgroundEffect *effect = com.handler->getBackgroundEffect();

    const SkRect box = SkRect::MakeXYWH((com.left + com.handler->p_Coating) * ratio,
                                        (com.top + com.handler->p_Coating) * ratio,
                                        com.handler->getComputedWidth() * ratio,
                                        com.handler->getComputedHeight() * ratio);
    const float spread = static_cast<float>(effect->spread() * ratio);
    /* Where it's drawn */
    const SkRect whole = box.makeOutset(spread, spread);
    SkRect visible     = whole;
    const bool clipped = com.needClip && !visible.intersect(item->clip);

    item->ofPoint = { ratio, ratio };

    if (com.scope) {
        item->ofPoint
            = BackgroundEffect::Pixels(com.scope->toWindow) * ratio;
    }

    /* A blur that can't be seen from that far does nothing */
    const bool reads = effect->readsBackdrop(item->ofPoint);

    if (com.scope) {
        visible = toWindow.mapRect(visible);
    }

    if (!clipped && (reads || effect->hasShader())
        && visible.intersect(SkRect::Make(windowSize))) {
        item->effect = effect;
        item->box    = box;
        key->effect  = mix(effect->version(), 1);

        for (float value : { box.left(), box.top(), box.width(), box.height(),
                             static_cast<float>(com.handler->getBackgroundRadius()) }) {
            key->effect = mixFloat(key->effect, value);
        }

        key->effect = mix(key->effect, key->transform);

        const SkIRect around = visible.roundOut().makeOutset(1, 1);

        item->bounds.join(around);
        key->effectBounds[0] = around.left();
        key->effectBounds[1] = around.top();
        key->effectBounds[2] = around.right();
        key->effectBounds[3] = around.bottom();

        if (reads) {
            item->backdrop = (com.scope ? toWindow.mapRect(whole) : whole).roundOut();
            (void)item->backdrop.intersect(SkIRect::MakeSize(windowSize));
        }
    }
}

/* What each canvas shows, and where : asked before anything is drawn on the window */
void Context::resolve(Frame &frame)
{
    const std::vector<ComposeContext> &compList = frame.canvases;
    std::vector<Composed> &composed = frame.composed;
    std::vector<Composition> &composition = frame.composition;

    composed.resize(compList.size());
    composition.reserve(compList.size());
    m_AtRest.asked.clear();
    m_AtRest.sections.clear();

    for (Group &group : m_Groups) {
        /* Alone, it's drawn with its opacity. A few that don't touch each other too : it's known once they are placed */
        group.live = group.end - group.first > 1;
    }

    for (size_t i = 0; i < compList.size(); i++) {
        this->resolveItem(frame, compList[i], i, composed[i],
                          composition.emplace_back(), nullptr);
    }

    frame.known = !frame.unknown;
}

/* The ones of a section that was just made. The others were, by the frame that made them */
void Context::resolveSection(Frame &frame, FrameSection *section)
{
    const size_t count = section->canvases.size();

    section->composed.resize(count);
    section->composition.reserve(count);

    for (size_t i = 0; i < count; i++) {
        this->resolveItem(frame, section->canvases[i], i, section->composed[i],
                          section->composition.emplace_back(), section);
        section->bounds.join(section->composed[i].bounds);
    }

    section->resolved = true;

    if (section->like) {
        Items before, after;

        Expand(section->like->composition, section->composition, 0, &before,
               &after);

        if (!SameItems(before, after, true)) {
            m_RedrawMismatches++;
            fprintf(stderr,
                    "[redraw] MISMATCH frame %llu: something changed in a "
                    "section, and nothing told it\n",
                    static_cast<unsigned long long>(m_FrameCount));
        }

        section->like = nullptr;
    }
}

/* |in| : the section it's in, if any, where it's the item |index| */
void Context::resolveItem(Frame &frame,
                          const ComposeContext &com,
                          size_t index,
                          Composed &item,
                          Composition &key,
                          FrameSection *in)
{
    const auto mix           = Mix;
    const auto mixFloat      = MixFloat;
    const float ratio        = frame.ratio;
    const SkISize windowSize = frame.window;

    if (FrameSection *section = com.section) {
        if (!section->resolved) {
            this->resolveSection(frame, section);
        }

        key.context = section;
        key.kind    = Composition::kSection;
        key.opacity = 1;
        /* (what makes it another one is |section|) */
        key.content   = section->unknown ? 0 : 1;
        key.section   = com.section;
        key.bounds[0] = section->bounds.left();
        key.bounds[1] = section->bounds.top();
        key.bounds[2] = section->bounds.right();
        key.bounds[3] = section->bounds.bottom();
        item.empty    = true;
        item.bounds   = section->bounds;

        if (section->asks()) {
            (in ? in->askers : m_AtRest.sections).push_back(section);
        }

        if (section->unknown) {
            (in ? in->unknown : frame.unknown) = true;
        }

        if (in) {
            in->unsettled = in->unsettled || section->unsettled;
        }

        return;
    }

    CanvasContext *canvasctx = com.handler->m_Context;
    /* The records that would be drawn in a layer of their own keep an image */
    const int group = com.group;
    const bool translucent
        = com.opacity < 1
          || (group >= 0
              && m_Groups[group].end - m_Groups[group].first <= kApart);
    SkRect area = SkRect::MakeEmpty();

    /* (it's new : the rest is 0) */
    key.context
        = canvasctx ? static_cast<const void *>(canvasctx) : com.handler;
    key.left    = com.left;
    key.top     = com.top;
    key.opacity = static_cast<float>(com.opacity);

    for (int g = com.group; g >= 0; g = m_Groups[g].outer) {
        key.opacity *= m_Groups[g].opacity;
        key.group = mixFloat(
            mix(key.group, reinterpret_cast<uintptr_t>(m_Groups[g].canvas)),
            m_Groups[g].opacity);
    }

    if (com.needClip) {
        key.clip[0] = com.clip.m_fLeft;
        key.clip[1] = com.clip.m_fTop;
        key.clip[2] = com.clip.m_fRight;
        key.clip[3] = com.clip.m_fBottom;
        key.kind    = Composition::kClipped;

        if (com.scope) {
            /* It can be turned, or between two pixels */
            item.clip = SkRect::MakeLTRB(
                com.clip.m_fLeft * ratio, com.clip.m_fTop * ratio,
                com.clip.m_fRight * ratio, com.clip.m_fBottom * ratio);
        } else {
            /* Whole pixels, as a scissor */
            item.clip = SkRect::MakeLTRB(roundf(com.clip.m_fLeft * ratio),
                                         roundf(com.clip.m_fTop * ratio),
                                         roundf(com.clip.m_fRight * ratio),
                                         roundf(com.clip.m_fBottom * ratio));
        }
    }

    /* Everything below is where the layout puts it, but for the bounds */
    SkMatrix toWindow;
    /*
        The image kept of a record has the pixels of its size : it's drawn again when it's shown larger, or much smaller
        (a board that is zoomed out : gigabytes of images, for a few pixels of each)
    */
    bool larger = com.inKept;

    if (com.scope) {
        key.transform     = com.scope->id;
        toWindow          = com.scope->pixels;
        const float scale = com.scope->scale;

        larger = larger || scale > 1.001f || scale < 0.5f;
    }

    if (const float corner = com.kept ? 0 : com.handler->innerCorner();
        corner > 0) {
        const float coating = com.handler->p_Coating;

        key.corner   = corner;
        item.rounded = SkRRect::MakeRectXY(
            SkRect::MakeXYWH((com.left + coating) * ratio,
                             (com.top + coating) * ratio,
                             com.handler->getComputedWidth() * ratio,
                             com.handler->getComputedHeight() * ratio),
            corner * ratio, corner * ratio);
    }

    if (com.kept) {
        const KeptTexture &kept = *com.kept;

        key.kind |= Composition::kKept;
        key.content = kept.image->uniqueID();
        item.image  = kept.image;
        item.src = SkRect::MakeIWH(kept.image->width(), kept.image->height());
        item.dst = SkRect::MakeXYWH((com.left + kept.bounds.left()) * ratio,
                                    (com.top + kept.bounds.top()) * ratio,
                                    kept.bounds.width() * ratio,
                                    kept.bounds.height() * ratio);

        const float scale = com.scope ? com.scope->askedScale : 1;

        item.smaller = kept.scale > scale * ratio * 1.01f;

        area = item.dst;

        if (com.needClip && !com.scope) {
            item.clipped = !item.clip.contains(area);

            if (!area.intersect(item.clip)) {
                area.setEmpty();
            }
        }
    } else if (!canvasctx) {
        /* Only an effect, or the "paint" listener of another canvas took it away (setBox(null)) */
        item.empty = true;
        key.kind |= Composition::kNothing;
        key.content = 1;
    } else if ((item.picture = canvasctx->composePicture(translucent ? 0.5 : 1,
                                                         &item.flat, larger))) {
        /* Another record each time something is drawn */
        key.kind |= Composition::kRecord;
        key.content = item.picture->uniqueID();

        if (com.scope) {
            item.inside = com.handler->drawsInside(item.picture.get(), false);

            if (in && !com.handler->m_InsideKnown) {
                /* At the next walk */
                in->unsettled = true;
            }
        }

        /* Nothing out of the surface it would have */
        area = item.picture->cullRect().makeOffset(com.left * ratio,
                                                   com.top * ratio);

        if (com.needClip && !com.scope && !area.intersect(item.clip)) {
            area.setEmpty();
        }
    } else {
        CanvasContext::Composed info;

        if ((item.image = canvasctx->composeImage(&info))) {
            key.kind |= Composition::kImage;
            key.content = info.content;
            key.x       = info.origin.x();
            key.y       = info.origin.y();
            key.width   = item.image->width();
            key.height  = item.image->height();

            const bool stretched = com.handler->hasSurfaceSize();

            item.src
                = SkRect::MakeIWH(item.image->width(), item.image->height());
            item.dst
                = com.handler->imageRect(item.image.get(), info.origin, ratio)
                      .makeOffset(stretched ? com.left * ratio
                                            : OnPixel(com.left * ratio),
                                  stretched ? com.top * ratio
                                            : OnPixel(com.top * ratio));

            /* How many pixels of the image a pixel of the window is */
            float stretchX = 1, stretchY = 1;

            if (stretched) {
                key.stretchWidth  = item.dst.width();
                key.stretchHeight = item.dst.height();

                if (item.dst.isEmpty()) {
                    item.hidden = true;
                } else {
                    stretchX = item.src.width() / item.dst.width();
                    stretchY = item.src.height() / item.dst.height();
                }
            }

            if (item.hidden) {
                item.dst.setEmpty();
            } else if (com.scope) {
                /* Clipped when it's drawn */
            } else if (com.needClip) {
                SkRect visible = item.dst;

                if (visible.intersect(item.clip)) {
                    item.src = SkRect::MakeXYWH(
                        (visible.left() - item.dst.left()) * stretchX,
                        (visible.top() - item.dst.top()) * stretchY,
                        visible.width() * stretchX,
                        visible.height() * stretchY);
                    item.dst = visible;
                } else {
                    item.hidden = true;
                    item.dst.setEmpty();
                }
            }

            area = item.dst;
        } else if (info.empty) {
            /* Known, and the same until it has an image */
            item.empty = true;
            key.kind |= Composition::kNothing;
            key.content = 1;
        }
    }

    if (key.content == 0) {
        bool &unknown = frame.unknown;

        (in ? in->unknown : unknown) = true;
    }

    if (in && canvasctx) {
        if (!com.handler->isBox()) {
            /* (not the image of a surface, see foreignInSection()) */
            in->unsettled = in->unsettled || item.image;
        } else if (!larger
                   && static_cast<Graphics::BoxContext *>(canvasctx)
                          ->canBeImage(translucent)) {
            in->asked.push_back({ com.handler, canvasctx, index, 0, translucent,
                                  larger, true });
        }
    }

    if (!com.kept) {
        const BackgroundEffect *effect = com.handler->getBackgroundEffect();

        if (effect || (canvasctx && !com.handler->isBox())) {
            (in ? in->asked : m_AtRest.asked)
                .push_back({ com.handler, canvasctx, index,
                             effect ? effect->version() : 0, translucent,
                             larger, false });
        }
    }

    if (com.scope && !area.isEmpty()) {
        if (com.needClip) {
            item.clipped       = !item.clip.contains(area);
            item.clippedAround = ClippedAround(com.scope, area, ratio);
        }

        if (com.needClip && !area.intersect(item.clip)) {
            area.setEmpty();
        } else {
            area = toWindow.mapRect(area);
        }
    }

    if (!area.isEmpty()) {
        /* With the pixels its edges are smoothed on */
        item.bounds = area.roundOut().makeOutset(1, 1);

        key.bounds[0] = item.bounds.left();
        key.bounds[1] = item.bounds.top();
        key.bounds[2] = item.bounds.right();
        key.bounds[3] = item.bounds.bottom();
    }

    if (!com.kept && com.handler->getBackgroundEffect()) {
        ResolveEffect(com, toWindow, ratio, windowSize, &item, &key);
    }
}

/* What reads the window, or draws on it by itself, can't be in a layer : each has the opacity, all the way up */
void Context::openGroups(const Frame &frame)
{
    const std::vector<ComposeContext> &compList = frame.canvases;
    const std::vector<Composed> &composed = frame.composed;

    for (size_t i = 0; i < compList.size(); i++) {
        const BackgroundEffect *effect
            = compList[i].group >= 0 && !compList[i].kept
                  ? compList[i].handler->getBackgroundEffect()
                  : nullptr;

        if (compList[i].group >= 0
            && ((effect && effect->readsBackdrop()) || (!composed[i].picture && !composed[i].image && !composed[i].empty))) {
            for (int group = compList[i].group; group >= 0; group = m_Groups[group].outer) {
                m_Groups[group].live = false;
            }
        }
    }
}

/* What moves as a whole : which ones are drawn from a texture, and whether it has to be made again */
void Context::settleUnits(const Frame &frame)
{
    const auto mix = Mix;
    const auto mixFloat = MixFloat;
    const std::vector<ComposeContext> &compList = frame.canvases;
    const std::vector<Composed> &composed = frame.composed;
    const std::vector<Composition> &composition = frame.composition;
    const float ratio = frame.ratio;
    const SkISize windowSize = frame.window;

    /* What the textures take : no more than a few windows */
    float room = 4.f * windowSize.width() * windowSize.height();

    std::unordered_set<const SkImage *> images;

    for (const auto &one : m_Moving) {
        const SkImage *image = one.second.image.get();

        if (image && images.insert(image).second) {
            room -= static_cast<float>(image->width()) * image->height();
        }
    }

    for (Unit &unit : m_Units) {
        Moving &moving   = *unit.moving;
        SkRect bounds    = SkRect::MakeEmpty();
        uint64_t content = 1;
        bool can         = unit.group < 0 || m_Groups[unit.group].end - m_Groups[unit.group].first < 2
                   || m_Groups[unit.group].live;

        for (size_t i = unit.first; i < unit.end; i++) {
            const ComposeContext &com = compList[i];
            const Composed &item      = composed[i];
            const Composition &key    = composition[i];

            /* What is behind a canvas, a program of OpenGL : drawn as they are */
            if (!com.whole || key.content == 0 || com.handler->getBackgroundEffect()) {
                can = false;
                break;
            }

            if (item.empty || item.hidden) {
                continue;
            }

            SkRect area = item.picture ? item.picture->cullRect().makeOffset(com.left * ratio, com.top * ratio) : item.dst;

            content = mix(content, reinterpret_cast<uintptr_t>(key.context));
            content = mix(content, key.content);

            for (float value : { com.left, com.top, static_cast<float>(com.opacity), area.width(), area.height() }) {
                content = mixFloat(content, value);
            }

            if (com.scope != unit.scope) {
                content = mix(content, com.scope->innerId);
            }

            /* The layers in it */
            for (int group = com.group; group != unit.group && group != unit.outer && group >= 0; group = m_Groups[group].outer) {
                content = mix(content, m_Groups[group].first - unit.first);
                content = mixFloat(content, m_Groups[group].opacity);
            }

            if (com.clippedInside) {
                const SkRect clip = InsideClip(com.inside, ratio);

                for (float value : { clip.left(), clip.top(), clip.right(), clip.bottom() }) {
                    content = mixFloat(content, value);
                }

                if (!area.intersect(clip)) {
                    continue;
                }
            }

            if (InnerArea(com.scope, ratio, &area)) {
                bounds.join(area);
            }
        }

        const bool settled = moving.content == content;

        moving.content = content;
        bounds         = SkRect::Make(bounds.roundOut());

        if (!can || (!bounds.isEmpty() && !this->canKeep(bounds.width() / ratio, bounds.height() / ratio))
            || (!settled && ++moving.changes > kMovingChanges)) {
            moving.refused = true;
            moving.image   = nullptr;
            continue;
        }

        if (!settled || bounds.isEmpty()) {
            moving.image = nullptr;
            continue;
        }

        /* Not much larger than its texture, nor so small that pixels of it are skipped */
        const float wanted = unit.scope ? unit.scope->scale : 1;

        if (moving.image && moving.drawn == content && wanted <= moving.scale * 1.1f && wanted >= moving.scale / 2) {
            moving.changes = 0;
            unit.content   = content;
        } else if (wanted > 0) {
            moving.image  = nullptr;
            moving.bounds = bounds;
            moving.scale  = wanted > 0.5f && wanted <= 1.001f ? 1 : wanted * 1.25f;

            /* A larger one is only less sharp */
            const float most = sqrtf(3.f * windowSize.width() * windowSize.height() / (bounds.width() * bounds.height()));

            moving.scale = nidium_min(moving.scale, nidium_max(most, 1.f));

            const float takes = bounds.width() * bounds.height() * moving.scale * moving.scale;

            if (takes <= room) {
                room -= takes;
                unit.content = content;
            }
        }
    }

    /* Only the ones that have a texture */
    std::erase_if(m_Units, [](const Unit &unit) { return unit.content == 0; });
}

/* The translucent canvases that need a layer, now that all of them are placed. The others give their opacity to what they have */
void Context::settleGroups(Frame &frame)
{
    const auto mix = Mix;
    std::vector<ComposeContext> &compList = frame.canvases;
    const std::vector<Composed> &composed = frame.composed;
    std::vector<Composition> &composition = frame.composition;

    size_t next = 0;

    /* The inner ones come after the ones they are in */
    for (size_t g = m_Groups.size(); g-- > 0;) {
        Group &group = m_Groups[g];

        if (!group.live || group.end - group.first > kApart) {
            continue;
        }

        /* (they are in the order of the list, and none is in another) */
        const auto unit = std::partition_point(m_Units.begin(), m_Units.end(),
                                               [&group](const Unit &one) { return one.end <= group.first; });

        if (unit != m_Units.end() && unit->first < group.end) {
            continue;
        }

        /* None over another : the same picture without a layer */
        bool apart = true;

        for (size_t i = group.first; apart && i < group.end; i++) {
            const SkIRect one = composed[i].bounds.makeInset(1, 1);

            for (size_t j = i + 1; apart && !one.isEmpty() && j < group.end; j++) {
                const SkIRect other = composed[j].bounds.makeInset(1, 1);

                apart = other.isEmpty() || !SkIRect::Intersects(one, other);
            }
        }

        group.live = !apart;
    }

    for (size_t i = 0; i < compList.size(); i++) {
        ComposeContext &com = compList[i];
        Composition &key    = composition[i];

        if (com.group < 0) {
            continue;
        }

        while (next < m_Units.size() && m_Units[next].end <= i) {
            next++;
        }

        const Unit *unit = next < m_Units.size() && m_Units[next].first <= i ? &m_Units[next] : nullptr;

        /* What is in a texture doesn't have what the texture is drawn with */
        com.opacity *= OpacityIn(m_Groups, com.group, unit ? (unit->group >= 0 ? unit->group : unit->outer) : -1);

        for (int g = com.group; g >= 0; g = m_Groups[g].outer) {
            key.group = mix(key.group, m_Groups[g].live);

            if (m_Groups[g].live) {
                m_Groups[g].bounds.join(SkRect::Make(composed[i].bounds));
            }
        }
    }
}

/*
    What the effects read : everything that was drawn there before them. The same canvases with the same pixels at the
    same place give the same backdrop, that its canvas kept (and what is drawn over it, or next to it, doesn't matter).

    The list is in the order of the tree, so the ones next to each other are close in the window : an effect only looks at the
    blocks of it that have something where it reads.
*/
void Context::signBackdrops(Frame &frame)
{
    const auto mix = Mix;
    const auto mixFloat = MixFloat;
    std::vector<Composed> &composed = frame.composed;
    std::vector<Composition> &composition = frame.composition;

    static constexpr size_t kBlock = 64;
    std::vector<SkIRect> blocks;
    /* The first one that can't tell what it shows */
    size_t unknown = composed.size();

    for (size_t i = 0; i < composed.size(); i++) {
        Composed &item = composed[i];

        if (!item.effect || item.backdrop.isEmpty()) {
            continue;
        }

        /* The whole ones before it, that weren't looked at yet */
        while ((blocks.size() + 1) * kBlock <= i) {
            const size_t first = blocks.size() * kBlock;
            SkIRect all        = SkIRect::MakeEmpty();

            for (size_t j = first; j < first + kBlock; j++) {
                const Composition &one = composition[j];

                all.join(SkIRect::MakeLTRB(one.bounds[0], one.bounds[1],
                                           one.bounds[2], one.bounds[3]));
                all.join(SkIRect::MakeLTRB(
                    one.effectBounds[0], one.effectBounds[1],
                    one.effectBounds[2], one.effectBounds[3]));

                if (one.content == 0) {
                    unknown = std::min(unknown, j);
                }
            }

            blocks.push_back(all);
        }

        const SkIRect &read = item.backdrop;
        uint64_t under      = mixFloat(
            mixFloat(mix(item.effect->filterId(), 2), item.ofPoint.x()),
            item.ofPoint.y());
        bool sure           = true;

        under = mix(under, static_cast<uint64_t>(read.left()) << 32 | static_cast<uint32_t>(read.top()));
        under = mix(under, static_cast<uint64_t>(read.right()) << 32 | static_cast<uint32_t>(read.bottom()));

        auto reads = [&read](const int32_t *bounds) {
            return Meet(read, SkIRect::MakeLTRB(bounds[0], bounds[1], bounds[2],
                                                bounds[3]));
        };

        if (unknown < i) {
            sure = false;
        }

        auto look = [&](const auto &self, const Composition &before) -> void {
            if (before.content == 0) {
                sure = false;
                return;
            }

            if (before.section) {
                /* One after the other, as if it wasn't one */
                if (reads(before.bounds)) {
                    for (const Composition &one : before.section->composition) {
                        self(self, one);
                    }
                }

                return;
            }

            if (before.effect != 0 && reads(before.effectBounds)) {
                under = mix(under, before.effect);
                under = mix(under, before.transform);
                under = mixFloat(under, before.opacity);

                /* What of it shows */
                for (float value : before.clip) {
                    under = mixFloat(under, value);
                }
            }

            if (!reads(before.bounds)) {
                return;
            }

            under = mix(under, reinterpret_cast<uintptr_t>(before.context));
            under = mix(under, before.content);
            under = mix(under, before.transform);
            under = mix(under, before.group);
            /* (the texture of what moves is less sharp) */
            under = mix(under, before.moving);
            under = mix(under, static_cast<uint64_t>(before.x) << 32 | static_cast<uint32_t>(before.y));

            for (float value : { before.left, before.top, before.opacity, before.clip[0], before.clip[1], before.clip[2],
                                 before.clip[3], before.stretchWidth, before.stretchHeight,
                                 before.corner }) {
                under = mixFloat(under, value);
            }
        };

        for (size_t j = 0; sure && j < i; j++) {
            if (j % kBlock == 0 && j / kBlock < blocks.size()
                && !SkIRect::Intersects(read, blocks[j / kBlock])) {
                j += kBlock - 1;
                continue;
            }

            look(look, composition[j]);
        }

        composition[i].effect = mix(composition[i].effect, under);
        item.under            = sure ? under : 0;
    }
}

/*
    The lists of two frames, from |first| (what is before is the same), without the end when that one is the same too. The sections
    that only one of them has are their canvases, whatever they are in : what is left is compared one by one.
*/
void Context::Expand(const std::vector<Composition> &before,
                     const std::vector<Composition> &after,
                     size_t first,
                     Items *from,
                     Items *to)
{
    size_t ends = before.size(), stops = after.size();

    while (ends > first && stops > first
           && before[ends - 1] == after[stops - 1]) {
        ends--;
        stops--;
    }

    auto isFlat = [first](const std::vector<Composition> &list, size_t end) {
        return std::none_of(
            list.begin() + first, list.begin() + end,
            [](const Composition &item) { return item.section != nullptr; });
    };

    if (isFlat(before, ends) && isFlat(after, stops)) {
        *from = { before.data() + first, ends - first, {} };
        *to   = { after.data() + first, stops - first, {} };

        return;
    }

    using Known = std::unordered_set<const FrameSection *>;

    auto all = [](const auto &self, const Composition &item,
                  Known *sections) -> void {
        if (item.section && sections->insert(item.section).second
            && !item.section->sections.empty()) {
            for (const Composition &one : item.section->composition) {
                self(self, one, sections);
            }
        }
    };

    auto add = [](const auto &self, const Composition &item, const Known &whole,
                  std::vector<const Composition *> *out) -> void {
        if (item.section && whole.count(item.section) == 0) {
            for (const Composition &one : item.section->composition) {
                self(self, one, whole, out);
            }
        } else {
            out->push_back(&item);
        }
    };

    Known later, both;

    for (size_t i = first; i < stops; i++) {
        all(all, after[i], &later);
    }

    for (size_t i = first; i < ends; i++) {
        add(add, before[i], later, &from->apart);
    }

    for (const Composition *item : from->apart) {
        if (item->section) {
            both.insert(item->section);
        }
    }

    for (size_t i = first; i < stops; i++) {
        add(add, after[i], both, &to->apart);
    }

    from->count = from->apart.size();
    to->count   = to->apart.size();
}

/* |pictures| : what is still for a few frames is kept in a texture, the same picture */
bool Context::SameItems(const Items &before, const Items &after, bool pictures)
{
    if (before.size() != after.size()) {
        return false;
    }

    for (size_t i = 0; i < before.size(); i++) {
        const Composition &a = before[i], &b = after[i];

        if (!(a == b)
            && !(pictures && a.context == b.context
                 && ((a.kind ^ b.kind) & Composition::kPicture)
                        == Composition::kPicture)) {
            return false;
        }
    }

    return true;
}

/*
    The pixels that differ between two frames : where the canvases that
    changed (content, place, clip, opacity), came or went were and are.
    False when it can't be told : the order of the canvases changed.
    The lists are the ones of Expand().
*/
bool Context::DamageBetween(const Items &before,
                            const Items &after,
                            SkRegion *out)
{
    std::vector<SkIRect> rects;

    auto addBounds = [&rects](const int32_t *bounds) {
        SkIRect rect = SkIRect::MakeLTRB(bounds[0], bounds[1], bounds[2], bounds[3]);

        if (!rect.isEmpty()) {
            rects.push_back(rect);
        }
    };

    auto add = [&addBounds](const Composition &item) {
        addBounds(item.bounds);
        addBounds(item.effectBounds);
    };

    /* What is over an effect changes far more often than the effect */
    auto addChange = [&addBounds](const Composition &item, const Composition &now) {
        /* Where it is, its clip and its opacity are the ones of both */
        if (!item.sameContent(now)) {
            addBounds(item.bounds);
            addBounds(now.bounds);
        }

        if (!item.sameEffect(now) || item.opacity != now.opacity
            || !std::equal(item.clip, item.clip + 4, now.clip)) {
            addBounds(item.effectBounds);
            addBounds(now.effectBounds);
        }
    };

    /* Most of the time : the same canvases, some were drawn or moved */
    bool aligned = before.size() == after.size();

    for (size_t i = 0; aligned && i < before.size(); i++) {
        aligned = before[i].context == after[i].context;
    }

    if (aligned) {
        for (size_t i = 0; i < before.size(); i++) {
            if (!(before[i] == after[i])) {
                addChange(before[i], after[i]);
            }
        }
    } else {
        std::unordered_map<const void *, size_t> index;
        std::vector<bool> matched(before.size(), false);
        size_t last = 0;
        bool any    = false;

        index.reserve(before.size());

        for (size_t i = 0; i < before.size(); i++) {
            if (!index.emplace(before[i].context, i).second) {
                return false;
            }
        }

        for (size_t j = 0; j < after.size(); j++) {
            const Composition &item = after[j];
            auto found = index.find(item.context);

            if (found == index.end()) {
                /* New */
                add(item);
                continue;
            }

            size_t i = found->second;

            if (matched[i] || (any && i < last)) {
                /* Above what it was under */
                return false;
            }

            matched[i] = true;
            last       = i;
            any        = true;

            if (!(before[i] == item)) {
                addChange(before[i], item);
            }
        }

        for (size_t i = 0; i < before.size(); i++) {
            if (!matched[i]) {
                /* Gone */
                add(before[i]);
            }
        }
    }

    if (rects.empty()) {
        out->setEmpty();
    } else if (rects.size() > 256) {
        SkIRect all = rects[0];

        for (const SkIRect &rect : rects) {
            all.join(rect);
        }

        out->setRect(all);
    } else {
        out->setRects(rects.data(), static_cast<int>(rects.size()));
    }

    return true;
}

/*
    The parts of the window to draw : none means all of it. |damage| is what changed, |whole| when it can't be told.

    With a WindowRenderer the window has a few images, used in turn,
    and each one keeps what was drawn in it : the one this frame draws
    in shows the window as it was 2 or 3 frames ago. What has to be
    drawn in it is what changed since, which each image accumulates
    (WindowRenderer::addDamage()). The rest is left as it is : the
    canvases that aren't in these parts aren't drawn at all.
*/
void Context::redrawAreas(Frame &frame, const SkRegion &damage, bool whole)
{
    const std::vector<ComposeContext> &compList = frame.canvases;
    const std::vector<Composed> &composed = frame.composed;
    std::vector<SkIRect> &areas = frame.areas;

#ifdef NIDIUM_WINDOW_RENDERER
    SkRegion redraw;
    Graphics::WindowRenderer *renderer = m_UI->getWindowRenderer();

    if (renderer) {
        if (whole) {
            renderer->damageAll();
        } else {
            renderer->addDamage(damage);
        }
    }

    /* The image of the window this frame is drawn in */
    frame.root->getSkiaContext()->useNextWindowSurface(&redraw);
#endif
    const SkISize size   = frame.root->getSkiaContext()->getCanvas()->getBaseLayerSize();
    const SkIRect window = SkIRect::MakeSize(size);

    m_DrawnWidth  = size.width();
    m_DrawnHeight = size.height();

#ifdef NIDIUM_WINDOW_RENDERER
    if (renderer && !whole && size == frame.window) {
        redraw.op(window, SkRegion::kIntersect_Op);

        for (SkRegion::Iterator it(redraw); !it.done(); it.next()) {
            AddRedrawArea(areas, it.rect());
        }

        /*
            An effect whose backdrop has to be made again reads pixels that are drawn by this frame : what is in the
            window around a part is an older frame, with what was over the effect. The part where it's drawn has all
            of what it reads. (An effect that kept its backdrop reads nothing.)
        */
        for (bool again = true; again;) {
            again = false;

            for (size_t i = 0; i < composed.size(); i++) {
                const Composed &item = composed[i];

                if (item.backdrop.isEmpty()
                    || (item.under != 0 && compList[i].handler->backdrop().signature == item.under)) {
                    continue;
                }

                /* With the pixels its edges are smoothed on : a part that has only these draws it too */
                SkIRect all = item.backdrop;
                bool drawn  = false;

                all.join(item.bounds);
                (void)all.intersect(window);

                for (const SkIRect &area : areas) {
                    drawn = drawn || (SkIRect::Intersects(area, item.bounds) && !area.contains(all));
                }

                if (!drawn) {
                    continue;
                }

                for (size_t j = 0; j < areas.size();) {
                    if (SkIRect::Intersects(areas[j], all)) {
                        all.join(areas[j]);
                        areas.erase(areas.begin() + j);
                        /* It's larger : the ones before may be in it now */
                        j = 0;
                    } else {
                        j++;
                    }
                }

                areas.push_back(all);
                again = true;
            }
        }

        if (areas.empty() || (areas.size() == 1 && areas[0] == window)) {
            areas.clear();
        }
    }
#endif
}

/*
    The textures of what moves, the first time or when it changed. The ones of a frame are in one image, in rows :
    hundreds of small ones are drawn at once, and a texture for each would be a pass, then a draw.
*/
void Context::drawMoving(const Frame &frame)
{
    SkCanvas *rootCanvas = frame.root->getSkiaContext()->getCanvas();
    const std::vector<ComposeContext> &compList = frame.canvases;
    const std::vector<Composed> &composed = frame.composed;
    const float ratio = frame.ratio;

    std::vector<const Unit *> asked;
    SkISize sheet = SkISize::Make(0, 0);

    auto pixelsOf = [](const Moving &moving) {
        return SkSize::Make(moving.bounds.width() * moving.scale, moving.bounds.height() * moving.scale).toCeil();
    };

    for (const Unit &unit : m_Units) {
        if (!unit.moving->image) {
            asked.push_back(&unit);
        }
    }

    if (!asked.empty()) {
        /* Nothing of one is drawn with the one next to it */
        static constexpr int kGap = 2;
        float all                 = 0;
        int widest                = 0, x = 0, y = 0, row = 0;

        for (const Unit *unit : asked) {
            const SkISize pixels = pixelsOf(*unit->moving);

            all += static_cast<float>(pixels.width() + kGap) * (pixels.height() + kGap);
            widest = nidium_max(widest, pixels.width());
        }

        widest = nidium_max(widest, static_cast<int>(sqrtf(all)));

        for (const Unit *unit : asked) {
            const SkISize pixels = pixelsOf(*unit->moving);

            if (x > 0 && x + pixels.width() > widest) {
                x = 0;
                y += row + kGap;
                row = 0;
            }

            unit->moving->place = SkIPoint::Make(x, y);
            row                 = nidium_max(row, pixels.height());
            sheet = SkISize::Make(nidium_max(sheet.width(), x + pixels.width()), nidium_max(sheet.height(), y + row));
            x += pixels.width() + kGap;
        }
    }

    sk_sp<SkSurface> surface;

    if (!asked.empty()) {
        surface = rootCanvas->makeSurface(SkImageInfo::Make(sheet, rootCanvas->imageInfo().colorType(), kPremul_SkAlphaType,
                                                            rootCanvas->imageInfo().refColorSpace()));
    }

    if (surface) {
        surface->getCanvas()->clear(SK_ColorTRANSPARENT);
    }

    for (const Unit *one : asked) {
        if (!surface) {
            break;
        }

        const Unit &unit     = *one;
        const Moving &moving = *unit.moving;
        SkCanvas *canvas = surface->getCanvas();

        canvas->save();
        canvas->clipIRect(SkIRect::MakePtSize(moving.place, pixelsOf(moving)));
        canvas->translate(moving.place.x(), moving.place.y());
        canvas->scale(moving.scale, moving.scale);
        canvas->translate(-moving.bounds.left(), -moving.bounds.top());

        Layers layers(canvas, m_Groups, unit.group >= 0 ? unit.group : unit.outer);

        for (size_t i = unit.first; i < unit.end; i++) {
            const ComposeContext &com = compList[i];
            const Composed &item      = composed[i];
            SkPaint paint;

            if (item.empty || item.hidden) {
                continue;
            }

            layers.enter(com.group, false);

            paint.setAntiAlias(true);
            paint.setAlphaf(static_cast<float>(com.opacity));
            canvas->save();
            EnterInner(canvas, com.scope, ratio);

            if (com.clippedInside) {
                canvas->clipRect(InsideClip(com.inside, ratio), true);
            }

            if (!item.rounded.isEmpty()) {
                canvas->clipRRect(item.rounded, true);
            }

            if (item.picture) {
                canvas->translate(com.left * ratio, com.top * ratio);

                if (!item.inside) {
                    canvas->clipRect(item.picture->cullRect(), true);
                }

                canvas->drawPicture(item.picture, nullptr, com.opacity < 1.0 ? &paint : nullptr);
            } else {
                canvas->drawImageRect(item.image, item.src, item.dst, SkSamplingOptions(SkFilterMode::kLinear), &paint,
                                      SkCanvas::kFast_SrcRectConstraint);
            }

            canvas->restore();
        }

        layers.leave();
        canvas->restore();
        m_MovingCount++;
    }

    if (surface) {
        const sk_sp<SkImage> image = Graphics::ImageOfSurface(surface.get());

        for (const Unit *unit : asked) {
            unit->moving->image = image;
            unit->moving->drawn = unit->content;
        }
    }
}

/*
    Compose the canvases on |canvas|, the framebuffer of the window :
    all of it, or only its |area|. Skia draws them, each run of
    canvases as one set of images (one flush for the frame), but for
    the ones with their own OpenGL program (a shader, WebGL) that are
    drawn directly : Skia is flushed before and gets its state back
    after. |fresh| : with nothing of what was kept, nor anything kept.
*/
void Context::compose(Frame &frame, SkCanvas *canvas, const SkIRect *area, bool fresh)
{
    Canvas2DContext *rootctx = frame.root;
    const std::vector<ComposeContext> &compList = frame.canvases;
    const std::vector<Composed> &composed = frame.composed;
    const float ratio = frame.ratio;

    std::vector<SkCanvas::ImageSetEntry> &images = frame.images;
    /* Made when a translucent record is drawn, see below */
    std::unique_ptr<OpacityCanvas> translucent;

    auto drawImages = [&]() {
        if (images.empty()) {
            return;
        }

        canvas->experimental_DrawEdgeAAImageSet(
            images.data(), images.size(), nullptr, nullptr,
            SkSamplingOptions(SkFilterMode::kLinear), nullptr,
            SkCanvas::kFast_SrcRectConstraint);

        images.clear();
    };

    canvas->save();
    /* The positions are in device pixels */
    canvas->resetMatrix();

    if (area) {
        /* Whole pixels : a scissor */
        canvas->clipIRect(*area);
    }

    canvas->clear(SK_ColorWHITE);

    size_t next = 0;
    Layers layers(canvas, m_Groups, -1);

    /* What was drawn before is in the layer that was there */
    auto enterGroup = [&](int group) {
        if (!layers.isIn(group)) {
            drawImages();
            layers.enter(group, true);
        }
    };

    auto drawOne = [&](const auto &self, const ComposeContext &com,
                       const Composed &item) -> void {
        if (area && !Meet(item.bounds, *area)) {
            /* Not in this part of the window */
            return;
        }

        if (const FrameSection *section = com.section) {
            for (size_t j = 0; j < section->canvases.size(); j++) {
                self(self, section->canvases[j], section->composed[j]);
            }

            return;
        }

        CanvasContext *canvasctx = com.handler->m_Context;

        m_Stats.composed++;
        enterGroup(com.group);

        if (item.effect) {
            drawImages();

            BackgroundEffect::Backdrop apart;
            /* |fresh| : with nothing of what was kept, nor anything kept */
            BackgroundEffect::Backdrop &kept = fresh ? apart : com.handler->backdrop();

            if (kept.generation != SkiaContext::DeviceGeneration()) {
                kept            = BackgroundEffect::Backdrop();
                kept.generation = SkiaContext::DeviceGeneration();
            }

            if (!item.backdrop.isEmpty() && (fresh || item.under == 0 || kept.signature != item.under || !kept.image)) {
                kept.image = item.effect->filter(canvas->getSurface(),
                                                 item.backdrop,
                                                 item.ofPoint, &kept);
                kept.signature = item.under;

                if (!fresh) {
                    m_BackdropCount++;
                }
            }

            canvas->save();
            EnterScope(canvas, com.scope, ratio, com.needClip);

            if (com.needClip) {
                canvas->clipRect(item.clip, com.scope != nullptr);
            }

            canvas->translate(item.box.left(), item.box.top());
            canvas->scale(ratio, ratio);

            /* From its box to the pixels of the window */
            SkMatrix pixels = SkMatrix::Translate(item.box.left(), item.box.top());

            if (com.scope) {
                pixels.postConcat(com.scope->pixels);
            }

            pixels.preScale(ratio, ratio);

            item.effect->draw(canvas, item.box.width() / ratio, item.box.height() / ratio,
                              com.handler->getBackgroundRadius(), item.backdrop.isEmpty() ? nullptr : kept.image,
                              item.backdrop.topLeft(), pixels, static_cast<float>(com.opacity));

            canvas->restore();
        }

        if (item.picture && com.opacity < 1.0 && item.flat && item.rounded.isEmpty()) {
            /*
                One shape of a translucent canvas : its opacity is given
                to its paint. A layer for each such canvas is what costs
                the most when hundreds of them move (20 us each).
            */
            drawImages();

            if (!translucent) {
                /* It takes the clip and the matrix |canvas| has now, and follows what it's told */
                translucent = std::make_unique<OpacityCanvas>(canvas);
            }

            translucent->m_Opacity = static_cast<float>(com.opacity);
            translucent->save();
            EnterScope(translucent.get(), com.scope, ratio, item.clippedAround);

            if (com.scope ? item.clipped : com.needClip) {
                translucent->clipRect(item.clip, com.scope != nullptr);
            }

            translucent->translate(com.left * ratio, com.top * ratio);
            if (!item.inside) {
                translucent->clipRect(item.picture->cullRect(), com.scope != nullptr);
            }

            item.picture->playback(translucent.get());
            translucent->restore();

            return;
        }

        if (item.empty) {
            return;
        }

        if (item.picture) {
            /* A canvas without surface : what was drawn on it is drawn here */
            SkRect bounds = item.picture->cullRect();

            drawImages();

            canvas->save();
            EnterScope(canvas, com.scope, ratio, item.clippedAround);

            if (com.scope ? item.clipped : com.needClip) {
                canvas->clipRect(item.clip, com.scope != nullptr);
            }

            if (!item.rounded.isEmpty()) {
                canvas->clipRRect(item.rounded, true);
            }

            canvas->translate(com.left * ratio, com.top * ratio);
            /* Nothing out of the surface it would have */
            if (!item.inside) {
                canvas->clipRect(bounds, com.scope != nullptr);
            }

            if (com.opacity < 1.0) {
                /* As a whole : what it draws can overlap */
                SkPaint paint;

                paint.setAlphaf(com.opacity);
                canvas->drawPicture(item.picture, nullptr, &paint);
            } else {
                canvas->drawPicture(item.picture);
            }

            canvas->restore();

            return;
        }

        if (item.image) {
            if (item.hidden) {
                return;
            }

            /* (a set of images has no clip of its own for each) */
            if (com.scope || com.kept || !item.rounded.isEmpty()) {
                SkPaint paint;

                paint.setAntiAlias(true);
                paint.setAlphaf(static_cast<float>(com.opacity));

                drawImages();
                canvas->save();
                EnterScope(canvas, com.scope, ratio, item.clippedAround);

                if (item.clipped) {
                    canvas->clipRect(item.clip, com.scope != nullptr);
                }

                if (!item.rounded.isEmpty()) {
                    canvas->clipRRect(item.rounded, true);
                }

                canvas->drawImageRect(
                    item.image, item.src, item.dst,
                    SkSamplingOptions(SkFilterMode::kLinear,
                                      item.smaller
                                          ? SkMipmapMode::kLinear
                                          : SkMipmapMode::kNone),
                    &paint, SkCanvas::kFast_SrcRectConstraint);
                canvas->restore();

                return;
            }

            /* Between two pixels the edges are smoothed */
            bool aligned = item.dst.left() == roundf(item.dst.left())
                           && item.dst.top() == roundf(item.dst.top());

            images.emplace_back(item.image, item.src, item.dst,
                                static_cast<float>(com.opacity),
                                aligned ? SkCanvas::kNone_QuadAAFlags
                                        : SkCanvas::kAll_QuadAAFlags);

            return;
        }

        drawImages();

        /* What Skia still has to draw : on the canvas, then on the window */
        canvasctx->flush();
        rootctx->flush();
        rootctx->resetGLContext();
#ifdef NIDIUM_WINDOW_RENDERER
        /* Nothing has an OpenGL program */
        return;
#endif
        /* We draw on the UI fbo */
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        canvasctx->preComposeOn(rootctx, com.left, com.top, com.opacity,
                                com.scope, com.needClip ? &com.clip : nullptr);

        /* The state of OpenGL isn't the one Skia left */
        rootctx->getSkiaContext()->resetGrBackendContext();
    };

    for (size_t i = 0; i < compList.size(); i++) {
        while (next < m_Units.size() && m_Units[next].end <= i) {
            next++;
        }

        if (next < m_Units.size() && m_Units[next].first == i
            && m_Units[next].moving->image) {
            /* All of it at once */
            const Unit &unit     = m_Units[next];
            const Moving &moving = *unit.moving;
            SkPaint paint;

            paint.setAntiAlias(true);
            paint.setAlphaf(unit.opacity);
            drawImages();
            layers.enter(unit.outer, true);
            canvas->save();
            EnterScope(canvas, unit.scope, ratio, true);

            if (unit.clips) {
                const SkRect clip = SkRect::MakeLTRB(
                    unit.clip.m_fLeft * ratio, unit.clip.m_fTop * ratio,
                    unit.clip.m_fRight * ratio, unit.clip.m_fBottom * ratio);

                /* Whole pixels when it isn't in a transform, as for the others */
                canvas->clipRect(unit.scope ? clip : SkRect::Make(clip.round()),
                                 unit.scope != nullptr);
            }

            canvas->drawImageRect(
                moving.image,
                SkRect::MakeXYWH(moving.place.x(), moving.place.y(),
                                 moving.bounds.width() * moving.scale,
                                 moving.bounds.height() * moving.scale),
                moving.bounds, SkSamplingOptions(SkFilterMode::kLinear), &paint,
                SkCanvas::kStrict_SrcRectConstraint);
            canvas->restore();

            m_Stats.composed++;
            i = unit.end - 1;

            continue;
        }

        drawOne(drawOne, compList[i], composed[i]);
    }

    drawImages();
    layers.leave();
    canvas->restore();
}

#ifdef NIDIUM_WINDOW_RENDERER
/*
    NIDIUM_VERIFY_REDRAW=1 : each frame that drew a part of the window
    is compared with the whole window drawn apart. They must be the
    same picture, a difference is a part that should have been drawn.
*/
void Context::verifyRedraw(Frame &frame)
{
    const std::vector<SkIRect> &areas = frame.areas;
    const SkISize size = frame.window;

    static const bool verify = getenv("NIDIUM_VERIFY_REDRAW") != nullptr;

    if (!verify || areas.empty()) {
        return;
    }

    sk_sp<SkSurface> shown = frame.root->getSkiaContext()->getSurface();

    if (!m_VerifySurface || m_VerifySurface->width() != size.width()
        || m_VerifySurface->height() != size.height()) {
        m_VerifySurface = shown->makeSurface(shown->imageInfo());
    }

    if (m_VerifySurface) {
        SkImageInfo info = SkImageInfo::Make(size, kRGBA_8888_SkColorType,
                                             kPremul_SkAlphaType);
        size_t count = static_cast<size_t>(size.width()) * size.height();
        std::vector<uint32_t> partial(count), full(count);
        int composedItems = m_Stats.composed;

        this->compose(frame, m_VerifySurface->getCanvas(), nullptr, true);
        m_Stats.composed = composedItems;

        SkiaGPU *gpu = SkiaContext::GetGrContext();

        if (Graphics::ReadGPUPixels(gpu, shown.get(), info, partial.data(), size.width() * 4, 0, 0)
            && Graphics::ReadGPUPixels(gpu, m_VerifySurface.get(), info, full.data(), size.width() * 4, 0, 0)) {
            SkIRect box  = SkIRect::MakeEmpty();
            size_t wrong = 0;
            int most     = 0;

            for (int y = 0; y < size.height(); y++) {
                const uint32_t *a = &partial[static_cast<size_t>(y) * size.width()];
                const uint32_t *b = &full[static_cast<size_t>(y) * size.width()];

                if (memcmp(a, b, size.width() * 4) == 0) {
                    continue;
                }

                for (int x = 0; x < size.width(); x++) {
                    if (a[x] == b[x]) {
                        continue;
                    }

                    for (int c = 0; c < 32; c += 8) {
                        most = nidium_max(most, abs(static_cast<int>((a[x] >> c) & 0xff)
                                                    - static_cast<int>((b[x] >> c) & 0xff)));
                    }

                    wrong++;
                    box.join(SkIRect::MakeXYWH(x, y, 1, 1));
                }
            }

            static uint64_t verified = 0;

            if (++verified % 200 == 0 || wrong) {
                fprintf(stderr, "[redraw] %llu frames compared, %llu differ\n",
                        static_cast<unsigned long long>(verified),
                        static_cast<unsigned long long>(m_RedrawMismatches + (wrong ? 1 : 0)));
            }

            if (wrong) {
                m_RedrawMismatches++;

                fprintf(stderr,
                        "[redraw] MISMATCH frame %llu isn't what a full redraw gives : %zu pixels in "
                        "%d,%d %dx%d differ (by %d at most). Drawn :",
                        static_cast<unsigned long long>(m_FrameCount), wrong, box.left(),
                        box.top(), box.width(), box.height(), most);

                for (const SkIRect &area : areas) {
                    fprintf(stderr, " %d,%d %dx%d", area.left(), area.top(), area.width(),
                            area.height());
                }

                fprintf(stderr, "\n");
            }
        }
    }
}

#endif

bool Context::frame()
{
    if (m_Walking) {
        /*
            A "paint" listener gave the window another size, or opened a dialog : the list of this walk, its scopes and its groups
            are being made. A whole one follows (endFrame())
        */
        m_FrameInWalk = true;

        return false;
    }

    NIDIUM_PROFILE_SCOPE("a frame (its self time: the layout, the composition, drawing the window)");

    TraceMemory();

    /*
        NIDIUM_CONTINUOUS_FRAMES=1 draws every frame, as it used to, and
        NIDIUM_NO_FRAME_SKIP=1 every frame that is run, even when the window
        already shows it (to compare)
    */
    static const bool continuous = getenv("NIDIUM_CONTINUOUS_FRAMES") != nullptr
                                   || getenv("NIDIUM_NO_FRAME_SKIP") != nullptr;

    assert(m_UI != NULL);

    m_FrameCount++;
    this->layOut();

    TakenFrame taken(m_Frame);
    Frame &frame = *taken;

    frame.root   = static_cast<Canvas2DContext *>(m_RootHandler->m_Context);
    frame.window = frame.root->getSkiaContext()->getCanvas()->getBaseLayerSize();
    frame.ratio  = Interface::SystemInterface::GetInstance()->backingStorePixelRatio();

    /* NIDIUM_VERIFY_REDRAW=1 goes through the canvases all the same, to compare */
    static const bool verifyRest = getenv("NIDIUM_VERIFY_REDRAW") != nullptr;
    const bool atRest = !continuous && this->isAtRest(frame.window);

    m_Walk++;

    if (atRest && !verifyRest) {
        KeptTextures::Rested();

        return this->endFrame(false);
    }

    /* The textures of the records that left the window go back to Skia */
    CanvasRecord::Sweep(m_DrawnWidth, m_DrawnHeight);

    m_WalkedFrames++;
    m_AtRest.known = false;

    /* (what a listener changes during the walk is for the next one) */
    const uint64_t changes = CanvasHandler::Changes();

    this->walk(frame);
    this->resolve(frame);
    std::erase_if(m_Moving, [this](const auto &one) { return one.second.frame != m_FrameCount; });

    if (!m_Groups.empty()) {
        this->openGroups(frame);
    }

    if (!m_Units.empty()) {
        this->settleUnits(frame);
    }

    if (!m_Moving.empty()) {
        /* Something has to see that it doesn't move anymore */
        this->requestFrame();
    }

    if (!m_Groups.empty()) {
        this->settleGroups(frame);
    }

    std::vector<Composition> &composition = frame.composition;

    for (Unit &unit : m_Units) {
        unit.opacity = unit.group >= 0 ? m_Groups[unit.group].opacity * OpacityIn(m_Groups, m_Groups[unit.group].outer, -1)
                                       : OpacityIn(m_Groups, unit.outer, -1);

        for (size_t i = unit.first; i < unit.end; i++) {
            composition[i].moving = MixFloat(unit.content, unit.moving->scale);
        }
    }

    this->signBackdrops(frame);

    /*
        The same canvases with the same pixels at the same place : the window
        already shows this frame. Nothing is drawn, and nothing is presented :
        JS code that changes nothing of what is displayed (a timer, drawing on
        a hidden canvas) costs the layout and this list, not a frame.
    */
    bool sameSize = frame.window.width() == m_DrawnWidth && frame.window.height() == m_DrawnHeight;
    /* The first canvas that isn't what it was */
    const size_t changed = std::mismatch(composition.begin(), composition.end(),
                                         m_Drawn.begin(), m_Drawn.end())
                               .first
                           - composition.begin();
    Items before, after;

    if (changed != composition.size() || changed != m_Drawn.size()) {
        Expand(m_Drawn, composition, changed, &before, &after);
    }

    bool same     = frame.known && !m_ForceDraw && sameSize
                    && SameItems(before, after, false);
    bool drawn    = !same || m_DrawnTimes < NIDIUM_FRAMES_TO_FILL_WINDOW || continuous;

    if (atRest && !same) {
        if (!SameItems(before, after, true)) {
            m_RedrawMismatches++;
            fprintf(stderr,
                    "[redraw] MISMATCH frame %llu: something changed, and "
                    "nothing told it\n",
                    static_cast<unsigned long long>(m_FrameCount));
        }
    }

    /*
        Something changed : only where it did is drawn (see below), when it
        can be told. |whole| : the window is drawn again entirely.
    */
    SkRegion damage;
    bool whole = true;

#ifdef NIDIUM_WINDOW_RENDERER
    /* NIDIUM_NO_PARTIAL_REDRAW=1 draws the whole window (to compare) */
    static const bool noPartial = getenv("NIDIUM_NO_PARTIAL_REDRAW") != nullptr;

    if (drawn && !same && frame.known && !m_ForceDraw && sameSize && !continuous && !noPartial
        && m_DrawnTimes > 0) {
        whole = !DamageBetween(before, after, &damage);

        if (!whole && damage.isEmpty()) {
            /* What changed has no pixel in the window (out of its clip, no size) */
            drawn = false;
        }
    }
#endif

    /* Also when it's the same : the sections can be others, and they are the ones the next walk takes */
    m_Drawn.swap(composition);
    m_DrawnSections.swap(m_WalkSections);

    if (drawn) {
        m_DrawnTimes = same ? m_DrawnTimes + 1 : 1;
        m_ForceDraw  = false;
        m_DrawnFrameCount++;

        m_UI->makeMainGLCurrent();
        this->redrawAreas(frame, damage, whole);
        this->drawMoving(frame);

        SkCanvas *canvas = frame.root->getSkiaContext()->getCanvas();

        m_Stats.composed = 0;

        if (frame.areas.empty()) {
            this->compose(frame, canvas, nullptr);
            m_PixelsDrawn += static_cast<uint64_t>(m_DrawnWidth) * m_DrawnHeight;
        } else {
            for (const SkIRect &area : frame.areas) {
                this->compose(frame, canvas, &area);
                m_PixelsDrawn += static_cast<uint64_t>(area.width()) * area.height();
            }

            m_PartialFrameCount++;
        }

        frame.root->flush();
#ifdef NIDIUM_WINDOW_RENDERER
        this->verifyRedraw(frame);
#endif
    }

    /* Something isn't finished, that only a frame like this one goes on with */
    const bool more
        = m_KeptTextures->finishFrame(frame.root->getSkiaContext()->getCanvas()->imageInfo()) || CanvasRecord::Waits();

    if (more) {
        this->requestFrame();
    }

    m_AtRest.known   = frame.known && !more;
    m_AtRest.changes = changes;
    m_AtRest.ratio   = frame.ratio;

    return this->endFrame(drawn);
}

bool Context::endFrame(bool drawn)
{
    m_UI->makeMainGLCurrent();
#ifndef NIDIUM_WINDOW_RENDERER
    /* Making a texture left its own framebuffer : the frame wouldn't be shown (macOS), nor read */
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
#endif
    /* Skia context is dirty after a call to layerize */
    static_cast<Canvas2DContext *>(m_RootHandler->m_Context)
        ->getSkiaContext()
        ->resetGrBackendContext();

    m_Stats.repaint = 0;
    m_Stats.resize  = 0;

    if (m_FrameInWalk) {
        m_FrameInWalk = false;
        this->forceDraw();
        this->requestFrame();
    }

    return drawn;
}

} // namespace Frontend
} // namespace Nidium
