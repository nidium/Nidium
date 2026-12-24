/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "X11UIInterface.h"

#include <algorithm>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>

#include <ape_netlib.h>

#include <SDL3/SDL.h>

#include "System.h"
#include "Core/Utils.h"

#include <gtk/gtk.h>
#include <X11/Xlib.h>

namespace Nidium {
namespace Interface {


// {{{ Functions
// }}}

// {{{ UIX11Interface
UIX11Interface::UIX11Interface()
    : SDLUIInterface(), m_Mainjs({ 0, 0, 0 }), m_Console(NULL)
{
}

static bool SystemUIReady()
{
    return static_cast<System *>(SystemInterface::_interface)->systemUIReady();
}

void UIX11Interface::quitApplication()
{
    this->processGtkPendingEvents();

    Core::Utils::Exit(0);
}

void UIX11Interface::hitRefresh()
{
    this->processGtkPendingEvents();

    this->restartApplication();
}

void UIX11Interface::onWindowCreated()
{
    m_Console = new UIX11Console(this);
    static_cast<System *>(SystemInterface::_interface)->initSystemUI();
}


void UIX11Interface::openFileDialog(const char *files[],
                                    void (*cb)(void *nof,
                                               const char *lst[],
                                               uint32_t len),
                                    void *arg,
                                    int flags)
{
    GtkWidget *dialog;

    if (!SystemUIReady()) {
        cb(arg, NULL, 0);
        return;
    }

    dialog = gtk_file_chooser_dialog_new(
        "Open File", nullptr, GTK_FILE_CHOOSER_ACTION_OPEN, "_Cancel",
        GTK_RESPONSE_CANCEL, "_Open", GTK_RESPONSE_ACCEPT, nullptr);

    if (files != NULL) {
        GtkFileFilter *filter;
        char names[256];
        memset(names, 0, 256);
        int nameLength = 0;

        filter = gtk_file_filter_new();

        for (int i = 0; files[i] != NULL; i++) {
            char *name = static_cast<char *>(
                calloc(sizeof(char), strlen(files[i]) + 3));
            if (!name) continue;

            strcat(name, "*.");
            strcat(name, files[i]);

            gtk_file_filter_add_pattern(filter, name);

            nameLength += strlen(files[i]) + 4;

            if (nameLength < 256) {
                strcat(names, name);
                strcat(names, " ");
            }

            free(name);
        }

        if (nameLength > 0) {
            gtk_file_filter_set_name(GTK_FILE_FILTER(filter),
                                     (const gchar *)names);
        }

        gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dialog),
                                    GTK_FILE_FILTER(filter));
    }

    gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(dialog), TRUE);
    const char **lst = NULL;
    int i = 0;
    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        GSList *filenames, *list;
        filenames = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(dialog));
        guint len = g_slist_length(filenames);

        lst = static_cast<const char **>(malloc(sizeof(char *) * len));
        if (!lst) {
            return;
        }

        list = filenames;

        while (list) {
            if (list->data) {
                lst[i] = strdup(static_cast<const char *>(list->data));
                g_free(list->data);
                i++;
            }
            list = list->next;
        }

        g_slist_free(filenames);
    }


    gtk_widget_destroy(dialog);

    this->processGtkPendingEvents();

    if (i > 0) {
        cb(arg, lst, i);

        for (int j = 0; j < i; j++) {
            // TODO: new style cast
            free((void *)(lst[j]));
        }
    } else {
        cb(arg, NULL, 0);
    }

    free(lst);
}

static int ProcessSystemLoop(void *arg)
{
    /*
        GTK only has what nidium shows with it : the console, and dialogs that run their own loop.
        It's asked every 4 ms while it has something to do, and less and less often when it hasn't
        (an application at rest was woken 250 times a second for it).
    */
    static int delay = 4;

    if (!SystemUIReady()) {
        return 500;
    }

    if (gtk_events_pending()) {
        delay = 4;

        for (int i = 0; i < 32 && gtk_events_pending(); i++) {
            gtk_main_iteration_do(FALSE);
        }
    } else if (delay < 128) {
        delay *= 2;
    }

    return delay;
}

void UIX11Interface::runLoop()
{
    this->startEventsTimer();
    APE_timer_create(m_Gnet, 1, ProcessSystemLoop, static_cast<void *>(this));
    this->runTurns();
}

/* The connection to X11 or to the compositor of Wayland, -1 when there is none (another driver of SDL) */
static int DisplayFD(SDL_Window *window)
{
    SDL_PropertiesID properties = SDL_GetWindowProperties(window);

    if (void *x11 = SDL_GetPointerProperty(
            properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr)) {
        return ConnectionNumber(static_cast<Display *>(x11));
    }

    if (void *wayland = SDL_GetPointerProperty(
            properties, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, nullptr)) {
        /* Not linked : SDL loaded it */
        static void *library = dlopen("libwayland-client.so.0", RTLD_LAZY);
        static auto getFD = library ? reinterpret_cast<int (*)(void *)>(
                                          dlsym(library, "wl_display_get_fd"))
                                    : nullptr;

        return getFD ? getFD(wayland) : -1;
    }

    return -1;
}

