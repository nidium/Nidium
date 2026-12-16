/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <cmath>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <signal.h>

#include <SDL3/SDL.h>

#include "Core/TaskManager.h"
#include "Core/Utils.h"
#include "Net/HTTPStream.h"
#include "SystemInterface.h"
#include "Frontend/Context.h"
#include "Interface/FrameTrace.h"
#include "Frontend/InputHandler.h"
#include "Graphics/GLHeader.h"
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
#include "SDL_keycode_translate.h"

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
using Nidium::Frontend::InputTouch;

namespace Nidium {
namespace Interface {

extern UIInterface *__NidiumUI;

// {{{ UIInterface
UIInterface::UIInterface()
    : m_CurrentCursor(UIInterface::ARROW), m_NidiumCtx(NULL), m_Nml(NULL),
      m_Win(NULL), m_Gnet(APE_init()), m_Width(0), m_Height(0),
      m_FilePath(NULL), m_Initialized(false), m_IsOffscreen(false),
      m_ReadPixelInBuffer(false), m_Hidden(false), m_FBO(0),
      m_FrameBuffer(NULL), m_Console(NULL), m_MainGLCtx(NULL),
      m_SystemMenu(this)
{
    this->setSignalHandler();
}

void UIInterface::setGLContextAttribute()
{
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_BUFFER_SIZE, 32);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
}

bool UIInterface::createWindow(int width, int height)
{
    if (!m_Initialized) {
        /*
            NIDIUM_HIDDEN_WINDOW=1 : the window is never shown, and the
            application neither comes to the front nor has an icon (macOS).
            Everything else runs as if it was : frames are drawn at each
            refresh and the window can be read back. For what runs tests on
            the desktop of somebody.
        */
        const char *hiddenEnv = getenv("NIDIUM_HIDDEN_WINDOW");
        SDL_WindowFlags hidden = hiddenEnv != nullptr && hiddenEnv[0] != '\0' && hiddenEnv[0] != '0'
                                     ? SDL_WINDOW_HIDDEN
                                     : 0;

        if (hidden) {
            SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "1");
        }

#ifdef __linux__
        /*
            X11 when there's an X server (XWayland included), since that's
            what is tested ; Wayland otherwise. SDL_VIDEODRIVER overrides it.
        */
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11,wayland");
#endif

        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
            ndm_logf(NDM_LOG_ERROR, "UIInterface", "Can't init SDL:  %s", SDL_GetError());
            return false;
        }

#ifdef NIDIUM_VULKAN
        const char *turn = getenv("NIDIUM_TURN");

        m_Turn = turn != nullptr ? atoi(turn) : 0;

        if (m_Turn != 90 && m_Turn != 180 && m_Turn != 270) {
            m_Turn = 0;
        }
#endif

        bool side = m_Turn == 90 || m_Turn == 270;

        if (this->hasFixedSize()) {
            const SDL_DisplayMode *mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());

            if (mode != nullptr) {
                width  = side ? mode->h : mode->w;
                height = side ? mode->w : mode->h;
            }
        }

        /* Ignored by SDL if it isn't initialized */
        this->setGLContextAttribute();

#ifdef NIDIUM_METAL
        m_Win = SDL_CreateWindow(
            "nidium", width, height,
            SDL_WINDOW_METAL | SDL_WINDOW_HIGH_PIXEL_DENSITY | hidden);
#else
#ifdef __linux__
        /*
            TODO: the scale of the display. Until then the window has one
            pixel per point, and a compositor that scales (Wayland) enlarges
            it.
        */
        m_Win = SDL_CreateWindow("nidium", side ? height : width, side ? width : height,
#ifdef NIDIUM_VULKAN
                                 SDL_WINDOW_VULKAN | hidden);
#else
                                 SDL_WINDOW_OPENGL | hidden);
#endif
#else
        m_Win = SDL_CreateWindow(
            "nidium", width, height,
            SDL_WINDOW_OPENGL | SDL_WINDOW_HIGH_PIXEL_DENSITY | hidden);
#endif
#endif

        if (m_Win == NULL) {
            ndm_logf(NDM_LOG_ERROR, "UIInterface", "Can't create window (SDL) : %s", SDL_GetError());
            return false;
        }

        this->setupWindow();

        m_Width  = width;
        m_Height = height;

