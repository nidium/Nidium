/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_osx_cocoauiinterface_h__
#define interface_osx_cocoauiinterface_h__

#include "Interface/sdl/SDLUIInterface.h"

#import <Cocoa/Cocoa.h>
#include <os/workgroup.h>

#include "UIConsole.h"

@class DragNSView;
@class UICocoaInterfaceWrapper;

namespace Nidium {
namespace Interface {

class UICocoaConsole;

class UICocoaInterface : public SDLUIInterface
{
public:
    UICocoaInterface();

    void quitApplication();
    void runLoop();
    /* Runs the application (|block|) : an exception it doesn't catch ends the process */
    static void run(void (^block)(void));
    void setTitleBarRGBAColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
    void setWindowControlsOffset(double x, double y);
    void setTitleBarHidden(int buttonsX, int buttonsY) override;
    void setSquareCorners(bool square) override;
    bool isResizeEdge(double x, double y) override;
    void setApplicationName(const char *name) override;
    /* The menus of the nib say "Nidium" */
    static void NameMenus(NSString *name);
    /* The icon of the Dock. An application made by "nidium build" has its own already */
    bool canSetIcon() const override;
    bool setIcon(const char *data, size_t len) override;
    void onTitleBarButtons() override
    {
        this->applyTitleBar();
    }
    /* Puts the window back as a window without title bar is : AppKit and SDL undo parts of it */
    void applyTitleBar();
    void initControls();
    void stopApplication();
    void setWindowFrame(int x, int y, int w, int h);
    void saveFileDialog(const SaveFileOptions &options, std::function<void(const char *path)> done) override;
    void openFileDialog(const OpenFileOptions &options,
                        std::function<void(const std::vector<std::string> &paths)> done) override;
    /* DragNSView follows the drag itself, with every step the callbacks of JS have */
    bool followsDragsItself() const override
    {
        return true;
    }
    UICocoaConsole *getConsole(bool create = false, bool *created = NULL);
    void enableSysTray(const void *imgData = NULL, size_t imageDataSize = 0);
    void disableSysTray();

    void hideWindow();
    void showWindow();
    void quit();

    /* From the display link : what is drawn when it ticks is displayed |ns| later */
    void displayedIn(uint64_t ns)
    {
        m_DisplayedIn.store(ns);
    }
    void refreshedEach(uint64_t time)
    {
        m_Refresh.store(time);
    }

    struct
    {
        CGRect closeFrame;
        CGRect zoomFrame;
        CGRect minFrame;
    } controls;

protected:
    bool nextEvent(SDL_Event *event) override;
    void setSystemCursor(CURSOR_TYPE cursor);
    void setupWindow();
    void onWindowCreated();
    /* A scroll of the wheel or of the trackpad, as AppKit gives it (an NSEvent) */
    void scrollWheelEvent(void *event);
    void hitRefresh() override;
    void onNMLLoaded() override;
    void onDisplayChanged() override;
    bool restDisplay() override;
    void wakeDisplay() override;
    int64_t loopTurn(int64_t next) override;

private:
    /* What listens to the scrolls of the window, before SDL (an id) */
    void *m_ScrollMonitor = nullptr;
    void *m_PressMonitor = nullptr;
    bool m_TitleBarHidden = false;
    bool m_SquareCorners  = false;
    int m_ButtonsX = -1;
    int m_ButtonsY = -1;

    void renderSystemTray();

    /* Calls UIInterface::displayTick() at each refresh of the display */
    void startDisplayLink();
    void stopDisplayLink();
    void *m_DisplayLink = nullptr; /* CVDisplayLinkRef */

    void tickStarts() override;
    void tickEnds() override;
    os_workgroup_join_token_s m_IntervalToken;
    bool m_JoinedInterval = false, m_InFrameInterval = false;
    void leaveFrameInterval();
    /* The time between two refreshes, in the unit of mach_absolute_time() */
    std::atomic<uint64_t> m_Refresh{ 0 };

    /* At rest : waits |timeout| ns at most, for an event of the system or for what the loop has to do */
    void waitAtRest(int64_t timeout);
    void *m_LoopFD = nullptr; /* CFFileDescriptorRef */
    std::atomic<uint64_t> m_DisplayedIn{ 0 };

    /*
        We need to patch SDLView in order to add NSView(drawRect:) method.
        This is done, so that we can avoid flickering during resize by
        redrawing the OpenGL scene when it's dirty.
    */
    void patchSDLView(NSView *sdlview);

    UICocoaConsole *m_Console = nullptr;
    DragNSView *m_DragNSView;
    NSStatusItem *m_StatusItem;
    UICocoaInterfaceWrapper *m_Wrapper;
};

} // namespace Interface
} // namespace Nidium

#endif
