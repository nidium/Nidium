/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <unistd.h>
#include <pwd.h>
#include <locale.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/param.h>

#include <dlfcn.h>

#include <gtk/gtk.h>

#include "System.h"
#include "Core/Path.h"
#include <libgen.h>
#include <string>

namespace Nidium {
namespace Interface {

/*
    libnotify is loaded when the first notification is sent, not linked : it isn't
    installed everywhere, and an executable doesn't start at all without a library
    it's linked with.
*/
namespace {
struct Notify
{
    int (*init)(const char *)                                   = nullptr;
    void *(*create)(const char *, const char *, const char *)   = nullptr;
    int (*show)(void *, void **)                                = nullptr;
    bool tried                                                  = false;
    bool ready                                                  = false;

    bool load()
    {
        if (tried) {
            return ready;
        }
        tried = true;

        void *lib = dlopen("libnotify.so.4", RTLD_NOW | RTLD_LOCAL);
        if (!lib) {
            return false;
        }
        init   = reinterpret_cast<decltype(init)>(dlsym(lib, "notify_init"));
        create = reinterpret_cast<decltype(create)>(dlsym(lib, "notify_notification_new"));
        show   = reinterpret_cast<decltype(show)>(dlsym(lib, "notify_notification_show"));
        ready  = init && create && show && init("Nidium");

        return ready;
    }
} s_Notify;
} // namespace

// {{{ System
System::System() : m_EmbedPath(nullptr)
{
    /*
        Nothing of the display here : this runs before main(), and the window
        system is the one SDL picks later.
        TODO: the scale of the display (the window is made of as many pixels
        as points for now)
    */
    m_fBackingStorePixelRatio = 1.0;

    char nidiumPath[PATH_MAX];
    /* Not terminated by readlink() */
    ssize_t len = readlink("/proc/self/exe", nidiumPath, sizeof(nidiumPath) - 1);

    if (len > 0) {
        nidiumPath[len] = '\0';

        const char *embed = "src/Embed/";
        char *dir         = dirname(dirname(nidiumPath));
        size_t size       = strlen(dir) + strlen(embed) + 2;

        m_EmbedPath = static_cast<char *>(malloc(sizeof(char) * size));

        /*
            Without it `m_EmbedPath` keeps the null it was given, which is
            already what a `readlink()` that says nothing leaves behind:
            `getEmbedDirectory()` answers null either way, instead of writing
            through a pointer that isn't there.
        */
        if (m_EmbedPath != nullptr) {
            snprintf(m_EmbedPath, size, "%s/%s", dir, embed);
        }
    }
}

System::~System()
{
    /* Null when `readlink()` said nothing or the allocation failed: free() takes it */
    free(m_EmbedPath);
}

float System::backingStorePixelRatio()
{
    return m_fBackingStorePixelRatio;
}

const char *System::getEmbedDirectory()
{
    return m_EmbedPath;
}

/* $XDG_CACHE_HOME/nidium/, ~/.cache/nidium/ by default (the parents are created) */
const char *System::getCacheDirectory()
{
    static char *dir = NULL;

    if (dir) {
        return dir;
    }

    const char *cache = getenv("XDG_CACHE_HOME");
    char path[4096];

    if (cache && cache[0] == '/') {
        snprintf(path, sizeof(path), "%s/nidium/", cache);
    } else {
        snprintf(path, sizeof(path), "%s.cache/nidium/", getUserDirectory());
    }

    Core::Path::Makedirs(path);

    struct stat st;

    if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) {
        ndm_logf(NDM_LOG_ERROR, "System", "Can't create cache directory %s", path);
        return NULL;
    }

    dir = strdup(path);

