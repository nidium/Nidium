/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <algorithm>
#include <cmath>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <signal.h>

#include "Interface/UIInterface.h"

#include "Binding/JSNode.h"
#include "Binding/JSUtils.h"
#include "Core/Messages.h"
#include "Core/TaskManager.h"
#include "Core/Utils.h"
#include "IO/Stream.h"
#include "Net/HTTPStream.h"
#include "SystemInterface.h"
#include "Frontend/Context.h"
#include "Interface/FrameTrace.h"
#include "Frontend/InputHandler.h"
#include "Graphics/GLHeader.h"
#ifndef NIDIUM_WINDOW_RENDERER
#include "Graphics/GLState.h"
#include "Graphics/SkiaContext.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/gl/GrGLTypes.h"
#endif
#ifdef NIDIUM_WINDOW_RENDERER
#include "Binding/JSCanvas2DContext.h"
#include "Graphics/CanvasHandler.h"
#include "Graphics/SkiaContext.h"
#include "Graphics/WindowRenderer.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkSurface.h"
#endif
#ifdef NIDIUM_METAL
#include "Graphics/MetalContext.h"
#endif
#ifdef NIDIUM_VULKAN
#include "Graphics/VulkanContext.h"
#endif
#include "Binding/JSWindow.h"

#define NIDIUM_TITLEBAR_HEIGHT 0
#define NIDIUM_VSYNC 1

uint32_t ttfps = 0;

using Nidium::Core::Path;
using Nidium::Core::TaskManager;
using Nidium::Net::HTTPStream;
using Nidium::Binding::JSWindow;
using Nidium::Frontend::Context;
using Nidium::Frontend::NML;
using Nidium::Frontend::InputEvent;
using Nidium::Frontend::InputHandler;

extern "C" int ape_running;

