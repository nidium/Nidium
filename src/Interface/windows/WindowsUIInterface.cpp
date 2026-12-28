/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/Port.h"

#include <dcomp.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <windowsx.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <SDL3/SDL.h>

#include <ape_netlib.h>
#include <ape_events_loop.h>

#include "Core/Thread.h"
#include "Core/Utils.h"
#include "Frontend/Context.h"
#include "Frontend/NML.h"
#include "Graphics/D3D11Context.h"
#include "Interface/LoopTurn.h"
#include "Interface/SystemInterface.h"
#include "Interface/windows/System.h"
#include "Interface/windows/WindowsUIInterface.h"

using Microsoft::WRL::ComPtr;

namespace Nidium {
namespace Interface {

/* NIDIUM_CHANGE_SCALE=<ms>:<scale> : as if the window went to a display with this scale (the tests) */
static float g_TestScale = 0;

// {{{ DisplayClock
/* A thread that tells each refresh of the compositor of Windows, which follows the display */
class WindowsUIInterface::DisplayClock
{
public:
    explicit DisplayClock(WindowsUIInterface *ui) : m_UI(ui)
    {
        this->measure();
        m_Thread = std::thread([this] { this->run(); });
    }

    ~DisplayClock()
    {
        {
            std::lock_guard<std::mutex> lock(m_Lock);
            m_Ended = true;
        }

        m_Wake.notify_one();
        m_Thread.join();
    }

    void start()
    {
        {
            std::lock_guard<std::mutex> lock(m_Lock);
            m_Runs = true;
        }

        m_Wake.notify_one();
    }

    void stop()
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        m_Runs = false;
    }

    /* How long a refresh is */
    void measure()
    {
        DWM_TIMING_INFO info = {};
        info.cbSize          = sizeof(info);

        if (SUCCEEDED(DwmGetCompositionTimingInfo(nullptr, &info)) && info.rateRefresh.uiNumerator > 0) {
            m_Period = 1000000000ULL * info.rateRefresh.uiDenominator / info.rateRefresh.uiNumerator;
        }
    }

    /* When what is drawn now is on the display : it's shown at the next refresh */
    uint64_t displayedAt() const
    {
        return Core::Utils::GetTick() + m_Period.load();
    }

private:
    void run()
    {
        Core::NameThread("DisplayClock");
        Core::PrioritizeThread();

        std::unique_lock<std::mutex> lock(m_Lock);

        while (true) {
            m_Wake.wait(lock, [this] { return m_Ended || m_Runs; });

            if (m_Ended) {
                return;
            }

            lock.unlock();

            const uint64_t before = Core::Utils::GetTick();

            /* It fails without a display (a remote session that is closed) */
            if (DCompositionWaitForCompositorClock(0, nullptr, 100) != WAIT_OBJECT_0
                && Core::Utils::GetTick() - before < 1000000) {
                Sleep(16);
            }

            m_UI->displayTick(this->displayedAt());
            lock.lock();
        }
    }

    WindowsUIInterface *m_UI;
    std::atomic<uint64_t> m_Period{ 16666667 };
    std::mutex m_Lock;
    std::condition_variable m_Wake;
    bool m_Runs = false, m_Ended = false;
    std::thread m_Thread;
};
// }}}

static HWND WindowOf(SDL_Window *window)
{
    return static_cast<HWND>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
}

// {{{ WindowsUIInterface
WindowsUIInterface::WindowsUIInterface()
{
    m_Unit = SystemInterface::GetInstance()->backingStorePixelRatio();
}

WindowsUIInterface::~WindowsUIInterface()
{
    m_Clock.reset();

    if (m_Timer) {
        CloseHandle(m_Timer);
    }
}

void WindowsUIInterface::quitApplication()
{
    m_Clock.reset();
    Core::Utils::Exit(0);
}

void WindowsUIInterface::hitRefresh()
{
    this->restartApplication();
}

/* Three lines a notch, as what the user set says */
double WindowsUIInterface::getScrollWheelStep()
{
    static const double step = [] {
        UINT lines = 3;

        SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);

        /* WHEEL_PAGESCROLL : a page at a time, what a notch can't tell here */
        return lines == 0 || lines > 20 ? 100.0 : lines * 100.0 / 3;
    }();

