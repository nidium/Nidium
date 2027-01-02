/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Interface/SystemInterface.h"
#include "Interface/sdl/SDLUIInterface.h"

#include <algorithm>
#include <math.h>
#include <string.h>
#include <utility>

#include <SDL3/SDL.h>
#ifdef NIDIUM_METAL
#include <SDL3/SDL_metal.h>
#endif

#include "Core/Utils.h"
#include "Frontend/Context.h"
#include "Frontend/InputHandler.h"
#include "Frontend/NML.h"
#include "Graphics/GLHeader.h"
#ifdef NIDIUM_METAL
#include "Graphics/MetalContext.h"
#endif
#ifdef NIDIUM_VULKAN
#include "Graphics/VulkanContext.h"
#endif
#ifdef _WIN32
#include "Graphics/D3D11Context.h"
#endif
#if defined(__linux__) && defined(NIDIUM_WEBGL_ENABLED) && !defined(NIDIUM_VULKAN)
/* The context of the window and the ones of ANGLE share their textures, and the thread */
#define NIDIUM_ANGLE_SHARES
#include "Graphics/ANGLEContext.h"
#endif
#include "Interface/sdl/SDL_keycode_translate.h"

#define NIDIUM_VSYNC 1

using Nidium::Frontend::InputEvent;

namespace Nidium {
namespace Interface {

SDLUIInterface::SDLUIInterface()
{
}

SDLUIInterface::~SDLUIInterface()
{
}

int SDLUIInterface::toSDL(int points) const
{
    return m_Unit == 1 ? points : static_cast<int>(floorf(points * m_Unit + 0.001f));
}

int SDLUIInterface::fromSDL(int units) const
{
    return m_Unit == 1 ? units : static_cast<int>(ceilf(units / m_Unit - 0.001f));
}

void SDLUIInterface::setGLContextAttribute()
{
#ifndef NIDIUM_NO_OPENGL
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_BUFFER_SIZE, 32);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    /*
        OpenGL 3.2 core : the lowest nidium runs on, and the driver answers with the best context
        compatible with it (Mesa 25 : 4.5, measured 2026-12-31 ; on macOS SDL only knows the legacy
        and the 3.2 core profiles of Cocoa, so more can't be asked for there). Nothing asks for more : the
        shaders are written in the GLSL of WebGL and translated to the GLSL of whatever context this
        makes (notes/skia.md), and of 653 frontend tests none needs more than 3.2 (issue 45).
    */
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                        SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
#endif
}

/*
    What the driver gives when no OpenGL 3.2 core context could be made : "2.1" says the machine is too
    old for nidium, "4.5 (Compatibility Profile)" that it has the version but not as a core profile, and
    "4.5 (Core Profile)" that something else went wrong (EGL, GLX, a driver that isn't loaded) -- which
    the error of SDL alone doesn't tell apart. EGL, GLX and Cocoa never give a version lower than the one
    asked for, they refuse (EGL_BAD_MATCH), so a context asked for with no attribute at all is the only
    way to know. On macOS that one is the legacy profile, which says 2.1 whatever the Mac can do : hence
    "without it", and not "at best".
*/
void SDLUIInterface::logGLContextFailure()
{
#ifndef NIDIUM_NO_OPENGL
    SDL_GL_ResetAttributes();

    SDL_GLContext any = SDL_GL_CreateContext(m_Win);

    if (any == NULL) {
        ndm_logf(NDM_LOG_ERROR, "UIInterface",
                 "nidium needs an OpenGL 3.2 core context, and this system "
                 "gives no OpenGL context at all");
    } else {
        /* The context SDL just made is the current one */
        const char *version
            = reinterpret_cast<const char *>(glGetString(GL_VERSION));
        const char *renderer
            = reinterpret_cast<const char *>(glGetString(GL_RENDERER));

        ndm_logf(NDM_LOG_ERROR, "UIInterface",
                 "nidium needs an OpenGL 3.2 core context : without it the "
                 "driver gives \"%s\" (%s)",
                 version != NULL ? version : "no version",
                 renderer != NULL ? renderer : "no renderer");

        SDL_GL_DestroyContext(any);
    }

    /* What the window asks for again, for whoever would ask for a context after this */
    this->setGLContextAttribute();
#endif
}

bool SDLUIInterface::createWindow(int width, int height)
{
    if (!m_Initialized) {
        /*
            NIDIUM_HIDDEN_WINDOW=1 : the window is never shown, and the
            application neither comes to the front nor has an icon (macOS).
            Everything else runs as if it was : frames are drawn at each
            refresh and the window can be read back. For what runs tests on
            the desktop of somebody.
        */
        SDL_WindowFlags hidden = SystemInterface::HidesWindow() ? SDL_WINDOW_HIDDEN : 0;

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
#ifdef NIDIUM_ANGLE_SHARES
        /* With X11 too, where SDL prefers GLX : what WebGL draws is shared through EGL. SDL_VIDEO_FORCE_EGL=0 for GLX */
        SDL_SetHint(SDL_HINT_VIDEO_FORCE_EGL, "1");
#endif

        /* A finger is given as it is : UIInterface::finger() makes the mouse of the first one */
        SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");

        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
            ndm_logf(NDM_LOG_ERROR, "UIInterface", "Can't init SDL:  %s",
                     SDL_GetError());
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
            const SDL_DisplayMode *mode
                = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());

            if (mode != nullptr) {
                width  = side ? mode->h : mode->w;
                height = side ? mode->w : mode->h;
            }
        }