    return dir;
}

const char *System::getUserDirectory()
{
    static char retHome[4096];

    const char *homedir = getenv("HOME");
    if (!homedir || homedir[0] == '\0') {
        /* NULL when the user has no entry (a container given a bare uid) */
        struct passwd *pw = getpwuid(getuid());

        homedir = pw && pw->pw_dir ? pw->pw_dir : "/tmp";
    }

    snprintf(retHome, 4096, "%s/", homedir);

    return retHome;
}

/*
    The browser or the mail program of the desktop, the one GIO answers with
    (gtk_show_uri_on_window()): not xdg-open, which the distributions nidium is tried on
    don't all install (tools/ci/linux-distro-test.sh), and no shell for the URL to pass
    through. macOS and Windows have had this; Linux did nothing at all until 2026-12-30.
*/
void System::openURLInBrowser(const char *url)
{
    if (!SystemInterface::OpensInBrowser(url)) {
        return;
    }

    /* Its own GTK, as this is answered before a window exists too */
    if (!InitSystemUI()) {
        return;
    }

    GError *error = nullptr;

    if (!gtk_show_uri_on_window(nullptr, url, GDK_CURRENT_TIME, &error)) {
        ndm_logf(NDM_LOG_ERROR, "System", "Can't open %s : %s", url,
                 error ? error->message : "nothing answers for it");
    }

    if (error) {
        g_error_free(error);
    }
}

void System::alert(const char *message, AlertType type)
{
    /*
        On the console first, always : the dialog below blocks in gtk_dialog_run() until somebody
        closes it, so a run with nobody to close it (a test, a CI job, a pipe) hung with nothing
        printed at all -- an NML file that doesn't parse looked like a freeze. The message went to
        stderr only where GTK had no display to open at all (2026-12-30).
    */
    fprintf(stderr, "%s\n", message);

    /*
        No window on screen to answer a dialog, as on macOS and on Windows. Before GTK, as
        InitSystemUI() opens the display : a run that shows nothing has no use for it
    */
    if (HidesWindow()) {
        return;
    }

    // SystemUI (GTK/QT) must be initialized after SDL (or GTK crash)
    // Since System::alert() can be called before SDL is initialized
    // we initialize system UI on the fly if needed
    if (!InitSystemUI()) {
        return;
    }

    GtkMessageType gtkType = GTK_MESSAGE_INFO;

    switch (type) {
        case ALERT_WARNING:
            gtkType = GTK_MESSAGE_WARNING;
            break;
        case ALERT_CRITIC:
            gtkType = GTK_MESSAGE_ERROR;
            break;
        case ALERT_INFO:
            break;
        default:
            break;
    }

    GtkWidget *dialog = gtk_message_dialog_new(
        (GtkWindow *)NULL, GTK_DIALOG_DESTROY_WITH_PARENT, gtkType,
        GTK_BUTTONS_CLOSE, "%s", message);

    //gtk_widget_show(dialog); // Non blocking dialog box, but how to close the dialog ?
    gtk_dialog_run(GTK_DIALOG(dialog));

    gtk_widget_destroy(dialog);
}

/*
    Of the process, not of the `System` : `gtk_init_check()` does nothing after the first call,
    and there is one `System`, so the two flags said no more as members than they do here.
*/
static bool s_SystemUIReady  = false;
static bool s_SystemUIFailed = false;

bool SystemUIReady()
{
    return s_SystemUIReady;
}

/* False when GTK has no display to open : no dialog, no console window */
bool InitSystemUI()
{
    if (s_SystemUIReady) {
        return true;
    }

    if (s_SystemUIFailed) {
        return false;
    }

    /*
        GTK would otherwise set every category of the locale from the
        environment, LC_NUMERIC included (see main())
    */
    gtk_disable_setlocale();

    /* Not gtk_init() : it ends the process when there's no display */
    if (!gtk_init_check(0, NULL)) {
        s_SystemUIFailed = true;
        return false;
    }

    s_SystemUIReady = true;

    return true;
}

void System::sendNotification(const char *title,
                              const char *content,
                              bool sound)
{
    if (!s_Notify.load()) {
        return;
    }

    void *notification = s_Notify.create(title, content, nullptr);
    if (!notification) {
        return;
    }
    s_Notify.show(notification, nullptr /* error reporter */);

    g_object_unref(G_OBJECT(notification));
}

const char *System::execute(const char *cmd)
{
    char buffer[128];
    FILE *fp = popen(cmd, "r");

    if (fp == nullptr) {
        return nullptr;
    }

    m_Output.clear();

    /* Until fgets() answers null, which is the end of the file and an error alike : feof() stays
       false when a read fails for another reason, and the loop had nothing left to end it */
    while (fgets(buffer, sizeof(buffer), fp) != nullptr) {
        m_Output.append(buffer);
    }

    pclose(fp);

    return m_Output.c_str();
}
// }}}


} // namespace Interface
} // namespace Nidium
