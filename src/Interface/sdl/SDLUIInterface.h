/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_sdl_sdluiinterface_h__
#define interface_sdl_sdluiinterface_h__

#include "Interface/UIInterface.h"

struct SDL_Window;
typedef union SDL_Event SDL_Event;

namespace Nidium {
namespace Interface {

/*
    The window, its contexts and its events where SDL makes them (macOS,
    Linux) : SDL's events become the calls of UIInterface (windowFocused(),
    mouseMoved()...). What is the same on every platform is in UIInterface.
*/
class SDLUIInterface : public UIInterface
{
public:
    bool createWindow(int width, int height) override;
    void setWindowTitle(const char *title) override;
    bool canSetIcon() const override
    {
        return true;
    }
    bool setIcon(const char *data, size_t len) override;
    const char *getWindowTitle() const override;
    void setWindowSize(int w, int h) override;
    void setWindowPosition(int x, int y) override;
    void getWindowPosition(int *x, int *y) override;
    void centerWindow() override;
    void getScreenSize(int *width, int *height) override;
    void setWindowFullscreen(bool on) override;
    bool isWindowFullscreen() const override;
    void minimizeWindow() override;
    void maximizeWindow() override;
    void restoreWindow() override;
    bool isWindowMaximized() const override;
    int keyModifiers() const override;
    void setWindowResizable(bool resizable,
                            int minWidth  = 0,
                            int minHeight = 0) override;
    bool hasFixedSize() const override;
    void hideWindow() override;
    void showWindow() override;
    void hideCursor(bool state) override;

    void setClipboardText(const char *text) override;
    char *getClipboardText() override;
    void startTextInput(const TextInputOptions &options) override;
    void stopTextInput() override;
    void setTextInputArea(int x, int y, int width, int height) override;

    bool makeMainGLCurrent() override;
    bool makeGLCurrent(NativeGLContext ctx) override;
    bool getEGL(void **display, void **context) override;
    void *getGLProcAddress(const char *name) override;
    void swapGLBuffers() override;
    void setGLSwapInterval(int interval) override;
    int getGLSwapInterval() override;

    SDL_Window *getSDLWindow() const
    {
        return m_Win;
    }

protected:
    SDLUIInterface();
    ~SDLUIInterface() override;

    /* Attributes of the OpenGL context of the window */
    virtual void setGLContextAttribute();
    bool pollEvents() override;
    /* The next event of the window, false when there is none (SDL_PollEvent()) */
    virtual bool nextEvent(SDL_Event *event);
    void applyUserResize(int width, int height) override;
    void shutdownWindowSystem() override;
    void onNMLLoaded() override;
    /* The cursors of SDL */
    void setSystemCursor(CURSOR_TYPE cursor) override;

    /*
        Whether the platform follows a drag of the system itself, with the steps the callbacks of
        JS have : macOS does, with a view registered for dragged types over the window of SDL
        (osx/DragNSView.mm), so what SDL reports there would be the same drop a second time
    */
    virtual bool followsDragsItself() const
    {
        return false;
    }

    /* Gives an event of SDL to UIInterface */
    void handleEvent(const SDL_Event *ev);
    /* An event of SDL as if the window wasn't shown turned (m_Turn) */
    void turnEvent(SDL_Event *event) const;
    static bool WatchEvents(void *arg, SDL_Event *event);

    /* The files of the drop that is being reported, and where the pointer last was */
    std::vector<std::string> m_DroppedFiles;
    float m_DropX = 0;
    float m_DropY = 0;
    /* The size of the window changed (in points), and what the system calls while the user drags its edge */
    virtual void sizeChanged(int width, int height)
    {
        this->windowResized(width, height);
    }
    virtual void whileResized()
    {
        this->liveResizeUpdate();
    }

    /*
        What a point is for SDL : 1 where it counts in points (macOS), the scale of the display where it
        counts in pixels (Windows)
    */
    float m_Unit = 1;
    /* Of the pinch, since its start */
    float m_PinchScale = 1;
    /* Rounded so that fromSDL() gives the points back, and covers the last pixels */
    int toSDL(int points) const;
    int fromSDL(int units) const;
    /* The scale of the display of the window may have changed : m_Unit has to be the current one */
    virtual void followScale()
    {
    }

    SDL_Window *m_Win = nullptr;
    /* The window is hidden until something shows it (Windows : its first image) */
    bool m_ShowLater = false;
#ifdef NIDIUM_METAL
    /* The view of the window where the layer of Metal is (SDL_MetalView) */
    void *m_MetalView = nullptr;
#endif
};

} // namespace Interface
} // namespace Nidium

#endif