        /* Ignored by SDL if it isn't initialized */
        this->setGLContextAttribute();

#ifdef NIDIUM_METAL
        m_Win = SDL_CreateWindow("nidium", width, height,
                                 SDL_WINDOW_METAL
                                     | SDL_WINDOW_HIGH_PIXEL_DENSITY | hidden);
#elif defined(_WIN32)
        /* Direct3D makes its swap chain itself */
        m_Win = SDL_CreateWindow("nidium", this->toSDL(width), this->toSDL(height),
                                 SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
        /* Shown with its first image (onFirstImage()) */
        m_ShowLater = !hidden;
#else
#ifdef __linux__
        /*
            TODO: the scale of the display. Until then the window has one
            pixel per point, and a compositor that scales (Wayland) enlarges
            it.
        */
        m_Win = SDL_CreateWindow("nidium", side ? height : width,
                                 side ? width : height,
#ifdef NIDIUM_VULKAN
                                 SDL_WINDOW_VULKAN | hidden);
#else
                                 SDL_WINDOW_OPENGL | hidden);
#endif
#else
        m_Win = SDL_CreateWindow("nidium", width, height,
                                 SDL_WINDOW_OPENGL
                                     | SDL_WINDOW_HIGH_PIXEL_DENSITY | hidden);
#endif
#endif

#ifdef NIDIUM_ANGLE_SHARES
        if (m_Win == NULL) {
            /* A system without EGL : GLX, and no WebGL */
            ndm_logf(NDM_LOG_ERROR, "UIInterface", "Can't create a window with EGL : %s", SDL_GetError());
            SDL_SetHintWithPriority(SDL_HINT_VIDEO_FORCE_EGL, "0", SDL_HINT_OVERRIDE);
            m_Win = SDL_CreateWindow("nidium", width, height, SDL_WINDOW_OPENGL | hidden);
        }
#endif

        if (m_Win == NULL) {
            ndm_logf(NDM_LOG_ERROR, "UIInterface",
                     "Can't create window (SDL) : %s", SDL_GetError());
            return false;
        }

        this->setupWindow();

        m_Width  = width;
        m_Height = height;

#ifdef NIDIUM_METAL
        /*
            No OpenGL context : the window is a layer of Metal. Its view is
            the one SDL makes, none of its drawables is ever asked.
        */
        SDL_MetalView view = SDL_Metal_CreateView(m_Win);

