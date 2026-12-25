/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/Port.h"

#include <dcomp.h>
#include <dwmapi.h>
#include <shobjidl.h>
#include <wrl/client.h>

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

// {{{ Console
namespace {
/* What the application logs goes to the terminal it was started from, if any */
class Terminal : public UIInterface::UIConsole
{
public:
    void log(const char *str) override
    {
        fputs(str, stdout);
        fflush(stdout);
    }
    void show() override {}
    void hide() override {}
    void clear() override {}
    void flush() override {}
    bool hidden() override
    {
        return true;
    }
};
} // namespace
// }}}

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

UIInterface::UIConsole *WindowsUIInterface::getConsole(bool create, bool *created)
{
    if (created) {
        *created = false;
    }

    if (!m_Log && create) {
        m_Log = std::make_unique<Terminal>();

        if (created) {
            *created = true;
        }
    }

    return m_Log.get();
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
                    static_cast<WindowsUIInterface *>(ui)->followScale();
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

    return SDLUIInterface::loopTurn(next);
}

bool WindowsUIInterface::nextEvent(SDL_Event *event)
{
    return SDL_PeepEvents(event, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) == 1;
}

void WindowsUIInterface::sizeChanged(int width, int height)
{
    if (!m_Pumping) {
        /* The application asked for it */
        this->windowResized(width, height);
        return;
    }

    LoopTurn turn(m_Gnet);

    this->windowResized(width, height);
}

float WindowsUIInterface::windowScale() const
{
    if (g_TestScale > 0) {
        return g_TestScale;
    }

    const UINT dpi = GetDpiForWindow(static_cast<HWND>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(m_Win), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr)));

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
        this->liveResizeUpdate();
        return;
    }

    /* One turn, without waiting : the timers, the network, and the frame if there is one */
    SDLUIInterface::loopTurn(0);
}

void WindowsUIInterface::onFirstImage()
{
    if (m_ShowLater && !m_Hidden) {
        SDL_ShowWindow(m_Win);
    }

    m_ShowLater = false;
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
            wchar_t extension[128] = L"";

            MultiByteToWideChar(CP_UTF8, 0, files[i], -1, extension, 128);
            patterns += (patterns.empty() ? L"*." : L";*.") + std::wstring(extension);
        }

        if (!patterns.empty()) {
            COMDLG_FILTERSPEC filter = { patterns.c_str(), patterns.c_str() };

            dialog->SetFileTypes(1, &filter);
        }

        HWND owner = static_cast<HWND>(
            SDL_GetPointerProperty(SDL_GetWindowProperties(m_Win), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
        ComPtr<IShellItemArray> items;
        DWORD count = 0;

        if (SUCCEEDED(dialog->Show(owner)) && SUCCEEDED(dialog->GetResults(&items))) {
            items->GetCount(&count);
        }

        for (DWORD i = 0; i < count; i++) {
            ComPtr<IShellItem> item;
            wchar_t *name = nullptr;

            if (FAILED(items->GetItemAt(i, &item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &name))) {
                continue;
            }

            int size = WideCharToMultiByte(CP_UTF8, 0, name, -1, nullptr, 0, nullptr, nullptr);
            std::string path(size > 0 ? size - 1 : 0, '\0');

            WideCharToMultiByte(CP_UTF8, 0, name, -1, path.data(), size, nullptr, nullptr);
            CoTaskMemFree(name);

            /* Paths have slashes in nidium */
            for (char &c : path) {
                if (c == '\\') {
                    c = '/';
                }
            }

            chosen.push_back(std::move(path));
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
