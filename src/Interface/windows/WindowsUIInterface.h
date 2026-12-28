/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_windows_windowsuiinterface_h__
#define interface_windows_windowsuiinterface_h__

#include <memory>

#include "Graphics/BoxLayers.h"
#include "Interface/sdl/SDLUIInterface.h"

namespace Nidium {
namespace Interface {

/*
    The window on Windows. The system gives its messages to the thread that made the window, when it asks for
    them, and that call doesn't get back while the user moves or resizes the window. So they are asked at the
    beginning of a turn of the loop of nidium, where nothing of it runs, and the turns go on from inside that
    call (whileResized()).

    The frames are paced by the clock of the compositor (DisplayClock), which stops when the application is
    at rest : the thread then waits for a message or for something of the loop, whichever comes first.
*/
class WindowsUIInterface : public SDLUIInterface
{
public:
    WindowsUIInterface();
    ~WindowsUIInterface() override;

    void runLoop() override;
    void quitApplication() override;
    void saveFileDialog(const SaveFileOptions &options, std::function<void(const char *path)> done) override;
    void openFileDialog(const char *files[],
                        void (*cb)(void *nof, const char *lst[], uint32_t len),
                        void *arg,
                        int flags = 0) override;
    void onNMLLoaded() override;
    void setTitleBarHidden(int buttonsX, int buttonsY) override;
    /* None : what an application logs goes to the terminal it was started from, if any */
    UIConsole *getConsole(bool create = false, bool *created = NULL) override
    {
        return nullptr;
    }

protected:
    void hitRefresh() override;
    bool nextEvent(SDL_Event *event) override;
    void onDisplayChanged() override;
    double getScrollWheelStep() override;
    bool restDisplay() override;
    void wakeDisplay() override;
    int64_t loopTurn(int64_t next) override;
    void sizeChanged(int width, int height) override;
    void whileResized() override;
    void onFirstImage() override;
    void followScale() override;
    /* A window without its application is only shown when that takes longer than what looks immediate */
    uint64_t holdTime() const override
    {
        return 1000;
    }

private:
    class DisplayClock;

    void waitAtRest(int64_t timeout);
    float windowScale() const;

    /* {{{ A window without title bar, see setTitleBarHidden() */
    static intptr_t __stdcall TitleBarProc(void *window, unsigned int message, uintptr_t wParam, intptr_t lParam);
    void watchWindow();
    bool titleBarMessage(unsigned int message, uintptr_t wParam, intptr_t lParam, intptr_t *result);
    intptr_t titleBarHit(intptr_t at);
    void updateTitleBar(int width);
    void updateButtons();
    void showWindowMenu(intptr_t at);
    void onTitleBarButtons() override
    {
        this->updateTitleBar(m_Width);
    }

    bool m_TitleBarHidden = false;
    /* What the window had before (WNDPROC) */
    void *m_WindowProc = nullptr;
    /* What they show : the one under the mouse, the one that is pressed... */
    Graphics::BoxWindowButtons m_Buttons;
    /* }}} */

    std::unique_ptr<DisplayClock> m_Clock;
    /* The timer of waitAtRest() (HANDLE) */
    void *m_Timer = nullptr;
    /* The messages are being asked (SDL_PumpEvents()) : outside of any turn of the loop */
    bool m_Pumping = false;

    /*
        A turn of the loop. What the application does to its window there (full screen, maximized...) resizes it at
        once, inside of the call : in a frame, when it's a click that did it. The rest waits for the end of the turn.
    */
    int64_t runTurn(int64_t next);
    bool m_InTurn = false, m_ButtonsWait = false;
    int m_WaitingWidth = 0, m_WaitingHeight = 0;
};

} // namespace Interface
} // namespace Nidium

#endif
