/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_windows_windowsuiinterface_h__
#define interface_windows_windowsuiinterface_h__

#include <memory>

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
    void openFileDialog(const char *files[],
                        void (*cb)(void *nof, const char *lst[], uint32_t len),
                        void *arg,
                        int flags = 0) override;
    UIConsole *getConsole(bool create = false, bool *created = NULL) override;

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

    std::unique_ptr<DisplayClock> m_Clock;
    std::unique_ptr<UIConsole> m_Log;
    /* The timer of waitAtRest() (HANDLE) */
    void *m_Timer = nullptr;
    /* The messages are being asked (SDL_PumpEvents()) : outside of any turn of the loop */
    bool m_Pumping = false;
};

} // namespace Interface
} // namespace Nidium

#endif
