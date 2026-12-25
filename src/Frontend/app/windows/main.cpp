/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/Port.h"

#include <locale.h>
#include <process.h>
#include <stdio.h>
#include <time.h>

#include "Interface/windows/System.h"
#include "Interface/windows/WindowsUIInterface.h"

/* (the names of the variables of C++ are mangled here) */
extern "C" unsigned long _ape_seed;
unsigned long _ape_seed;

namespace Nidium {
namespace Interface {

SystemInterface *SystemInterface::_interface = new System();
UIInterface *__NidiumUI;

} // namespace Interface
} // namespace Nidium

/*
    An application with a window has no terminal, even when it's started from one : what it writes goes there
    anyway, unless it was sent somewhere else (a file, a pipe).
*/
static void UseTerminal()
{
    const bool out = GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) != FILE_TYPE_UNKNOWN;
    const bool err = GetFileType(GetStdHandle(STD_ERROR_HANDLE)) != FILE_TYPE_UNKNOWN;

    if ((out && err) || !AttachConsole(ATTACH_PARENT_PROCESS)) {
        return;
    }

    if (!out) {
        freopen("CONOUT$", "w", stdout);
    }

    if (!err) {
        freopen("CONOUT$", "w", stderr);
    }
}

int main(int argc, char **argv)
{
    UseTerminal();

    /* The locale of the user, but not for numbers : what nidium parses and prints is CSS and JS ("0.5") */
    setlocale(LC_ALL, ".UTF-8");
    setlocale(LC_NUMERIC, "C");

    /* Not on exit only : a process that is stopped loses what waits (Windows has no buffer by line) */
    setvbuf(stderr, nullptr, _IONBF, 0);

    Nidium::Interface::WindowsUIInterface UI;

    Nidium::Interface::__NidiumUI = &UI;
    _ape_seed                     = time(nullptr) ^ (_getpid() << 16);

    UI.setArguments(argc, argv);

    if (!UI.runApplication(argc > 1 ? argv[1] : "embed://default.nml")) {
        return 0;
    }

    UI.runLoop();

    return 0;
}