    return step;
}

void WindowsUIInterface::onDisplayChanged()
{
    if (m_Clock) {
        m_Clock->measure();
    }
}

void WindowsUIInterface::runLoop()
{
    this->startDisplayPacing();

    if (this->isPacedByDisplay()) {
        m_Clock = std::make_unique<DisplayClock>(this);
        m_Clock->start();
    }

    if (const char *test = getenv("NIDIUM_CHANGE_SCALE")) {
        std::thread([this, test] {
            Sleep(static_cast<DWORD>(atoi(test)));
            SDL_RunOnMainThread(
                [](void *ui) {
                    const char *scale = strchr(getenv("NIDIUM_CHANGE_SCALE"), ':');

                    g_TestScale = scale ? strtof(scale + 1, nullptr) : 1;
                    WindowsUIInterface *self = static_cast<WindowsUIInterface *>(ui);
                    const int width = self->m_Width, height = self->m_Height;

                    self->followScale();

                    /* What Windows does for a window the user can resize */
                    if (SDL_GetWindowFlags(self->m_Win) & SDL_WINDOW_RESIZABLE) {
                        SDL_SetWindowSize(self->m_Win, self->toSDL(width), self->toSDL(height));
                    }
                },
                this, false);
        }).detach();
    }

    this->startEventsTimer();
    this->runTurns();
}

bool WindowsUIInterface::restDisplay()
{
    if (!m_Timer) {
        m_Timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                         SYNCHRONIZE | TIMER_MODIFY_STATE);
    }

    if (!m_Timer) {
        return false;
    }

    if (m_Clock) {
        m_Clock->stop();
    }

    return true;
}

void WindowsUIInterface::wakeDisplay()
{
    const bool idle = m_DisplayIdle;

    SDLUIInterface::wakeDisplay();

    if (idle && m_Clock) {
        m_Clock->start();
        /* What woke it is shown now, not at the first refresh the clock tells */
        this->displayTick(m_Clock->displayedAt());
    }
}

void WindowsUIInterface::waitAtRest(int64_t timeout)
{
    HANDLE handles[] = { APE_loop_handle(m_Gnet), m_Timer, Graphics::D3D11Context::LostEvent() };
    const DWORD count = handles[2] ? 3 : 2;
    LARGE_INTEGER due;

    /* In 100 ns, negative : from now */
    due.QuadPart = -((timeout + 99) / 100);

    if (!SetWaitableTimerEx(m_Timer, &due, 0, nullptr, nullptr, nullptr, 0)) {
        return;
    }

    /* A message, that is read right after (loopTurn()), or a device that is lost (tick()) */
    if (MsgWaitForMultipleObjectsEx(count, handles, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE) >= WAIT_OBJECT_0 + 2) {
        LoopTurn turn(m_Gnet);

        this->wakeDisplay();
    }
}

int64_t WindowsUIInterface::loopTurn(int64_t next)
{
    if (m_DisplayIdle && next > 0) {
        this->waitAtRest(next);
        next = 0;
    }

    if (m_Initialized && !m_Pumping) {
        /* The messages become events of SDL, that pollEvents() reads */
        m_Pumping = true;
        SDL_PumpEvents();
        m_Pumping = false;
    }

    return this->runTurn(next);
}

int64_t WindowsUIInterface::runTurn(int64_t next)
{
    const bool inside = m_InTurn;

    m_InTurn = true;
    next     = SDLUIInterface::loopTurn(next);
    m_InTurn = inside;

    if (inside) {
        return next;
    }

    if (m_ButtonsWait) {
        m_ButtonsWait = false;
        this->updateButtons();
        next = 0;
    }

    if (m_WaitingWidth > 0) {
        LoopTurn turn(m_Gnet);
        const int width = m_WaitingWidth, height = m_WaitingHeight;

        m_WaitingWidth = 0;
        /* Its frame runs the application, that can resize it again */
        m_InTurn = true;
        this->windowResized(width, height);
        m_InTurn = false;
        next     = 0;
    }

    return next;
}

