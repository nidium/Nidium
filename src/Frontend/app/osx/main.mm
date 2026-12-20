/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#import <Cocoa/Cocoa.h>

#include <mach-o/dyld.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/*
    The commands of the command line tool (nidium help) : given one, the executable
    runs the CLI of the bundle (Contents/Resources/cli/nidium.zsh) instead of an
    application. Anything else is what it always was : an NML to open.
*/
static const char *kCommands[] = { "help", "-h", "--help", "version", "--version", "init", "run",
                                   "build", "sign", "dmg", "notarize", "verify", "publish",
                                   "doctor", "install-cli", "notary-setup", nullptr };

static bool IsCommand(const char *arg)
{
    for (int i = 0; kCommands[i]; i++) {
        if (strcmp(arg, kCommands[i]) == 0) {
            return true;
        }
    }

    return false;
}

/* Never returns : the CLI replaces the process (its exit code is the one of the command) */
static int RunCLI(int argc, char *argv[])
{
    char executable[PATH_MAX];
    char resolved[PATH_MAX];
    uint32_t size = sizeof(executable);

    if (_NSGetExecutablePath(executable, &size) != 0 || !realpath(executable, resolved)) {
        fprintf(stderr, "nidium: can't find where this executable is\n");
        return 1;
    }

    /* What the CLI runs applications with, and copies to build one */
    setenv("NIDIUM_EXECUTABLE", resolved, 1);

    /* .../Contents/MacOS/nidium -> .../Contents/Resources/cli/nidium.zsh */
    char *slash = strrchr(resolved, '/');

    if (!slash) {
        return 1;
    }

    *slash = '\0';

    char script[PATH_MAX];

    snprintf(script, sizeof(script), "%s/../Resources/cli/nidium.zsh", resolved);

    if (access(script, R_OK) != 0) {
        fprintf(stderr, "nidium: the command line tool isn't in this bundle (%s)\n", script);
        return 1;
    }

    char **args = static_cast<char **>(calloc(argc + 2, sizeof(char *)));

    args[0] = const_cast<char *>("/bin/zsh");
    args[1] = script;

    for (int i = 1; i < argc; i++) {
        args[i + 1] = argv[i];
    }

    execv("/bin/zsh", args);
    perror("nidium: /bin/zsh");

    return 1;
}

int main(int argc, char *argv[])
{
    /*
        A built application (NidiumApplication in its Info.plist) is never a CLI : its
        arguments are its own
    */
    if (argc > 1 && IsCommand(argv[1])
        && ![[NSBundle mainBundle] objectForInfoDictionaryKey:@"NidiumApplication"]) {
        return RunCLI(argc, argv);
    }

    /* What the application logs is read as it comes, also from a file or a pipe (nidium run > log.txt) */
    setvbuf(stdout, NULL, _IOLBF, 0);

    return NSApplicationMain(argc, const_cast<const char **>(argv));
}