        if (!view) {
            ndm_logf(NDM_LOG_ERROR, "UIInterface",
                     "Can't create the Metal view : %s", SDL_GetError());
            return false;
        }

        m_MetalView = view;

        if ((m_Renderer
             = Graphics::MetalContext::Create(SDL_Metal_GetLayer(view), view))
            == NULL) {
            return false;
        }
#elif defined(_WIN32)
        void *hwnd = SDL_GetPointerProperty(SDL_GetWindowProperties(m_Win), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);

        if ((m_Renderer = Graphics::D3D11Context::Create(hwnd)) == NULL) {
            return false;
        }
#elif defined(NIDIUM_VULKAN)
        /* No OpenGL context either */
        if ((m_Renderer = Graphics::VulkanContext::Create(m_Win, m_Turn))
            == NULL) {
            return false;
        }
#else
        if ((m_MainGLCtx
             = reinterpret_cast<NativeGLContext>(SDL_GL_CreateContext(m_Win)))
            == NULL) {
            ndm_logf(NDM_LOG_ERROR, "UIInterface",
                     "Failed to create OpenGL context : %s", SDL_GetError());
            this->logGLContextFailure();
            m_WindowFailure = "its window needs OpenGL 3.2 core, which this "
                              "driver doesn't give";
            return false;
        }
#endif

        m_Held      = this->holdTime() > 0;
        m_HeldSince = Core::Utils::GetTick();

        this->initControls();

        /*
            Text input isn't enabled by default (SDL3) : without this, only
            the key events are sent. Where the keyboard is on the screen it
            would come now : it comes when a field has the focus instead
            (startTextInput()).
        */
        if (!SDL_HasScreenKeyboardSupport()) {
            SDL_StartTextInput(m_Win);
        }

#ifndef NIDIUM_WINDOW_RENDERER
        /*
            Enable vertical sync
        */
        if (!SDL_GL_SetSwapInterval(m_DisplayPaced ? 0 : NIDIUM_VSYNC)) {
            ndm_log(NDM_LOG_ERROR, "UIInterface", "Can't vsync");
        }

        ndm_logf(NDM_LOG_INFO, "UIInterface", "OpenGL version : %s",
                 glGetString(GL_VERSION));
#endif

        /* Whether the system is dark (prefers-color-scheme), and later when it changes (SDL_EVENT_SYSTEM_THEME_CHANGED) */
        this->setColorScheme(SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK);

        this->onWindowCreated();