bool WindowsUIInterface::nextEvent(SDL_Event *event)
{
    return SDL_PeepEvents(event, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) == 1;
}

void WindowsUIInterface::sizeChanged(int width, int height)
{
    if (m_InTurn) {
        /* The application did it : see runTurn() */
        m_WaitingWidth  = width;
        m_WaitingHeight = height;
        this->updateTitleBar(width);
        return;
    }

    m_WaitingWidth = 0;

    if (!m_Pumping) {
        this->updateTitleBar(width);
        this->windowResized(width, height);
        return;
    }

    LoopTurn turn(m_Gnet);

    this->updateTitleBar(width);
    this->windowResized(width, height);
}

float WindowsUIInterface::windowScale() const
{
    if (g_TestScale > 0) {
        return g_TestScale;
    }

    const UINT dpi = GetDpiForWindow(WindowOf(m_Win));

    return dpi ? dpi / 96.0f : m_Unit;
}

void WindowsUIInterface::followScale()
{
    const float scale = this->windowScale();

    if (scale == m_Unit) {
        return;
    }

    const float by = scale / m_Unit;
    int width = 0, height = 0;

    m_Unit = scale;
    static_cast<System *>(SystemInterface::GetInstance())->setBackingStorePixelRatio(scale);

    if (SDL_GetWindowMinimumSize(m_Win, &width, &height) && width > 0) {
        SDL_SetWindowMinimumSize(m_Win, static_cast<int>(lroundf(width * by)), static_cast<int>(lroundf(height * by)));
    }

    if (m_NidiumCtx && this->isContextReady()) {
        m_NidiumCtx->pixelRatioChanged();
    }

    /* Windows resizes the ones the user can resize, SDL keeps the pixels of the others */
    if (!(SDL_GetWindowFlags(m_Win) & SDL_WINDOW_RESIZABLE)) {
        SDL_SetWindowSize(m_Win, this->toSDL(m_Width), this->toSDL(m_Height));
    }
}

void WindowsUIInterface::whileResized()
{
    if (!m_Pumping) {
        /* Not in what the application is doing : a dialog that it waits for has a loop of its own */
        if (!m_InTurn) {
            this->liveResizeUpdate();
        }

        return;
    }

    /* One turn, without waiting : the timers, the network, and the frame if there is one */
    this->runTurn(0);
}

void WindowsUIInterface::onFirstImage()
{
    if (m_ShowLater && !m_Hidden) {
        SDL_ShowWindow(m_Win);
    }

    m_ShowLater = false;
}

// {{{ A window without title bar
/*
    The window keeps the style of any window : its shadow, its corners, its animations, its place in the layouts and
    its edges are the ones of the system. Only its frame doesn't have the title anymore (WM_NCCALCSIZE) : what nidium
    draws goes up to the top. The system draws no button there, so nidium does (BoxWindowButtons), and says which one
    is where (WM_NCHITTEST) : the menu of the layouts comes over the one that maximizes, as over any other.

    SDL works out the size of a window from its style, with a title : it asks for this property
    (patch/sdl_windows_no_title.patch).
*/
static const wchar_t kNoTitle[] = L"nidium.NoTitle";
static const wchar_t kInterface[] = L"nidium.UIInterface";

/* Without its title it has no frame at all : it's in full screen */
static bool HasFrame(HWND window)
{
    return (GetWindowLongPtrW(window, GWL_STYLE) & WS_CAPTION) == WS_CAPTION;
}

/* How far the system resizes a window from, inside its edges */
static int FrameThickness(HWND window)
{
    const UINT dpi = GetDpiForWindow(window);

    return GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}

/* Its messages go through TitleBarProc() first */
void WindowsUIInterface::watchWindow()
{
    HWND window = WindowOf(m_Win);

    if (!m_WindowProc) {
        SetPropW(window, kInterface, this);
        m_WindowProc = reinterpret_cast<void *>(
            SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&WindowsUIInterface::TitleBarProc)));
    }
}