/*
    At rest the events aren't asked every 8 ms : the loop waits for the connection of the display to be
    readable. The one that Xlib or the library of Wayland read with something else is seen by the timer
    (HandleEvents(), twice a second then).
*/
bool UIX11Interface::restDisplay()
{
    int count          = 0;
    const bool *states = SDL_GetKeyboardState(&count);

    /* With Wayland it's SDL that repeats a key that is held, when it's asked for its events */
    if (std::any_of(states, states + count, [](bool down) { return down; })) {
        return false;
    }

    if (m_DisplayIO.s.fd <= 0) {
        const int fd = m_Win ? DisplayFD(m_Win) : -1;

        if (fd < 0) {
            return false;
        }

        m_DisplayIO.s.type = APE_EVENT_DELEGATE;
        m_DisplayIO.s.fd   = fd;
        m_DisplayIO.data   = this;
        m_DisplayIO.on_io  = [](int, int, void *data, ape_global *) {
            static_cast<UIX11Interface *>(data)->wakeDisplay();
        };

        /* (told once for what arrives, not for as long as it isn't read) */
        if (events_add(&m_DisplayIO.s, EVENT_READ, m_Gnet) == -1) {
            m_DisplayIO.s.fd = 0;
            return false;
        }
    }

    return true;
}

void UIX11Interface::processGtkPendingEvents()
{
    while (SystemUIReady() && gtk_events_pending()) {
        gtk_main_iteration();
    }
}

/* The cursors of SDL : the same with X11 and with Wayland */
void UIX11Interface::setSystemCursor(CURSOR_TYPE cursorvalue)
{
    static SDL_Cursor *cursors[UIInterface::HIDDEN + 1] = {};

    if (cursorvalue == UIInterface::HIDDEN) {
        this->hideCursor(true);
        return;
    }

    this->hideCursor(false);

    SDL_Cursor *cursor = cursors[cursorvalue];

    if (!cursor) {
        SDL_SystemCursor id = SDL_SYSTEM_CURSOR_DEFAULT;

        switch (cursorvalue) {
            case UIInterface::BEAM:
                id = SDL_SYSTEM_CURSOR_TEXT;
                break;
            case UIInterface::CROSS:
                id = SDL_SYSTEM_CURSOR_CROSSHAIR;
                break;
            case UIInterface::POINTING:
                id = SDL_SYSTEM_CURSOR_POINTER;
                break;
            case UIInterface::CLOSEDHAND:
            case UIInterface::OPENHAND:
                /* SDL has no hand that grabs */
                id = SDL_SYSTEM_CURSOR_MOVE;
                break;
            case UIInterface::RESIZELEFT:
            case UIInterface::RESIZERIGHT:
            case UIInterface::RESIZELEFTRIGHT:
                id = SDL_SYSTEM_CURSOR_EW_RESIZE;
                break;
            case UIInterface::RESIZEUP:
            case UIInterface::RESIZEDOWN:
            case UIInterface::RESIZEUPDOWN:
                id = SDL_SYSTEM_CURSOR_NS_RESIZE;
                break;
            default:
                break;
        }

        cursor = SDL_CreateSystemCursor(id);
        cursors[cursorvalue] = cursor;
    }

    if (cursor) {
        SDL_SetCursor(cursor);
    }
}

void tray_icon_on_click(GtkStatusIcon *status_icon, gpointer user_data)
{
    ndm_log(NDM_LOG_DEBUG, "X11UI", "Clicked on tray icon");
}
void UIX11Interface::enableSysTray()
{
}

void UIX11Interface::renderSystemTray()
{
}

// }}}

// {{{ UIX11Console
void UIX11Console::log(const char *str)
{
    if (m_IsOpen) {
        GtkScrolledWindow *scroll = GTK_SCROLLED_WINDOW(m_Scroll);
        GtkTextMark *mark         = gtk_text_buffer_get_insert(m_Buffer);
        GtkTextIter iter;

        // Add the text
        gtk_text_buffer_get_iter_at_mark(m_Buffer, &iter, mark);
        gtk_text_buffer_insert(m_Buffer, &iter, str, -1);

        // Scroll the window
        GtkAdjustment *adjustment = gtk_scrolled_window_get_vadjustment(scroll);

        gtk_adjustment_set_value(adjustment,
                                 gtk_adjustment_get_upper(adjustment));

        m_Interface->processGtkPendingEvents();
    } else {
        fprintf(stdout, "%s", str);
        fflush(stdout);
    }
}

static void consoleHidden(GtkWidget *widget, GdkEvent *ev, gpointer priv)
{
    UIX11Console *console = static_cast<UIX11Console *>(priv);
    console->hide();
}

void UIX11Console::show()
{
    if (m_IsOpen || !SystemUIReady()) return;

    if (!m_Window) {
        GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

        m_TextView = gtk_text_view_new();
        m_Window   = gtk_window_new(GTK_WINDOW_TOPLEVEL);
        m_Buffer   = gtk_text_view_get_buffer(GTK_TEXT_VIEW(m_TextView));
        m_Scroll   = gtk_scrolled_window_new(NULL, NULL);

        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(m_Scroll),
                                       GTK_POLICY_AUTOMATIC,
                                       GTK_POLICY_AUTOMATIC);

        gtk_text_view_set_editable(GTK_TEXT_VIEW(m_TextView), FALSE);
        gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(m_TextView), FALSE);

        g_object_set(m_TextView, "monospace", TRUE, NULL);

        gtk_window_set_default_size(GTK_WINDOW(m_Window), 300, 200);
        gtk_window_set_title(GTK_WINDOW(m_Window), "Nidium Console");

        gtk_container_add(GTK_CONTAINER(m_Scroll), m_TextView);

        gtk_box_pack_start(GTK_BOX(vbox), m_Scroll, TRUE, TRUE, 0);

        gtk_container_add(GTK_CONTAINER(m_Window), vbox);

        g_signal_connect(m_Window, "delete-event", G_CALLBACK(consoleHidden),
                         this);
    }

    gtk_widget_show_all(m_Window);

    m_IsOpen = true;
}

void UIX11Console::hide()
{
    if (!m_Window || !m_IsOpen) return;

    ndm_log(NDM_LOG_DEBUG, "X11UI", "Hide");

    gtk_widget_hide(m_Window);
}
// }}}

} // namespace Interface
} // namespace Nidium