        /*
            While the user resizes the window the events are not polled:
            a watcher is called as soon as the size changes
        */
        SDL_AddEventWatch(SDLUIInterface::WatchEvents, this);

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

void SDLUIInterface::onNMLLoaded()
{
    UIInterface::onNMLLoaded();

    /*
        A press where the application says so drags the window (canvas.windowDrag) : what a
        window without title bar is moved from. SDL asks at each press.
    */
    SDL_SetWindowHitTest(
        this->m_Win,
        [](SDL_Window *, const SDL_Point *at, void *data) -> SDL_HitTestResult {
            SDLUIInterface *ui = static_cast<SDLUIInterface *>(data);

            return ui->m_Turn == 0 && ui->m_NidiumCtx
                           && ui->m_NidiumCtx->isWindowDragAt(at->x / ui->m_Unit, at->y / ui->m_Unit)
                       ? SDL_HITTEST_DRAGGABLE
                       : SDL_HITTEST_NORMAL;
        },
        this);
}

bool SDLUIInterface::hasFixedSize() const
{
    const char *driver = SDL_GetCurrentVideoDriver();

    return driver != nullptr && strcmp(driver, "kmsdrm") == 0;
}

void SDLUIInterface::turnEvent(SDL_Event *event) const
{
    if (m_Unit != 1) {
        switch (event->type) {
            case SDL_EVENT_MOUSE_MOTION:
                event->motion.x /= m_Unit;
                event->motion.y /= m_Unit;
                event->motion.xrel /= m_Unit;
                event->motion.yrel /= m_Unit;
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                event->button.x /= m_Unit;
                event->button.y /= m_Unit;
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                event->wheel.mouse_x /= m_Unit;
                event->wheel.mouse_y /= m_Unit;
                break;
            default:
                break;
        }
    }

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
        case SDL_EVENT_FINGER_CANCELED:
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

bool SDLUIInterface::nextEvent(SDL_Event *event)
{
    return SDL_PollEvent(event);
}

bool SDLUIInterface::pollEvents()
{
    SDL_Event event;
    bool gotEvents = false;

    while (this->nextEvent(&event)) {
        this->turnEvent(&event);
        this->handleEvent(&event);
        gotEvents = true;
    }

    return gotEvents;
}

void SDLUIInterface::handleEvent(const SDL_Event *event)
{
    switch (event->type) {
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            this->windowFocused(true);
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            this->windowFocused(false);
            break;
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            this->windowMouseLeft();
            break;
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
            this->followScale();
            break;
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
            this->onDisplayChanged();
            [[fallthrough]];
        case SDL_EVENT_SYSTEM_THEME_CHANGED:
            this->setColorScheme(SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK);
            break;
        case SDL_EVENT_WINDOW_EXPOSED:
        case SDL_EVENT_WINDOW_SHOWN:
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            this->windowExposed();
            break;
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED: {
            /*
                A trackpad says where its fingers are too, and isn't a touch
                screen : what they scroll comes as a wheel.
            */
            if (SDL_GetTouchDeviceType(event->tfinger.touchID)
                != SDL_TOUCH_DEVICE_DIRECT) {
                break;
            }

            /* SDL says where it is from 0 to 1 across the window, a little out of it at times */
            this->finger(event->type == SDL_EVENT_FINGER_DOWN
                             ? TouchScroll::kDown
                             : (event->type == SDL_EVENT_FINGER_UP
                                    ? TouchScroll::kUp
                                    : (event->type == SDL_EVENT_FINGER_CANCELED
                                           ? TouchScroll::kCancel
                                           : TouchScroll::kMotion)),
                         event->tfinger.fingerID,
                         nidium_clamp(event->tfinger.x, 0.0f, 1.0f) * m_Width,
                         nidium_clamp(event->tfinger.y, 0.0f, 1.0f) * m_Height);
        } break;
        case SDL_EVENT_TEXT_EDITING:
            if (event->edit.text) {
                this->textEditing(event->edit.text, event->edit.start,
                                  event->edit.length);
            }
            break;
        case SDL_EVENT_TEXT_INPUT:
            if (event->text.text) {
                this->textInput(event->text.text);
            }
            break;
        case SDL_EVENT_QUIT:
            this->windowCloseRequested();
            break;
        case SDL_EVENT_MOUSE_MOTION:
            /* (a touch makes none : SDL_HINT_TOUCH_MOUSE_EVENTS) */
            if (event->motion.which != SDL_TOUCH_MOUSEID) {
                this->mouseMoved(event->motion.x, event->motion.y,
                                 event->motion.xrel, event->motion.yrel, false);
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

            this->scrollWheel(event->wheel.mouse_x, event->wheel.mouse_y,
                              event->wheel.x * step, -event->wheel.y * step,
                              InputEvent::kScrollState_move, 0);
            break;
        }
        case SDL_EVENT_PINCH_BEGIN:
            m_PinchScale = 1;
            break;
        case SDL_EVENT_PINCH_UPDATE: {
            float scale = event->pinch.scale;

#ifndef __APPLE__
            /* X11 and Wayland count from the start of the gesture, and SDL gives it as it is */
            if (!(scale > 0)) {
                break;
            }

            std::swap(scale, m_PinchScale);
            scale = m_PinchScale / scale;
#endif

            /* It doesn't say where */
            SDL_Event at = {};

            at.type = SDL_EVENT_MOUSE_WHEEL;
            SDL_GetMouseState(&at.wheel.mouse_x, &at.wheel.mouse_y);
            this->turnEvent(&at);
            this->pinch(at.wheel.mouse_x, at.wheel.mouse_y, scale);
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (event->button.which != SDL_TOUCH_MOUSEID) {
                this->mouseButton(event->button.x, event->button.y,
                                  event->button.down, event->button.button,
                                  event->button.clicks, false);
            }
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            int keyCode = SDLKeycodeToDOMCode(event->key.key);
            int code    = SDL_KEYCODE_GET_CODE(keyCode);
            int mod     = 0;

            if (event->key.mod & SDL_KMOD_SHIFT || code == 16) {
                mod |= InputEvent::kKeyModifier_Shift;
            }
            if (event->key.mod & SDL_KMOD_ALT || code == 18) {
                mod |= InputEvent::kKeyModifier_Alt;
            }
            if (event->key.mod & SDL_KMOD_CTRL || code == 17) {
                mod |= InputEvent::kKeyModifier_Control;
            }
            if (event->key.mod & SDL_KMOD_GUI || code == 91) {
                mod |= InputEvent::kKeyModifier_Meta;
            }

            this->keyEvent(code, SDL_KEYCODE_GET_LOCATION(keyCode), mod,
                           event->key.repeat, event->type == SDL_EVENT_KEY_UP);
            break;
        }
        default:
            break;
    }
}

bool SDLUIInterface::WatchEvents(void *arg, SDL_Event *event)
{
    SDLUIInterface *UI = static_cast<SDLUIInterface *>(arg);

    if (event->type == SDL_EVENT_WINDOW_RESIZED
        && event->window.windowID == SDL_GetWindowID(UI->m_Win)) {

        bool side = UI->m_Turn == 90 || UI->m_Turn == 270;

        /* On a display with another scale the window gets another size in pixels, for the same one in points */
        UI->followScale();
        UI->sizeChanged(UI->fromSDL(side ? event->window.data2 : event->window.data1),
                        UI->fromSDL(side ? event->window.data1 : event->window.data2));
    } else if (event->type == SDL_EVENT_WINDOW_EXPOSED
               && event->window.data1 == 1
               && event->window.windowID == SDL_GetWindowID(UI->m_Win)) {
        /* SDL says so 60 times a second while an edge of the window is dragged */
        UI->whileResized();
    }

    return true;
}

void SDLUIInterface::applyUserResize(int width, int height)
{
    /*
        The window is given a size nidium doesn't have : the event that comes
        (WatchEvents()) is the one of a resize by the user
    */
    SDL_SetWindowSize(m_Win, this->toSDL(width), this->toSDL(height));
    SDL_SyncWindow(m_Win);
    this->windowResized(width, height);
}

void SDLUIInterface::shutdownWindowSystem()
{
#ifdef NIDIUM_METAL
    if (m_MetalView) {
        SDL_Metal_DestroyView(static_cast<SDL_MetalView>(m_MetalView));
        m_MetalView = nullptr;
    }
#endif
    SDL_Quit();
}

bool SDLUIInterface::makeMainGLCurrent()
{
    if (!m_MainGLCtx) return false;
#ifdef NIDIUM_ANGLE_SHARES
    Graphics::ANGLEContext::GiveDriverBack();
#endif
    return SDL_GL_MakeCurrent(this->m_Win,
                              reinterpret_cast<SDL_GLContext>(m_MainGLCtx));
}

bool SDLUIInterface::getEGL(void **display, void **context)
{
    /* Null with GLX */
    *display = SDL_EGL_GetCurrentDisplay();
    /* What a context of SDL is with EGL */
    *context = m_MainGLCtx;

    return *display != nullptr && *context != nullptr;
}

bool SDLUIInterface::makeGLCurrent(NativeGLContext ctx)
{
#ifdef NIDIUM_ANGLE_SHARES
    Graphics::ANGLEContext::GiveDriverBack();
#endif
    return SDL_GL_MakeCurrent(this->m_Win,
                              reinterpret_cast<SDL_GLContext>(ctx));
}

void *SDLUIInterface::getGLProcAddress(const char *name)
{
    /*
        Skia also asks for eglQueryString(), to read the extensions of EGL
        when it gets one. GLX (through libglvnd) never says that it doesn't
        know a name : it makes a function for it, which does nothing and
        returns what the register had. On x86_64 that was a pointer Skia
        then read (a crash when the first context is made); on arm64 it was
        the display given, null. The functions of EGL are only the ones of a
        context of EGL.
    */
    if (strncmp(name, "egl", 3) == 0 && !SDL_EGL_GetCurrentDisplay()) {
        return nullptr;
    }

    return reinterpret_cast<void *>(SDL_GL_GetProcAddress(name));
}

void SDLUIInterface::swapGLBuffers()
{
    SDL_GL_SwapWindow(m_Win);
}

void SDLUIInterface::setGLSwapInterval(int interval)
{
    SDL_GL_SetSwapInterval(interval);
}

int SDLUIInterface::getGLSwapInterval()
{
    int interval = 0;

    SDL_GL_GetSwapInterval(&interval);

    return interval;
}

/* What SDL knows, the keys held when the window got the focus included */
int SDLUIInterface::keyModifiers() const
{
    SDL_Keymod held = SDL_GetModState();
    int mods        = 0;

    if (held & SDL_KMOD_SHIFT) {
        mods |= InputEvent::kKeyModifier_Shift;
    }
    if (held & SDL_KMOD_ALT) {
        mods |= InputEvent::kKeyModifier_Alt;
    }
    if (held & SDL_KMOD_CTRL) {
        mods |= InputEvent::kKeyModifier_Control;
    }
    if (held & SDL_KMOD_GUI) {
        mods |= InputEvent::kKeyModifier_Meta;
    }

    return mods;
}

/* The one of the window, and of the task bar. macOS has another, see UICocoaInterface */
bool SDLUIInterface::setIcon(const char *data, size_t len)
{
    /* SDL can't give the window the icon it had : it keeps the last one */
    if (!data) {
        return true;
    }

    SDL_Surface *icon = SDL_LoadPNG_IO(SDL_IOFromConstMem(data, len), true);

    /* By halves : each pixel is the mean of four. X11 is given all of it, 4 MB for 1024 x 1024 */
    while (icon && (icon->w > 256 || icon->h > 256)) {
        SDL_Surface *half
            = SDL_ScaleSurface(icon, std::max(icon->w / 2, 1), std::max(icon->h / 2, 1), SDL_SCALEMODE_LINEAR);

        SDL_DestroySurface(icon);
        icon = half;
    }

    if (!icon) {
        return false;
    }

    const bool done = SDL_SetWindowIcon(m_Win, icon);

    SDL_DestroySurface(icon);

    return done;
}

void SDLUIInterface::setWindowTitle(const char *name)
{
    SDL_SetWindowTitle(m_Win,
                       (name == NULL || *name == '\0' ? "nidium" : name));
}

const char *SDLUIInterface::getWindowTitle() const
{
    return SDL_GetWindowTitle(m_Win);
}

void SDLUIInterface::setClipboardText(const char *text)
{
    SDL_SetClipboardText(text);
}

char *SDLUIInterface::getClipboardText()
{
    return SDL_GetClipboardText();
}

void SDLUIInterface::startTextInput(const TextInputOptions &options)
{
    /* With a keyboard, text input is always on (createWindow()) */
    if (!m_Win || !SDL_HasScreenKeyboardSupport()) {
        return;
    }

    SDL_TextInputType type = SDL_TEXTINPUT_TYPE_TEXT;

    if (options.type == "email") {
        type = SDL_TEXTINPUT_TYPE_TEXT_EMAIL;
    } else if (options.type == "password") {
        type = SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN;
    } else if (options.type == "number" || options.type == "decimal"
               || options.type == "tel") {
        type = SDL_TEXTINPUT_TYPE_NUMBER;
    }

    SDL_Capitalization capitalize = SDL_CAPITALIZE_SENTENCES;

    if (options.autocapitalize == "none") {
        capitalize = SDL_CAPITALIZE_NONE;
    } else if (options.autocapitalize == "words") {
        capitalize = SDL_CAPITALIZE_WORDS;
    } else if (options.autocapitalize == "characters") {
        capitalize = SDL_CAPITALIZE_LETTERS;
    }

    SDL_PropertiesID props = SDL_CreateProperties();

    SDL_SetNumberProperty(props, SDL_PROP_TEXTINPUT_TYPE_NUMBER, type);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTINPUT_CAPITALIZATION_NUMBER,
                          capitalize);
    SDL_SetBooleanProperty(props, SDL_PROP_TEXTINPUT_AUTOCORRECT_BOOLEAN,
                           options.autocorrect);
    SDL_SetBooleanProperty(props, SDL_PROP_TEXTINPUT_MULTILINE_BOOLEAN,
                           options.multiline);

    SDL_StartTextInputWithProperties(m_Win, props);
    SDL_DestroyProperties(props);
}

void SDLUIInterface::stopTextInput()
{
    if (m_Win && SDL_HasScreenKeyboardSupport()) {
        SDL_StopTextInput(m_Win);
    }
}

void SDLUIInterface::setTextInputArea(int x, int y, int width, int height)
{
    SDL_Rect rect = { this->toSDL(x), this->toSDL(y), this->toSDL(width), this->toSDL(height) };

    if (m_Win) {
        SDL_SetTextInputArea(m_Win, &rect, 0);
    }
}

void SDLUIInterface::centerWindow()
{
    SDL_SetWindowPosition(this->m_Win, SDL_WINDOWPOS_CENTERED,
                          SDL_WINDOWPOS_CENTERED);
}

void SDLUIInterface::getScreenSize(int *width, int *height)
{
    SDL_Rect bounds;
    memset(&bounds, 0, sizeof(bounds));

    SDL_GetDisplayBounds(SDL_GetDisplayForWindow(this->m_Win), &bounds);

    if (width) *width = this->fromSDL(bounds.w);
    if (height) *height = this->fromSDL(bounds.h);
}

static int SDLWindowPos(int pos, float unit)
{
    if (pos == NIDIUM_WINDOWPOS_UNDEFINED_MASK) {
        return SDL_WINDOWPOS_UNDEFINED_MASK;
    }

    if (pos == NIDIUM_WINDOWPOS_CENTER_MASK) {
        return SDL_WINDOWPOS_CENTERED;
    }

    return unit == 1 ? pos : static_cast<int>(lroundf(pos * unit));
}

void SDLUIInterface::setWindowPosition(int x, int y)
{
    SDL_SetWindowPosition(this->m_Win, SDLWindowPos(x, m_Unit), SDLWindowPos(y, m_Unit));
}

void SDLUIInterface::getWindowPosition(int *x, int *y)
{
    int left = 0, top = 0;

    SDL_GetWindowPosition(this->m_Win, &left, &top);

    if (x) *x = m_Unit == 1 ? left : static_cast<int>(lroundf(left / m_Unit));
    if (y) *y = m_Unit == 1 ? top : static_cast<int>(lroundf(top / m_Unit));
}

void SDLUIInterface::setWindowSize(int w, int h)
{
    if (this->hasFixedSize()) {
        return;
    }

    UIInterface::setWindowSize(w, h);

    if (m_Turn == 90 || m_Turn == 270) {
        std::swap(w, h);
    }

    SDL_SetWindowSize(this->m_Win, this->toSDL(w), this->toSDL(h));
}

void SDLUIInterface::setWindowResizable(bool resizable,
                                        int minWidth,
                                        int minHeight)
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
        SDL_SetWindowMinimumSize(this->m_Win, this->toSDL(minWidth > 0 ? minWidth : 320),
                                 this->toSDL(minHeight > 0 ? minHeight : 240));
    }
}