#ifdef NIDIUM_METAL
        /* No OpenGL context : the window is a layer of Metal */
        if ((m_Renderer = Graphics::MetalContext::Create(m_Win)) == NULL) {
            return false;
        }
#elif defined(NIDIUM_VULKAN)
        /* No OpenGL context either */
        if ((m_Renderer = Graphics::VulkanContext::Create(m_Win, m_Turn)) == NULL) {
            return false;
        }
#else
        if ((m_MainGLCtx = SDL_GL_CreateContext(m_Win)) == NULL) {
            ndm_logf(NDM_LOG_ERROR, "UIInterface", "Failed to create OpenGL context : %s", SDL_GetError());
            return false;
        }
#endif

        m_Held      = this->hasFixedSize();
        m_HeldSince = SDL_GetTicks();

        this->initControls();

        /*
            Text input isn't enabled by default (SDL3) : without this,
            only the key events are sent
        */
        SDL_StartTextInput(m_Win);

#ifndef NIDIUM_WINDOW_RENDERER
        /*
            Enable vertical sync
        */
        if (!SDL_GL_SetSwapInterval(m_DisplayPaced ? 0 : NIDIUM_VSYNC)) {
            ndm_log(NDM_LOG_ERROR, "UIInterface", "Can't vsync");
        }

        // glViewport(0, 0, width*2, height*2);
        ndm_logf(NDM_LOG_INFO, "UIInterface", "OpenGL version : %s", glGetString(GL_VERSION));
#endif

        this->onWindowCreated();

        /*
            While the user resizes the window the events are not polled:
            a watcher is called as soon as the size changes
        */
        SDL_AddEventWatch(UIInterface::WatchEvents, this);

        this->m_Initialized = true;
    }

    this->setWindowFrame(NIDIUM_WINDOWPOS_UNDEFINED_MASK,
                         NIDIUM_WINDOWPOS_UNDEFINED_MASK, width, height);

    /*
        This will create root canvas, initial size and so on
    */
    m_NidiumCtx->setUIObject(this);

    return true;
}

