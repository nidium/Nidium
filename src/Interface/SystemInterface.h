/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_systeminterface_h__
#define interface_systeminterface_h__

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

namespace Nidium {
namespace Interface {

class SystemInterface
{
public:
    enum AlertType
    {
        ALERT_WARNING = 0,
        ALERT_INFO    = 1,
        ALERT_CRITIC  = 2
    };

    /* The pixels of a point, on the display the window is on */
    virtual float backingStorePixelRatio() = 0;
    /*
        What the display answers with, or the one the window moved to. Not virtual and on the
        base since 2026-12-31 -- it only writes the member the base already holds, and iOS and
        Windows each carried the same four lines, which their window interface reached by
        casting the instance down to the System of the platform.
        It isn't always the scale of a display. iOS writes it twice -- the shell with the scale
        of the scene (`app/ios/main.mm`), then `UIKitUIInterface::fitApplication()` with that
        times the scale an application asking for more than the screen (`<minsize>`) is fitted
        by, which is the value it keeps, so the layer and the ratio have the pixels of the screen
        (`notes/platforms.md`, "The size of an application"). Windows writes the scale of the
        display, in `followScale()`. Not macOS: the event of SDL does arrive
        (`SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED`, dispatched by `SDLUIInterface.cpp:421` to the
        empty `followScale()` of the base) and nothing overrides it, so a window moved to a
        display of another scale keeps what its constructor read from
        `[[NSScreen mainScreen] backingScaleFactor]` -- a gap, not a decision. Linux pins the
        ratio to 1.0 on purpose for now (`linux/System.cpp:73`).
        Writing it is not the whole of a change of scale, where a platform follows one: the
        window has its own unit (`SDLUIInterface::m_Unit`) and what draws is told by
        `Frontend::Context::pixelRatioChanged()` -- `WindowsUIInterface::followScale()` is the
        complete example. Nothing follows a change on iOS, where canvases read the ratio once.
    */
    void setBackingStorePixelRatio(float ratio)
    {
        m_fBackingStorePixelRatio = ratio;
    }
    virtual void openURLInBrowser(const char *url)
    {
        return;
    }
    virtual const char *execute(const char *cmd)
    {
        return NULL;
    }
    virtual const char *getCacheDirectory() = 0;
    /*
        Where an application built on its own keeps its data (private://) : null for
        nidium itself, whose applications each have a directory of its cache
    */
    virtual const char *getDataDirectory()
    {
        return nullptr;
    }
    virtual const char *getEmbedDirectory() = 0;
    virtual const char *getUserDirectory()
    {
        return "~/";
    };
    virtual void alert(const char *message, AlertType type = ALERT_INFO) = 0;
    virtual void sendNotification(const char *title,
                                  const char *content,
                                  bool sound = false) {};
    static SystemInterface *GetInstance()
    {
        return SystemInterface::_interface;
    }
    static SystemInterface *_interface;

    /*
        NIDIUM_HIDDEN_WINDOW=1 : the window is never shown (what runs tests on the desktop of somebody), and nobody
        is there to answer a dialog
    */
    static bool HidesWindow()
    {
        const char *hidden = getenv("NIDIUM_HIDDEN_WINDOW");

        return hidden && *hidden && strcmp(hidden, "0") != 0;
    }
    /*
        Whether openURLInBrowser() passes a URL on. Only what a browser or a mail program
        opens : another scheme could name a program for the desktop to run, and the URL
        comes from an application (window.openURL()). Every platform answers the same.
    */
    static bool OpensInBrowser(const char *url)
    {
        return url
               && (SystemInterface::HasScheme(url, "http://")
                   || SystemInterface::HasScheme(url, "https://")
                   || SystemInterface::HasScheme(url, "mailto:"));
    }
    virtual ~SystemInterface(){};

private:
    /*
        "HTTPS://" has the scheme "https://" : what names a scheme is of ASCII and its case
        means nothing (RFC 3986). Not strncasecmp(), which on Windows comes with Core/Port.h
        and windows.h behind it, and this header is read by much of the frontend.
    */
    static bool HasScheme(const char *url, const char *scheme)
    {
        for (size_t i = 0; scheme[i] != '\0'; i++) {
            char c = url[i];

            if (c >= 'A' && c <= 'Z') {
                c += 'a' - 'A';
            }

            /* A URL shorter than the scheme ends here, at its own '\0' */
            if (c != scheme[i]) {
                return false;
            }
        }

        return true;
    }

protected:
    float m_fBackingStorePixelRatio;
};

} // namespace Interface
} // namespace Nidium

#endif
