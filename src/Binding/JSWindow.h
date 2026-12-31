/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jswindow_h__
#define binding_jswindow_h__

#include "Frontend/NML.h"
#include "Binding/ClassMapperWithEvents.h"
#include "Frontend/InputHandler.h"
#include "Binding/JSGlobal.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Nidium {
namespace Graphics {
  class CanvasHandler;
}

namespace Binding {

class JSWindow : public ClassMapperWithEvents<JSWindow>
{
public:

    JSWindow(NidiumJS *njs)
        : m_Dragging(false){};

    virtual ~JSWindow();

    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();

    static JSClass *GetJSClass();

    static inline JSWindow *GetInstance(v8::Local<v8::Object> obj,
        v8::Isolate *cx = nullptr)
    {
        return ClassMapper<JSWindow>::GetInstanceSingleton();
    }

    /* The window is the global object : not an object of its class */
    static constexpr bool kInstanceOfContext = true;

    static inline JSWindow *GetInstanceUnsafe(v8::Local<v8::Object> obj,
        v8::Isolate *cx = nullptr)
    {
        return GetInstance(obj, cx);
    }

    void onReady(v8::Local<v8::Object> layout);
    void onLoaded();
    bool onClose();
    void assetReady(const Frontend::NMLTag &tag);
    void windowFocus();
    /* What the system covers at the edges of the window changed (UIInterface::setSafeArea()) */
    void safeAreaChanged(const float *area);
    void keyboardChanged(const float *rect, double duration);
    /* The system became dark, or light : "colorschemechange" */
    void colorSchemeChanged(bool dark);
    void windowBlur();
    /* Documents the system asked the application to open : "openfiles" */
    void openFiles(const std::vector<std::string> &files);
    void onListenerAdded(const char *name) override;
    void windowMouseLeave();
    void resized(int width, int height);
    /* |modifiers| : held too, for the event (InputEvent::KeyModifiers) */
    void mouseWheel(double xrel, double yrel, int x, int y, int modifiers = 0);
    void mouseMove(int x, int y, int xrel, int yrel);
    /* What a press or a release of the mouse can be, besides what it says (|flags| of mouseClick()) */
    enum MouseFlags {
        /* A release that isn't the end of a click : what was pressed is scrolled instead */
        kMouse_Cancelled = 1 << 0,
        /* Made of a finger on a touch screen : once it's released there is no pointer anymore, nothing is hovered */
        kMouse_Touch = 1 << 1,
    };

    void mouseClick(int x, int y, int state, int button, int clicks, int flags = 0);
    void systemMenuClicked(const char *id);
    bool onHardwareKey(Frontend::InputEvent::Type evType);

    bool dragBegin(int x, int y, const char *const *files, size_t nfiles);
    bool dragUpdate(int x, int y);
    bool dragDroped(int x, int y);
    void dragLeave();
    void dragEnd();

    void textInput(const char *data);
    void textEdit(const char *data, int start = -1, int length = -1);
    /* The system selected in the field : "_ontextselect" */
    void textSelect(int start, int end);
    /*
        A finger of a touch screen : the "finger" event, { phase ("start", "move", "end",
        "cancel"), id (from 1), x, y }. True when the application kept it (preventDefault())
    */
    /* True when the application keeps the finger ; |pan| : what it may scroll (0 both, 1 horizontally, 2 vertically) */
    bool finger(int phase, int id, float x, float y, int *pan = nullptr);
    void keyupdown(int keycode, int mod, int state, int repeat, int location);

    void onKeyUpDown(int keyCode, int location, int mod, bool repeat, bool isUpKey);
    void onKeyPress(const char *c);
    void onCompositionStart();
    void onCompositionUpdate(const char *data);
    void onCompositionEnd();