/*
    The wheel or the trackpad scrolls by (dx, dy) points (positive: to the right
    and down), with the mouse at (x, y). The canvases get a scroll event, which
    scrolls the one that can (CanvasHandler::handleScroll()), and a mousewheel
    event, which is the "wheel" of the DOM.
*/
void UIInterface::scrollWheel(int x, int y, double dx, double dy, int state, int flags, bool wheel)
{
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

bool UIInterface::hasFixedSize() const
{
    const char *driver = SDL_GetCurrentVideoDriver();

    return driver != nullptr && strcmp(driver, "kmsdrm") == 0;
}

void UIInterface::turnEvent(SDL_Event *event) const
{
    if (m_Turn == 0) {
        return;
    }

    /* From the window, |width| x |height|, to the picture. */
    auto point = [this](float *x, float *y, float width, float height) {
        float wx = *x, wy = *y;

        *x = m_Turn == 90 ? height - wy : (m_Turn == 180 ? width - wx : wy);
        *y = m_Turn == 90 ? wx : (m_Turn == 180 ? height - wy : width - wx);
    };
    auto vector = [this](float *x, float *y) {
        float wx = *x, wy = *y;

        *x = m_Turn == 90 ? -wy : (m_Turn == 180 ? -wx : wy);
        *y = m_Turn == 90 ? wx : (m_Turn == 180 ? -wy : -wx);
    };

    bool side = m_Turn == 90 || m_Turn == 270;
    /* The last pixel, not the edge : a position is in the pixel that has it */
    float width  = (side ? m_Height : m_Width) - 1;
    float height = (side ? m_Width : m_Height) - 1;

    switch (event->type) {
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP:
            point(&event->tfinger.x, &event->tfinger.y, 1, 1);
            vector(&event->tfinger.dx, &event->tfinger.dy);
            break;
        case SDL_EVENT_MOUSE_MOTION:
            point(&event->motion.x, &event->motion.y, width, height);
            vector(&event->motion.xrel, &event->motion.yrel);
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            point(&event->button.x, &event->button.y, width, height);
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            /* How it's turned is how the content goes, whichever way the display is */
            point(&event->wheel.mouse_x, &event->wheel.mouse_y, width, height);
            break;
        default:
            break;
    }
}

void UIInterface::handleEvent(const SDL_Event *event)
{
    float pixelRatio = Interface::SystemInterface::GetInstance()->backingStorePixelRatio();
    JSWindow *window = NULL;

    if (this->isContextReady()) {
        this->makeMainGLCurrent();
        window = JSWindow::GetObject(this->m_NidiumCtx->getNJS());
    }

    switch (event->type) {
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            if (window) {
                window->windowFocus();
            }
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            if (window) {
                window->windowBlur();
            }
            break;
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            /* No mouse event comes anymore : what was under the mouse isn't */
            if (window) {
                window->windowMouseLeave();
            }
            break;
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
            this->onDisplayChanged();
            [[fallthrough]];
        case SDL_EVENT_WINDOW_EXPOSED:
        case SDL_EVENT_WINDOW_SHOWN:
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            /* What the window shows may be lost : drawn again whatever changed */
            if (this->isContextReady()) {
                this->m_NidiumCtx->forceDraw();
            }
            break;
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP: {
            /*
                A finger on a touch screen : what it does to what scrolls
                (TouchScroll). A trackpad says where its fingers are too, and
                isn't one : what they scroll comes as a wheel.
            */
            if (SDL_GetTouchDeviceType(event->tfinger.touchID) != SDL_TOUCH_DEVICE_DIRECT) {
                break;
            }

            this->pointedBy(true);

            int width = m_Width, height = m_Height;

            /* SDL says where it is from 0 to 1 across the window, a little out of it at times */
            m_TouchScroll.finger(event->type == SDL_EVENT_FINGER_DOWN
                                     ? TouchScroll::kDown
                                     : (event->type == SDL_EVENT_FINGER_UP ? TouchScroll::kUp : TouchScroll::kMotion),
                                 event->tfinger.fingerID, nidium_clamp(event->tfinger.x, 0.0f, 1.0f) * width,
                                 nidium_clamp(event->tfinger.y, 0.0f, 1.0f) * height - NIDIUM_TITLEBAR_HEIGHT);
        } break;
        case SDL_EVENT_TEXT_EDITING:
            if (window && event->edit.text) {
                if (strlen(event->edit.text) > 0) {
                    window->onCompositionStart();
                    window->onCompositionUpdate(event->edit.text);
                    window->onCompositionEnd();
                }

                /* The text being composed (a dead key, an input method), empty once it ends */
                window->textEdit(event->edit.text, event->edit.start,
                                 event->edit.length);
            }
            break;
        case SDL_EVENT_TEXT_INPUT:
            if (window && event->text.text
                && strlen(event->text.text) > 0) {
                window->onKeyPress(event->text.text);
                window->textInput(event->text.text);
            }
            break;
        case SDL_EVENT_USER:
            break;
        case SDL_EVENT_QUIT:
            if (window && !window->onClose()) {
                break;
            }
            this->quit();

            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (event->motion.which != SDL_TOUCH_MOUSEID && (event->motion.xrel != 0 || event->motion.yrel != 0)) {
                this->pointedBy(false);
            }

            if (event->motion.which == SDL_TOUCH_MOUSEID && !m_TouchScroll.passes(TouchScroll::kMove)) {
                break;
            }

            if (window) {
                int x = event->motion.x;
                int y = event->motion.y;
                int xrel = event->motion.xrel;
                int yrel = event->motion.yrel;

                window->mouseMove(x, y - NIDIUM_TITLEBAR_HEIGHT, xrel, yrel);
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL: {
            /*
                What SDL makes of the wheel: notches (parts of them with a wheel
                that has no notches), positive away from the user and to the
                right. macOS doesn't come here: its events say more, and
                UICocoaInterface reads them itself.
            */
            double step = this->getScrollWheelStep();

            this->scrollWheel(event->wheel.mouse_x, event->wheel.mouse_y, event->wheel.x * step,
                              -event->wheel.y * step, InputEvent::kScrollState_move, 0);
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            /* The ones SDL makes of a finger : not for the application while that finger scrolls */
            if (event->button.which == SDL_TOUCH_MOUSEID
                && !m_TouchScroll.passes(event->button.down ? TouchScroll::kPress : TouchScroll::kRelease)) {
                break;
            }

            if (window) {
                int x = event->button.x;
                int y = event->button.y;

                window->mouseClick(x, y - NIDIUM_TITLEBAR_HEIGHT,
                                   event->button.down ? 1 : 0, event->button.button,
                                   event->button.clicks,
                                   event->button.which == SDL_TOUCH_MOUSEID ? JSWindow::kMouse_Touch : 0);
            }
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            int keyCode = 0;
            int mod     = 0;

            if (event->key.key == SDLK_R
                && (event->key.mod & SDL_KMOD_CTRL)
                && event->type == SDL_EVENT_KEY_DOWN) {

                if (m_PendingRefresh) {
                    break;
                }

                m_PendingRefresh = true;

                this->hitRefresh();

                break;
            }
            keyCode = SDLKeycodeToDOMCode(event->key.key);

            if (event->key.mod & SDL_KMOD_SHIFT
                || SDL_KEYCODE_GET_CODE(keyCode) == 16) {
                mod |= InputEvent::kKeyModifier_Shift;
            }
            if (event->key.mod & SDL_KMOD_ALT
                || SDL_KEYCODE_GET_CODE(keyCode) == 18) {
                mod |= InputEvent::kKeyModifier_Alt;
            }
            if (event->key.mod & SDL_KMOD_CTRL
                || SDL_KEYCODE_GET_CODE(keyCode) == 17) {
                mod |= InputEvent::kKeyModifier_Control;
            }
            if (event->key.mod & SDL_KMOD_GUI
                || SDL_KEYCODE_GET_CODE(keyCode) == 91) {
                mod |= InputEvent::kKeyModifier_Meta;
            }
            if (window) {
                window->onKeyUpDown(SDL_KEYCODE_GET_CODE(keyCode),
                                    SDL_KEYCODE_GET_LOCATION(keyCode),
                                    mod, event->key.repeat,
                                    event->type == SDL_EVENT_KEY_UP ? true : false);

                // Legacy method
                window->keyupdown(SDL_KEYCODE_GET_CODE(keyCode), mod,
                                  event->key.down ? 1 : 0, event->key.repeat,
                                  SDL_KEYCODE_GET_LOCATION(keyCode));
            }

            break;
        }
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
        SDL_GL_SetSwapInterval(0);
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
        SDL_GL_SetSwapInterval(NIDIUM_VSYNC);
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

/* The loop was woken up, maybe by something else */
void UIInterface::DisplayWakeup(ape_global *ape, void *arg)
{
    UIInterface *uii = static_cast<UIInterface *>(arg);

    if (!uii->m_DisplayTickPending.exchange(false)) {
        return;
    }

    uii->m_LastDisplayTick = Core::Utils::GetTick();
    FrameTrace::Count(FrameTrace::Woken);

    uii->tick(uii->m_DisplayTickTime.load());
}

int UIInterface::HandleEvents(void *arg)
{
    UIInterface *uii = static_cast<UIInterface *>(arg);

    if (uii->m_DisplayPaced
        && Core::Utils::GetTick() - uii->m_LastDisplayTick
               < NIDIUM_DISPLAY_TICK_TIMEOUT_NS) {
        /* The display runs tick(), this only watches that it goes on */
        return 50;
    }

    FrameTrace::Count(FrameTrace::TimerTicks);
    /* The display doesn't tick : the lines of the trace are asked from here */
    FrameTrace::Line(Core::Utils::GetTick());
    uii->tick(0);

    return 8;
}

void UIInterface::tick(uint64_t frameTime)
{
    UIInterface *uii = this;

    SDL_Event event;
    bool gotEvents = false;

    FrameTrace::Count(FrameTrace::Ticks);

    while (SDL_PollEvent(&event)) {
        uii->turnEvent(&event);
        uii->handleEvent(&event);
        gotEvents = true;
    }

    if (!uii->m_UserResize.empty()) {
        std::vector<int> sizes;

        sizes.swap(uii->m_UserResize);

        for (size_t i = 0; i + 1 < sizes.size(); i += 2) {
            /*
                The window is given a size nidium doesn't have : the event that comes
                (WatchEvents()) is the one of a resize by the user
            */
            SDL_SetWindowSize(uii->m_Win, sizes[i], sizes[i + 1]);
            SDL_SyncWindow(uii->m_Win);
            uii->windowResized(sizes[i], sizes[i + 1]);
        }

        gotEvents = true;
    }

    /* What a finger scrolled goes on once it left */
    uii->m_TouchScroll.tick();

    if (uii->m_DoRefresh) {
        uii->hitRefresh();
        uii->m_DoRefresh = false;
    }

    if (uii->m_DoRefresh) {
        uii->hitRefresh();
        uii->m_DoRefresh = false;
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

        /* Nothing changed : what is displayed is kept */
        if (!uii->m_NidiumCtx->needsFrame()) {
            uii->presentPending();
            return;
        }

        FrameTrace::Count(FrameTrace::Needed);
        uii->makeMainGLCurrent();
        uii->m_NidiumCtx->setFrameTime(frameTime);
        FrameTrace::Count(FrameTrace::Run);

        /* This frame is the first one that shows the application */
        if (uii->m_Held
            && (uii->m_NidiumCtx->isApplicationReady() || SDL_GetTicks() - uii->m_HeldSince > 10000)) {
            uii->m_Held = false;
        }

        if (!uii->m_NidiumCtx->frame(true)) {
            /* The window already shows this frame : nothing to present */
            uii->presentPending();
            return;
        }

        FrameTrace::Count(FrameTrace::Drawn);
    }

#ifndef NIDIUM_WINDOW_RENDERER
    if (uii->getFBO() != 0 && uii->m_NidiumCtx) {
        glReadBuffer(GL_COLOR_ATTACHMENT0);

        glReadPixels(0, 0, uii->getWidth(), uii->getHeight(), GL_RGBA,
                     GL_UNSIGNED_BYTE, uii->getFrameBufferData());
        uint8_t *pdata = uii->getFrameBufferData();

        uii->m_NidiumCtx->rendered(pdata, uii->getWidth(), uii->getHeight());
    } else
#endif
    {
        uii->present();
    }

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

void UIInterface::onNMLLoaded()
{
    if (!this->createWindow(this->m_Nml->getMetaWidth(),
                            this->m_Nml->getMetaHeight()
                                + NIDIUM_TITLEBAR_HEIGHT)) {
        Core::Utils::Exit(2);
    }

    this->setWindowTitle(this->m_Nml->getMetaTitle());
    this->setWindowResizable(this->m_Nml->getMetaResizable(), this->m_Nml->getMetaMinWidth(),
                             this->m_Nml->getMetaMinHeight());

    /*
        A press where the application says so drags the window (canvas.windowDrag) : what a
        window without title bar is moved from. SDL asks at each press.
    */
    SDL_SetWindowHitTest(this->m_Win, [](SDL_Window *, const SDL_Point *at, void *data) -> SDL_HitTestResult {
        UIInterface *ui = static_cast<UIInterface *>(data);

        return ui->m_Turn == 0 && ui->m_NidiumCtx && ui->m_NidiumCtx->isWindowDragAt(at->x, at->y) ? SDL_HITTEST_DRAGGABLE : SDL_HITTEST_NORMAL;
    }, this);

    if (this->m_Nml->getMetaTitleBarHidden()) {
        this->setTitleBarHidden(this->m_Nml->getMetaButtonsX(), this->m_Nml->getMetaButtonsY());
    }
}

bool UIInterface::makeMainGLCurrent()
{
    if (!m_MainGLCtx) return false;
    return SDL_GL_MakeCurrent(this->m_Win, m_MainGLCtx);
}

void UIInterface::present()
{
    if (m_Held) {
        return;
    }

#ifdef NIDIUM_WINDOW_RENDERER
    if (m_Renderer) {
        m_Renderer->present(Graphics::SkiaContext::GetGrContext());
    }
#else
    this->makeMainGLCurrent();
    SDL_GL_SwapWindow(m_Win);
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

SDL_GLContext UIInterface::getCurrentGLContext()
{
    return SDL_GL_GetCurrentContext();
}

bool UIInterface::makeGLCurrent(SDL_GLContext ctx)
{
    return SDL_GL_MakeCurrent(this->m_Win, ctx);
}

SDL_GLContext UIInterface::createSharedContext(bool webgl)
{
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);

    SDL_GLContext created = SDL_GL_CreateContext(this->m_Win);

    return created;
}

void UIInterface::setWindowTitle(const char *name)
{
    SDL_SetWindowTitle(m_Win,
                       (name == NULL || *name == '\0' ? "nidium" : name));
}

const char *UIInterface::getWindowTitle() const
{
    return SDL_GetWindowTitle(m_Win);
}

void UIInterface::setClipboardText(const char *text)
{
    SDL_SetClipboardText(text);
}

void UIInterface::setTextInputArea(int x, int y, int width, int height)
{
    SDL_Rect rect = { x, y, width, height };

    if (m_Win) {
        SDL_SetTextInputArea(m_Win, &rect, 0);
    }
}

char *UIInterface::getClipboardText()
{
    return SDL_GetClipboardText();
}


void UIInterface::setCursor(CURSOR_TYPE type)
{
    if (m_CurrentCursor != type) {
        m_CursorNeedsUpdate = true;
        m_CurrentCursor = type;
        ndm_logf(NDM_LOG_DEBUG, "UIInterface", "Set new cursor %d", type);
    }
}


void UIInterface::deleteGLContext(SDL_GLContext ctx)
{
    SDL_GL_DestroyContext(ctx);
}

void UIInterface::quit()
{
    this->stopApplication();
    SDL_Quit();
    /* Ends the process */
    this->quitApplication();
}

void UIInterface::refresh()
{
#ifdef NIDIUM_WINDOW_RENDERER
    if (this->m_NidiumCtx) {
        this->m_NidiumCtx->forceDraw();
        this->m_NidiumCtx->frame();
    }

    this->present();
#else
    int oswap = 0;

    SDL_GL_GetSwapInterval(&oswap);
    SDL_GL_SetSwapInterval(0);

    if (this->m_NidiumCtx) {
        this->makeMainGLCurrent();
        this->m_NidiumCtx->forceDraw();
        this->m_NidiumCtx->frame();
    }

    SDL_GL_SwapWindow(this->m_Win);

    SDL_GL_SetSwapInterval(oswap);
#endif
}

static void SignalHandler(int sig)
{
    UIInterface *interface = Nidium::Interface::__NidiumUI;

    interface->signalHandler(sig);
}

void UIInterface::setSignalHandler()
{
    signal(SIGHUP, SignalHandler);
}

void UIInterface::signalHandler(int sig)
{
    switch(sig) {
        case SIGHUP:
            this->m_DoRefresh = true;;
            break;
    }
}

void UIInterface::centerWindow()
{
    SDL_SetWindowPosition(this->m_Win, SDL_WINDOWPOS_CENTERED,
                          SDL_WINDOWPOS_CENTERED);
}

void UIInterface::getScreenSize(int *width, int *height)
{
    SDL_Rect bounds;
    memset(&bounds, 0, sizeof(bounds));

    SDL_GetDisplayBounds(SDL_GetDisplayForWindow(this->m_Win), &bounds);

    if (width) *width = bounds.w;
    if (height) *height = bounds.h;
}

void UIInterface::setWindowPosition(int x, int y)
{
    SDL_SetWindowPosition(this->m_Win, (x == NIDIUM_WINDOWPOS_UNDEFINED_MASK)
                                           ? SDL_WINDOWPOS_UNDEFINED_MASK
                                           : x,
                          (y == NIDIUM_WINDOWPOS_UNDEFINED_MASK)
                              ? SDL_WINDOWPOS_UNDEFINED_MASK
                              : y);
}

void UIInterface::getWindowPosition(int *x, int *y)
{
    SDL_GetWindowPosition(this->m_Win, x, y);
}

void UIInterface::setWindowSize(int w, int h)
{
    if (this->hasFixedSize()) {
        return;
    }

    this->m_Width  = w;
    this->m_Height = h;

    if (m_Turn == 90 || m_Turn == 270) {
        std::swap(w, h);
    }

    SDL_SetWindowSize(this->m_Win, w, h);
}

void UIInterface::setWindowResizable(bool resizable, int minWidth, int minHeight)
{
    if (this->hasFixedSize()) {
        return;
    }

    if (m_Turn == 90 || m_Turn == 270) {
        std::swap(minWidth, minHeight);
    }

    SDL_SetWindowResizable(this->m_Win, resizable);

    if (resizable) {
        /* What the application says it needs (<minsize>), or a size nothing is readable under */
        SDL_SetWindowMinimumSize(this->m_Win, minWidth > 0 ? minWidth : 320, minHeight > 0 ? minHeight : 240);
    }
}

bool UIInterface::WatchEvents(void *arg, SDL_Event *event)
{
    UIInterface *UI = static_cast<UIInterface *>(arg);

    if (event->type == SDL_EVENT_WINDOW_RESIZED
        && event->window.windowID == SDL_GetWindowID(UI->m_Win)) {

        bool side = UI->m_Turn == 90 || UI->m_Turn == 270;

        UI->windowResized(side ? event->window.data2 : event->window.data1,
                          side ? event->window.data1 : event->window.data2);
    } else if (event->type == SDL_EVENT_WINDOW_EXPOSED && event->window.data1 == 1
               && event->window.windowID == SDL_GetWindowID(UI->m_Win)) {
        /* SDL says so 60 times a second while an edge of the window is dragged */
        UI->liveResizeUpdate();
    }

    return true;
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

    if (m_NidiumCtx->frame(true)) {
        FrameTrace::Count(FrameTrace::Drawn);
        this->present();
    }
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
    m_NidiumCtx->sizeNeedUpdate();
    m_NidiumCtx->sizeChanged(w, h);
}

void UIInterface::setWindowFrame(int x, int y, int w, int h)
{
    if (x == NIDIUM_WINDOWPOS_CENTER_MASK) x = SDL_WINDOWPOS_CENTERED;
    if (y == NIDIUM_WINDOWPOS_CENTER_MASK) y = SDL_WINDOWPOS_CENTERED;

    this->setWindowSize(w, h);
    this->setWindowPosition(x, y);
}

void UIInterface::setWindowFullscreen(bool on)
{
    if (m_Win != nullptr && !SDL_SetWindowFullscreen(m_Win, on)) {
        ndm_logf(NDM_LOG_ERROR, "UIInterface", "The window can't be %s : %s", on ? "made full screen" : "taken out of full screen",
                 SDL_GetError());
    }
}

bool UIInterface::isWindowFullscreen() const
{
    return m_Win != nullptr && (SDL_GetWindowFlags(m_Win) & SDL_WINDOW_FULLSCREEN) != 0;
}

void UIInterface::toggleOfflineBuffer(bool val)
{
#if !defined(NIDIUM_OPENGLES) && !defined(NIDIUM_WINDOW_RENDERER)
    if (val && !m_ReadPixelInBuffer) {
        this->initPBOs();
    } else if (!val && m_ReadPixelInBuffer) {

        glDeleteBuffers(NUM_PBOS, m_PBOs.pbo);
        free(m_FrameBuffer);
        m_FrameBuffer     = nullptr;
        m_FrameBufferSize = 0;
    }
    m_ReadPixelInBuffer = val;
#endif
}

void UIInterface::initPBOs()
{
    if (m_ReadPixelInBuffer) {
        return;
    }

#ifdef NIDIUM_WINDOW_RENDERER
    return;
#endif

    /* The size readScreenPixel() reads */
    float pixelRatio = SystemInterface::GetInstance()->backingStorePixelRatio();
    int width = m_Width * pixelRatio;
    int height = m_Height * pixelRatio;
    uint32_t screenPixelSize = static_cast<uint32_t>(width) * height * 4;

    glGenBuffers(NUM_PBOS, m_PBOs.pbo);
    for (int i = 0; i < NUM_PBOS; i++) {
        glBindBuffer(GL_PIXEL_PACK_BUFFER, m_PBOs.pbo[i]);
        glBufferData(GL_PIXEL_PACK_BUFFER, screenPixelSize, 0, GL_DYNAMIC_READ);
    }

    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

    m_PBOs.vram2sys = 0;
    m_PBOs.gpu2vram = NUM_PBOS - 1;

    m_FrameBuffer     = static_cast<uint8_t *>(malloc(screenPixelSize));
    m_FrameBufferSize = m_FrameBuffer ? screenPixelSize : 0;
}

uint8_t *UIInterface::readScreenPixel()
{
    /*
        The context of a WebGL canvas can be the current one (e.g. the GC
        just finalized it) : the screen is in the main one
    */
    this->makeMainGLCurrent();

    float pixelRatio = SystemInterface::GetInstance()->backingStorePixelRatio();
    int width = m_Width * pixelRatio;
    int height = m_Height * pixelRatio;

#ifdef NIDIUM_WINDOW_RENDERER
    /* The last image of the window is kept by the renderer */
    size_t size = static_cast<size_t>(width) * height * 4;

    if (size != m_FrameBufferSize) {
        free(m_FrameBuffer);
        m_FrameBuffer     = static_cast<uint8_t *>(calloc(1, size));
        m_FrameBufferSize = m_FrameBuffer ? size : 0;
    }

    if (!m_FrameBuffer || !m_Renderer
        || !m_Renderer->readPixels(Graphics::SkiaContext::GetGrContext(),
                                   m_FrameBuffer, width, height)) {
        ndm_log(NDM_LOG_ERROR, "UIInterface", "Failed to read the window");
        return NULL;
    }

    return m_FrameBuffer;
#else
    if (m_ReadPixelInBuffer && m_FrameBufferSize != static_cast<size_t>(width) * height * 4) {
        /* The buffers have the size the window had : it was resized since */
        this->toggleOfflineBuffer(false);
    }

    if (!m_ReadPixelInBuffer) {
        this->toggleOfflineBuffer(true);
    }

    if (!m_FrameBuffer) {
        return NULL;
    }

    glReadBuffer(GL_COLOR_ATTACHMENT0);

    glBindBuffer(GL_PIXEL_PACK_BUFFER, m_PBOs.pbo[m_PBOs.gpu2vram]);

    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, 0);

    glBindBuffer(GL_PIXEL_PACK_BUFFER, m_PBOs.pbo[m_PBOs.vram2sys]);
    uint8_t *ret = (uint8_t *)glMapBuffer(GL_PIXEL_PACK_BUFFER, GL_READ_ONLY);
    if (!ret) {
        uint32_t err = glGetError();
        ndm_logf(NDM_LOG_ERROR, "UIInterface", "Failed to map buffer: Error %d", err);
        return NULL;
    }

    /* Flip Y pixels (row by row) */
    for (uint32_t i = 0; i < height; i++) {
        memcpy(m_FrameBuffer + i * width * 4,
                &ret[(height - i - 1) * width * 4],
                width * 4);
    }

    glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

    int temp = m_PBOs.pbo[0];
    for (int i = 1; i < NUM_PBOS; i++)
        m_PBOs.pbo[i - 1]    = m_PBOs.pbo[i];
    m_PBOs.pbo[NUM_PBOS - 1] = temp;

    return m_FrameBuffer;
#endif
}

int UIInterface::useOffScreenRendering(bool val)
{
#ifdef NIDIUM_WINDOW_RENDERER
    /* Nothing uses it */
    return 0;
#endif
    if (!val && m_IsOffscreen) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        m_IsOffscreen = false;
        m_FBO = 0;
        free(m_FrameBuffer);
        m_FrameBuffer = NULL;
        // TODO : delete fbo & renderbuffer
        return 0;
    }

    if (val && !m_IsOffscreen) {
        GLuint fbo, render_buf;
        glGenFramebuffers(1, &fbo);
        glGenRenderbuffers(1, &render_buf);

        glBindRenderbuffer(GL_RENDERBUFFER, render_buf);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA4, m_Width, m_Height);

        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
        glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                  GL_RENDERBUFFER, render_buf);

        m_FBO = fbo;

        m_FrameBuffer = (uint8_t *)malloc(m_Width * m_Height * 4);

        SDL_HideWindow(m_Win);

        return fbo;
    }

    return 0;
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
    if (this->m_Nml) {
        delete this->m_Nml;
        this->m_Nml = NULL;
    }
    if (this->m_NidiumCtx) {
        delete this->m_NidiumCtx;
        this->m_NidiumCtx = NULL;
    }

    m_PendingRefresh = false;

#ifdef NIDIUM_WINDOW_RENDERER
    if (m_Renderer) {
        GrDirectContext *gr = Graphics::SkiaContext::GetGrContext();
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
    SDL_GL_SwapWindow(this->m_Win);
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
        SDL_HideWindow(m_Win);

        APE_timer_setlowresolution(this->m_Gnet, 1);
    }
}

void UIInterface::showWindow()
{
    if (m_Hidden) {
        m_Hidden = false;
        SDL_ShowWindow(m_Win);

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

void UIInterface::hideCursor(bool state)
{
    if (state) {
        SDL_HideCursor();
    } else {
        SDL_ShowCursor();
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