namespace Nidium {
namespace Interface {

extern UIInterface *__NidiumUI;

// {{{ UIInterface
UIInterface::UIInterface()
    : m_CurrentCursor(UIInterface::ARROW), m_NidiumCtx(NULL), m_Nml(NULL),
      m_Gnet(APE_init()), m_Width(0), m_Height(0), m_FilePath(NULL),
      m_Initialized(false), m_Hidden(false), m_Console(NULL),
      m_MainGLCtx(NULL), m_SystemMenu(this)
{
    this->setSignalHandler();
}

/*
    The wheel or the trackpad scrolls by (dx, dy) points (positive: to the right
    and down), with the mouse at (x, y). The canvases get a scroll event, which
    scrolls the one that can (CanvasHandler::handleScroll()), and a mousewheel
    event, which is the "wheel" of the DOM.
*/
void UIInterface::scrollWheel(int x, int y, double dx, double dy, int state, int flags, bool wheel)
{
    this->userActs();

    if (!m_NidiumCtx) {
        return;
    }

    InputEvent ev(InputEvent::kScroll_type, x, y);

    /* Along one axis at a time, the one that moves the most, as the scroll views of the system */
    ev.m_ScrollX = fabs(dx) > fabs(dy) ? dx : 0;
    ev.m_ScrollY = fabs(dx) > fabs(dy) ? 0 : dy;
    ev.m_data[4] = state;
    ev.m_data[6] = flags;

    m_NidiumCtx->getInputHandler()->pushEvent(ev);

    if (wheel && (dx != 0 || dy != 0)) {
        JSWindow *window = JSWindow::GetObject(m_NidiumCtx->getNJS());

        if (window) {
            window->mouseWheel(-dx, -dy, x, y);
        }
    }

    m_NidiumCtx->requestFrame();
}

/*
    As browsers do it : a "wheel" with Control, whose deltaY is -100 times the logarithm of the scale. It scrolls nothing.
*/
void UIInterface::pinch(int x, int y, double scale)
{
    this->userActs();

    JSWindow *window
        = m_NidiumCtx ? JSWindow::GetObject(m_NidiumCtx->getNJS()) : nullptr;

    if (!window || !(scale > 0) || !std::isfinite(scale) || scale == 1) {
        return;
    }

    window->mouseWheel(0, 100 * std::log(scale), x, y,
                       InputEvent::kKeyModifier_Control);
    m_NidiumCtx->requestFrame();
}

JSWindow *UIInterface::eventWindow()
{
    if (!this->isContextReady()) {
        return nullptr;
    }

    this->makeMainGLCurrent();

    return JSWindow::GetObject(this->m_NidiumCtx->getNJS());
}

void UIInterface::windowFocused(bool focused)
{
    JSWindow *window = this->eventWindow();

    if (!window) {
        return;
    }

    if (focused) {
        window->windowFocus();
    } else {
        window->windowBlur();
    }
}

void UIInterface::windowMouseLeft()
{
    JSWindow *window = this->eventWindow();

    /* No mouse event comes anymore : what was under the mouse isn't */
    if (window) {
        window->windowMouseLeave();
    }
}

void UIInterface::windowExposed()
{
    /* What the window shows may be lost : drawn again whatever changed */
    if (this->isContextReady()) {
        this->m_NidiumCtx->forceDraw();
    }
}

void UIInterface::windowCloseRequested()
{
    JSWindow *window = this->eventWindow();

    if (window && !window->onClose()) {
        return;
    }

    this->quit();
}

void UIInterface::finger(int phase, uint64_t id, float x, float y)
{
    this->userActs();

    this->pointedBy(true);

    /* The number of the finger for the application : the smallest one that is free, from 1 */
    int number = 0;

    for (auto &known : m_Fingers) {
        if (known.first == id) {
            number = known.second;
        }
    }

    if (number == 0) {
        if (phase != TouchScroll::kDown) {
            return;
        }

        for (number = 1;; number++) {
            bool used = false;

            for (auto &known : m_Fingers) {
                used = used || known.second == number;
            }

            if (!used) {
                break;
            }
        }

        m_Fingers.push_back({ id, number });
    }

    /* The application gets every finger, and may keep it (its touchstart or touchmove prevented, touch-action) */
    bool kept = false;
    int pan   = 0;

    if (JSWindow *window = this->eventWindow()) {
        kept = window->finger(phase, number, x, y - NIDIUM_TITLEBAR_HEIGHT,
                              &pan);
    }

    if (phase == TouchScroll::kUp || phase == TouchScroll::kCancel) {
        for (auto known = m_Fingers.begin(); known != m_Fingers.end();
             ++known) {
            if (known->first == id) {
                m_Fingers.erase(known);
                break;
            }
        }
    }

    /*
        The first one is also the mouse, as the web makes one of a touch : it moves where the finger is,
        then presses (TouchScroll::passes() relies on this order, before the finger is told). Moves in
        whole points : a slow one adds up instead of being 0 each time. Taps in a row near each other
        are clicks in a row (a double tap is a dblclick).
    */
    const int wholeX = static_cast<int>(lroundf(x)),
              wholeY = static_cast<int>(lroundf(y));

    switch (phase) {
        case TouchScroll::kDown:
            if (!m_Primary.down && kept) {
                /* As the web does : a touchstart prevented makes no mouse */
                m_Primary.down = true;
                m_Primary.held = true;
                m_Primary.id   = id;
            } else if (!m_Primary.down) {
                uint64_t now = Core::Utils::GetTick();
                bool again   = now - m_Primary.pressedAt < 500 * 1000000ULL
                             && abs(wholeX - m_Primary.pressedX) <= 20
                             && abs(wholeY - m_Primary.pressedY) <= 20;

                m_Primary.down      = true;
                m_Primary.held      = false;
                m_Primary.id        = id;
                m_Primary.x         = wholeX;
                m_Primary.y         = wholeY;
                m_Primary.clicks    = again ? m_Primary.clicks + 1 : 1;
                m_Primary.pressedAt = now;
                m_Primary.pressedX  = wholeX;
                m_Primary.pressedY  = wholeY;

                this->mouseMoved(wholeX, wholeY, 0, 0, true);
                this->mouseButton(wholeX, wholeY, true, 1, m_Primary.clicks,
                                  true);
            }
            break;
        case TouchScroll::kMotion:
            if (m_Primary.down && !m_Primary.held && m_Primary.id == id
                && (wholeX != m_Primary.x || wholeY != m_Primary.y)) {
                int dx = wholeX - m_Primary.x, dy = wholeY - m_Primary.y;

                m_Primary.x = wholeX;
                m_Primary.y = wholeY;
                this->mouseMoved(wholeX, wholeY, dx, dy, true);
            }
            break;
        case TouchScroll::kUp:
        case TouchScroll::kCancel:
            if (m_Primary.down && m_Primary.id == id) {
                m_Primary.down = false;

                if (m_Primary.held) {
                    break;
                }

                if (phase == TouchScroll::kCancel) {
                    this->mouseCancelled(wholeX, wholeY, true);
                } else {
                    this->mouseButton(wholeX, wholeY, false, 1,
                                      m_Primary.clicks, true);
                }
            }
            break;
    }

    /* What it does to what scrolls : nothing, when the application keeps it */
    m_TouchScroll.finger(static_cast<TouchScroll::Finger>(phase), id, x,
                         y - NIDIUM_TITLEBAR_HEIGHT);

    if (kept) {
        m_TouchScroll.hold(id);
    } else if (pan != 0) {
        m_TouchScroll.pan(id, pan == 1 ? TouchScroll::kPan_Horizontal
                                       : TouchScroll::kPan_Vertical);
    }
}

void UIInterface::fingerMomentum(double dx, double dy)
{
    m_TouchScroll.momentum(dx, dy);
}

void UIInterface::fingerMomentumEnded()
{
    m_TouchScroll.momentumEnded();
}

/*
    Files that were let go over the window, where no drag was followed. XDND on X11 and the shell
    of Windows only name what is being dragged at the moment it is dropped, so the three steps the
    callbacks of JS have -- they enter, they move, they are dropped -- all happen here and in that
    order, and the application can still refuse at each of them. macOS follows a real drag and
    calls the steps as they happen (osx/DragNSView.mm), which is also why it can say no to the
    drag itself and show the cursor for it.
*/
bool UIInterface::filesDropped(const std::vector<std::string> &paths,
                               int x,
                               int y)
{
    JSWindow *window = this->eventWindow();

    if (!window || paths.empty()) {
        return false;
    }

    std::vector<const char *> list;

    for (const std::string &path : paths) {
        list.push_back(path.c_str());
    }

    const int top   = y - NIDIUM_TITLEBAR_HEIGHT;
    const bool took = window->dragBegin(x, top, list.data(), list.size())
                      && window->dragUpdate(x, top)
                      && window->dragDroped(x, top);

    /* Whatever was answered : dragBegin() marked a drag as going on */
    window->dragEnd();

    m_NidiumCtx->requestFrame();

    return took;
}

void UIInterface::mouseMoved(int x, int y, int xrel, int yrel, bool byFinger)
{
    this->userActs();

    if (!byFinger && (xrel != 0 || yrel != 0)) {
        this->pointedBy(false);
    }

    /* The ones the system makes of a finger : not for the application while that finger scrolls */
    if (byFinger && !m_TouchScroll.passes(TouchScroll::kMove)) {
        return;
    }

    JSWindow *window = this->eventWindow();

    if (window) {
        window->mouseMove(x, y - NIDIUM_TITLEBAR_HEIGHT, xrel, yrel);
    }
}

void UIInterface::mouseButton(int x,
                              int y,
                              bool down,
                              int button,
                              int clicks,
                              bool byFinger)
{
    this->userActs();

    if (byFinger
        && !m_TouchScroll.passes(down ? TouchScroll::kPress
                                      : TouchScroll::kRelease)) {
        return;
    }

    JSWindow *window = this->eventWindow();

    if (window) {
        window->mouseClick(x, y - NIDIUM_TITLEBAR_HEIGHT, down ? 1 : 0, button,
                           clicks, byFinger ? JSWindow::kMouse_Touch : 0);
    }
}

void UIInterface::mouseCancelled(int x, int y, bool byFinger)
{
    if (byFinger && !m_TouchScroll.passes(TouchScroll::kRelease)) {
        return;
    }

    JSWindow *window = this->eventWindow();

    if (window) {
        window->mouseClick(x, y - NIDIUM_TITLEBAR_HEIGHT, 0, 1, 1,
                           JSWindow::kMouse_Cancelled | (byFinger ? JSWindow::kMouse_Touch : 0));
    }
}

void UIInterface::keyEvent(int code,
                           int location,
                           int mods,
                           bool repeat,
                           bool up)
{
    this->userActs();

    /* A modifier key that is released is in |mods| (the key itself) */
    m_KeyModifiers = mods;
    if (up) {
        switch (code) {
            case 16:
                m_KeyModifiers &= ~InputEvent::kKeyModifier_Shift;
                break;
            case 17:
                m_KeyModifiers &= ~InputEvent::kKeyModifier_Control;
                break;
            case 18:
                m_KeyModifiers &= ~InputEvent::kKeyModifier_Alt;
                break;
            case 91:
                m_KeyModifiers &= ~InputEvent::kKeyModifier_Meta;
                break;
        }
    }

    /* Ctrl+R : the application is loaded again */
    if (code == 82 && (mods & InputEvent::kKeyModifier_Control) && !up) {
        this->askRefresh();

        return;
    }

    JSWindow *window = this->eventWindow();

    if (!window) {
        return;
    }

    window->onKeyUpDown(code, location, mods, repeat, up);

    // Legacy method
    window->keyupdown(code, mods, up ? 0 : 1, repeat, location);
}

void UIInterface::textInput(const char *text)
{
    JSWindow *window = this->eventWindow();

    if (window && text && strlen(text) > 0) {
        window->onKeyPress(text);
        window->textInput(text);
    }
}

void UIInterface::textEditing(const char *text, int start, int length)
{
    JSWindow *window = this->eventWindow();

    if (!window || !text) {
        return;
    }

    if (strlen(text) > 0) {
        window->onCompositionStart();
        window->onCompositionUpdate(text);
        window->onCompositionEnd();
    }

    /* The text being composed (a dead key, an input method), empty once it ends */
    window->textEdit(text, start, length);
}

void UIInterface::textSelect(int start, int end)
{
    if (JSWindow *window = this->eventWindow()) {
        window->textSelect(start, end);
    }
}

/* The display link stopped (display asleep...) if it didn't tick for this long */
#define NIDIUM_DISPLAY_TICK_TIMEOUT_NS (100 * 1000000ULL)

void UIInterface::startDisplayPacing()
{
    if (m_DisplayPaced
        || !APE_loop_add_wakeup_callback(m_Gnet, UIInterface::DisplayWakeup,
                                         this)) {
        return;
    }

    m_DisplayPaced = true;

    /* The frames are started by the display : the swap doesn't wait for it */
    if (m_MainGLCtx) {
        this->makeMainGLCurrent();
        this->setGLSwapInterval(0);
    }
}

void UIInterface::stopDisplayPacing()
{
    if (!m_DisplayPaced) {
        return;
    }

    APE_loop_remove_wakeup_callback(m_Gnet, UIInterface::DisplayWakeup, this);

    m_DisplayPaced = false;

    if (m_MainGLCtx) {
        this->makeMainGLCurrent();
        this->setGLSwapInterval(NIDIUM_VSYNC);
    }
}

/* From the thread of the display link */
void UIInterface::displayTick(uint64_t time)
{
    m_DisplayTickTime.store(time);
    FrameTrace::Count(FrameTrace::DisplayTicks);
    FrameTrace::Line(time);

    /* Not handled yet (a long frame) : this refresh is skipped */
    if (!m_DisplayTickPending.exchange(true)) {
        APE_loop_wakeup(m_Gnet);
    }
}

void UIInterface::displayRefresh(uint64_t time)
{
    m_DisplayTickTime.store(time);
    m_LastDisplayTick = Core::Utils::GetTick();

    FrameTrace::Count(FrameTrace::DisplayTicks);
    FrameTrace::Line(time);

    this->tick(time);
}

void UIInterface::userActs()
{
    m_ActedAt = Core::Utils::GetTick();

    if (m_InTick) {
        /* The events are read in the tick that draws what they change */
        this->tickStarts();
    }
}

/* The loop was woken up, maybe by something else */
void UIInterface::DisplayWakeup(ape_global *ape, void *arg)
{
    UIInterface *uii = static_cast<UIInterface *>(arg);

    if (!uii->m_DisplayTickPending.exchange(false)) {
        return;
    }

    uii->m_LastDisplayTick = Core::Utils::GetTick();
    FrameTrace::Count(FrameTrace::Woken);

    uii->m_InTick = true;
    uii->tickStarts();
    uii->tick(uii->m_DisplayTickTime.load());
    uii->tickEnds();
    uii->m_InTick = false;
    uii->countIdleTick();
}

int UIInterface::HandleEvents(void *arg)
{
    UIInterface *uii = static_cast<UIInterface *>(arg);

    if (uii->m_Suspended) {
        return 100;
    }

    if (uii->m_DisplayIdle) {
        /* Whatever needs a frame wakes the display : this is in case something didn't */
        uii->m_InEventsTimer = true;
        uii->tick(0);
        uii->m_InEventsTimer = false;

        return uii->m_DisplayIdle ? uii->idleDelay() : 1;
    }

    if (uii->m_DisplayPaced
        && Core::Utils::GetTick() - uii->m_LastDisplayTick
               < NIDIUM_DISPLAY_TICK_TIMEOUT_NS) {
        /* The display runs tick(), this only watches that it goes on */
        return 50;
    }

    FrameTrace::Count(FrameTrace::TimerTicks);
    /* The display doesn't tick : the lines of the trace are asked from here */
    FrameTrace::Line(Core::Utils::GetTick());
    uii->m_InEventsTimer = true;
    uii->tick(0);
    uii->countIdleTick();
    uii->m_InEventsTimer = false;

    return uii->m_DisplayIdle ? uii->idleDelay() : 8;
}

/* In ms. An animation in its delay needs a frame when it's over, and nothing else tells */
int UIInterface::idleDelay()
{
    const uint64_t next
        = this->isContextReady() ? m_NidiumCtx->nextFrame() : UINT64_MAX;

    return static_cast<int>(std::clamp<uint64_t>(next / 1000000, 1, 500));
}

void UIInterface::startEventsTimer()
{
    /* From the timer itself, what it returns is when it runs next */
    if (m_InEventsTimer) {
        return;
    }

    if (m_EventsTimer) {
        APE_timer_clearbyid(m_Gnet, m_EventsTimer, 1);
    }

    m_EventsTimer = APE_timer_getid(
        APE_timer_create(m_Gnet, 1, UIInterface::HandleEvents, this));
}

void UIInterface::countIdleTick()
{
    if (m_DisplayIdle) {
        return;
    }

    bool pending = m_TickRanFrame || m_Held || !this->isContextReady()
                   || m_TouchScroll.busy();

#ifdef NIDIUM_WINDOW_RENDERER
    pending = pending || (m_Renderer && (m_Renderer->presentPending() || m_Renderer->isLost()));
#endif

    /* NIDIUM_NO_REST=1 : the display always ticks, to compare with */
    static const bool never = getenv("NIDIUM_NO_REST") != nullptr;

    if (pending || never) {
        m_IdleTicks = 0;
    } else if (++m_IdleTicks >= kIdleTicks) {
        m_IdleTicks   = 0;
        m_DisplayIdle = this->restDisplay();
    }
}

void UIInterface::wakeDisplay()
{
    m_IdleTicks = 0;

    if (m_DisplayIdle) {
        m_DisplayIdle = false;
        this->startEventsTimer();
    }
}

int64_t UIInterface::loopTurn(int64_t next)
{
    next = APE_loop_step(m_Gnet, next);

    const uint64_t entries  = Binding::JSAutoEntry::Count();
    const uint64_t messages = Core::Messages::HandledCount();
    const bool ran = entries != m_TurnEntries || messages != m_TurnMessages;

    m_TurnEntries  = entries;
    m_TurnMessages = messages;

    /* What ran may have changed what is displayed */
    if (m_DisplayIdle
        && (ran || (this->isContextReady() && m_NidiumCtx->frameRequested()))) {
        this->wakeDisplay();

        return 0;
    }

    return next;
}

void UIInterface::runTurns()
{
    int64_t next = 1000000;

    while (true) {
        while (m_Gnet->is_running && ape_running) {
            next = this->loopTurn(next);
        }

        /* process.shutdown() : the application can refuse */
        if (!m_Gnet->is_running || !m_Gnet->kill_handler
            || !m_Gnet->kill_handler(0, m_Gnet)) {
            break;
        }

        ape_running = 1;
    }
}

void UIInterface::tick(uint64_t frameTime)
{
    UIInterface *uii = this;

    FrameTrace::Count(FrameTrace::Ticks);

#ifdef NIDIUM_WINDOW_RENDERER
    /* Nothing of the application runs here. No frame without a device : the rest of the loop goes on */
    if (m_Renderer && m_Renderer->isLost()) {
        if (!m_Renderer->recover()) {
            return;
        }

        if (uii->isContextReady()) {
            uii->m_NidiumCtx->deviceLost();
        }
    }
#endif

    bool gotEvents = uii->pollEvents();

    if (!uii->m_UserResize.empty()) {
        std::vector<int> sizes;

        sizes.swap(uii->m_UserResize);

        for (size_t i = 0; i + 1 < sizes.size(); i += 2) {
            uii->applyUserResize(sizes[i], sizes[i + 1]);
        }

        gotEvents = true;
    }

    /* What a finger scrolled goes on once it left */
    uii->m_TouchScroll.tick();

    /* Asked by a key, the menu or a signal : done here, where nothing of the application runs */
    if (uii->m_DoRefresh) {
        uii->m_DoRefresh = false;
        uii->hitRefresh();
    }

    if (uii->isContextReady()) {
        uii->m_NidiumCtx->getNJS()->maybeGC();
        /* The surfaces of the canvases that were collected */
        uii->m_NidiumCtx->m_ContextCache.sweep(Core::Utils::GetTick(true));
    }

    if (uii->m_CursorNeedsUpdate) {
        uii->setSystemCursor(uii->m_FingerPoints ? HIDDEN : uii->m_CurrentCursor);
        uii->m_CursorNeedsUpdate = false;
    }

    if (uii->getConsole()) {
        uii->getConsole()->flush();
    }

    if (uii->isContextReady()) {
        /* Input events are dispatched by the frame, the window can need to be drawn again */
        if (gotEvents) {
            uii->m_NidiumCtx->requestFrame();
        }

        /* This frame is the first one that shows the application. What was drawn before wasn't displayed */
        if (uii->m_Held
            && (uii->m_NidiumCtx->isApplicationReady()
                || Core::Utils::GetTick() - uii->m_HeldSince > uii->holdTime() * 1000000)) {
            uii->m_Held = false;
            uii->m_NidiumCtx->forceDraw();
            uii->m_NidiumCtx->requestFrame();
        }

        /* Nothing changed : what is displayed is kept */
        if (!uii->m_NidiumCtx->needsFrame()) {
            uii->m_TickRanFrame = false;
            uii->presentPending();
            return;
        }

        uii->m_TickRanFrame = true;

        if (uii->m_DisplayIdle) {
            /* Something needed a frame that didn't wake the display */
            uii->wakeDisplay();
        }

        FrameTrace::Count(FrameTrace::Needed);
        uii->makeMainGLCurrent();
        uii->m_NidiumCtx->setFrameTime(frameTime);
        FrameTrace::Count(FrameTrace::Run);

        if (!uii->m_NidiumCtx->frame()) {
            /* The window already shows this frame : nothing to present */
            uii->presentPending();
            return;
        }

        FrameTrace::Count(FrameTrace::Drawn);
    }

    uii->present();

    ttfps++;
}

bool UIInterface::isContextReady()
{
    return (this->m_NidiumCtx && m_NidiumCtx->getUI());
}

void UIInterface::initControls()
{
}

void UIInterface::OnNMLLoaded(void *arg)
{
    UIInterface *UI = static_cast<UIInterface *>(arg);
    UI->onNMLLoaded();
}

void UIInterface::applicationFailed(const char *reason)
{
    std::string message = std::string("The application can't be run : ")
                          + (reason ? reason : "unknown error");

    SystemInterface::GetInstance()->alert(message.c_str(),
                                          SystemInterface::ALERT_CRITIC);
    Core::Utils::Exit(1);
}

void UIInterface::onNMLLoaded()
{
    const int metaWidth  = m_Nml->getMetaWidth(),
              metaHeight = m_Nml->getMetaHeight();
    int width = metaWidth, height = metaHeight + NIDIUM_TITLEBAR_HEIGHT;

    /*
        The same application again : the window stays as the user made it, unless its file now asks for
        another size
    */
    if (m_SizedPath == m_FilePath && m_SizedWidth == metaWidth
        && m_SizedHeight == metaHeight && m_Width > 0 && m_Height > 0) {
        width  = m_Width;
        height = m_Height;
    }

    m_SizedPath   = m_FilePath;
    m_SizedWidth  = metaWidth;
    m_SizedHeight = metaHeight;

    if (!this->createWindow(width, height)) {
        this->applicationFailed("no window could be made");
        return;
    }

    this->setWindowTitle(this->m_Nml->getMetaTitle());
    this->setApplicationName(this->m_Nml->getMetaTitle());
    this->loadIcon();
    this->setWindowResizable(this->m_Nml->getMetaResizable(), this->m_Nml->getMetaMinWidth(),
                             this->m_Nml->getMetaMinHeight());

    this->setSquareCorners(this->m_Nml->getMetaSquareCorners());

    m_TitleBarButtons = kTitleBarButtons_Auto;

    if (this->m_Nml->getMetaTitleBarHidden()) {
        this->setTitleBarHidden(this->m_Nml->getMetaButtonsX(), this->m_Nml->getMetaButtonsY());
    }

    /* The status bar of a phone (<statusbar>) */
    const Frontend::NML::StatusBar statusBar = this->m_Nml->getMetaStatusBar();

    if (statusBar != Frontend::NML::kStatusBar_Default) {
        SystemBars bars = m_SystemBars;

        bars.statusBarHidden = statusBar == Frontend::NML::kStatusBar_Hidden;
        bars.statusBarText   = statusBar == Frontend::NML::kStatusBar_Dark
                                   ? kStatusBarText_Dark
                               : statusBar == Frontend::NML::kStatusBar_Light
                                   ? kStatusBarText_Light
                                   : kStatusBarText_Auto;
        this->setSystemBars(bars);
    }
}

// {{{ Icon
class UIInterface::IconLoader : public Core::Messages
{
public:
    IconLoader(UIInterface *ui, IO::Stream *stream) : m_UI(ui), m_Stream(stream)
    {
        m_Stream->setListener(this);
        m_Stream->getContent();
    }