void SDLUIInterface::setWindowFullscreen(bool on)
{
    if (m_Win != nullptr && !SDL_SetWindowFullscreen(m_Win, on)) {
        ndm_logf(NDM_LOG_ERROR, "UIInterface", "The window can't be %s : %s",
                 on ? "made full screen" : "taken out of full screen",
                 SDL_GetError());
    }
}

bool SDLUIInterface::isWindowFullscreen() const
{
    return m_Win != nullptr
           && (SDL_GetWindowFlags(m_Win) & SDL_WINDOW_FULLSCREEN) != 0;
}

void SDLUIInterface::minimizeWindow()
{
    if (m_Win != nullptr) {
        SDL_MinimizeWindow(m_Win);
    }
}

void SDLUIInterface::maximizeWindow()
{
    /* One that can't be resized can't be maximized either */
    if (m_Win != nullptr && (SDL_GetWindowFlags(m_Win) & SDL_WINDOW_RESIZABLE)) {
        SDL_MaximizeWindow(m_Win);
    }
}

void SDLUIInterface::restoreWindow()
{
    if (m_Win != nullptr) {
        SDL_RestoreWindow(m_Win);
    }
}

bool SDLUIInterface::isWindowMaximized() const
{
    return m_Win != nullptr && (SDL_GetWindowFlags(m_Win) & SDL_WINDOW_MAXIMIZED) != 0;
}