    uint32_t addFrameCallback(v8::Local<v8::Value> cb);
    void cancelFrameCallback(uint32_t id);
    void callFrameCallbacks(double ts, bool garbage = false);
    /*
        Calls the "_onbeforelayout" function of the window, if it has one :
        in each frame, after the requestAnimationFrame() callbacks and
        before the layout is computed. What displays a document applies
        there what changed since the last frame.
    */
    void callBeforeLayout();
    bool callAfterLayout();
    /* How many times JS was entered by a hook of the layout that had nothing to do */
    uint64_t idleEntries() const
    {
        return m_IdleEntries;
    }
    /* A callback of requestAnimationFrame() waits for the next frame */
    bool hasFrameCallbacks() const
    {
        return !m_FrameCallbacks.empty();
    }

    void initDataBase();

    static JSWindow *
    RegisterObject(v8::Isolate *cx, int width, int height, v8::Local<v8::Object> doc);

    static JSWindow *GetObject(v8::Isolate *cx);
    static JSWindow *GetObject(NidiumJS *njs);

    /*
        Nothing visited m_DraggedFiles, the only JSHeap here, so a collection while files were
        over the window took its node and dragEnd() reset one that is no longer in use ("Debug
        check failed: node->is_in_use()", found by the drop of a test under --gc-interval=200).
        A drag of the Finder is short and only macOS ever had one, which is why it was never
        seen (2026-12-31).
    */
    void jsTrace(JSTracer *trc) override
    {
        m_DraggedFiles.trace(trc);
    }

protected:

    NIDIUM_DECL_JSCALL(requestAnimationFrame);
    NIDIUM_DECL_JSCALL(cancelAnimationFrame);
    NIDIUM_DECL_JSCALL(openFileDialog);
    NIDIUM_DECL_JSCALL(openDirDialog);
    bool JS_saveFileDialog(v8::Isolate *cx, v8::Local<v8::Value> options, v8::Local<v8::Value> callback);
    /* The three of them answer the same way : the paths that were chosen, none when there are none */
    using DialogAnswer
        = std::function<void(const std::vector<std::string> &paths)>;
    /* What openFileDialog() and openDirDialog() share, which differ only in what is asked for */
    bool askToOpen(v8::Isolate *cx,
                   const std::vector<std::string> &types,
                   bool directories,
                   bool multiple,
                   v8::Local<v8::Value> callback);
    NIDIUM_DECL_JSCALL(setSize);
    NIDIUM_DECL_JSCALL(center);
    NIDIUM_DECL_JSCALL(setPosition);
    NIDIUM_DECL_JSCALL(setFrame);
    NIDIUM_DECL_JSCALL(setFullscreen);
    NIDIUM_DECL_JSCALL(isFullscreen);
    NIDIUM_DECL_JSCALL(notify);
    NIDIUM_DECL_JSCALL(quit);
    NIDIUM_DECL_JSCALL(close);
    NIDIUM_DECL_JSCALL(open);
    NIDIUM_DECL_JSCALL(setSystemTray);
    NIDIUM_DECL_JSCALL(openURL);
    NIDIUM_DECL_JSCALL(haptic);
    void JS_setTextInputArea(v8::Isolate *cx, double x, double y, double width, double height);
    NIDIUM_DECL_JSCALL(startTextInput);
    void JS_stopTextInput(v8::Isolate *cx);
    bool JS_setTextInputLayout(v8::Isolate *cx,
                               class JSCanvas *canvas,
                               class JSParagraph *paragraph,
                               double x,
                               double y,
                               v8::Local<v8::Value> caretColor);
    void JS_setTextInputState(v8::Isolate *cx,
                              v8::Local<v8::String> text,
                              double start,
                              double end);
    bool JS_dragsWindowAt(v8::Isolate *cx, double x, double y);
    bool JS_dropFiles(v8::Isolate *cx,
                      v8::Local<v8::Object> files,
                      double x,
                      double y);
    void JS_minimize(v8::Isolate *cx);
    void JS_maximize(v8::Isolate *cx);
    void JS_restore(v8::Isolate *cx);
    bool JS_isMaximized(v8::Isolate *cx);
    void JS_mouse(v8::Isolate *cx,
                  v8::Local<v8::String> phase,
                  double x,
                  double y,
                  std::optional<int32_t> button);
    /* Where JS_mouse() left it */
    double m_MouseX = 0, m_MouseY = 0;
    void JS_touch(v8::Isolate *cx,
                  v8::Local<v8::String> phase,
                  double id,
                  double x,
                  double y);
    bool JS_resizeByUser(v8::Isolate *cx, v8::Local<v8::Object> sizes);
    void JS_pinch(v8::Isolate *cx, double x, double y, double scale);
    void JS_scrollWheel(v8::Isolate *cx, double x, double y, double dx, double dy,
                        std::optional<int32_t> state, std::optional<int32_t> flags);
    NIDIUM_DECL_JSCALL(exec);
    NIDIUM_DECL_JSCALL(alert);

