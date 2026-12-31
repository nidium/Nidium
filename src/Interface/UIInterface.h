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

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "Interface/TouchScroll.h"

#define NIDIUM_WINDOWPOS_UNDEFINED_MASK 0xFFFFFFF0
#define NIDIUM_WINDOWPOS_CENTER_MASK 0xFFFFFFF1

typedef struct _ape_global ape_global;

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
class Paragraph;
}

namespace Interface {

class UIInterface;

/* A context of the OpenGL of the system, as the platform makes it (SDL : an SDL_GLContext) */
typedef struct NativeGLContextState *NativeGLContext;

/* What is typed in a field (startTextInput()) : what a keyboard on the screen is made for */
struct TextInputOptions
{
    /* "text", "email", "url", "tel", "number", "decimal", "search", "password" */
    std::string type = "text";
    /* What the return key says : "enter", "done", "go", "next", "previous", "search", "send" */
    std::string enterKey = "enter";
    /* "none", "sentences", "words", "characters" */
    std::string autocapitalize = "sentences";
    bool autocorrect           = true;
    /* Return makes a new line */
    bool multiline = false;
};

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

    inline Frontend::Context *getNidiumContext() const
    {
        return m_NidiumCtx;
    }


    virtual ~UIInterface();

    /*
        What the system calls what runs (macOS : the Dock, Cmd+Tab, the menus), the <title> of its
        NML. The title of the window can change, not this
    */
    virtual void setApplicationName(const char *name){};

    /* The system shows an icon for what runs, which can be changed */
    virtual bool canSetIcon() const
    {
        return false;
    }

    /*
        A picture in a file (PNG), or the icon of nidium when |data| is null.
        false when it can't be read.
    */
    virtual bool setIcon(const char *data, size_t len)
    {
        return false;
    }

    /*
        Start the window main loop
        This call must be the last one upon initialization
        (it blocks by running the APE event loop)
    */
    virtual void runLoop() = 0;


    /*
        Create the initial window
        ::onWindowCreated() is then called on the subclass
    */
    virtual bool createWindow(int width, int height) = 0;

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
        The application can't be run (its NML is missing, can't be read or isn't valid, there is no window) :
        |reason| says why. On a desktop an alert says it and the process ends ; a phone shows it instead
        (iOS : a process that ends looks like a crash)
    */
    virtual void applicationFailed(const char *reason);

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
        The same at the next tick : from an event, a menu or a signal, when the
        application may be running
    */
    void askRefresh()
    {
        m_DoRefresh = true;
    }

    /*
        Schedule a cursor change
    */
    virtual void setCursor(CURSOR_TYPE);

    virtual void hideCursor(bool state) {};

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
        Where the system has no such windows (Windows), nidium draws the buttons, at the top right.
    */
    virtual void setTitleBarHidden(int buttonsX, int buttonsY){};

    /* Square corners for the window, or the ones of the system. Left alone where the system has no such thing */
    virtual void setSquareCorners(bool square){};

    /*
        Whether a press at this point of a window without title bar is for the system, which
        resizes the window from there, whatever the application says (Context::isWindowDragAt())
    */
    virtual bool isResizeEdge(double x, double y)
    {
        return false;
    }

    /*
        The buttons of a window without title bar (window.titleBarButtons) : without them (the application has its
        own), or the color of what they show where nidium draws them, which otherwise follows what is under them
    */
    enum TitleBarButtons
    {
        kTitleBarButtons_Auto,
        kTitleBarButtons_Dark,
        kTitleBarButtons_Light,
        kTitleBarButtons_None
    };
    void setTitleBarButtons(TitleBarButtons buttons)
    {
        m_TitleBarButtons = buttons;
        this->onTitleBarButtons();
    }
    TitleBarButtons getTitleBarButtons() const
    {
        return m_TitleBarButtons;
    }

    /* What the buttons of a window do */
    virtual void minimizeWindow(){};
    virtual void maximizeWindow(){};
    /* Back from either */
    virtual void restoreWindow(){};
    virtual bool isWindowMaximized() const
    {
        return false;
    }