void SDLUIInterface::hideWindow()
{
    if (!m_Hidden) {
        SDL_HideWindow(m_Win);
    }

    UIInterface::hideWindow();
}

void SDLUIInterface::showWindow()
{
    if (m_Hidden && !m_ShowLater) {
        SDL_ShowWindow(m_Win);
    }

    UIInterface::showWindow();
}

/* macOS has its own */
void SDLUIInterface::setSystemCursor(CURSOR_TYPE cursorvalue)
{
    static SDL_Cursor *cursors[UIInterface::HIDDEN + 1] = {};

    if (cursorvalue == UIInterface::HIDDEN) {
        this->hideCursor(true);
        return;
    }

    this->hideCursor(false);

    SDL_Cursor *cursor = cursors[cursorvalue];

    if (!cursor) {
        SDL_SystemCursor id = SDL_SYSTEM_CURSOR_DEFAULT;

        switch (cursorvalue) {
            case UIInterface::BEAM:
                id = SDL_SYSTEM_CURSOR_TEXT;
                break;
            case UIInterface::CROSS:
                id = SDL_SYSTEM_CURSOR_CROSSHAIR;
                break;
            case UIInterface::POINTING:
                id = SDL_SYSTEM_CURSOR_POINTER;
                break;
            case UIInterface::CLOSEDHAND:
            case UIInterface::OPENHAND:
                /* SDL has no hand that grabs */
                id = SDL_SYSTEM_CURSOR_MOVE;
                break;
            case UIInterface::RESIZELEFT:
            case UIInterface::RESIZERIGHT:
            case UIInterface::RESIZELEFTRIGHT:
                id = SDL_SYSTEM_CURSOR_EW_RESIZE;
                break;
            case UIInterface::RESIZEUP:
            case UIInterface::RESIZEDOWN:
            case UIInterface::RESIZEUPDOWN:
                id = SDL_SYSTEM_CURSOR_NS_RESIZE;
                break;
            default:
                break;
        }

        cursor = SDL_CreateSystemCursor(id);
        cursors[cursorvalue] = cursor;
    }

    if (cursor) {
        SDL_SetCursor(cursor);
    }
}

void SDLUIInterface::hideCursor(bool state)
{
    if (state) {
        SDL_HideCursor();
    } else {
        SDL_ShowCursor();
    }
}

} // namespace Interface
} // namespace Nidium
