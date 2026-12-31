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
#include "include/core/SkSurface.h"
#include "include/core/SkPicture.h"
#ifdef NIDIUM_WINDOW_RENDERER
#include "Graphics/WindowRenderer.h"
#endif

using Nidium::Core::SharedMessages;
using Nidium::Core::Path;
using Nidium::Core::Utils;

using Nidium::Interface::UIInterface;
using Nidium::Graphics::GLState;

using namespace Nidium::Graphics;
using namespace Nidium::Binding;
using namespace Nidium::IO;


namespace Nidium {
namespace Frontend {

enum
{
    NIDIUM_SCTAG_IMAGEDATA = NidiumJS::kSctag_Max,
};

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
    if (!this->initShaderLang()) {
        /* It logged what the driver gives ; this says it and ends the process */
        m_UI->applicationFailed("its window needs OpenGL 3.2 core (GLSL 1.50), "
                                "which this driver doesn't give");
        return;
    }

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
    m_Drawn.clear();
    m_DrawnSections.clear();
    m_AtRest = AtRest();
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
    m_KeptTextures->windowResized();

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
    if (!m_WindowDragSaid || m_UI->isResizeEdge(x, y)) {
        return false;
    }

    CanvasHandler::Hit hit;

    hit.any = true;
    m_RootHandler->hit(x, y, 0, 0, true, &hit);

    for (const CanvasHandler *cur = hit.top; cur; cur = cur->getParent()) {
        if (cur->getWindowDrag() != CanvasHandler::kWindowDrag_Inherit) {
            return cur->getWindowDrag() == CanvasHandler::kWindowDrag_Yes;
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
        ndm_logf(NDM_LOG_ERROR, "Context",
                 "Failed to parse GL's major-minor version number separator.");
        return -1;
    }

    versionString = (const char *)tmp;

    if (!versionString) {
        // This happened on the Android emulators (gone since) : no version to
        // read, which initShaderLang() tells apart from one below 1.50
        return -1;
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
        ndm_logf(NDM_LOG_ERROR, "Context",
                 "Failed to parse the GL major version number.");
        return -1;
    }

    if (*end != '.') {
        ndm_logf(NDM_LOG_ERROR, "Context",
                 "Failed to parse GL's major-minor version number separator.");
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
        return -1;
    }

    if (minorVersion < 0 || minorVersion >= 100) {
        ndm_logf(NDM_LOG_ERROR, "Context", "Invalid minor version.");
        return -1;
    }

    return (uint32_t)majorVersion * 100 + (uint32_t)minorVersion;
}

// From Mozilla dom/canvas/WebGLShaderValidator.cpp
static ShShaderOutput GetShaderOutputVersion(int version)
{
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
            /* Between the two : 1.50, which every later core context reads (lower was refused) */
            ndm_logf(NDM_LOG_WARN, "Context", "Unexpected GLSL version %d.",
                     version);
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

    const int glslVersion = GetGLSLVersion();

    if (glslVersion < 0) {
        /*
            A driver that says no version, or says it in a way this can't read : its context was
            asked for OpenGL 3.2 core, which EGL, GLX and Cocoa answer with that or with nothing at
            all (they refuse), so 1.50 is written and compiles -- what happened before the two
            cases were told apart.
        */
        ndm_log(NDM_LOG_WARN, "Context",
                "The driver gives no GLSL version : the shaders are written "
                "for 1.50");

        m_ShShaderOutput = SH_GLSL_150_CORE_OUTPUT;
    } else if (glslVersion < 150) {
        /*
            Below the 1.50 of OpenGL 3.2 core the translator has no output this driver could read
            (notes/skia.md) : nothing would be drawn, and every shader would fail to parse one
            after the other. Only a driver that gives a context lower than the one it was asked for
            gets here.
        */
        ndm_logf(NDM_LOG_ERROR, "Context",
                 "nidium needs GLSL 1.50 or later (OpenGL 3.2 core), and this "
                 "driver gives %d.%02d",
                 glslVersion / 100, glslVersion % 100);

        return false;
    } else {
        m_ShShaderOutput = GetShaderOutputVersion(glslVersion);
    }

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
    /* (the sections have images) */
    m_Drawn.clear();
    m_DrawnSections.clear();
    m_AtRest = AtRest();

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