    /*
        The window alone on its display, without its title bar nor what the desktop has around
        it; or back to what it was. The system tells its new size as it does for any resize.
    */
    virtual void setWindowFullscreen(bool on) {};
    virtual bool isWindowFullscreen() const
    {
        return false;
    }

    /*
        Let the user resize the window, down to a size (0: the default one)
    */
    virtual void setWindowResizable(bool resizable,
                                    int minWidth  = 0,
                                    int minHeight = 0) {};

    std::vector<int> m_UserResize;

    /*
        The window has been resized by the user
    */
    void windowResized(int w, int h);

    /*
        While the user drags an edge of the window the system keeps the loop : nothing calls
        tick(). The platform says 60 times a second that the window can be drawn (SDL : an
        "exposed" event that its watchers get) : a frame runs then if one is needed, so what
        moves goes on moving, whether the size changes or not.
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
    virtual void setClipboardText(const char *text) {};
    /*
        A field that text is typed in has the focus, or doesn't anymore : where the keyboard
        is on the screen (a touch screen) it's shown, or hidden. Where there's a keyboard,
        text is typed whether a field has the focus or not.
    */
    virtual void startTextInput(const TextInputOptions &options) {};
    virtual void stopTextInput() {};
    /* Where text is typed in the window : the windows of the input methods open next to it */
    virtual void setTextInputArea(int x, int y, int width, int height) {};
    /*
        The field that has the focus : its text (UTF-8) and its selection (UTF-16 offsets). Where
        the system edits a copy of it (iOS), the copy is this again.
    */
    virtual void setTextInputState(const char *text, int start, int end) {};
    /*
        Where the text of that field is drawn : |paragraph| (its offsets are the ones of the text) at
        |x|, |y| in the canvas whose identifier is |canvas|, which is the field (0 : not known, a
        password). Where the system shows the selection itself, with its handles, its magnifier and
        its menu (iOS), it asks the paragraph where the text is. True when the system draws the caret
        and the selection : the field doesn't. |caretColor| is the one of its caret (caret-color,
        0xRRGGBBAA), -1 for the one of the system.
    */
    virtual bool setTextInputLayout(
        uint64_t canvas,
        std::shared_ptr<Graphics::Paragraph> paragraph,
        float x,
        float y,
        int64_t caretColor = -1)
    {
        return false;
    }
    /* Allocated with malloc(), or null */
    virtual char *getClipboardText()
    {
        return nullptr;
    }
    struct OpenFileOptions
    {
        /* Extensions, without their dot. Empty : every file */
        std::vector<std::string> types;
        /*
            Directories rather than files. A chooser of GTK and a dialog of Windows do one or
            the other, never both at once, so this is which of the two it is
        */
        bool directories = false;
        /* More than one may be chosen */
        bool multiple = false;
    };
    /*
        Asks which files to open, which aren't opened. |done| gets their paths, none of them
        when nothing was chosen : before this returns, where the dialog has a loop of its own,
        or later
    */
    virtual void openFileDialog(
        const OpenFileOptions &options,
        std::function<void(const std::vector<std::string> &paths)> done)
        = 0;

    struct SaveFileOptions
    {
        /* What the dialog suggests, and where it opens. Empty : the choice of the system */
        std::string name;
        std::string directory;
        /* Extensions, without their dot. The first one is added to a name that has none of them */
        std::vector<std::string> types;
    };
    /*
        Asks where to save a file, which isn't made. |done| gets its path, null when there is none :
        before this returns, where the dialog has a loop of its own, or later.
        Pure, as openFileDialog() is : a default that answered with no path made the platform that
        had none of this look like a user who cancelled, and iOS went that way for a year
    */
    virtual void saveFileDialog(const SaveFileOptions &options, std::function<void(const char *path)> done)
        = 0;
    /*
        Files that were let go over the window (absolute paths), where the platform doesn't follow
        the drag itself : the application is asked whether they enter, whether they move and
        whether it takes them, one after the other, and this answers whether it did
    */
    bool filesDropped(const std::vector<std::string> &paths, int x, int y);

