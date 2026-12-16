/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_uiinterface_h__
#define interface_uiinterface_h__

#include <atomic>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include <vector>

#include "Interface/TouchScroll.h"

#define NIDIUM_WINDOWPOS_UNDEFINED_MASK 0xFFFFFFF0
#define NIDIUM_WINDOWPOS_CENTER_MASK 0xFFFFFFF1

struct SDL_Window;
typedef struct _ape_global ape_global;
typedef union SDL_Event SDL_Event;
typedef struct SDL_GLContextState *SDL_GLContext;

namespace Nidium {
namespace Frontend {
class Context;
class NML;
}
namespace Binding{
class JSWindow;
}
namespace Graphics {
class WindowRenderer;
}

namespace Interface {

class UIInterface;

// {{{ SystemMenuItem
class SystemMenuItem
{
public:
    SystemMenuItem(char *title = NULL, char *id = NULL)
        : m_Next(NULL), m_Id(NULL), m_Title(NULL), m_Enabled(false)
    {
        this->id(id);
        this->title(title);
    }

    ~SystemMenuItem()
    {
        free(m_Title);
        free(m_Id);
    };

    bool enabled(bool val)
    {
        m_Enabled = val;

        return m_Enabled;
    }

    bool enabled() const
    {
        return m_Enabled;
    }

    const char *id() const
    {
        return static_cast<const char *>(m_Id);
    }

    void id(const char *id)
    {
        if (m_Id) {
            free(m_Id);
        }
        m_Id = id ? strdup(id) : NULL;
    }

    const char *title() const
    {
        return m_Title;
    }

    void title(const char *title)
    {
        if (m_Title) {
            free(m_Title);
        }
        m_Title = title ? strdup(title) : NULL;
    }

    SystemMenuItem *m_Next;

private:
    char *m_Id;
    char *m_Title;
    bool m_Enabled;
};
// }}}

// {{{ SystemMenu
class SystemMenu
{
public:
    SystemMenu(UIInterface *ui);
    ~SystemMenu();

    void enable(bool val);
    /* |data| : RGBA pixels, not premultiplied */
    void setIcon(std::vector<uint8_t> data, size_t width, size_t height);
    void addItem(SystemMenuItem *item);
    void deleteItems();
    const uint8_t *getIcon(size_t *len, size_t *width, size_t *height) const
    {
        *len    = m_Icon.data.size();
        *width  = m_Icon.width;
        *height = m_Icon.height;
        return m_Icon.data.data();
    }

    SystemMenuItem *items() const
    {
        return m_Items;
    }

private:
    struct
    {
        std::vector<uint8_t> data;
        size_t width = 0, height = 0;
    } m_Icon;

    SystemMenuItem *m_Items;
    UIInterface *m_UI;
};
// }}}

// {{{ UIInterface
class UIInterface
{
public:
    friend class SystemMenu;

    enum CURSOR_TYPE
    {
        ARROW,
        BEAM,
        CROSS,
        CLOSEDHAND,
        OPENHAND,
        POINTING,
        RESIZELEFT,
        RESIZERIGHT,
        RESIZELEFTRIGHT,
        RESIZEUP,
        RESIZEDOWN,
        RESIZEUPDOWN,
        HIDDEN
    } m_CurrentCursor;

    enum OPENFILE_FLAGS
    {
        kOpenFile_CanChooseDir          = 1 << 0,
        kOpenFile_CanChooseFile         = 1 << 1,
        kOpenFile_AlloMultipleSelection = 1 << 2
    };

    inline Frontend::Context *getNidiumContext() const
    {
        return m_NidiumCtx;
    }


    virtual ~UIInterface(){};

    /*
        Start the window main loop
        This call must be the last one upon initialization
        (it blocks by running the APE event loop)
    */
    virtual void runLoop() = 0;


    /*
        Set OpenGL context attribute
     */
    virtual void setGLContextAttribute();

    /*
        Create the initial window
        ::onWindowCreated() is then called on the subclass
    */
    virtual bool createWindow(int width, int height);

    /*
        Set the system window title
    */
    virtual void setWindowTitle(const char *title);

    /*
        Get the system window title
    */
    virtual const char *getWindowTitle() const;

    /*
        Shutdown the application
    */
    virtual void quitApplication() = 0;

    /*
        Run the NML at the specified path
    */
    virtual bool runApplication(const char *path);

    /*
        Stop the current running nml application
    */
    virtual void stopApplication();

    /*
        Start a new application
    */
    virtual void restartApplication(const char *path = NULL);

    /*
        Refresh the current application
        Internally calls restartApplication with the current NML Path
    */
    virtual void refreshApplication(bool clearConsole = false);

