/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_linux_x11uiinterface_h__
#define interface_linux_x11uiinterface_h__

#include "Interface/sdl/SDLUIInterface.h"
#include <gtk/gtk.h>
#include <ape_netlib.h>
#include <ape_events.h>

namespace Nidium {
namespace Interface {

class UIX11Interface;

// {{{ UIX11Console
class UIX11Console : public UIInterface::UIConsole
{
public:
    UIX11Console(UIX11Interface *interface) : m_Interface(interface){};
    ~UIX11Console(){};
    void log(const char *str);
    void show();
    void hide();
    void clear(){};
    void flush(){};
    bool hidden()
    {
        return !m_IsOpen;
    };

private:
    bool m_IsOpen               = false;
    UIX11Interface *m_Interface = nullptr;

    GtkWidget *m_Window     = nullptr;
    GtkTextBuffer *m_Buffer = nullptr;
    GtkWidget *m_TextView   = nullptr;
    GtkWidget *m_Scroll     = nullptr;
};
// }}}

// {{{ UIX11Interface
class UIX11Interface : public SDLUIInterface
{
    friend class UIX11Console;

public:
    UIX11Interface();
    void runLoop() override;
    void quitApplication() override;
    void setTitleBarRGBAColor(uint8_t r,
                              uint8_t g,
                              uint8_t b,
                              uint8_t a) override {};
    void setWindowControlsOffset(double x, double y) override {};
    void saveFileDialog(const SaveFileOptions &options, std::function<void(const char *path)> done) override;
    void openFileDialog(const char *files[],
                        void (*cb)(void *nof, const char *lst[], uint32_t len),
                        void *arg,
                        int flags = 0) override;
    void enableSysTray() override;

    UIX11Console *getConsole(bool create = false, bool *created = NULL) override
    {
        return m_Console;
    }

    /*
    struct {
        CGRect closeFrame;
        CGRect zoomFrame;
        CGRect minFrame;
    } m_Controls;
    */

    struct
    {
        char *buf;
        size_t len;
        size_t offset;
    } m_Mainjs;

    /* The connection of the display, in the loop */
    struct _ape_fd_delegate m_DisplayIO = {};

protected:
    void renderSystemTray();
    double getScrollWheelStep() override
    {
        return 64;
    }
    void hitRefresh() override;
    bool restDisplay() override;
    void onWindowCreated() override;

private:
    void processGtkPendingEvents();

    UIX11Console *m_Console;
};
// }}}

} // namespace Interface
} // namespace Nidium

#endif
