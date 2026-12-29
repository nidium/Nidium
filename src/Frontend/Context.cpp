/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Frontend/Context.h"
#include "Net/HTTPCache.h"
#include "Binding/NativeProfile.h"
#ifdef NIDIUM_METAL
#include "Graphics/MetalContext.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include <algorithm>
#include <optional>

#include "Interface/SystemInterface.h"
#include "Binding/JSCanvas2DContext.h"
#include "Binding/JSDocument.h"
#include "Binding/JSCanvas.h"
#include "Binding/JSAnimation.h"
#include "Binding/JSBackgroundEffect.h"
#include "Binding/JSBoxStyle.h"
#include "Binding/JSDisplay.h"
#include "Graphics/DisplayTree.h"
#include "Binding/JSParagraph.h"
#include "Binding/JSWindow.h"
#ifdef NIDIUM_WEBGPU
#include "Binding/JSWebGPU.h"
#endif
#include "Binding/JSProcess.h"
#include "Binding/JSImageData.h"
#include "Binding/JSNML.h"

#include "Graphics/CanvasHandler.h"
#include "Graphics/FontFaces.h"
#include "Graphics/KeptTextures.h"
#include "Graphics/NodeMemory.h"
#include "Graphics/SkiaContext.h"
#include "Graphics/GLHeader.h"


#ifdef DEBUG
#endif

#ifdef NIDIUM_AUDIO_ENABLED
#include "Binding/JSAudio.h"
#include "Binding/JSAudioContext.h"
#include "Binding/JSAudioNode.h"
#include "Binding/JSVideo.h"
#endif

#ifdef NIDIUM_WEBGL_ENABLED
#include "Graphics/GLHeader.h"
#include "Graphics/GLState.h"
#include "Binding/JSWebGL.h"
#endif

#include "IO/EmbedStream.h"
#include "IO/SystemStream.h"
#include "Interface/UIInterface.h"
#include <unordered_set>
#include "include/core/SkRRect.h"
#include "include/core/SkRegion.h"
#include "include/core/SkSurface.h"
#include "include/core/SkPicture.h"
#include "include/utils/SkPaintFilterCanvas.h"
#ifdef NIDIUM_WINDOW_RENDERER
#include "Graphics/WindowRenderer.h"
#endif

#ifdef __APPLE__
#include <mach/mach.h>
#endif

using Nidium::Core::SharedMessages;
using Nidium::Core::Path;
using Nidium::Core::Utils;

using Nidium::Interface::UIInterface;
using Nidium::Graphics::GLState;

using namespace Nidium::Graphics;
using namespace Nidium::Binding;
using namespace Nidium::IO;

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

uint64_t Mix(uint64_t hash, uint64_t value)
{
    /* The finalizer of splitmix64 */
    hash += value + 0x9e3779b97f4a7c15;
    hash = (hash ^ (hash >> 30)) * 0xbf58476d1ce4e5b9;
    hash = (hash ^ (hash >> 27)) * 0x94d049bb133111eb;

    return hash ^ (hash >> 31);
}

uint64_t MixFloat(uint64_t hash, float value)
{
    uint32_t bits;

    memcpy(&bits, &value, sizeof(bits));

    return Mix(hash, bits);
}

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

enum
{
    NIDIUM_SCTAG_IMAGEDATA = NidiumJS::kSctag_Max,
};

const Graphics::TransformScope *Context::addScope(
    const SkMatrix &own,
    const Graphics::TransformScope *outer,
    const Graphics::Rect *clip,
    bool whole,
    const Graphics::Rect *inside,
    const SkMatrix *onPixels)
{
    Graphics::TransformScope &scope = m_Scopes.emplace_back();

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

    moving.still = moved ? 0 : moving.still + 1;

    if (moving.still > kMovingStill) {
        /* It's drawn as sharp as it can be again */
        m_Moving.erase(found);

        return false;
    }

    moving.frame = m_FrameCount;

    return !moving.refused;
}

void Context::measureScopes(float ratio)
{
    /* Without a clip : larger than any canvas */
    static constexpr float kAll = 1e9f;

    /* The one around a scope was made before it */
    for (Graphics::TransformScope &scope : m_Scopes) {
        scope.pixels     = InPixels(scope.toWindow, ratio);
        scope.scale      = scope.toWindow.getMaxScale();
        scope.askedScale = scope.asked.getMaxScale();

        SkRect seen = scope.outer ? scope.outer->seen
                                  : SkRect::MakeLTRB(-kAll, -kAll, kAll, kAll);

        scope.straight = (!scope.outer || scope.outer->straight)
                         && scope.own.isScaleTranslate();

        if (!scope.straight) {
            continue;
        }

        if (scope.clips) {
            /* What fills what clips it isn't cut, whatever the roundings : a 64th of a pixel of the window is nothing */
            const float slack
                = scope.outer ? 1 / (64 * std::max(scope.outer->scale, 1e-6f))
                              : 1.f / 64;
            const SkRect clip = SkRect::MakeLTRB(
                scope.clip.m_fLeft * ratio, scope.clip.m_fTop * ratio,
                scope.clip.m_fRight * ratio, scope.clip.m_fBottom * ratio);

            if (!seen.intersect(clip.makeOutset(slack, slack))) {
                seen.setEmpty();
            }
        }

        const std::optional<SkMatrix> back
            = InPixels(scope.own, ratio).invert();

        scope.straight = back.has_value();
        scope.seen     = back ? back->mapRect(seen) : SkRect::MakeEmpty();
    }
}

int Context::addGroup(const Graphics::CanvasHandler *canvas, float opacity, int outer, size_t first)
{
    m_Groups.push_back({ canvas, opacity, outer, first, first, true, SkRect::MakeEmpty() });

    return static_cast<int>(m_Groups.size()) - 1;
}