    /*
        Schedule a cursor change
    */
    virtual void setCursor(CURSOR_TYPE);

    virtual void hideCursor(bool state);

    /*
        What points is a finger on a touch screen, or a mouse : a finger has
        no cursor, and the one of the mouse is back when the mouse moves
    */
    void pointedBy(bool finger);

    /*
        Change the window width and height
    */
    virtual void setWindowSize(int w, int h);

    /*
        Change the window position and size
    */
    virtual void setWindowFrame(int x, int y, int w, int h);

    /*
        A window without title bar : what is drawn fills it, the buttons of the system stay
        (at |buttonsX|, |buttonsY| from its top left corner, -1 : where the system puts them).
        Only where the system has such windows (macOS).
    */
    virtual void setTitleBarHidden(int buttonsX, int buttonsY){};

    /*
        The window alone on its display, without its title bar nor what the desktop has around
        it; or back to what it was. The system tells its new size as it does for any resize.
    */
    virtual void setWindowFullscreen(bool on);
    bool isWindowFullscreen() const;

    /*
        Let the user resize the window, down to a size (0: the default one)
    */
    virtual void setWindowResizable(bool resizable, int minWidth = 0, int minHeight = 0);

    std::vector<int> m_UserResize;

    /*
        The window has been resized by the user
    */
    void windowResized(int w, int h);

    /*
        While the user drags an edge of the window the system keeps the loop : nothing calls
        tick(). SDL says 60 times a second that the window can be drawn (an "exposed" event
        that its watchers get) : a frame runs then if one is needed, so what moves goes on
        moving, whether the size changes or not.
    */
    void liveResizeUpdate();

    /*
        For tests : the window takes these sizes (a width, a height, a width...) one after the
        other as it does when the user drags its edge, at the next tick. The system then
        tells the size at each step, a frame is drawn from there (windowResized()), and
        nothing else runs between two steps : the loop waits until the mouse is released.
    */
    void resizeByUser(std::vector<int> sizes)
    {
        m_UserResize = std::move(sizes);
    }

    virtual void
    setTitleBarRGBAColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a){};
    virtual void setWindowControlsOffset(double x, double y){};
    virtual void setClipboardText(const char *text);
    /* Where text is typed in the window : the windows of the input methods open next to it */
    virtual void setTextInputArea(int x, int y, int width, int height);
    virtual char *getClipboardText();
    virtual void
    openFileDialog(const char *files[],
                   void (*cb)(void *nof, const char *lst[], uint32_t len),
                   void *arg,
                   int flags = 0)
        = 0;

    virtual void getScreenSize(int *width, int *height);
    virtual void setWindowPosition(int x, int y);
    virtual void getWindowPosition(int *x, int *y);
    virtual void centerWindow();

    virtual void refresh();

    virtual void setSignalHandler();
    virtual void signalHandler(int sign);

    void setArguments(int argc, char **argv)
    {
        m_Argc = argc;
        m_Argv = argv;
    }

    int getWidth() const
    {
        return this->m_Width;
    }

    int getHeight() const
    {
        return this->m_Height;
    }

    /* Without window system the window is the display, whatever size is asked */
    bool hasFixedSize() const;

    virtual void hideWindow();
    virtual void showWindow();

    virtual bool makeMainGLCurrent();
    virtual bool makeGLCurrent(SDL_GLContext ctx);
    virtual SDL_GLContext getCurrentGLContext();
    virtual int useOffScreenRendering(bool val);
    virtual void toggleOfflineBuffer(bool val);
    virtual void enableSysTray(){};
    virtual void disableSysTray(){};

    virtual void handleEvent(const SDL_Event *ev);
    /* See UIInterface.cpp: |state| is an InputEvent::ScrollState, |flags| InputEvent::ScrollFlags */
    /* |wheel| : false when it isn't a wheel for the application (its "wheel" event), only what scrolls */
    void scrollWheel(int x, int y, double dx, double dy, int state, int flags, bool wheel = true);

    virtual void quit();

    uint8_t *readScreenPixel();

    void initPBOs();

    bool hasPixelBuffer() const
    {
        return m_ReadPixelInBuffer;
    }

    SDL_GLContext getGLContext()
    {
        return m_MainGLCtx;
    }

    /* What draws the window, null when it is OpenGL */
    Graphics::WindowRenderer *getWindowRenderer() const
    {
        return m_Renderer;
    }

    /* Show the frame that was drawn */
    void present();
    /* Show the one that couldn't be (WindowRenderer::presentPending()), if any */
    void presentPending();

    SDL_GLContext createSharedContext(bool webgl = false);


    void deleteGLContext(SDL_GLContext ctx);