void WindowsUIInterface::onNMLLoaded()
{
    SDLUIInterface::onNMLLoaded();
    this->watchWindow();

    if (m_TitleBarHidden && !m_Nml->getMetaTitleBarHidden()) {
        /* Another application, that has one */
        HWND window     = WindowOf(m_Win);
        const int width = m_Width, height = m_Height;

        m_TitleBarHidden = false;
        RemovePropW(window, kNoTitle);
        SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        SDL_SetWindowSize(m_Win, this->toSDL(width), this->toSDL(height));
        this->updateTitleBar(m_Width);
    }
}

void WindowsUIInterface::setTitleBarHidden(int, int)
{
    HWND window = WindowOf(m_Win);
    /* It gets another one with another frame */
    const int width = m_Width, height = m_Height;

    this->watchWindow();

    if (!m_TitleBarHidden) {
        m_TitleBarHidden = true;
        m_Buttons.active = GetForegroundWindow() == window || !IsWindowVisible(window);
        SetPropW(window, kNoTitle, reinterpret_cast<HANDLE>(1));
        SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        /* What is drawn has the size the application asked for */
        SDL_SetWindowSize(m_Win, this->toSDL(width), this->toSDL(height));
    }

    this->updateTitleBar(m_Width);
}

/* The buttons, and what they leave to the application in a window that is |width| points wide */
void WindowsUIInterface::updateTitleBar(int width)
{
    using Buttons = Graphics::BoxWindowButtons;

    if (!m_NidiumCtx || !m_NidiumCtx->getRootHandler()) {
        return;
    }

    HWND window       = WindowOf(m_Win);
    const bool hidden = m_TitleBarHidden && HasFrame(window);
    const bool shown  = hidden && m_TitleBarButtons != kTitleBarButtons_None;

    this->updateButtons();

    if (hidden) {
        this->setTitleBarArea(0, 0, std::max(0.f, width - (shown ? Buttons::kWidth * Buttons::kCount : 0)),
                              Buttons::kHeight);
    } else {
        this->setTitleBarArea(0, 0, 0, 0);
    }
}

void WindowsUIInterface::updateButtons()
{
    if (m_InTurn) {
        /* A canvas can't come or go in a frame */
        m_ButtonsWait = true;
        return;
    }

    if (!m_NidiumCtx || !m_NidiumCtx->getRootHandler()) {
        return;
    }

    HWND window      = WindowOf(m_Win);
    const bool shown = m_TitleBarHidden && HasFrame(window) && m_TitleBarButtons != kTitleBarButtons_None;

    m_Buttons.maximized   = IsZoomed(window);
    m_Buttons.canMaximize = (SDL_GetWindowFlags(m_Win) & SDL_WINDOW_RESIZABLE) != 0;
    m_Buttons.dark        = m_TitleBarButtons == kTitleBarButtons_Light;

    if (shown || m_NidiumCtx->hasWindowButtons()) {
        m_NidiumCtx->setWindowButtons(shown ? &m_Buttons : nullptr, m_TitleBarButtons == kTitleBarButtons_Auto);
    }
}

/* The menu a press of the right button opens on any title bar */
void WindowsUIInterface::showWindowMenu(intptr_t at)
{
    HWND window       = WindowOf(m_Win);
    HMENU menu        = GetSystemMenu(window, FALSE);
    const bool zoomed = IsZoomed(window), resizable = m_Buttons.canMaximize;

    if (!menu) {
        return;
    }

    const auto enable = [menu](UINT item, bool on) {
        EnableMenuItem(menu, item, MF_BYCOMMAND | (on ? MF_ENABLED : MF_GRAYED));
    };

    enable(SC_RESTORE, zoomed);
    enable(SC_MOVE, !zoomed);
    enable(SC_SIZE, !zoomed && resizable);
    enable(SC_MINIMIZE, true);
    enable(SC_MAXIMIZE, !zoomed && resizable);
    SetMenuDefaultItem(menu, SC_CLOSE, FALSE);

    const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, GET_X_LPARAM(at), GET_Y_LPARAM(at), 0,
                                       window, nullptr);

    if (command) {
        PostMessageW(window, WM_SYSCOMMAND, command, 0);
    }
}