int Context::addUnit(const Graphics::CanvasHandler *canvas, const Graphics::TransformScope *scope, const Graphics::Rect *clip,
                     int group, int outer, size_t first)
{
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

uint64_t Context::getKeptCount() const
{
    return m_KeptTextures->made();
}

bool Context::canKeep(float width, float height) const
{
    return width > 0 && height > 0
           && width * height <= 2 * m_RootHandler->getComputedWidth() * m_RootHandler->getComputedHeight();
}

// {{{ Logging
void Context::log(const char *str)
{
    /* The console is a window, only the main thread can use it */
    if (!this->isGenesisThread()) {
        this->postMessage(strdup(str), kContextMessage_threadLog, true);
        return;
    }

    UIInterface::UIConsole *console = Interface::__NidiumUI->getConsole(true);
    if (console && !console->hidden()) {
        console->log(str);
    } else {
        Core::Context::log(str);
    }
}

void Context::onMessage(const Core::SharedMessages::Message &msg)
{
    switch (msg.event()) {
        case kContextMessage_threadLog:
            this->log(static_cast<char *>(msg.dataPtr()));
            free(msg.dataPtr());
            break;
        case kContextMessage_threadLogClear:
            this->logClear();
            break;
        case kContextMessage_threadLogShow:
            this->logShow();
            break;
        case kContextMessage_threadLogHide:
            this->logHide();
            break;
        default:
            Core::Context::onMessage(msg);
            break;
    }
}

void Context::logClear()
{
    if (!this->isGenesisThread()) {
        this->postMessage(static_cast<void *>(nullptr), kContextMessage_threadLogClear, true);
        return;
    }

    UIInterface::UIConsole *console = Interface::__NidiumUI->getConsole(true);
    if (console && !console->hidden()) {
        console->clear();
    }
}

void Context::logShow()
{
    if (!this->isGenesisThread()) {
        this->postMessage(static_cast<void *>(nullptr), kContextMessage_threadLogShow, true);
        return;
    }

    UIInterface::UIConsole *console = Interface::__NidiumUI->getConsole(true);
    if (console && console->hidden()) {
        console->show();
    }
}

void Context::logHide()
{
    if (!this->isGenesisThread()) {
        this->postMessage(static_cast<void *>(nullptr), kContextMessage_threadLogHide, true);
        return;
    }

    UIInterface::UIConsole *console = Interface::__NidiumUI->getConsole(true);
    if (console && !console->hidden()) {
        console->hide();
    }
}
// }}}

void Context::initStats()
{
    m_Stats.nframe           = 0;
    m_Stats.starttime        = Utils::GetTick();
    m_Stats.lastmeasuredtime = m_Stats.starttime;
    m_Stats.lastdifftime     = 0;
    m_Stats.cumulframe       = 0;
    m_Stats.cumultimems      = 0.f;
    m_Stats.fps              = 0.f;

    memset(m_Stats.samples, 0, sizeof(m_Stats.samples));
}


Context::Context(ape_global *net)
    : Core::Context(net), m_RootHandler(NULL), m_DebugHandler(NULL),
      m_UI(NULL), m_NML(NULL), m_GLState(NULL),
      m_JSWindow(NULL), m_SizeDirty(false)
{
    m_KeptTextures = std::make_unique<Graphics::KeptTextures>();
    this->requestFrame();

    Binding::NidiumLocalContext *nlc = Binding::NidiumLocalContext::Get();

    /*
        One for the process : it has the context of Skia, and the surfaces of
        the window, which outlive the application (it's loaded again), only
        draw the textures of their own.
    */
    static LocalContext *local = new LocalContext();
    nlc->ptr                   = local;

    /* What is loaded by its URL, kept for the next time */
    if (const char *cache = Interface::SystemInterface::GetInstance()->getCacheDirectory()) {
        Net::HTTPCache::Enable(std::string(cache) + "http/");
    }

#ifdef NIDIUM_PACKAGE_EMBED
    // When nidium is packaged with the embedded resources, the embed://
    // prefix should be kept for correctly resolving the path of the files.
    Path::RegisterScheme(SCHEME_DEFINE("embed://", EmbedStream, true));
#else
    Path::RegisterScheme(SCHEME_DEFINE("embed://", EmbedStream, false));
#endif

    Path::RegisterScheme(SCHEME_DEFINE("system://", SystemStream, false));
    Path::RegisterScheme(SCHEME_DEFINE("user://", UserStream, false));
    Path::RegisterScheme(SCHEME_DEFINE("private://", PrivateStream, false));

    m_JS->setStructuredCloneAddition(Context::WriteStructuredCloneOp,
                                     Context::ReadStructuredCloneOp);

    v8::Local<v8::Object> globalObj = m_JS->m_Cx->GetCurrentContext()->Global();
}


void Context::setUIObject(Interface::UIInterface *ui)
{
    m_UI  = ui;
    m_NML = m_UI->m_Nml;

#ifndef NIDIUM_WINDOW_RENDERER
    /* Used to compile the shaders of the GLState */
    this->initShaderLang();

    GLState::CreateForContext(this);
#endif

    this->initStats();
    this->initHandlers(ui->getWidth(), ui->getHeight());
    this->loadNativeObjects(ui->getWidth(), ui->getHeight());
}


void Context::removeDisplayTree(Graphics::DisplayTree *tree)
{
    m_DisplayTrees.erase(std::remove(m_DisplayTrees.begin(), m_DisplayTrees.end(), tree), m_DisplayTrees.end());
}

void Context::fontsChanged(const std::string &family)
{
    for (Graphics::DisplayTree *tree : m_DisplayTrees) {
        tree->fontsChanged({ family });
    }
}

void Context::loadNativeObjects(int width, int height)
{
    assert(m_UI != NULL);

    v8::Isolate *cx = m_JS->m_Cx;

    Canvas2DContext::RegisterObject(cx);
    JSCanvas::RegisterObject(cx);
    JSImage::RegisterObject(cx);
    JSTextStyle::RegisterObject(cx);
    JSParagraph::RegisterObject(cx);
    JSBackgroundEffect::RegisterObject(cx);
    JSAnimation::RegisterObject(cx);
    JSBoxStyle::RegisterObject(cx);
    JSDisplayTree::RegisterAllObjects(cx);
    JSImageData::RegisterObject(cx);
    JSNML::RegisterObject(cx);
#ifdef NIDIUM_AUDIO_ENABLED
    JSAudio::RegisterAllObjects(cx);
    JSVideo::RegisterAllObjects(cx);
#endif
#ifdef NIDIUM_WEBGL_ENABLED
    JSWebGLRenderingContext::RegisterAllObjects(cx);
#endif
    v8::Local<v8::Object> docObj = JSDocument::RegisterObject(cx);
    m_JSWindow = JSWindow::RegisterObject(cx, width, height, docObj);
#ifdef NIDIUM_WEBGPU
    JSWebGPU::RegisterObject(cx);
#endif

    JSProcess::RegisterObject(cx, m_UI->m_Argv, m_UI->m_Argc, 0);
}

void Context::setWindowSize(int w, int h)
{
    assert(m_UI != NULL);

    m_SizeDirty = true;
    /* OS window */
    m_UI->setWindowSize((int)w, (int)h);
    /* Root canvases */
    if (!m_UI->hasFixedSize()) {
        this->sizeChanged(w, h);
    }
}

void Context::deviceLost()
{
#ifdef NIDIUM_GRAPHITE
    m_Moving.clear();
    m_KeptTextures->forget();
    m_VerifySurface.reset();

    SkiaGPU *gpu = SkiaContext::ReplaceGrContext(this);

    Graphics::CanvasContext::DeviceLost();

    if (gpu) {
        m_ContextCache.recover(gpu);
    }

#ifdef NIDIUM_AUDIO_ENABLED
    AV::Video::DeviceLost();
#endif

    this->forceDraw();
    this->requestFrame();
#endif
}

/* What is on a pixel but for the precision of the numbers (a place in points, with a scale of 175%) is on it */
static float OnPixel(float at)
{
    const float pixel = roundf(at);

    return fabsf(at - pixel) < 0.01f ? pixel : at;
}

void Context::pixelRatioChanged()
{
    const float ratio = Interface::SystemInterface::GetInstance()->backingStorePixelRatio();

    m_Moving.clear();
    m_KeptTextures->forget();
    CanvasHandler::SetLayoutRatio(ratio);
    Graphics::CanvasContext::PixelRatioChanged();

    this->forceDraw();
    this->requestFrame();
}

void Context::setWindowFrame(int x, int y, int w, int h)
{
    assert(m_UI != NULL);

    m_SizeDirty = true;
    /* OS window */
    m_UI->setWindowFrame(static_cast<int>(x), static_cast<int>(y),
                         static_cast<int>(w), static_cast<int>(h));
    /* Root canvases */
    if (!m_UI->hasFixedSize()) {
        this->sizeChanged(w, h);
    }
}

void Context::sizeChanged(int w, int h)
{
    assert(m_UI != NULL);

    if (!m_SizeDirty) {
        return;
    }

    m_SizeDirty = false;

    /* Skia GL */
    this->getRootHandler()->setSize(static_cast<int>(w), static_cast<int>(h));

    /* Redraw */
    m_UI->refresh();
}

void Context::createDebugCanvas()
{
    Canvas2DContext *context
        = static_cast<Canvas2DContext *>(m_RootHandler->getContext());
    static const int DEBUG_HEIGHT = 60;
    m_DebugHandler = new CanvasHandler(NAN, NAN, this);
    Canvas2DContext *ctx2d
        = new Canvas2DContext(m_DebugHandler, 1,
                              1, NULL, false);
    m_DebugHandler->setContext(ctx2d);
    ctx2d->setGLState(this->getGLState());

    m_RootHandler->addChild(m_DebugHandler);

    m_DebugHandler->setPropHeight(DEBUG_HEIGHT);
    m_DebugHandler->setPropRight(0);
    m_DebugHandler->setPropLeft(0);
    m_DebugHandler->setPropBottom(0);
    m_DebugHandler->setPositioning(CanvasHandler::COORD_ABSOLUTE);
    m_DebugHandler->setPropOpacity(0.8);
    m_DebugHandler->setPointerEvents(CanvasHandler::kPointerEvents_None);
    ctx2d->getSkiaContext()->setFontType("monospace");
}

void Context::postDraw()
{
    if (JSDocument::m_ShowFPS && m_DebugHandler) {

        SkiaContext *s = (static_cast<Canvas2DContext *>(m_DebugHandler->getContext())
                   ->getSkiaContext());

        s->setFillColor(0xFF000000u);

        s->drawRect(0, 0, m_DebugHandler->getComputedWidth(),
                    m_DebugHandler->getComputedHeight(), 0);
        s->setFillColor(0xFFEEEEEEu);

        s->drawTextf(5, 12, "nidium build %s %s", __DATE__, __TIME__);
        s->drawTextf(5, 25, "Frame: %lld (%lldms)", m_Stats.nframe,
                     m_Stats.lastdifftime / 1000000LL);
        s->drawTextf(5, 38, "Time : %lldns",
                     m_Stats.lastmeasuredtime - m_Stats.starttime);
        s->drawTextf(5, 51, "FPS  : %.2f (%d/%d/%d)", m_Stats.fps,
                     m_Stats.composed, m_Stats.repaint, m_Stats.resize);

        s->setLineWidth(0.0);

        for (int i = 0; i < sizeof(m_Stats.samples) / sizeof(float); i++) {
            // s->drawLine(300 + i * 3, 55, 300 + i * 3, (40 / 60) *
            // m_Stats.samples[i]);
            s->setStrokeColor(0xFF004400u);
            s->drawLine(m_DebugHandler->getComputedWidth() - 20 - i * 3, 55,
                        m_DebugHandler->getComputedWidth() - 20 - i * 3, 20.f);
            s->setStrokeColor(0xFF00BB00u);
            s->drawLine(
                m_DebugHandler->getComputedWidth() - 20 - i * 3, 55,
                m_DebugHandler->getComputedWidth() - 20 - i * 3,
                nidium_min(60 - ((40.f / 62.f)
                                 * static_cast<float>(m_Stats.samples[i])),
                           55));
        }
        // s->setLineWidth(1.0);

        // s->translate(10, 10);
        // sprintf(fps, "%d fps", currentFPS);
        // s->system(fps, 5, 10);
        s->flush();
        m_DebugHandler->bringToFront();
    }
}

/* TODO, move out */
void Context::callFrame()
{
    assert(m_JSWindow != NULL);

    uint64_t tmptime = m_FrameTime ? m_FrameTime : Utils::GetTick();
    m_FrameTime      = 0;

    /*
        The time of a frame never goes back, as on the web. It would : the display tells
        when its frame will be shown, which is after now, and a frame that isn't one of the
        display (the window resized by the user) is told now; and a tick that waited (the
        system keeps the loop for as long as an edge of the window is dragged, frames run
        from there meanwhile) goes on with the time it had before. What counts the time
        between two frames would find it negative, by seconds.
    */
    if (tmptime < m_LastFrameTime) {
        tmptime = m_LastFrameTime;
    }

    m_LastFrameTime = tmptime;
    m_Stats.nframe++;

    m_Stats.lastdifftime     = tmptime - m_Stats.lastmeasuredtime;
    m_Stats.lastmeasuredtime = tmptime;

    /* convert to ms */
    m_Stats.cumultimems += (float)m_Stats.lastdifftime / 1000000.f;
    m_Stats.cumulframe++;

    /* Sample every 1000ms */
    if (m_Stats.cumultimems >= 1000.f) {
        m_Stats.fps = 1000.f/(float)(m_Stats.cumultimems/(float)m_Stats.cumulframe);
        m_Stats.cumulframe = 0;
        m_Stats.cumultimems = 0.f;

        memmove(&m_Stats.samples[1], m_Stats.samples, sizeof(m_Stats.samples)-sizeof(float));

        m_Stats.samples[0] = m_Stats.fps;
    }

    /* What is animated has its value of this frame when the callbacks run */
    Animation::Frame(tmptime);
    m_JSWindow->callFrameCallbacks(tmptime);
}


/*
    Frames drawn once the activity stopped : what a frame changes can need
    the next one (a layout read back by a script, a resize handled by the
    canvases at the next frame).
*/
#define NIDIUM_FRAMES_AFTER_ACTIVITY 3

void Context::requestFrame()
{
    m_FramesNeeded = NIDIUM_FRAMES_AFTER_ACTIVITY;
}

bool Context::isWindowDragAt(double x, double y) const
{
    if (m_UI->isResizeEdge(x, y)) {
        return false;
    }

    /* The last canvas drawn at this point is the one that shows there */
    for (auto region = m_DragRegions.rbegin(); region != m_DragRegions.rend(); ++region) {
        if (region->rect.contains(x, y)) {
            return region->drag;
        }
    }

    return false;
}

void Context::setWindowButtons(const Graphics::BoxWindowButtons *buttons, bool automatic)
{
    if (!buttons) {
        delete m_ButtonsHandler;
        m_ButtonsHandler = nullptr;
        this->requestFrame();
        return;
    }

    const bool dark = m_Buttons.dark;

    if (!m_ButtonsHandler) {
        using Buttons = Graphics::BoxWindowButtons;

        m_ButtonsHandler = new CanvasHandler(NAN, NAN, this);
        m_ButtonsHandler->setPointerEvents(CanvasHandler::kPointerEvents_None);
        m_ButtonsHandler->setPositioning(CanvasHandler::COORD_ABSOLUTE);
        m_ButtonsHandler->setPropWidth(Buttons::kWidth * Buttons::kCount);
        m_ButtonsHandler->setPropHeight(Buttons::kHeight);
        m_ButtonsHandler->setPropTop(0);
        m_ButtonsHandler->setPropRight(0);
        m_RootHandler->addChild(m_ButtonsHandler);
        this->requestFrame();
    } else if (buttons->dark == dark || automatic) {
        Graphics::BoxWindowButtons same = *buttons;

        same.dark = dark;

        if (same == m_Buttons && automatic == m_ButtonsAutomatic) {
            return;
        }
    }

    m_Buttons          = *buttons;
    m_ButtonsAutomatic = automatic;

    if (automatic) {
        m_Buttons.dark = dark;
    }

    this->paintWindowButtons();
}

void Context::paintWindowButtons()
{
    auto content = std::make_shared<Graphics::BoxContent>();

    content->buttons = std::make_shared<Graphics::BoxWindowButtons>(m_Buttons);
    m_ButtonsHandler->setBox(nullptr, nullptr, std::move(content));
    this->requestFrame();
}

void Context::paintedUnderButtons(const Graphics::Rect &rect, uint32_t color)
{
    if (!m_ButtonsHandler || SkColorGetA(color) < 128) {
        return;
    }

    /* The middle of them */
    const float x = m_UI->getWidth() - Graphics::BoxWindowButtons::kWidth * Graphics::BoxWindowButtons::kCount / 2;
    const float y = Graphics::BoxWindowButtons::kHeight / 2;

    if (rect.contains(x, y)) {
        m_UnderButtons = color;
    }
}

bool Context::needsFrame()
{
    /* NIDIUM_CONTINUOUS_FRAMES=1 draws every frame, as it used to */
    static const bool continuous = getenv("NIDIUM_CONTINUOUS_FRAMES") != nullptr;

    /* Without what the hooks of the layout ran when they had nothing to do */
    uint64_t entryCount   = Binding::JSAutoEntry::Count() - (m_JSWindow ? m_JSWindow->idleEntries() : 0);
    uint64_t messageCount = Core::Messages::HandledCount();

    if (continuous || entryCount != m_FrameEntryCount
        || messageCount != m_FrameMessageCount || m_SizeDirty
        || (m_JSWindow && m_JSWindow->hasFrameCallbacks())
        || Animation::NeedsFrame(Utils::GetTick())
        || std::any_of(m_DisplayTrees.begin(), m_DisplayTrees.end(),
                       [](DisplayTree *tree) { return tree->needsFrame(Utils::GetTick()); })) {
        this->requestFrame();
    }

    m_FrameEntryCount   = entryCount;
    m_FrameMessageCount = messageCount;

    if (m_FramesNeeded == 0) {
        return false;
    }

    m_FramesNeeded--;

    return true;
}

uint64_t Context::nextFrame() const
{
    const uint64_t now = Utils::GetTick();
    uint64_t next      = Animation::NextFrame(now);

    for (const DisplayTree *tree : m_DisplayTrees) {
        next = std::min(next, tree->nextFrame(now));
    }

    return next;
}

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

/*
    What the mouse, the wheel and the fingers did since the last frame, before anything of this one : what an application changes
    when it hears it is in the picture that follows, as in a browser. Each event is for the canvas at the top of the ones
    under it, where the last layout put them (CanvasHandler::hit()).

    A button that is held keeps the mouse : the window still gets what it does when it goes out
    of it (SDL captures the mouse while a button is down), but no canvas is there. These moves,
    and the release, are for the canvas that was pressed, with the place they have : a scroll bar
    that is dragged further than the edge of the window, a selection, a slider go on.

    The scrolls of a gesture that goes on are for the canvas it started on, wherever the mouse is now (out of the window too).
*/
void Context::triggerEvents()
{
    /* What is asked for meanwhile is for the next frame */
    for (size_t count = m_InputHandler.count();
         count > 0 && m_InputHandler.count() > 0; count--) {
        InputHandler::Taken taken(&m_InputHandler);
        InputEvent &ev = taken.event;

        if (ev.getType() == InputEvent::kScroll_type
            && (ev.m_data[6] & InputEvent::kScrollFlag_Gesture)
            && ev.m_data[4] != InputEvent::kScrollState_start) {
            if (CanvasHandler *target
                = m_InputHandler.getCurrentScrollHandler()) {
                ev.m_data[5] = 1; // consumed
                target->scrollFromEvent(&ev);
            }
        }

        CanvasHandler::Hit hit;

        m_RootHandler->hit(ev.m_x, ev.m_y, 0, 0, true, &hit);

        ev.m_Handler = hit.top;
        ev.m_Under   = hit.under;

        const bool held
            = ev.getType() == InputEvent::kMouseMove_Type
              || (ev.getType() == InputEvent::kMouseClickRelease_Type
                  && ev.m_data[0] == 1);

        if (!ev.m_Handler && held) {
            ev.m_Handler = m_InputHandler.getCurrentClickedHandler();
        }

        if (ev.m_Handler) {
            ev.m_Handler->handleEvent(&ev);
        }
    }
}

void Context::bouncing(CanvasHandler *canvas, bool goes)
{
    std::erase(m_Bouncing, canvas);

    if (goes) {
        m_Bouncing.push_back(canvas);
        this->requestFrame();
    }
}

void Context::bounce()
{
    if (m_Bouncing.empty()) {
        return;
    }

    const uint64_t now = Utils::GetTick();

    bool goes          = false;

    std::erase_if(m_Bouncing, [now, &goes](CanvasHandler *canvas) {
        if (canvas->isBounceHeld()) {
            /* Where the fingers left it : nothing to draw until they move */
            return false;
        }

        goes = true;

        return !canvas->stepBounce(now);
    });

    if (goes) {
        this->requestFrame();
    }
}

void Context::letGo(const CanvasHandler *but)
{
    for (CanvasHandler *canvas : m_Bouncing) {
        if (canvas != but) {
            canvas->releaseBounce();
        }
    }
}

/*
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
    SkRect box = SkRect::MakeEmpty();
    /* The pixels a point of its canvas has, for the effect */
    SkVector ofPoint = { 1, 1 };
    /* The pixels under it that the effect reads, empty when it reads none, and what they are made of (0 : unknown) */
    SkIRect backdrop = SkIRect::MakeEmpty();
    uint64_t under = 0;
};