    int getFBO() const
    {
        return m_FBO;
    }

    uint8_t *getFrameBufferData()
    {
        return m_FrameBuffer;
    }

    bool isWindowHidden() const
    {
        return m_Hidden;
    }

    SystemMenu &getSystemMenu()
    {
        return m_SystemMenu;
    }

    static int HandleEvents(void *arg);

    /*
        Frame pacing. A display link of the platform calls displayTick() at
        each refresh of the display, from any thread : the loop is woken up
        and runs tick() (events, then a frame if one is needed) for this
        refresh. The buffers are then swapped without waiting for the
        display, which would block the loop.
        Without it (or when it stops, display asleep), the HandleEvents
        timer runs tick() every 8ms and the swap waits for the display.
    */
    void displayTick(uint64_t time /* Utils::GetTick() clock */);
    bool isPacedByDisplay() const
    {
        return m_DisplayPaced;
    }
    static bool WatchEvents(void *arg, SDL_Event *event);

    static void OnNMLLoaded(void *arg);

    class UIConsole
    {
    public:
        virtual void log(const char *str) = 0;
        virtual void show() = 0;
        virtual void hide() = 0;
        virtual void clear() = 0;
        virtual void flush() = 0;
        virtual bool hidden() = 0;
    };
    virtual UIConsole *getConsole(bool create = false, bool *created = NULL)
        = 0;

    Frontend::Context *m_NidiumCtx;
    Frontend::NML *m_Nml;
    SDL_Window *m_Win;
    ape_global *m_Gnet;
    int m_Argc    = 0;
    char **m_Argv = nullptr;

protected:
    UIInterface();
    bool isContextReady();
    virtual void initControls();
    virtual void setupWindow(){};
    virtual void onWindowCreated(){};
    virtual void onNMLLoaded();
    virtual void setSystemCursor(CURSOR_TYPE cursor)=0;
    /* How many points a notch of the wheel scrolls, where the system doesn't say */
    virtual double getScrollWheelStep()
    {
        return 40;
    }

    /*
        Ctrl+R action
        OSX: does nothing, this is handled by the menu action
    */
    virtual void hitRefresh()
    {
    }

    /*
        On a display without window system, what was there (the picture of
        the boot) stays until the application has something to show : its
        files are loaded, and a frame was drawn since. For 10 s at most.
    */
    bool m_Held          = false;
    uint64_t m_HeldSince = 0;

    /* An event of SDL as if the window wasn't shown turned (m_Turn) */
    void turnEvent(SDL_Event *event) const;

    int m_Width;
    int m_Height;
    /*
        NIDIUM_TURN=90, 180 or 270 : the window is shown turned by these
        degrees, counterclockwise, for a display mounted on its side that no
        compositor turns. m_Width and m_Height are the ones of the picture.
        Only with NIDIUM_VULKAN.
    */
    int m_Turn = 0;
    char *m_FilePath;
    bool m_Initialized;
    bool m_IsOffscreen;
    bool m_ReadPixelInBuffer;
    bool m_Hidden;

    /* Events, then a frame if needed. |frameTime| : 0 if it's not known */
    void tick(uint64_t frameTime);

    /* Called by the platform once its display link exists (and before it's destroyed) */
    void startDisplayPacing();
    void stopDisplayPacing();
    /* The window is on another display */
    virtual void onDisplayChanged() {}

    static void DisplayWakeup(ape_global *ape, void *arg);

    std::atomic<uint64_t> m_DisplayTickTime{ 0 };
    std::atomic<bool> m_DisplayTickPending{ false };
    /* Time of the last tick handled by the loop */
    uint64_t m_LastDisplayTick = 0;
    bool m_DisplayPaced        = false;
    int m_FBO;
    uint8_t *m_FrameBuffer;
    bool m_PendingRefresh = false;

#define NUM_PBOS 1

    struct
    {
        uint32_t pbo[NUM_PBOS];
        int vram2sys;
        int gpu2vram;
    } m_PBOs;


    UIConsole *m_Console;
    SDL_GLContext m_MainGLCtx;
    Graphics::WindowRenderer *m_Renderer = nullptr;
    /* The fingers of a touch screen */
    TouchScroll m_TouchScroll{ this };
    /* Size of m_FrameBuffer, in bytes */
    size_t m_FrameBufferSize = 0;
    SystemMenu m_SystemMenu;

    bool m_CursorNeedsUpdate = false;
    /* The last thing that pointed is a finger, and when (ns) */
    bool m_FingerPoints = false;
    uint64_t m_FingerAt = 0;

private:
    bool m_DoRefresh = false;
};
// }}}

} // namespace Interface
} // namespace Nidium

#endif