    /*
        Documents the system asks the application to open (absolute paths). They wait for the application to
        listen to "openfiles" : the ones that start it come before its JS runs
    */
    void openFiles(const std::vector<std::string> &files);
    /* Gives the ones that wait, at the next turn of the loop, if somebody listens */
    void giveOpenedFiles();
    /* |path| with the extension it has to have : what a system that doesn't add it has to ask about */
    static std::string WithExtension(const std::string &path, const std::vector<std::string> &types);

    virtual void getScreenSize(int *width, int *height)
    {
        if (width) *width = m_Width;
        if (height) *height = m_Height;
    }
    virtual void setWindowPosition(int x, int y) {};
    virtual void getWindowPosition(int *x, int *y)
    {
        if (x) *x = 0;
        if (y) *y = 0;
    }
    virtual void centerWindow() {};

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

    /*
        What the system covers at the edges of the window (the status bar, the island, the indicator of
        home...), in points : top, right, bottom, left. What env(safe-area-inset-*) gives. Set by the
        platform (iOS), 0 elsewhere.
    */
    void setTitleBarArea(float x, float y, float width, float height);
    virtual void onTitleBarButtons(){};
    void setSafeArea(float top, float right, float bottom, float left);

    /*
        Whether the system is dark (its appearance, prefers-color-scheme, window.colorScheme). Set by
        the platform when it says, and each time it changes
    */
    void setColorScheme(bool dark);
    bool isDark() const
    {
        return m_Dark;
    }
    const float *getSafeArea() const
    {
        return m_SafeArea;
    }

    /*
        What the buttons leave at the top of a window without title bar : x, y, width, height, in points.
        All 0 when it has one (or in full screen, without buttons).
    */
    const float *getTitleBarArea() const
    {
        return m_TitleBarArea;
    }

    /*
        What the window does while the keyboard of the screen comes or goes (window.keyboardResize) :
        its height follows the keyboard at each frame, or changes once, when it starts to move, or
        doesn't change (the keyboard is over the application, which knows where : keyboardRect)
    */
    enum KeyboardResize {
        kKeyboardResize_Animated,
        kKeyboardResize_Once,
        kKeyboardResize_None
    };

    /*
        Where the keyboard of the screen goes, in the points of the window : x, y, width, height, all 0
        when it isn't there (or floats, on an iPad), and how long it takes to get there, in seconds. Told
        by the platform when the keyboard starts to move ; the application is told ("keyboardchange")
    */
    void setKeyboardRect(float x,
                         float y,
                         float width,
                         float height,
                         double duration);
    const float *getKeyboardRect() const
    {
        return m_KeyboardRect;
    }
    void setKeyboardResize(KeyboardResize mode)
    {
        m_KeyboardResize = mode;
    }
    KeyboardResize getKeyboardResize() const
    {
        return m_KeyboardResize;
    }

    /*
        The bars of the system over the window, on a phone (window.statusBarText...) : the color of the
        text of the status bar (dark for a light application, light for a dark one, or the one of the
        appearance of the system), whether it's hidden, whether the indicator of home hides itself, and
        whether a swipe from an edge goes to the application before the system (a game). The platform
        that has them overrides setSystemBars() to apply them (iOS); nothing elsewhere.
    */
    enum StatusBarText {
        kStatusBarText_Auto,
        kStatusBarText_Dark,
        kStatusBarText_Light
    };
    struct SystemBars
    {
        StatusBarText statusBarText = kStatusBarText_Auto;
        bool statusBarHidden        = false;
        bool homeIndicatorHidden    = false;
        bool edgeGesturesDeferred   = false;
    };
    virtual void setSystemBars(const SystemBars &bars)
    {
        m_SystemBars = bars;
    }

    /*
        Haptic feedback (window.haptic()) : what the system has, an impact (with its intensity, 0 to 1), a
        notification or a selection that changes ; or a pattern of taps (duration 0) and continuous buzzes,
        each with its time, duration (seconds), intensity and sharpness (0 to 1). False where there is none
        (a desktop, a phone without the engine of haptics).
    */
    enum Haptic {
        kHaptic_Light,
        kHaptic_Medium,
        kHaptic_Heavy,
        kHaptic_Soft,
        kHaptic_Rigid,
        kHaptic_Success,
        kHaptic_Warning,
        kHaptic_Error,
        kHaptic_Selection
    };
    struct HapticEvent
    {
        double time     = 0;
        double duration = 0;
        float intensity = 1;
        float sharpness = 0.5;
    };
    virtual bool haptic(Haptic kind, float intensity)
    {
        return false;
    }
    virtual bool hapticPattern(const std::vector<HapticEvent> &events)
    {
        return false;
    }
    const SystemBars &getSystemBars() const
    {
        return m_SystemBars;
    }