/*
    What frame() fills, kept from one to the next : hundreds of KB for a window that has a thousand boxes. It's taken out
    while it's used : a frame can come in another (a dialog that a listener opens).
*/
struct Context::FrameLists
{
    std::vector<ComposeContext> canvases;
    std::vector<Composed> composed;
    std::vector<Composition> composition;
    std::vector<SkCanvas::ImageSetEntry> images;
};

class Context::TakenLists
{
public:
    explicit TakenLists(std::unique_ptr<FrameLists> &from)
        : m_From(from), m_Lists(from ? std::move(from) : std::make_unique<FrameLists>())
    {
    }

    ~TakenLists()
    {
        m_Lists->canvases.clear();
        m_Lists->composed.clear();
        m_Lists->composition.clear();
        m_Lists->images.clear();
        m_From = std::move(m_Lists);
    }

    FrameLists *operator->() const
    {
        return m_Lists.get();
    }

private:
    std::unique_ptr<FrameLists> &m_From;
    std::unique_ptr<FrameLists> m_Lists;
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
        const Composition &shown = m_Drawn[one.index];
        CanvasContext *context   = one.canvas->m_Context;

        if (context != one.context) {
            return false;
        }

        if (one.effect != 0) {
            const BackgroundEffect *effect = one.canvas->getBackgroundEffect();

            if (!effect || effect->version() != one.effect) {
                return false;
            }
        }

