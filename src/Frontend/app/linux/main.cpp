/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <libgen.h>
#include <time.h>
#include <locale.h>
#include <sys/types.h>
#include <linux/limits.h>

#ifdef NIDIUM_ENABLE_CRASHREPORTER
#include <client/linux/handler/exception_handler.h>
#endif

#include "X11UIInterface.h"
#include "System.h"

unsigned long _ape_seed;

namespace Nidium {
namespace Interface {
class SystemInterface;
class UIInterface;

SystemInterface *SystemInterface::_interface = new System();
UIInterface *__NidiumUI;
}
namespace App {

char _root[PATH_MAX]; // Using _root to store the location of nidium exec

#ifdef NIDIUM_ENABLE_CRASHREPORTER
static bool dumpCallback(const google_breakpad::MinidumpDescriptor &descriptor,
                         void *context,
                         bool succeeded)
{
    fprintf(stderr,
            "Nidium crash - Sending report - No personal information is "
            "transmited\n");
    char reporter[PATH_MAX];
    snprintf(reporter, PATH_MAX, "%s/nidium-crash-reporter",
             Nidium::App::_root);
    int ret = execl(reporter, "nidium-crash-reporter", descriptor.path(), NULL);
    printf("Crash reporter returned code %d\n", ret);
    return succeeded;
}
#endif

} // namespace App
} // namespace Nidium

int main(int argc, char **argv)
{
    /*
        The locale of the user, but not for numbers : the C library would
        then read and write them with the decimal separator of the language
        ("0,5"), where what nidium parses and prints is CSS and JS ("0.5").
        GTK is told not to set it again (System::initSystemUI()).
    */
    setlocale(LC_ALL, "");
    setlocale(LC_NUMERIC, "C");

    /* What the application logs is read as it comes, also from a file or a pipe */
    setvbuf(stdout, NULL, _IOLBF, 0);

    Nidium::Interface::UIX11Interface UI;

#ifdef NIDIUM_ENABLE_CRASHREPORTER
    google_breakpad::MinidumpDescriptor descriptor(UI.getCacheDirectory());
    google_breakpad::ExceptionHandler eh(descriptor, NULL, dumpCallback, NULL,
                                         true, -1);
#endif

    Nidium::Interface::__NidiumUI = &UI;
    _ape_seed = time(NULL) ^ (getpid() << 16);
    if (getcwd(Nidium::App::_root, PATH_MAX)) {
        int l                 = strlen(Nidium::App::_root);
        Nidium::App::_root[l] = '/';
        l += 1;
        strncpy(&Nidium::App::_root[l], argv[0], PATH_MAX - l);
        dirname(Nidium::App::_root);
    }

    const char *nml = NULL;

    nml = argc > 1 ? argv[1] : "embed://default.nml";

    UI.setArguments(argc, argv);

    if (!UI.runApplication(nml)) {
        return 0;
    }

    UI.runLoop();

    return 0;
}