    void onMessage(const Core::SharedMessages::Message &msg) override
    {
        switch (msg.event()) {
            case IO::Stream::kEvents_ReadBuffer: {
                buffer *buf      = static_cast<buffer *>(msg.m_Args[0].toPtr());
                const int status = m_Stream->getStatusCode();
                const bool found = status == 0 || (status >= 200 && status < 300);

                m_UI->onIcon(reinterpret_cast<const char *>(buf->data), found ? buf->used : 0);
                break;
            }
            case IO::Stream::kEvents_Error:
                m_UI->onIcon(nullptr, 0);
                break;
            case kDone:
                m_Stream.reset();
                return;
            default:
                return;
        }

        /* The stream is what calls : not from here */
        this->postMessage(static_cast<void *>(nullptr), kDone, true);
    }

private:
    static const int kDone = 1;

    UIInterface *m_UI;
    std::unique_ptr<IO::Stream> m_Stream;
};

UIInterface::~UIInterface()
{
}

void UIInterface::loadIcon()
{
    m_IconLoader.reset();

    if (!this->canSetIcon()) {
        return;
    }

    const std::string &named = m_Nml->getMetaIcon();
    std::unique_ptr<IO::Stream> stream;

    if (!named.empty()) {
        stream.reset(IO::Stream::Create(Core::Path(named.c_str())));
    } else {
        for (const char *name : { "icon.icns", "icon.png" }) {
            Core::Path path(name);

#ifndef __APPLE__
            if (strcmp(name, "icon.icns") == 0) {
                continue;
            }
#endif
            if (path.GetScheme() && path.GetScheme()->AllowSyncStream()) {
                /* Most applications have none : not an error */
                stream.reset(path.CreateStream(true));

                if (stream && stream->exists()) {
                    break;
                }

                stream.reset();
            } else if (strcmp(name, "icon.png") == 0) {
                /* A server says */
                stream.reset(IO::Stream::Create(path));
            }
        }
    }

    if (!stream) {
        this->onIcon(nullptr, 0);
        return;
    }

    m_IconLoader = std::make_unique<IconLoader>(this, stream.release());
}

void UIInterface::onIcon(const char *data, size_t len)
{
    if (len && this->setIcon(data, len)) {
        m_HasIcon = true;
        return;
    }

    /* The one that is looked for without being asked can be missing */
    if (m_Nml && !m_Nml->getMetaIcon().empty()) {
        ndm_logf(NDM_LOG_ERROR, "UIInterface", "The icon of the application can't be read : %s",
                 m_Nml->getMetaIcon().c_str());
    }

    /* The application before had one */
    if (m_HasIcon) {
        m_HasIcon = false;
        this->setIcon(nullptr, 0);
    }
}
// }}}

void UIInterface::present()
{
    if (m_Held) {
        return;
    }

#ifdef NIDIUM_WINDOW_RENDERER
    if (m_Renderer) {
        m_Renderer->present(Graphics::SkiaContext::GetGrContext());

        if (!m_HasImage && !m_Renderer->presentPending()) {
            m_HasImage = true;

            if (FrameTrace::Enabled) {
                fprintf(stderr, "[frames] first image %.1f ms after the window was made, the application %s\n",
                        (Core::Utils::GetTick() - m_HeldSince) / 1e6,
                        m_NidiumCtx && m_NidiumCtx->isApplicationReady() ? "ready" : "not ready");
            }

            this->onFirstImage();
        }
    }
#else
    this->makeMainGLCurrent();
    this->swapGLBuffers();
#endif
}

void UIInterface::presentPending()
{
#ifdef NIDIUM_WINDOW_RENDERER
    /* A frame that was drawn and that the window couldn't take then */
    if (m_Renderer && m_Renderer->presentPending()) {
        this->present();
    }
#endif
}

void UIInterface::setCursor(CURSOR_TYPE type)
{
    if (m_CurrentCursor != type) {
        m_CursorNeedsUpdate = true;
        m_CurrentCursor = type;
        ndm_logf(NDM_LOG_DEBUG, "UIInterface", "Set new cursor %d", type);
    }
}


void UIInterface::quit()
{
    Binding::JSNode::Exiting();
    this->stopApplication();
    this->shutdownWindowSystem();
    /* Ends the process */
    this->quitApplication();
}

void UIInterface::refresh()
{
    if (m_NidiumCtx && m_NidiumCtx->isWalking()) {
        /* Not now : it's said to the frame that is run, and there is nothing to show */
        m_NidiumCtx->frame();

        return;
    }

#ifdef NIDIUM_WINDOW_RENDERER
    if (this->m_NidiumCtx) {
        this->m_NidiumCtx->forceDraw();
        this->m_NidiumCtx->frame();
    }

    this->present();
#else
    int oswap = this->getGLSwapInterval();

    this->setGLSwapInterval(0);

    if (this->m_NidiumCtx) {
        this->makeMainGLCurrent();
        this->m_NidiumCtx->forceDraw();
        this->m_NidiumCtx->frame();
    }

    this->swapGLBuffers();

    this->setGLSwapInterval(oswap);
#endif
}

static void SignalHandler(int sig)
{
    UIInterface *interface = Nidium::Interface::__NidiumUI;

    interface->signalHandler(sig);
}

void UIInterface::setSignalHandler()
{
#ifdef SIGHUP
    signal(SIGHUP, SignalHandler);
#endif
}

void UIInterface::signalHandler(int sig)
{
    switch(sig) {
#ifdef SIGHUP
        case SIGHUP:
            this->askRefresh();
            break;
#endif
        default:
            break;
    }
}

void UIInterface::setSafeArea(float top, float right, float bottom, float left)
{
    const float area[4] = { top, right, bottom, left };

    if (memcmp(area, m_SafeArea, sizeof(area)) == 0) {
        return;
    }

    memcpy(m_SafeArea, area, sizeof(area));

    /* The application is told ("safeareachange"); the styles that use it are computed at the next frame (DisplayTree::syncViewport()) */
    if (JSWindow *window = this->eventWindow()) {
        window->safeAreaChanged(m_SafeArea);
    }

    if (m_NidiumCtx) {
        m_NidiumCtx->requestFrame();
    }
}

void UIInterface::setTitleBarArea(float x, float y, float width, float height)
{
    const float area[4] = { x, y, width, height };

    if (memcmp(area, m_TitleBarArea, sizeof(area)) == 0) {
        return;
    }

    memcpy(m_TitleBarArea, area, sizeof(area));

    if (m_NidiumCtx) {
        m_NidiumCtx->requestFrame();
    }
}

void UIInterface::setKeyboardRect(float x,
                                  float y,
                                  float width,
                                  float height,
                                  double duration)
{
    const float rect[4] = { x, y, width, height };

    if (memcmp(rect, m_KeyboardRect, sizeof(rect)) == 0) {
        return;
    }

    memcpy(m_KeyboardRect, rect, sizeof(rect));

    if (JSWindow *window = this->eventWindow()) {
        window->keyboardChanged(m_KeyboardRect, duration);
    }
}

void UIInterface::setColorScheme(bool dark)
{
    if (dark == m_Dark) {
        return;
    }

    m_Dark = dark;

    /* The application is told ("colorschemechange"); the styles that use it are computed at the next frame */
    if (JSWindow *window = this->eventWindow()) {
        window->colorSchemeChanged(dark);
    }

    if (m_NidiumCtx) {
        m_NidiumCtx->requestFrame();
    }
}

void UIInterface::setWindowSize(int w, int h)
{
    if (this->hasFixedSize()) {
        return;
    }

    this->m_Width  = w;
    this->m_Height = h;
}

void UIInterface::frameOfSystem(const std::function<void()> &frame)
{
    this->tickEnds();
    m_ActedAt = Core::Utils::GetTick();
    this->tickStarts();
    frame();
    this->tickEnds();
}

void UIInterface::liveResizeUpdate()
{
    FrameTrace::Count(FrameTrace::LiveUpdates);

    if (!m_NidiumCtx || !this->isContextReady()) {
        return;
    }

    if (!m_NidiumCtx->needsFrame()) {
        return;
    }

    FrameTrace::Count(FrameTrace::Needed);
    this->makeMainGLCurrent();
    /* Not known : the time it is */
    m_NidiumCtx->setFrameTime(0);
    FrameTrace::Count(FrameTrace::Run);

    this->frameOfSystem([&] {
        if (m_NidiumCtx->frame()) {
            FrameTrace::Count(FrameTrace::Drawn);
            this->present();
        }
    });
}

void UIInterface::windowResized(int w, int h)
{
    /*
        Nothing to do when the size was set by setWindowSize()
    */
    if (!m_NidiumCtx || !this->isContextReady()
        || (w == m_Width && h == m_Height) || w < 1 || h < 1) {
        return;
    }

    m_Width  = w;
    m_Height = h;
    FrameTrace::Count(FrameTrace::Resizes);

    /* Resize the root canvas, compute the layout and draw a frame */
    this->frameOfSystem([&] {
        m_NidiumCtx->sizeNeedUpdate();
        m_NidiumCtx->sizeChanged(w, h);
    });
}

void UIInterface::setWindowFrame(int x, int y, int w, int h)
{
    this->setWindowSize(w, h);
    this->setWindowPosition(x, y);
}

void UIInterface::setWindowTitle(const char *title)
{
}

const char *UIInterface::getWindowTitle() const
{
    return "";
}

uint8_t *UIInterface::readScreenPixel(int *readWidth, int *readHeight)
{
    /*
        The context of a WebGL canvas can be the current one (e.g. the GC
        just finalized it) : the screen is in the main one
    */
    this->makeMainGLCurrent();

    float pixelRatio = SystemInterface::GetInstance()->backingStorePixelRatio();
    int width = m_Width * pixelRatio;
    int height = m_Height * pixelRatio;

    *readWidth  = width;
    *readHeight = height;

    m_ScreenPixels.resize(static_cast<size_t>(width) * height * 4);

#ifdef NIDIUM_WINDOW_RENDERER
    /* The last image of the window is kept by the renderer */
    if (!m_Renderer
        || !m_Renderer->readPixels(Graphics::SkiaContext::GetGrContext(), m_ScreenPixels.data(), width, height)) {
        ndm_log(NDM_LOG_ERROR, "UIInterface", "Failed to read the window");
        return NULL;
    }
#else
    const size_t row = static_cast<size_t>(width) * 4;
    uint8_t *pixels  = m_ScreenPixels.data();

    /* What Skia drew last can be a texture */
    NIDIUM_GL_CALL_MAIN(BindFramebuffer(GL_FRAMEBUFFER, 0));
    if (GrDirectContext *gr = Graphics::SkiaContext::GetGrContext()) {
        gr->resetContext(kRenderTarget_GrGLBackendState);
    }

    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);