/* What is at a point of the screen, HTNOWHERE for what SDL knows */
intptr_t WindowsUIInterface::titleBarHit(intptr_t at)
{
    using Buttons = Graphics::BoxWindowButtons;

    HWND window = WindowOf(m_Win);
    POINT point = { GET_X_LPARAM(at), GET_Y_LPARAM(at) };
    RECT client;

    /* The other edges are out of what is drawn : the system has them */
    if (const LRESULT area = DefWindowProcW(window, WM_NCHITTEST, 0, at); area != HTCLIENT) {
        return area;
    }

    GetClientRect(window, &client);
    ScreenToClient(window, &point);

    const float x = point.x / m_Unit, y = point.y / m_Unit, right = client.right / m_Unit;
    const bool shown  = m_TitleBarButtons != kTitleBarButtons_None;
    const bool button = shown && y < Buttons::kHeight && x >= right - Buttons::kWidth * Buttons::kCount;

    if (m_Buttons.canMaximize && !IsZoomed(window) && point.y < FrameThickness(window) / (button ? 2 : 1)) {
        const int corner = FrameThickness(window);

        return point.x < corner ? HTTOPLEFT : point.x >= client.right - corner ? HTTOPRIGHT : HTTOP;
    }

    if (button) {
        const int which = Buttons::kCount - 1 - static_cast<int>((right - x) / Buttons::kWidth);

        return which >= Buttons::kClose ? HTCLOSE : which == Buttons::kMaximize ? HTMAXBUTTON : HTMINBUTTON;
    }

    return m_NidiumCtx && m_NidiumCtx->isWindowDragAt(x, y) ? HTCAPTION : HTNOWHERE;
}

static Graphics::BoxWindowButtons::Button ButtonOf(intptr_t hit)
{
    using Buttons = Graphics::BoxWindowButtons;

    return hit == HTCLOSE ? Buttons::kClose : hit == HTMAXBUTTON ? Buttons::kMaximize
           : hit == HTMINBUTTON ? Buttons::kMinimize : Buttons::kNone;
}

