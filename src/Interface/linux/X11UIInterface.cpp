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
    InitSystemUI();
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

    /*
        What the caller asks for, which was read by nobody here until 2026-12-31 : the chooser
        was always the one for files, with more than one selectable, so window.openDirDialog()
        gave back files and no directory could be picked at all. A chooser of GTK does one or
        the other, not both at once, so a caller that will take either gets the one for files --
        the rule Windows derives FOS_PICKFOLDERS by (WindowsUIInterface.cpp).
    */
    const bool directories
        = (flags & kOpenFile_CanChooseDir) && !(flags & kOpenFile_CanChooseFile);

    dialog = gtk_file_chooser_dialog_new(
        directories ? "Open Folder" : "Open File", nullptr,
        directories ? GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER
                    : GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancel", GTK_RESPONSE_CANCEL, "_Open", GTK_RESPONSE_ACCEPT, nullptr);

    /* An extension says nothing about a directory */
    if (files != NULL && !directories) {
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

        /*
            Only one that got a pattern : a filter that has none lets no file through, so the
            dialog showed an empty directory and nothing could be chosen at all.
            window.openFileDialog([], cb) reaches this -- an array of JS that is empty isn't
            null, so JS_openFileDialog() hands over a list of one NULL and the loop above adds
            nothing. macOS (CocoaUIInterface.mm) and Windows (WindowsUIInterface.cpp) ask the
            same question before they set theirs (2026-12-30).
        */
        if (nameLength > 0) {
            gtk_file_filter_set_name(GTK_FILE_FILTER(filter),
                                     (const gchar *)names);

            gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dialog),
                                        GTK_FILE_FILTER(filter));
        } else {
            /* Nothing took its floating reference : sink it to drop it */
            g_object_ref_sink(filter);
            g_object_unref(filter);
        }
    }

    gtk_file_chooser_set_select_multiple(
        GTK_FILE_CHOOSER(dialog),
        flags & kOpenFile_AlloMultipleSelection ? TRUE : FALSE);

    const char **lst = NULL;
    int i = 0;
    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        GSList *filenames
            = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(dialog));
        guint len = g_slist_length(filenames);

        /*
            Whatever happens, |cb| is called and the dialog goes : returning here left the
            application with a dialog nobody can close and a callback of JS that is never
            answered. malloc() is also allowed to answer null for the no file that an ACCEPT
            with nothing selected lists (2026-12-31).
        */
        lst = len > 0 ? static_cast<const char **>(malloc(sizeof(char *) * len))
                      : NULL;

        for (GSList *list = filenames; list && lst; list = list->next) {
            if (list->data) {
                char *path = strdup(static_cast<const char *>(list->data));

                /* One that couldn't be copied is left out, not given as null */
                if (path) {
                    lst[i] = path;
                    i++;
                }
            }
        }

        g_slist_free_full(filenames, g_free);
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

/* The name the file will have isn't the one that was typed : GTK would ask about the wrong one */
static GtkFileChooserConfirmation ConfirmOverwrite(GtkFileChooser *chooser, gpointer arg)
{
    const auto types = static_cast<const std::vector<std::string> *>(arg);
    char *path       = gtk_file_chooser_get_filename(chooser);
    const bool same  = !path || UIInterface::WithExtension(path, *types) == path;

    g_free(path);

    return same ? GTK_FILE_CHOOSER_CONFIRMATION_CONFIRM : GTK_FILE_CHOOSER_CONFIRMATION_ACCEPT_FILENAME;
}

static bool AskToReplace(GtkWidget *parent, const std::string &path)
{
    char *name        = g_filename_display_basename(path.c_str());
    GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(parent), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
                                               GTK_BUTTONS_NONE, "\"%s\" already exists. Do you want to replace it?", name);

    gtk_dialog_add_buttons(GTK_DIALOG(dialog), "_Cancel", GTK_RESPONSE_CANCEL, "_Replace", GTK_RESPONSE_ACCEPT, nullptr);

    const bool replace = gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT;

    gtk_widget_destroy(dialog);
    g_free(name);

    return replace;
}

void UIX11Interface::saveFileDialog(const SaveFileOptions &options, std::function<void(const char *path)> done)
{
    if (!SystemUIReady()) {
        done(nullptr);
        return;
    }

    GtkWidget *dialog = gtk_file_chooser_dialog_new("Save File", nullptr, GTK_FILE_CHOOSER_ACTION_SAVE, "_Cancel",
                                                    GTK_RESPONSE_CANCEL, "_Save", GTK_RESPONSE_ACCEPT, nullptr);
    GtkFileChooser *chooser = GTK_FILE_CHOOSER(dialog);
    std::string chosen;

    gtk_file_chooser_set_do_overwrite_confirmation(chooser, TRUE);
    g_signal_connect(dialog, "confirm-overwrite", G_CALLBACK(ConfirmOverwrite),
                     const_cast<std::vector<std::string> *>(&options.types));

    if (!options.types.empty()) {
        GtkFileFilter *filter = gtk_file_filter_new();
        std::string names;

        for (const std::string &type : options.types) {
            const std::string pattern = "*." + type;

            gtk_file_filter_add_pattern(filter, pattern.c_str());
            names += (names.empty() ? "" : " ") + pattern;
        }

        gtk_file_filter_set_name(filter, names.c_str());
        gtk_file_chooser_add_filter(chooser, filter);
    }
    if (!options.directory.empty()) {
        gtk_file_chooser_set_current_folder(chooser, options.directory.c_str());
    }
    if (!options.name.empty()) {
        gtk_file_chooser_set_current_name(chooser, options.name.c_str());
    }

    while (chosen.empty() && gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        char *typed = gtk_file_chooser_get_filename(chooser);

        if (!typed) {
            break;
        }

        chosen = WithExtension(typed, options.types);

        if (chosen != typed && g_file_test(chosen.c_str(), G_FILE_TEST_EXISTS) && !AskToReplace(dialog, chosen)) {
            chosen.clear();
        }

        g_free(typed);
    }

    gtk_widget_destroy(dialog);
    this->processGtkPendingEvents();

    done(chosen.empty() ? nullptr : chosen.c_str());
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
