/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_ios_uikituiinterface_h__
#define interface_ios_uikituiinterface_h__

#include <functional>
#include <string>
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

    /* What the controller allows (UIInterfaceOrientationMask) : what the application asked for */
    static unsigned long SupportedOrientations()
    {
        return s_Orientations;
    }

    bool createWindow(int width, int height) override;
    /* Doesn't block : the loop is now driven by the run loop of the main thread */
    void runLoop() override;
    void quitApplication() override;
    void openFileDialog(const OpenFileOptions &options,
                        std::function<void(const std::vector<std::string> &paths)> done) override;
    /*
        No panel of iOS asks where to save : the picker asks for a directory, and the name goes
        in it. The file isn't made, as everywhere else
    */
    void saveFileDialog(const SaveFileOptions &options,
                        std::function<void(const char *path)> done) override;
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
    /* What the menu pastes, read when the user asked (later the system would ask) : the next getClipboardText() */
    void setPasted(const char *text)
    {
        m_Pasted    = text;
        m_HasPasted = true;
    }

    /*
        The picker of the system, for the three dialogs. |name| not empty : a directory is asked
        for and the file of that name in it is the answer (saveFileDialog())
    */
    void pickDocuments(const std::vector<std::string> &types,
                       bool directories,
                       bool multiple,
                       const std::string &name,
                       std::function<void(const std::vector<std::string> &paths)> done);

    /* From the main thread : given to the application at the next tick */
    void queueEvent(std::function<void()> event);
    /*
        What the system did in the field typed in (NidiumTextInput) : while some of it is still on its
        way, what the application says of the field is older than the copy, and isn't taken
        (setTextInputState())
    */
    void queueTextEvent(std::function<void()> event)
    {
        m_TextPending++;
        this->queueEvent([this, event] {
            m_TextPending--;
            event();
        });
    }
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
    /* Brings the timer of the run loop forward, for a timer made outside of stepLoop() */
    void armLoopTimer();

    void stopSystemMomentum() override;
    /* The bars of the system : the controller of the window answers UIKit from them */
    void setSystemBars(const SystemBars &bars) override;
    /* Says it on the screen, and the process goes on : one that ends looks like a crash */
    void applicationFailed(const char *reason) override;
    /* The feedback generators of UIKit, and Core Haptics for a pattern */
    bool haptic(Haptic kind, float intensity) override;
    bool hapticPattern(const std::vector<HapticEvent> &events) override;
    /* The display link ticks again (it stops once nothing was drawn for a while) */
    void wakeDisplay() override;

    /* A field has the focus : NidiumTextInput is the first responder, the keyboard of the screen comes */
    void startTextInput(const TextInputOptions &options) override;
    void stopTextInput() override;
    void setTextInputArea(int x, int y, int width, int height) override;
    void setTextInputState(const char *text, int start, int end) override;
    bool setTextInputLayout(uint64_t canvas,
                            std::shared_ptr<Graphics::Paragraph> paragraph,
                            float x,
                            float y,
                            int64_t caretColor) override;

protected:
    void setSystemCursor(CURSOR_TYPE cursor) override
    {
    }
    bool pollEvents() override;

private:
    void startDisplayLink();
    void fitApplication();
    void stopDisplayLink();

    void *m_View        = nullptr; /* NidiumView */
    void *m_DisplayLink = nullptr; /* CADisplayLink (and its target) */
    void *m_LinkTarget  = nullptr;
    void *m_LoopFD      = nullptr; /* CFFileDescriptorRef */
    void *m_LoopSource  = nullptr; /* CFRunLoopSourceRef */
    void *m_LoopTimer   = nullptr; /* CFRunLoopTimerRef */
    void *m_TextInput   = nullptr; /* NidiumTextInput : a field is typed in */
    /* A turn of the loop or a frame runs : not another one inside it */
    bool m_Busy = false;

    std::vector<std::function<void()>> m_Events;
    /* Made once asked for, retained : the generators of the impacts (by style), of the notifications, of the selection, and the engine of the patterns */
    void *m_Impacts[5]    = { nullptr, nullptr, nullptr, nullptr, nullptr };
    void *m_Notifications = nullptr;
    void *m_Selection     = nullptr;
    void *m_HapticEngine  = nullptr;
    static unsigned long s_Orientations;
    std::string m_Pasted;
    int m_TextPending = 0;
    bool m_HasPasted  = false;
};

} // namespace Interface
} // namespace Nidium

#endif