    int getHeight() const
    {
        return this->m_Height;
    }

    /* Without window system the window is the display, whatever size is asked */
    virtual bool hasFixedSize() const
    {
        return false;
    }

    /*
        How long the window waits for the application to have something to show, in ms : nothing is given to
        it until then (m_Held). 0 : it shows whatever is drawn
    */
    virtual uint64_t holdTime() const
    {
        return this->hasFixedSize() ? 10000 : 0;
    }

    virtual void hideWindow();
    virtual void showWindow();

    /*
        The context of the OpenGL of the system, in a build where the window is drawn
        with it (not NIDIUM_WINDOW_RENDERER). The platform makes it.
    */
    virtual bool makeMainGLCurrent()
    {
        return false;
    }
    virtual bool makeGLCurrent(NativeGLContext ctx)
    {
        return false;
    }
    /* The display and the main context, when they are ones of EGL : what ANGLE shares its textures with (Linux) */
    virtual bool getEGL(void **display, void **context)
    {
        return false;
    }
    /* A function of OpenGL for the current context, null if it has none of that name */
    virtual void *getGLProcAddress(const char *name)
    {
        return nullptr;
    }
    /* Shows what was drawn with OpenGL in the window */
    virtual void swapGLBuffers() {};
    /* 0 : the swap doesn't wait for the display, 1 : it does */
    virtual void setGLSwapInterval(int interval) {};
    virtual int getGLSwapInterval()
    {
        return 0;
    }
    virtual void enableSysTray(){};
    virtual void disableSysTray(){};

    /*
        What the platform says, as the application sees it : a platform (SDL, UIKit...)
        turns its events into these calls. Positions are points of the window, from its
        top left corner.
    */
    /* The window has the focus of the keyboard, or lost it */
    void windowFocused(bool focused);
    /* The mouse left the window : no event of it comes anymore */
    void windowMouseLeft();
    /* What the window shows may be lost : drawn again whatever changed */
    void windowExposed();
    /* The user asks to close the window */
    void windowCloseRequested();
    /* |byFinger| : made by the system of a finger on a touch screen */
    void mouseMoved(int x, int y, int xrel, int yrel, bool byFinger);
    /* |button| : 1 left, 2 middle, 3 right... |clicks| : how many in a row */
    void mouseButton(int x,
                     int y,
                     bool down,
                     int button,
                     int clicks,
                     bool byFinger);
    /*
        The button that is down is let go without being released by the user : the system took
        the finger that made it (a gesture of its own, a call). Nothing is clicked.
    */
    void mouseCancelled(int x, int y, bool byFinger);
    /*
        A finger on a touch screen (|phase| : a TouchScroll::Finger), what a platform gives of it all :
        the application gets each finger (the "finger" event of the window : the touch events of the
        DOM), the first one is also its mouse (mouseMoved(), mouseButton() with |byFinger|), and
        TouchScroll scrolls with it. A platform makes no mouse of a finger itself.
    */
    void finger(int phase, uint64_t id, float x, float y);
    /*
        Where the system scrolls by itself once a finger left (TouchScroll::setSystemMomentum()) :
        how much it moved, in points, and when it stopped
    */
    void fingerMomentum(double dx, double dy);
    void fingerMomentumEnded();
    /* The finger that comes next came down on what the system still moved (TouchScroll::caught()) */
    void fingerCaught()
    {
        m_TouchScroll.caught();
    }
    /* What scrolls doesn't anymore (its end, a finger came down) : the system stops its momentum */
    virtual void stopSystemMomentum(){};
    /*
        A key. |code| is the keyCode of the DOM, |location| its location
        (KeyboardEvent), |mods| InputEvent::KeyModifiers.
    */
    void keyEvent(int code, int location, int mods, bool repeat, bool up);
    /*
        The modifier keys held now (InputEvent::KeyModifiers), that mouse events
        carry : the ones of the last keys, where the system can't be asked
    */
    virtual int keyModifiers() const
    {
        return m_KeyModifiers;
    }
    /* Text typed (UTF-8) */
    void textInput(const char *text);
    /*
        The text being composed (a dead key, an input method), and where its cursor
        and its selection are in it ; empty once it ends
    */
    void textEditing(const char *text, int start, int length);
    /* The system selected from |start| to |end| in the field (UTF-16 offsets of setTextInputState()) */
    void textSelect(int start, int end);