bool WindowsUIInterface::titleBarMessage(unsigned int message, uintptr_t wParam, intptr_t lParam, intptr_t *result)
{
    using Buttons = Graphics::BoxWindowButtons;

    HWND window = WindowOf(m_Win);

    *result = 0;

    switch (message) {
        case WM_NCCALCSIZE: {
            if (!wParam) {
                return false;
            }

            RECT &rect     = reinterpret_cast<NCCALCSIZE_PARAMS *>(lParam)->rgrc[0];
            const RECT all = rect;

            DefWindowProcW(window, message, wParam, lParam);
            rect.top = all.top;

            if (IsZoomed(window)) {
                /* It goes past the edges of its display by the thickness of its frame */
                rect.top += FrameThickness(window);

                /* A task bar that hides itself is only called back from an edge the window leaves */
                MONITORINFO monitor = {};
                monitor.cbSize      = sizeof(monitor);

                if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) {
                    for (UINT edge : { ABE_LEFT, ABE_TOP, ABE_RIGHT, ABE_BOTTOM }) {
                        APPBARDATA bar = {};
                        bar.cbSize     = sizeof(bar);
                        bar.uEdge      = edge;
                        bar.rc         = monitor.rcMonitor;

                        if (SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &bar)) {
                            (edge == ABE_LEFT ? rect.left : edge == ABE_TOP ? rect.top
                             : edge == ABE_RIGHT ? rect.right : rect.bottom)
                                += edge == ABE_LEFT || edge == ABE_TOP ? 2 : -2;
                        }
                    }
                }
            }

            return true;
        }

        case WM_NCHITTEST:
            *result = this->titleBarHit(lParam);
            return *result != HTNOWHERE;

        case WM_NCMOUSEMOVE:
        case WM_NCMOUSELEAVE: {
            const Buttons::Button button = message == WM_NCMOUSEMOVE ? ButtonOf(wParam) : Buttons::kNone;

            if (button != m_Buttons.hot) {
                m_Buttons.hot = button;

                if (button != Buttons::kNone) {
                    TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE | TME_NONCLIENT, window, 0 };

                    TrackMouseEvent(&track);
                }
            }

            if (m_Buttons.pressed != Buttons::kNone && GetKeyState(VK_LBUTTON) >= 0) {
                m_Buttons.pressed = Buttons::kNone;
            }

            this->updateTitleBar(m_Width);
            /* The system would draw its own */
            return button != Buttons::kNone;
        }

        case WM_NCLBUTTONDOWN:
        case WM_NCLBUTTONDBLCLK:
            if (ButtonOf(wParam) == Buttons::kNone) {
                return false;
            }

            m_Buttons.hot = m_Buttons.pressed = ButtonOf(wParam);
            this->updateTitleBar(m_Width);
            return true;

        case WM_NCLBUTTONUP: {
            const Buttons::Button button = ButtonOf(wParam), pressed = m_Buttons.pressed;

            m_Buttons.pressed = Buttons::kNone;
            this->updateTitleBar(m_Width);

            if (button == Buttons::kNone) {
                return false;
            }

            if (button == pressed && (button != Buttons::kMaximize || m_Buttons.canMaximize)) {
                /* As from the menu of the window : the application is asked before it's closed */
                PostMessageW(window, WM_SYSCOMMAND,
                             button == Buttons::kClose ? SC_CLOSE : button == Buttons::kMinimize ? SC_MINIMIZE
                             : IsZoomed(window) ? SC_RESTORE : SC_MAXIMIZE, 0);
            }

            return true;
        }

        case WM_NCRBUTTONDOWN:
            return wParam == HTCAPTION;

        case WM_NCRBUTTONUP:
            if (wParam != HTCAPTION) {
                return false;
            }

            this->showWindowMenu(lParam);
            return true;

        case WM_NCACTIVATE:
            m_Buttons.active = wParam != 0;
            this->updateTitleBar(m_Width);
            return false;

        default:
            return false;
    }
}

intptr_t WindowsUIInterface::TitleBarProc(void *window, unsigned int message, uintptr_t wParam, intptr_t lParam)
{
    HWND hwnd = static_cast<HWND>(window);
    auto ui   = static_cast<WindowsUIInterface *>(GetPropW(hwnd, kInterface));
    LRESULT result;

    if (!ui) {
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    if (ui->m_TitleBarHidden && HasFrame(hwnd) && ui->titleBarMessage(message, wParam, lParam, &result)) {
        return result;
    }

    /*
        The frame stays the one of the system : with a hit test (canvas.windowDrag), SDL answers that all that isn't
        dragged is the content, and no edge could resize the window
    */
    if (message == WM_NCHITTEST) {
        const LRESULT area = DefWindowProcW(hwnd, message, wParam, lParam);

        if (area != HTCLIENT) {
            return area;
        }
    }

    const auto before = reinterpret_cast<WNDPROC>(ui->m_WindowProc);

    if (message == WM_NCDESTROY) {
        RemovePropW(hwnd, kInterface);
        RemovePropW(hwnd, kNoTitle);
    }

    result = CallWindowProcW(before, hwnd, message, wParam, lParam);

    /* Maximized or back, without another size when it's minimized */
    if (message == WM_SIZE && ui->m_TitleBarHidden && wParam != SIZE_MINIMIZED) {
        ui->updateTitleBar(ui->m_Width);
    }

    return result;
}
// }}}

/* As openFileDialog() : the application waits for it */
void WindowsUIInterface::saveFileDialog(const SaveFileOptions &options, std::function<void(const char *path)> done)
{
    std::string chosen;
    ComPtr<IFileSaveDialog> dialog;
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    if (SUCCEEDED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        FILEOPENDIALOGOPTIONS flags = 0;
        std::wstring patterns;

        dialog->GetOptions(&flags);
        dialog->SetOptions(flags | FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST);

        for (const std::string &type : options.types) {
            patterns += (patterns.empty() ? L"*." : L";*.") + ToWide(type.c_str());
        }

        if (!patterns.empty()) {
            COMDLG_FILTERSPEC filter = { patterns.c_str(), patterns.c_str() };

            dialog->SetFileTypes(1, &filter);
            dialog->SetDefaultExtension(ToWide(options.types[0].c_str()).c_str());
        }
        if (!options.name.empty()) {
            dialog->SetFileName(ToWide(options.name.c_str()).c_str());
        }
        if (!options.directory.empty()) {
            std::wstring directory = ToWide(options.directory.c_str());
            ComPtr<IShellItem> folder;

            /* The shell only knows this one */
            std::replace(directory.begin(), directory.end(), L'/', L'\\');

            if (SUCCEEDED(SHCreateItemFromParsingName(directory.c_str(), nullptr, IID_PPV_ARGS(&folder)))) {
                dialog->SetFolder(folder.Get());
            }
        }

        while (chosen.empty() && SUCCEEDED(dialog->Show(WindowOf(m_Win)))) {
            ComPtr<IShellItem> item;
            wchar_t *name = nullptr;

            if (FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &name))) {
                break;
            }

            const std::string typed = PathOf(name);

            CoTaskMemFree(name);
            chosen = WithExtension(typed, options.types);

            /* A name with another extension keeps it there : what is asked about is the one it gets */
            if (chosen != typed && GetFileAttributesW(ToWide(chosen.c_str()).c_str()) != INVALID_FILE_ATTRIBUTES) {
                const std::wstring text = ToWide(chosen.c_str()) + L" already exists.\nDo you want to replace it?";

                if (MessageBoxW(WindowOf(m_Win), text.c_str(), L"Save As", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2)
                    != IDYES) {
                    chosen.clear();
                }
            }
        }
    }

    dialog.Reset();

    if (SUCCEEDED(com)) {
        CoUninitialize();
    }

    done(chosen.empty() ? nullptr : chosen.c_str());
}