    NIDIUM_DECL_JSGETTER(devicePixelRatio);
    NIDIUM_DECL_JSGETTER(safeAreaInsets);
    NIDIUM_DECL_JSGETTER(keyboardRect);
    NIDIUM_DECL_JSGETTER(colorScheme);
    NIDIUM_DECL_JSGETTER(cacheUsage);
    NIDIUM_DECL_JSGETTERSETTER(cacheBudget);

    NIDIUM_DECL_JSGETTERSETTER(left);
    NIDIUM_DECL_JSGETTERSETTER(top);
    NIDIUM_DECL_JSGETTERSETTER(innerWidth);
    NIDIUM_DECL_JSGETTERSETTER(keyboardResize);
    NIDIUM_DECL_JSGETTERSETTER(statusBarText);
    NIDIUM_DECL_JSGETTERSETTER(titleBarButtons);
    NIDIUM_DECL_JSGETTERSETTER(statusBarHidden);
    NIDIUM_DECL_JSGETTERSETTER(homeIndicatorHidden);
    NIDIUM_DECL_JSGETTERSETTER(edgeGesturesDeferred);
    NIDIUM_DECL_JSGETTERSETTER(innerHeight);
    NIDIUM_DECL_JSGETTERSETTER(title);

private:
    bool dragEvent(const char *name, int x, int y);

    /*
        What requestAnimationFrame() registered : called in order by the
        next frame, unless cancelAnimationFrame() was given its id
    */
    struct FrameCallback
    {
        uint32_t m_Id;
        bool m_Cancelled = false;
        JSPersistent<v8::Value> m_Cb;

        FrameCallback(v8::Isolate *cx, uint32_t id, v8::Local<v8::Value> cb)
            : m_Id(id), m_Cb(cx, cb)
        {
        }
    };

    std::vector<std::unique_ptr<FrameCallback>> m_FrameCallbacks;
    /* The ones of the frame that is running */
    std::vector<std::unique_ptr<FrameCallback>> *m_RunningFrameCallbacks = nullptr;
    uint64_t m_IdleEntries = 0;
    uint32_t m_LastFrameCallbackId = 0;

    /*
        A dialog that was asked where to save, or what to open : what waits for its answer. It
        goes with the application, since a dialog of the system can stay after it
    */
    struct Dialog
    {
        JSPersistent<v8::Function> m_Cb;
        /* What was chosen. For a save, the one path, or nothing at all : no path is null */
        std::vector<std::string> m_Paths;
        /* An array of File (open), rather than a path or null (save) */
        bool m_List = false;
    };

    static int DialogDone(void *arg);

    /*
        Keeps |cb| until it is answered, and gives what answers it : a dialog calls that with
        what was chosen, from wherever it runs, and the callback of JS is called at the next
        turn of the loop (DialogDone)
    */
    DialogAnswer armDialog(bool list, v8::Local<v8::Function> cb);

    std::vector<std::shared_ptr<Dialog>> m_Dialogs;

    bool m_Dragging;
    JSHeap<v8::Object> m_DraggedFiles;
};

} // namespace Binding
} // namespace Nidium

#endif