    /* Something may need a frame : the display ticks again (m_DisplayIdle) */
    virtual void wakeDisplay();

    /* See UIInterface.cpp: |state| is an InputEvent::ScrollState, |flags| InputEvent::ScrollFlags */
    /* |wheel| : false when it isn't a wheel for the application (its "wheel" event), only what scrolls */
    void scrollWheel(int x, int y, double dx, double dy, int state, int flags, bool wheel = true);
    /* Two fingers of a trackpad that open or close, with the mouse at (x, y) : |scale| times what it was at the event before */
    void pinch(int x, int y, double scale);

    virtual void quit();

    /* The pixels of the window, and their size. Null when it can't be read. They are the ones of the interface */
    uint8_t *readScreenPixel(int *readWidth, int *readHeight);


    NativeGLContext getGLContext()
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
    /*
        The same, from a display link on the thread of the loop (iOS) : the frame runs now,
        with no wake up of the loop in between
    */
    void displayRefresh(uint64_t time /* Utils::GetTick() clock */);
    bool isPacedByDisplay() const
    {
        return m_DisplayPaced;
    }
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

    /* The window was just given its first image */
    virtual void onFirstImage()
    {
    }

    /*
        On a display without window system, what was there (the picture of
        the boot) stays until the application has something to show : its
        files are loaded, and a frame was drawn since. For holdTime() at most.
    */
    bool m_Held          = false;
    /* The window got an image, onFirstImage() was called */
    bool m_HasImage      = false;
    /* Utils::GetTick() */
    uint64_t m_HeldSince = 0;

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
    /* The application the window got its size for, and the size its file asked */
    std::string m_SizedPath;

    // {{{ The icon of the application that runs
    class IconLoader;

    /*
        The file its NML names (<icon>), or the icon.png next to it, what "nidium build" gives to
        the application it makes
    */
    void loadIcon();
    /* What was read, nothing when there's none : the icon of nidium then */
    void onIcon(const char *data, size_t len);

    std::unique_ptr<IconLoader> m_IconLoader;
    bool m_HasIcon = false;
    // }}}
    int m_SizedWidth  = 0;
    int m_SizedHeight = 0;
    bool m_Initialized;
    bool m_Hidden;

    /* Events, then a frame if needed. |frameTime| : 0 if it's not known */
    void tick(uint64_t frameTime);
    /*
        The events of the platform that wait, given to the calls above (windowFocused()...).
        True if there were some.
    */
    virtual bool pollEvents()
    {
        return false;
    }
    /* For resizeByUser() : the window takes this size, as when the user drags its edge */
    virtual void applyUserResize(int width, int height)
    {
        this->windowResized(width, height);
    }
    /* The window system ends, before quitApplication() */
    virtual void shutdownWindowSystem() {};
    /* The JS object of the window, once the application runs (and its OpenGL context current) */
    Binding::JSWindow *eventWindow();

    /* Called by the platform once its display link exists (and before it's destroyed) */
    void startDisplayPacing();
    void stopDisplayPacing();
    /* The window is on another display */
    virtual void onDisplayChanged() {}

    static void DisplayWakeup(ape_global *ape, void *arg);

    /* {{{ An application at rest (m_DisplayIdle) */
    /*
        The display stops once this many ticks in a row drew nothing : soon enough for a caret that blinks,
        and not between the changes of what moves 20 times a second (to stop and start again costs more)
    */
    static const int kIdleTicks = 10;

