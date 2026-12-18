/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_ios_uikituiinterface_h__
#define interface_ios_uikituiinterface_h__

#include <functional>
#include <vector>

#include "Interface/UIInterface.h"

namespace Nidium {
namespace Interface {

/*
    The window of iOS : a view of UIKit (NidiumView) whose layer is the host of
    the one MetalContext draws in. No SDL.

    UIKit owns the main thread : the loop of nidium (libapenetwork) is driven by
    the run loop of the system (its kqueue is a source of it, a timer of it waits
    for the next timer of nidium), instead of keeping the thread. A CADisplayLink
    paces the frames (displayTick()).

    What the view gets (touches, keys, its size) waits in a queue and is given to
    the application at the next tick, as SDL's events are on the other platforms.
*/
class UIKitUIInterface : public UIInterface
{
public:
    UIKitUIInterface();
    ~UIKitUIInterface() override;

    /*
        The view the application is drawn in (a NidiumView, retained), before runApplication() ;
        another one when a scene of iOS connects again, null when it's gone
    */
    void setView(void *view);

    bool createWindow(int width, int height) override;
    /* Doesn't block : the loop is now driven by the run loop of the main thread */
    void runLoop() override;
    void quitApplication() override;
    void openFileDialog(const char *files[],
                        void (*cb)(void *nof, const char *lst[], uint32_t len),
                        void *arg,
                        int flags = 0) override;
    UIConsole *getConsole(bool create = false, bool *created = NULL) override
    {
        return nullptr;
    }
    /* The window is the screen (or the part of it the system gives) : its size is the one of the view */
    bool hasFixedSize() const override
    {
        return true;
    }
    void getScreenSize(int *width, int *height) override;
    void setClipboardText(const char *text) override;
    char *getClipboardText() override;

    /* From the main thread : given to the application at the next tick */
    void queueEvent(std::function<void()> event);
    /* The view has another size (rotation, split view), in points. Its safe area : UIInterface::setSafeArea() */
    void viewResized(int width, int height);
    /* In the background nothing is drawn (the GPU can't be used there) : UIInterface::m_Suspended */
    void setActive(bool active);
    /* From the display link */
    void displayRefreshed(uint64_t time);
    /* The system needs memory */
    void memoryWarning();

    /* One turn of the loop of nidium, from the run loop */
    void stepLoop();

    void stopSystemMomentum() override;

protected:
    void setSystemCursor(CURSOR_TYPE cursor) override
    {
    }
    bool pollEvents() override;

private:
    void startDisplayLink();
    void stopDisplayLink();

    void *m_View        = nullptr; /* NidiumView */
    void *m_DisplayLink = nullptr; /* CADisplayLink (and its target) */
    void *m_LinkTarget  = nullptr;
    void *m_LoopFD      = nullptr; /* CFFileDescriptorRef */
    void *m_LoopSource  = nullptr; /* CFRunLoopSourceRef */
    void *m_LoopTimer   = nullptr; /* CFRunLoopTimerRef */
    /* A turn of the loop or a frame runs : not another one inside it */
    bool m_Busy = false;

    std::vector<std::function<void()>> m_Events;
};

} // namespace Interface
} // namespace Nidium

#endif