/* The dialog of the system. It runs its own loop : the application waits for it */
void WindowsUIInterface::openFileDialog(const char *files[],
                                        void (*cb)(void *nof, const char *lst[], uint32_t len),
                                        void *arg,
                                        int flags)
{
    std::vector<std::string> chosen;
    ComPtr<IFileOpenDialog> dialog;
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        FILEOPENDIALOGOPTIONS options = 0;
        std::wstring patterns;

        dialog->GetOptions(&options);
        options |= FOS_FORCEFILESYSTEM;

        if (!(flags & kOpenFile_CanChooseFile) && (flags & kOpenFile_CanChooseDir)) {
            options |= FOS_PICKFOLDERS;
        }

        if (flags & kOpenFile_AlloMultipleSelection) {
            options |= FOS_ALLOWMULTISELECT;
        }

        dialog->SetOptions(options);

        for (int i = 0; files && files[i]; i++) {
            patterns += (patterns.empty() ? L"*." : L";*.") + ToWide(files[i]);
        }

        if (!patterns.empty()) {
            COMDLG_FILTERSPEC filter = { patterns.c_str(), patterns.c_str() };

            dialog->SetFileTypes(1, &filter);
        }

        ComPtr<IShellItemArray> items;
        DWORD count = 0;

        if (SUCCEEDED(dialog->Show(WindowOf(m_Win))) && SUCCEEDED(dialog->GetResults(&items))) {
            items->GetCount(&count);
        }

        for (DWORD i = 0; i < count; i++) {
            ComPtr<IShellItem> item;
            wchar_t *name = nullptr;

            if (FAILED(items->GetItemAt(i, &item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &name))) {
                continue;
            }

            chosen.push_back(PathOf(name));
            CoTaskMemFree(name);
        }
    }

    dialog.Reset();

    if (SUCCEEDED(com)) {
        CoUninitialize();
    }

    std::vector<const char *> list;

    for (const std::string &path : chosen) {
        list.push_back(path.c_str());
    }

    cb(arg, list.empty() ? nullptr : list.data(), static_cast<uint32_t>(list.size()));
}
// }}}

} // namespace Interface
} // namespace Nidium