    /* What HandleEvents() waits then */
    int idleDelay();
    /*
        A frame from the loop of the system, that keeps ours while the user resizes the window : the tick it's in is as long as that
        lasts, so it has a deadline of its own
    */
    void frameOfSystem(const std::function<void()> &frame);
    /* Around the tick() of a refresh, for a system that wants to know what has a deadline */
    virtual void tickStarts()
    {
    }
    virtual void tickEnds()
    {
    }
    /* When the user last did something : the mouse, a key, the fingers */
    uint64_t m_ActedAt = 0;
    bool m_InTick      = false;
    void userActs();
    /* After a tick() */
    void countIdleTick();
    /*
        Stops what calls tick() at each refresh : from now on an event of the system calls wakeDisplay().
        False when the platform can't tell that one waits, it's then asked as before.
    */
    virtual bool restDisplay()
    {
        return false;
    }
    /* (Re)starts the HandleEvents timer, which runs at the next turn of the loop */
    void startEventsTimer();
    /* One turn of the loop, which waits |next| ns at most. Returns what the next one can wait */
    virtual int64_t loopTurn(int64_t next);
    /* APE_loop_run(), with loopTurn() */
    std::vector<std::string> m_OpenedFiles;
    static int GiveOpenedFiles(void *arg);
    void runTurns();

    int m_IdleTicks        = 0;
    uint64_t m_EventsTimer = 0;
    bool m_InEventsTimer   = false;
    /* What had run at the end of the last turn : JSAutoEntry::Count() and Messages::HandledCount() */
    uint64_t m_TurnEntries  = 0;
    uint64_t m_TurnMessages = 0;
    /* }}} */

    /*
        Nothing is to be drawn (an application of iOS in the background, where the GPU can't be
        used) : the HandleEvents timer doesn't run frames, and the platform stops its display link
    */
    bool m_Suspended = false;
    float m_SafeArea[4] = { 0, 0, 0, 0 };
    float m_TitleBarArea[4] = { 0, 0, 0, 0 };
    TitleBarButtons m_TitleBarButtons = kTitleBarButtons_Auto;
    float m_KeyboardRect[4]         = { 0, 0, 0, 0 };
    KeyboardResize m_KeyboardResize = kKeyboardResize_Animated;
    SystemBars m_SystemBars;
    bool m_Dark                     = false;

    std::atomic<uint64_t> m_DisplayTickTime{ 0 };
    std::atomic<bool> m_DisplayTickPending{ false };
    /* Time of the last tick handled by the loop */
    uint64_t m_LastDisplayTick = 0;
    bool m_DisplayPaced        = false;
    int m_KeyModifiers    = 0;

    UIConsole *m_Console;
    NativeGLContext m_MainGLCtx;
    Graphics::WindowRenderer *m_Renderer = nullptr;
    /* The fingers of a touch screen */
    TouchScroll m_TouchScroll{ this };
    /* The finger that is the mouse (finger()), where it is in whole points, and the taps in a row */
    struct
    {
        bool down;
        /* The application kept it (touchstart prevented) : no mouse */
        bool held;
        uint64_t id;
        int x, y;
        int clicks;
        uint64_t pressedAt;
        int pressedX, pressedY;
    } m_Primary = {};
    /* The fingers that are down, and the number the application knows each by (from 1) */
    std::vector<std::pair<uint64_t, int>> m_Fingers;
    /*
        The display doesn't tick : nothing was drawn for a while, the platform stopped asking (for
        the battery). HandleEvents() ticks seldom then, in case native code needs a frame
        without waking it ; whatever wakes it up calls wakeDisplay().
    */
    bool m_DisplayIdle = false;
    /* The last tick() ran a frame */
    bool m_TickRanFrame = false;
    /* What readScreenPixel() gives, kept until the next time */
    std::vector<uint8_t> m_ScreenPixels;
    SystemMenu m_SystemMenu;

    bool m_CursorNeedsUpdate = false;
    /* The last thing that pointed is a finger, and when (ns) */
    bool m_FingerPoints = false;
    uint64_t m_FingerAt = 0;

private:
    bool m_DoRefresh = false;
};
// }}}

/* The interface of the window of the process (set by its main()) */
extern UIInterface *__NidiumUI;

} // namespace Interface
} // namespace Nidium

#endif