        if (!context || one.canvas->isBox()) {
            continue;
        }

        CanvasContext::Composed info;
        bool flat;

        context->markFrame(this->getCurrentFrame());

        if (sk_sp<SkPicture> picture = context->composePicture(
                one.translucent ? 0.5 : 1, &flat, one.larger)) {
            if (!(shown.kind & 2) || shown.content != picture->uniqueID()) {
                return false;
            }
        } else if (sk_sp<SkImage> image = context->composeImage(&info)) {
            if (!(shown.kind & 4) || shown.content != info.content
                || shown.width != image->width()
                || shown.height != image->height() || shown.x != info.origin.x()
                || shown.y != info.origin.y()) {
                return false;
            }
        } else if (!info.empty || !(shown.kind & 8)) {
            return false;
        }
    }

    return true;
}

bool Context::frame(bool draw)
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

    LayerizeContext ctx;
    Canvas2DContext *rootctx;
    TakenLists lists(m_FrameLists);
    std::vector<ComposeContext> &compList = lists->canvases;

    ctx.reset();

    rootctx = (Canvas2DContext *)m_RootHandler->m_Context;

    assert(m_UI != NULL);

    m_FrameCount++;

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
    if (draw) {
        this->postDraw();
    }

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

    /* NIDIUM_VERIFY_REDRAW=1 goes through the canvases all the same, to compare */
    static const bool verifyRest = getenv("NIDIUM_VERIFY_REDRAW") != nullptr;
    const SkISize windowSize
        = rootctx->getSkiaContext()->getCanvas()->getBaseLayerSize();
    const bool atRest = draw && !continuous && this->isAtRest(windowSize);

    m_Walk++;

    if (atRest && !verifyRest) {
        m_RootHandler->m_MousePosition.consumed = true;
        m_RootHandler->m_MousePosition.xrel     = 0;
        m_RootHandler->m_MousePosition.yrel     = 0;
        KeptTextures::Rested();

        return this->endFrame(false);
    }

    /* The textures of the records that left the window go back to Skia */
    CanvasRecord::Sweep(m_DrawnWidth, m_DrawnHeight);

    m_WalkedFrames++;
    m_AtRest.known = false;

    /* (what a listener changes during the walk is for the next one) */
    const uint64_t changes = CanvasHandler::Changes();

    /* Build the composition list, and the list of what shows for isWindowDragAt() */
    m_DragRegions.clear();
    m_DragArea = SkRect::MakeEmpty();
    m_Scopes.clear();
    m_Groups.clear();
    m_Units.clear();
    m_Placement++;
    m_Walking = true;
    m_UnderButtons = m_WindowBackground;
    m_KeptTextures->startFrame(
        m_WalkedFrames, this->getCurrentFrame(),
        Interface::SystemInterface::GetInstance()->backingStorePixelRatio());
    m_RootHandler->layerize(ctx, compList, draw, getCurrentFrame());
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

    const auto mix      = Mix;
    const auto mixFloat = MixFloat;

    float ratio = Interface::SystemInterface::GetInstance()->backingStorePixelRatio();

    std::vector<Composed> &composed       = lists->composed;
    std::vector<Composition> &composition = lists->composition;
    /* Every canvas tells whether its pixels changed */
    bool known = true;

    composed.resize(compList.size());
    composition.reserve(compList.size());
    m_AtRest.asked.clear();

    for (Group &group : m_Groups) {
        /* Alone, it's drawn with its opacity. A few that don't touch each other too : it's known once they are placed */
        group.live = group.end - group.first > 1;
    }

    this->measureScopes(ratio);

    for (size_t i = 0; i < compList.size(); i++) {
        const ComposeContext &com = compList[i];
        CanvasContext *canvasctx  = com.handler->m_Context;
        Composed &item            = composed[i];
        /* The records that would be drawn in a layer of their own keep an image */
        const int in         = com.group;
        const bool translucent = com.opacity < 1 || (in >= 0 && m_Groups[in].end - m_Groups[in].first <= kApart);
        SkRect area               = SkRect::MakeEmpty();

        Composition key = { canvasctx ? static_cast<const void *>(canvasctx) : com.handler, 0, 0, com.left, com.top,
                            static_cast<float>(com.opacity), { 0, 0, 0, 0 }, 0, 0, 0, 0,
                            { 0, 0, 0, 0 } };

        for (int g = com.group; g >= 0; g = m_Groups[g].outer) {
            key.opacity *= m_Groups[g].opacity;
            key.group = mixFloat(mix(key.group, reinterpret_cast<uintptr_t>(m_Groups[g].canvas)), m_Groups[g].opacity);
        }

        if (com.needClip) {
            key.clip[0] = com.clip.m_fLeft;
            key.clip[1] = com.clip.m_fTop;
            key.clip[2] = com.clip.m_fRight;
            key.clip[3] = com.clip.m_fBottom;
            key.kind    = 1;

            if (com.scope) {
                /* It can be turned, or between two pixels */
                item.clip = SkRect::MakeLTRB(com.clip.m_fLeft * ratio, com.clip.m_fTop * ratio,
                                             com.clip.m_fRight * ratio, com.clip.m_fBottom * ratio);
            } else {
                /* Whole pixels, as a scissor */
                item.clip = SkRect::MakeLTRB(
                    roundf(com.clip.m_fLeft * ratio), roundf(com.clip.m_fTop * ratio),
                    roundf(com.clip.m_fRight * ratio), roundf(com.clip.m_fBottom * ratio));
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
            key.transform = com.scope->id;
            toWindow          = com.scope->pixels;
            const float scale = com.scope->scale;

            larger = larger || scale > 1.001f || scale < 0.5f;
        }

        if (const float corner = com.kept ? 0 : com.handler->innerCorner();
            corner > 0) {
            const float coating = com.handler->p_Coating;

            key.corner   = corner;
            item.rounded = SkRRect::MakeRectXY(
                SkRect::MakeXYWH((com.left + coating) * ratio, (com.top + coating) * ratio,
                                 com.handler->getComputedWidth() * ratio, com.handler->getComputedHeight() * ratio),
                corner * ratio, corner * ratio);
        }

        if (com.kept) {
            const KeptTexture &kept = *com.kept;

            key.kind |= 16;
            key.content = kept.image->uniqueID();
            item.image  = kept.image;
            item.src
                = SkRect::MakeIWH(kept.image->width(), kept.image->height());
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
            item.empty  = true;
            key.kind   |= 8;
            key.content = 1;
        } else if ((item.picture = canvasctx->composePicture(
                        translucent ? 0.5 : 1, &item.flat, larger))) {
            /* Another record each time something is drawn */
            key.kind |= 2;
            key.content = item.picture->uniqueID();

            if (com.scope) {
                item.inside = com.handler->drawsInside(item.picture.get(), false);
            }

            /* Nothing out of the surface it would have */
            area = item.picture->cullRect().makeOffset(com.left * ratio, com.top * ratio);

            if (com.needClip && !com.scope && !area.intersect(item.clip)) {
                area.setEmpty();
            }
        } else {
            CanvasContext::Composed info;

            if ((item.image = canvasctx->composeImage(&info))) {
                key.kind |= 4;
                key.content = info.content;
                key.x       = info.origin.x();
                key.y       = info.origin.y();
                key.width   = item.image->width();
                key.height  = item.image->height();

                const bool stretched = com.handler->hasSurfaceSize();

                item.src = SkRect::MakeIWH(item.image->width(), item.image->height());
                item.dst = com.handler->imageRect(item.image.get(), info.origin, ratio)
                               .makeOffset(stretched ? com.left * ratio : OnPixel(com.left * ratio),
                                           stretched ? com.top * ratio : OnPixel(com.top * ratio));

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
                        item.src = SkRect::MakeXYWH((visible.left() - item.dst.left()) * stretchX,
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
                item.empty  = true;
                key.kind   |= 8;
                key.content = 1;
            }
        }

        if (key.content == 0) {
            known = false;
        }

        if (!com.kept) {
            const BackgroundEffect *effect = com.handler->getBackgroundEffect();

            if (effect || (canvasctx && !com.handler->isBox())) {
                m_AtRest.asked.push_back({ com.handler, canvasctx, i,
                                           effect ? effect->version() : 0,
                                           translucent, larger });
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

        if (const BackgroundEffect *effect
            = com.kept ? nullptr : com.handler->getBackgroundEffect()) {
            const SkRect box = SkRect::MakeXYWH((com.left + com.handler->p_Coating) * ratio,
                                                (com.top + com.handler->p_Coating) * ratio,
                                                com.handler->getComputedWidth() * ratio,
                                                com.handler->getComputedHeight() * ratio);
            const float spread = static_cast<float>(effect->spread() * ratio);
            /* Where it's drawn */
            const SkRect whole = box.makeOutset(spread, spread);
            SkRect visible     = whole;
            const bool clipped = com.needClip && !visible.intersect(item.clip);

            item.ofPoint = { ratio, ratio };

            if (com.scope) {
                item.ofPoint
                    = BackgroundEffect::Pixels(com.scope->toWindow) * ratio;
            }

            /* A blur that can't be seen from that far does nothing */
            const bool reads = effect->readsBackdrop(item.ofPoint);

            if (com.scope) {
                visible = toWindow.mapRect(visible);
            }

            if (!clipped && (reads || effect->hasShader())
                && visible.intersect(SkRect::Make(windowSize))) {
                item.effect = effect;
                item.box    = box;
                key.effect  = mix(effect->version(), 1);

                for (float value : { box.left(), box.top(), box.width(), box.height(),
                                     static_cast<float>(com.handler->getBackgroundRadius()) }) {
                    key.effect = mixFloat(key.effect, value);
                }

                key.effect = mix(key.effect, key.transform);

                const SkIRect around = visible.roundOut().makeOutset(1, 1);

                item.bounds.join(around);
                key.effectBounds[0] = around.left();
                key.effectBounds[1] = around.top();
                key.effectBounds[2] = around.right();
                key.effectBounds[3] = around.bottom();

                if (reads) {
                    item.backdrop = (com.scope ? toWindow.mapRect(whole) : whole).roundOut();
                    (void)item.backdrop.intersect(SkIRect::MakeSize(windowSize));
                }
            }
        }

        composition.push_back(key);
    }

    std::erase_if(m_Moving, [this](const auto &one) { return one.second.frame != m_FrameCount; });

    if (!m_Groups.empty()) {
        /* What reads the window, or draws on it by itself, can't be in a layer : each has the opacity, all the way up */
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

    if (!m_Units.empty()) {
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

    if (!m_Moving.empty()) {
        /* Something has to see that it doesn't move anymore */
        this->requestFrame();
    }

    if (!m_Groups.empty()) {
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

    for (Unit &unit : m_Units) {
        unit.opacity = unit.group >= 0 ? m_Groups[unit.group].opacity * OpacityIn(m_Groups, m_Groups[unit.group].outer, -1)
                                       : OpacityIn(m_Groups, unit.outer, -1);

        for (size_t i = unit.first; i < unit.end; i++) {
            composition[i].moving = mixFloat(unit.content, unit.moving->scale);
        }
    }

    /*
        What the effects read : everything that was drawn there before them. The same canvases with the same pixels at the
        same place give the same backdrop, that its canvas kept (and what is drawn over it, or next to it, doesn't matter).

        The list is in the order of the tree, so the ones next to each other are close in the window : an effect only looks at the
        blocks of it that have something where it reads.
    */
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

        for (size_t j = 0; sure && j < i; j++) {
            if (j % kBlock == 0 && j / kBlock < blocks.size()
                && !SkIRect::Intersects(read, blocks[j / kBlock])) {
                j += kBlock - 1;
                continue;
            }

            const Composition &before = composition[j];

            if (before.content == 0) {
                sure = false;
                break;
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
                continue;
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
        }

        composition[i].effect = mix(composition[i].effect, under);
        item.under            = sure ? under : 0;
    }

    /*
        The pixels that differ between two frames : where the canvases that
        changed (content, place, clip, opacity), came or went were and are.
        False when it can't be told : the order of the canvases changed.
        The ones before |first| are the same.
    */
    auto damageBetween = [](const std::vector<Composition> &before,
                            const std::vector<Composition> &after, size_t first,
                            SkRegion *out) {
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

        for (size_t i = first; aligned && i < before.size(); i++) {
            aligned = before[i].context == after[i].context;
        }

        if (aligned) {
            for (size_t i = first; i < before.size(); i++) {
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

            for (const Composition &item : after) {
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
    };

    /*
        The same canvases with the same pixels at the same place : the window
        already shows this frame. Nothing is drawn, and nothing is presented :
        JS code that changes nothing of what is displayed (a timer, drawing on
        a hidden canvas) costs the layout and this list, not a frame.
    */
    bool sameSize = windowSize.width() == m_DrawnWidth && windowSize.height() == m_DrawnHeight;
    /* The first canvas that isn't what it was */
    const size_t changed = std::mismatch(composition.begin(), composition.end(),
                                         m_Drawn.begin(), m_Drawn.end())
                               .first
                           - composition.begin();
    bool same = known && !m_ForceDraw && draw && sameSize
                && changed == composition.size() && changed == m_Drawn.size();
    bool drawn    = !same || m_DrawnTimes < NIDIUM_FRAMES_TO_FILL_WINDOW || continuous;

    if (atRest && !same) {
        /* (what is still for a few frames is kept in a texture : the same picture) */
        const bool other
            = composition.size() != m_Drawn.size()
              || !std::equal(composition.begin(), composition.end(),
                             m_Drawn.begin(),
                             [](const Composition &a, const Composition &b) {
                                 return a == b
                                        || (a.context == b.context
                                            && ((a.kind ^ b.kind) & 6) == 6);
                             });

        if (other) {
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

    if (drawn && !same && known && !m_ForceDraw && draw && sameSize && !continuous && !noPartial
        && m_DrawnTimes > 0) {
        whole = !damageBetween(m_Drawn, composition, changed, &damage);

        if (!whole && damage.isEmpty()) {
            /* What changed has no pixel in the window (out of its clip, no size) */
            m_Drawn.swap(composition);
            drawn = false;
        }
    }
#endif

    if (drawn) {
        m_DrawnTimes = same ? m_DrawnTimes + 1 : 1;
        m_Drawn.swap(composition);
        m_ForceDraw  = false;
        m_DrawnFrameCount++;

        m_UI->makeMainGLCurrent();

        /*
            The parts of the window to draw : none means all of it.

            With a WindowRenderer the window has a few images, used in turn,
            and each one keeps what was drawn in it : the one this frame draws
            in shows the window as it was 2 or 3 frames ago. What has to be
            drawn in it is what changed since, which each image accumulates
            (WindowRenderer::addDamage()). The rest is left as it is : the
            canvases that aren't in these parts aren't drawn at all.
        */
        std::vector<SkIRect> areas;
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
        rootctx->getSkiaContext()->useNextWindowSurface(&redraw);
#endif
        SkCanvas *rootCanvas = rootctx->getSkiaContext()->getCanvas();
        SkISize size         = rootCanvas->getBaseLayerSize();
        SkIRect window       = SkIRect::MakeSize(size);

        m_DrawnWidth  = size.width();
        m_DrawnHeight = size.height();

#ifdef NIDIUM_WINDOW_RENDERER
        if (renderer && !whole && size == windowSize) {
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

        /*
            The textures of what moves, the first time or when it changed. The ones of a frame are in one image, in rows :
            hundreds of small ones are drawn at once, and a texture for each would be a pass, then a draw.
        */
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

        /*
            Compose the canvases on |canvas|, the framebuffer of the window :
            all of it, or only its |area|. Skia draws them, each run of
            canvases as one set of images (one flush for the frame), but for
            the ones with their own OpenGL program (a shader, WebGL) that are
            drawn directly : Skia is flushed before and gets its state back
            after.
        */
        auto compose = [&](SkCanvas *canvas, const SkIRect *area, bool fresh = false) {
            std::vector<SkCanvas::ImageSetEntry> &images = lists->images;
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

            for (size_t i = 0; i < compList.size(); i++) {
                while (next < m_Units.size() && m_Units[next].end <= i) {
                    next++;
                }

                if (next < m_Units.size() && m_Units[next].first == i && m_Units[next].moving->image) {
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
                        const SkRect clip = SkRect::MakeLTRB(unit.clip.m_fLeft * ratio, unit.clip.m_fTop * ratio,
                                                             unit.clip.m_fRight * ratio, unit.clip.m_fBottom * ratio);

                        /* Whole pixels when it isn't in a transform, as for the others */
                        canvas->clipRect(unit.scope ? clip : SkRect::Make(clip.round()), unit.scope != nullptr);
                    }

                    canvas->drawImageRect(moving.image,
                                          SkRect::MakeXYWH(moving.place.x(), moving.place.y(), moving.bounds.width() * moving.scale,
                                                           moving.bounds.height() * moving.scale),
                                          moving.bounds, SkSamplingOptions(SkFilterMode::kLinear), &paint,
                                          SkCanvas::kStrict_SrcRectConstraint);
                    canvas->restore();

                    m_Stats.composed++;
                    i = unit.end - 1;

                    continue;
                }

                const ComposeContext &com = compList[i];
                CanvasContext *canvasctx  = com.handler->m_Context;
                const Composed &item      = composed[i];

                if (area && !Meet(item.bounds, *area)) {
                    /* Not in this part of the window */
                    continue;
                }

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

                    continue;
                }

                if (item.empty) {
                    continue;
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

                    continue;
                }

                if (item.image) {
                    if (item.hidden) {
                        continue;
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

                        continue;
                    }

                    /* Between two pixels the edges are smoothed */
                    bool aligned = item.dst.left() == roundf(item.dst.left())
                                   && item.dst.top() == roundf(item.dst.top());

                    images.emplace_back(item.image, item.src, item.dst,
                                        static_cast<float>(com.opacity),
                                        aligned ? SkCanvas::kNone_QuadAAFlags
                                                : SkCanvas::kAll_QuadAAFlags);

                    continue;
                }

                drawImages();

                /* What Skia still has to draw : on the canvas, then on the window */
                canvasctx->flush();
                rootctx->flush();
                rootctx->resetGLContext();
#ifdef NIDIUM_WINDOW_RENDERER
                /* Nothing has an OpenGL program */
                continue;
#endif
                /* We draw on the UI fbo */
                glBindFramebuffer(GL_FRAMEBUFFER, 0);

                canvasctx->preComposeOn(rootctx, com.left, com.top, com.opacity,
                                        com.scope, com.needClip ? &com.clip : nullptr);

                /* The state of OpenGL isn't the one Skia left */
                rootctx->getSkiaContext()->resetGrBackendContext();
            }

            drawImages();
            layers.leave();
            canvas->restore();
        };

        m_Stats.composed = 0;

        if (areas.empty()) {
            compose(rootCanvas, nullptr);
            m_PixelsDrawn += static_cast<uint64_t>(size.width()) * size.height();
        } else {
            for (const SkIRect &area : areas) {
                compose(rootCanvas, &area);
                m_PixelsDrawn += static_cast<uint64_t>(area.width()) * area.height();
            }

            m_PartialFrameCount++;
        }

        rootctx->flush();

#ifdef NIDIUM_WINDOW_RENDERER
        /*
            NIDIUM_VERIFY_REDRAW=1 : each frame that drew a part of the window
            is compared with the whole window drawn apart. They must be the
            same picture, a difference is a part that should have been drawn.
        */
        static const bool verify = getenv("NIDIUM_VERIFY_REDRAW") != nullptr;

        if (verify && !areas.empty()) {
            sk_sp<SkSurface> shown = rootctx->getSkiaContext()->getSurface();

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

                compose(m_VerifySurface->getCanvas(), nullptr, true);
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
    }

    /* Something isn't finished, that only a frame like this one goes on with */
    const bool more
        = draw
          && (m_KeptTextures->finishFrame(
                  rootctx->getSkiaContext()->getCanvas()->imageInfo())
              || CanvasRecord::Waits());

    if (more) {
        this->requestFrame();
    }

    m_AtRest.known   = draw && known && !more;
    m_AtRest.changes = changes;
    m_AtRest.ratio   = ratio;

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

#ifndef NIDIUM_WINDOW_RENDERER
/* The shaders of the canvases are translated for the OpenGL of the window */

// From Mozilla gfx/gl/GLContext.cpp
static int GetGLSLVersion()
{
    /**
     * OpenGL 2.x, 3.x, 4.x specifications:
     *  The VERSION and SHADING_LANGUAGE_VERSION strings are laid out as
     * follows:
     *
     *    <version number><space><vendor-specific information>
     *
     *  The version number is either of the form major_number.minor_number or
     *  major_number.minor_number.release_number, where the numbers all have
     *  one or more digits.
     *
     * SHADING_LANGUAGE_VERSION is *almost* identical to VERSION. The
     * difference is that the minor version always has two digits and the
     * prefix has an additional 'GLSL ES'
     *
     *
     * OpenGL ES 2.0, 3.0 specifications:
     *  The VERSION string is laid out as follows:
     *
     *     "OpenGL ES N.M vendor-specific information"
     *
     *  The version number is either of the form major_number.minor_number or
     *  major_number.minor_number.release_number, where the numbers all have
     *  one or more digits.
     *
     *
     * Note:
     *  We don't care about release_number.
     */
    const unsigned char *tmp;
    const char *versionString;
    int err;

    /* The GLState doesn't exist yet, but the main GL context is the current one */
    glGetError();
    tmp = glGetString(GL_SHADING_LANGUAGE_VERSION);
    err = glGetError();

    if (err != GL_NO_ERROR) {
        ndm_logf(NDM_LOG_ERROR, "Context", "Failed to parse GL's major-minor version number separator.");
        return -1;
    }

    versionString = (const char *)tmp;

    if (!versionString) {
        // This happens on the Android emulators. We'll just return 100
        return 100;
    }

    const auto fnSkipPrefix = [&versionString](const char *prefix) {
        const auto len = strlen(prefix);
        if (strncmp(versionString, prefix, len) == 0) {
            versionString += len;
        }
    };

    const char kGLESVersionPrefix[] = "OpenGL ES GLSL ES";
    fnSkipPrefix(kGLESVersionPrefix);

    const char *itr   = versionString;
    char *end         = nullptr;
    auto majorVersion = strtol(itr, &end, 10);

    if (!end) {
        ndm_logf(NDM_LOG_ERROR, "Context", "Failed to parse the GL major version number.");
        return -1;
    }

    if (*end != '.') {
        ndm_logf(NDM_LOG_ERROR, "Context", "Failed to parse GL's major-minor version number separator.");
        return -1;
    }

    // we skip the '.' between the major and the minor version
    itr = end + 1;
    end = nullptr;

    auto minorVersion = strtol(itr, &end, 10);
    if (!end) {
        ndm_logf(NDM_LOG_ERROR, "Context", "Failed to parse GL's minor version number.");
        return -1;
    }

    if (majorVersion <= 0 || majorVersion >= 100) {
        ndm_logf(NDM_LOG_ERROR, "Context", "Invalid major version.");
        return false;
    }

    if (minorVersion < 0 || minorVersion >= 100) {
        ndm_logf(NDM_LOG_ERROR, "Context", "Invalid minor version.");
        return false;
    }

    return (uint32_t)majorVersion * 100 + (uint32_t)minorVersion;
}

// From Mozilla dom/canvas/WebGLShaderValidator.cpp
static ShShaderOutput GetShaderOutputVersion()
{
    int version = GetGLSLVersion();

    // nidium asks for a core profile : there is no GLSL before 1.50
    switch (version) {
        case 150:
            return SH_GLSL_150_CORE_OUTPUT;
        case 330:
            return SH_GLSL_330_CORE_OUTPUT;
        case 400:
            return SH_GLSL_400_CORE_OUTPUT;
        case 410:
            return SH_GLSL_410_CORE_OUTPUT;
        case 420:
            return SH_GLSL_420_CORE_OUTPUT;
        case 430:
            return SH_GLSL_430_CORE_OUTPUT;
        case 440:
            return SH_GLSL_440_CORE_OUTPUT;
        case 450:
            return SH_GLSL_450_CORE_OUTPUT;
        default:
            // Later than what the translator writes (4.60 : Mesa, any recent driver),
            // which reads the GLSL of the versions before
            if (version > 450) {
                return SH_GLSL_450_CORE_OUTPUT;
            }
            ndm_logf(NDM_LOG_ERROR, "Context", "Unexpected GLSL version %d.", version);
            return SH_GLSL_150_CORE_OUTPUT;
    }

}

// From Mozilla canvas/src/WebGLContextValidate.cpp
// TODO : Handle OpenGL ESJSVAL_
bool Context::initShaderLang()
{
    GLint maxVertexAttribs;
    GLint maxTextureUnits;
    GLint maxTextureSize;
    GLint maxCubeMapTextureSize;
    GLint maxRenderbufferSize;
    GLint maxTextureImageUnits;
    GLint maxVertexTextureImageUnits;
    GLint maxFragmentUniformVectors;
    GLint maxVertexUniformVectors;

    glGetIntegerv(GL_MAX_VERTEX_ATTRIBS, &maxVertexAttribs);
    glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &maxTextureUnits);

    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTextureSize);
    glGetIntegerv(GL_MAX_CUBE_MAP_TEXTURE_SIZE, &maxCubeMapTextureSize);
    glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &maxRenderbufferSize);
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &maxTextureImageUnits);
    glGetIntegerv(GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS,
                  &maxVertexTextureImageUnits);

    glGetIntegerv(GL_MAX_FRAGMENT_UNIFORM_COMPONENTS,
                  &maxFragmentUniformVectors);
    maxFragmentUniformVectors /= 4;
    glGetIntegerv(GL_MAX_VERTEX_UNIFORM_COMPONENTS, &maxVertexUniformVectors);
    maxVertexUniformVectors /= 4;

    m_ShShaderOutput = GetShaderOutputVersion();



    sh::Initialize();

    sh::InitBuiltInResources(&m_ShResources);

    m_ShResources.MaxVertexAttribs             = maxVertexAttribs;
    m_ShResources.MaxVertexUniformVectors      = maxVertexUniformVectors;
    m_ShResources.MaxVaryingVectors            = 16;
    m_ShResources.MaxVertexTextureImageUnits   = maxVertexTextureImageUnits;
    m_ShResources.MaxCombinedTextureImageUnits = maxTextureImageUnits;
    m_ShResources.MaxTextureImageUnits         = maxTextureImageUnits;
    m_ShResources.MaxFragmentUniformVectors    = maxFragmentUniformVectors;
    m_ShResources.MaxDrawBuffers               = 1;

    m_ShResources.FragmentPrecisionHigh = 1;

    // FIXME : Check if extension is supported and enable or not
    m_ShResources.OES_standard_derivatives = 1;
    m_ShResources.OES_EGL_image_external   = 0;
    m_ShResources.EXT_shader_texture_lod   = 1;

    return true;
}
#endif

void Context::initHandlers(int width, int height)
{
    assert(m_UI != NULL);

    m_RootHandler = new CanvasHandler(width, height, this);

    m_RootHandler->setPositioning(CanvasHandler::COORD_RELATIVE);

    m_RootHandler->setContext(
        new Canvas2DContext(m_RootHandler, width, height, m_UI));
    m_RootHandler->getContext()->setGLState(this->getGLState());
}

bool Context::WriteStructuredCloneOp(v8::Isolate *cx,
                                     v8::ValueSerializer *w,
                                     v8::Local<v8::Object> obj,
                                     void *closure)
{
    if (!JSImageData::InstanceOf(obj)) {
        return false;
    }

    v8::Local<v8::Value> iwidth, iheight, idata;
    uint8_t *bytes = nullptr;
    size_t length  = 0;

    if (!JSUtils::GetProperty(cx, obj, "width", &iwidth)
        || !JSUtils::GetProperty(cx, obj, "height", &iheight)
        || !JSUtils::GetProperty(cx, obj, "data", &idata)) {
        return false;
    }

    if (!iwidth->IsUint32() || !iheight->IsUint32()
        || !JSUtils::GetBufferData(idata, &bytes, &length)) {
        return false;
    }

    w->WriteUint32(NIDIUM_SCTAG_IMAGEDATA);
    w->WriteUint32(iwidth.As<v8::Uint32>()->Value());
    w->WriteUint32(iheight.As<v8::Uint32>()->Value());
    w->WriteUint32(static_cast<uint32_t>(length));
    w->WriteRawBytes(bytes, length);

    return true;
}

v8::Local<v8::Object> Context::ReadStructuredCloneOp(v8::Isolate *cx,
                                                     v8::ValueDeserializer *r,
                                                     uint32_t tag,
                                                     void *closure)
{
    if (tag != NIDIUM_SCTAG_IMAGEDATA) {
        return JSUtils::NewObject(cx);
    }

    uint32_t width, height, length;
    const void *bytes;

    /* What is read can be anything : the sizes are the ones of the bytes that are there */
    if (!r->ReadUint32(&width) || !r->ReadUint32(&height)
        || !r->ReadUint32(&length) || !r->ReadRawBytes(length, &bytes)
        || static_cast<uint64_t>(width) * height * 4 != length) {
        return {};
    }

    v8::Local<v8::ArrayBuffer> buffer
        = Binding::JSUtils::NewArrayBuffer(cx, length);

    if (buffer.IsEmpty()) {
        return {};
    }

    if (length) {
        memcpy(buffer->Data(), bytes, length);
    }

    v8::Local<v8::Value> arr = v8::Uint8ClampedArray::New(buffer, 0, length);
    v8::Local<v8::Object> dataObject
        = JSImageData::CreateObject(cx, new JSImageData());

    if (dataObject.IsEmpty()) {
        return {};
    }

    JSUtils::DefineProperty(cx, dataObject, "width", width,
                            JSPROP_PERMANENT | JSPROP_ENUMERATE
                                | JSPROP_READONLY);
    JSUtils::DefineProperty(cx, dataObject, "height", height,
                            JSPROP_PERMANENT | JSPROP_ENUMERATE
                                | JSPROP_READONLY);
    JSUtils::DefineProperty(cx, dataObject, "data", arr,
                            JSPROP_PERMANENT | JSPROP_ENUMERATE
                                | JSPROP_READONLY);

    return dataObject;
}

Context::~Context()
{
    m_VerifySurface.reset();

    m_ContextCache.emptyCache();

    delete m_ButtonsHandler;

    if (m_DebugHandler != NULL) {
        delete m_DebugHandler->getContext();
        delete m_DebugHandler;
    }

    if (m_RootHandler != NULL) {
        delete m_RootHandler->getContext();
        delete m_RootHandler;
    }

    if (m_JSWindow) {
        m_JSWindow->callFrameCallbacks(0, true);

        delete m_JSWindow;
    }

    /*
        Don't let the base class destroy the JS.
        CanvasHandler are released by the JS engine (unroot) and require
        this context to be available in their destructor.
    */
#ifdef NIDIUM_WEBGPU
    JSWebGPU::Shutdown();
#endif
    NodeMemory::Forget(v8::Isolate::GetCurrent());
    destroyJS();

    /* The next application has its own */
    FontFaces::Get()->clear();

#ifndef NIDIUM_NO_OPENGL
    /* Without OpenGL there is none */
    delete m_GLState;
#endif
    m_InputHandler.clear();

#ifndef NIDIUM_WINDOW_RENDERER
    sh::Finalize();
#endif
}

} // namespace Frontend
} // namespace Nidium