    /* The first row OpenGL gives is the one at the bottom */
    for (int top = 0, bottom = height - 1; top < bottom; top++, bottom--) {
        std::swap_ranges(pixels + top * row, pixels + (top + 1) * row, pixels + bottom * row);
    }
#endif

    return m_ScreenPixels.data();
}

void UIInterface::refreshApplication(bool clearConsole)
{

    if (clearConsole) {
        UIConsole *console = this->getConsole();
        if (console && !console->hidden()) {
            console->clear();
        }
    }

    /* Trigger GC before refreshing */
    if (m_NidiumCtx && m_NidiumCtx->getNJS()) {
        m_NidiumCtx->getNJS()->gc();
    }

    this->restartApplication();
}

void UIInterface::openFiles(const std::vector<std::string> &files)
{
    m_OpenedFiles.insert(m_OpenedFiles.end(), files.begin(), files.end());
    this->giveOpenedFiles();
}

void UIInterface::giveOpenedFiles()
{
    if (!m_OpenedFiles.empty()) {
        APE_timer_create(m_Gnet, 0, UIInterface::GiveOpenedFiles, this);
    }
}

int UIInterface::GiveOpenedFiles(void *arg)
{
    UIInterface *ui  = static_cast<UIInterface *>(arg);
    JSWindow *window = ui->eventWindow();

    if (!ui->m_OpenedFiles.empty() && window && window->hasJSEventListener("openfiles")) {
        std::vector<std::string> files;

        files.swap(ui->m_OpenedFiles);
        window->openFiles(files);
    }

    return 0;
}

std::string UIInterface::WithExtension(const std::string &path, const std::vector<std::string> &types)
{
    const size_t name = path.find_last_of("/\\") + 1;

    for (const std::string &type : types) {
        const size_t size = type.size() + 1;

        /* (".sick" alone is a name) */
        if (path.size() - name > size && path[path.size() - size] == '.'
            && strcasecmp(path.c_str() + path.size() - type.size(), type.c_str()) == 0) {
            return path;
        }
    }

    return types.empty() ? path : path + "." + types[0];
}

bool UIInterface::runApplication(const char *path)
{
    if (path != this->m_FilePath) {
        if (this->m_FilePath) {
            free(this->m_FilePath);
        }
        this->m_FilePath = strdup(path);
    }
    if (path == NULL || strlen(path) < 5) {
        return false;
    }
    //    FILE *main = fopen("index.nml", "r");
    //    const char *ext = &path[strlen(path)-4];

    m_NidiumCtx = new Context(this->m_Gnet);
    m_Nml = new NML(this->m_Gnet);
    m_Nml->setNJS(m_NidiumCtx->getNJS());

    m_Nml->loadFile(path, UIInterface::OnNMLLoaded, this);

    return true;
}

void UIInterface::stopApplication()
{
    m_IconLoader.reset();

    if (this->m_Nml) {
        delete this->m_Nml;
        this->m_Nml = NULL;
    }
    if (this->m_NidiumCtx) {
        delete this->m_NidiumCtx;
        this->m_NidiumCtx = NULL;
    }

#ifdef NIDIUM_WINDOW_RENDERER
    if (m_Renderer) {
        SkiaGPU *gr = Graphics::SkiaContext::GetGrContext();
        /* The surfaces of the application that ended are gone : a new one */
        sk_sp<SkSurface> surface = m_Renderer->nextSurface(gr);

        if (surface) {
            surface->getCanvas()->clear(0xffffffff);
            m_Renderer->present(gr);
        }
    }
#else
    glClearColor(1, 1, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    /* Also clear the front buffer */
    this->swapGLBuffers();
    glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
#endif
}

void UIInterface::restartApplication(const char *path)
{
    this->stopApplication();
    this->runApplication(path == NULL ? this->m_FilePath : path);
}

void UIInterface::hideWindow()
{
    if (!m_Hidden) {
        m_Hidden = true;

        APE_timer_setlowresolution(this->m_Gnet, 1);
    }
}

void UIInterface::showWindow()
{
    if (m_Hidden) {
        m_Hidden = false;

        APE_timer_setlowresolution(this->m_Gnet, 0);
    }
}

void UIInterface::pointedBy(bool finger)
{
    uint64_t now = Core::Utils::GetTick();

    if (finger) {
        m_FingerAt = now;
    } else if (m_FingerPoints && now - m_FingerAt < 1000 * 1000000ULL) {
        /*
            Where a finger is, the system may move its pointer : what it
            says of the mouse around a touch isn't a hand on the mouse
        */
        return;
    }

    if (m_FingerPoints != finger) {
        m_FingerPoints      = finger;
        m_CursorNeedsUpdate = true;
    }
}

// }}}

// {{{ SystemMenu
void SystemMenu::addItem(SystemMenuItem *item)
{
    item->m_Next = m_Items;
    m_Items      = item;
}

void SystemMenu::deleteItems()
{
    SystemMenuItem *tmp = NULL, *cur = m_Items;
    while (cur != NULL) {
        tmp = cur->m_Next;
        delete cur;
        cur = tmp;
    }

    m_Items = NULL;
}

void SystemMenu::setIcon(std::vector<uint8_t> data, size_t width, size_t height)
{
    m_Icon.data   = std::move(data);
    m_Icon.width  = width;
    m_Icon.height = height;
}

SystemMenu::SystemMenu(UIInterface *ui) : m_UI(ui)
{
    m_Items = NULL;
}

SystemMenu::~SystemMenu()
{
    this->deleteItems();
}
// }}}

} // namespace Interface
} // namespace Nidium
