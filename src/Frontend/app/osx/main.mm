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
#include <sys/stat.h>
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

/*
    The command that runs what the arguments name, null when they are for the
    application (an NML, a URL, options). A directory is run by the CLI, which finds its
    NML, and a name that is nothing is one of its errors : Cocoa would take it for a file
    to open, and wait
*/
static const char *CommandFor(int argc, char *argv[])
{
    if (argc < 2) {
        return nullptr;
    }

    const char *arg = argv[1];

    if (IsCommand(arg)) {
        return "";
    }

    struct stat info;

    if (arg[0] == '-' || strstr(arg, "://")) {
        return nullptr;
    }

    if (stat(arg, &info) == 0) {
        return S_ISDIR(info.st_mode) ? "run" : nullptr;
    }

    size_t len = strlen(arg);
    bool file  = strchr(arg, '/') || (len > 4 && strcmp(arg + len - 4, ".nml") == 0);

    return file ? "run" : "";
}

/*
    Replaces the process with the CLI (its exit code is the one of the command), only
    returns when it can't. |command| is put before the arguments, unless it's empty
*/
static int RunCLI(const char *command, int argc, char *argv[], const char *executable)
{
    char resolved[PATH_MAX];

    strlcpy(resolved, executable, sizeof(resolved));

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

    char **args = static_cast<char **>(calloc(argc + 4, sizeof(char *)));
    int count   = 0;

    /* -f : without the ~/.zshenv of the user, which could change what the script calls */
    args[count++] = const_cast<char *>("/bin/zsh");
    args[count++] = const_cast<char *>("-f");
    args[count++] = script;

    if (command[0]) {
        args[count++] = const_cast<char *>(command);
    }

    for (int i = 1; i < argc; i++) {
        args[count++] = argv[i];
    }

    execv("/bin/zsh", args);
    perror("nidium: /bin/zsh");

    return 1;
}

int main(int argc, char *argv[])
{
    char executable[PATH_MAX];
    char resolved[PATH_MAX];
    uint32_t size = sizeof(executable);
    struct stat info;

    if (_NSGetExecutablePath(executable, &size) != 0 || !realpath(executable, resolved)) {
        fprintf(stderr, "nidium: can't find where this executable is\n");
        return 1;
    }

    /*
        Started through a link (nidium install-cli) : Cocoa looks for the bundle around the
        link, finds no interface there, and waits for ever. Started again from its bundle
    */
    if (lstat(executable, &info) == 0 && S_ISLNK(info.st_mode)) {
        execv(resolved, argv);
        perror("nidium");
        return 1;
    }

    @autoreleasepool {
        /*
            A built application (NidiumApplication in its Info.plist) is never a CLI : its
            arguments are its own
        */
        bool built = [[NSBundle mainBundle] objectForInfoDictionaryKey:@"NidiumApplication"] != nil;

        if (!built) {
            if (const char *command = CommandFor(argc, argv)) {
                return RunCLI(command, argc, argv, resolved);
            }
        }

        /*
            The first argument is the application (AppDelegate reads it), the others are
            its arguments : Cocoa would open each one that doesn't start with "-"
        */
        if (built || (argc > 1 && argv[1][0] != '-')) {
            [[NSUserDefaults standardUserDefaults] registerDefaults:@{ @"NSTreatUnknownArgumentsAsOpen" : @"NO" }];
        }
    }

    /* What the application logs is read as it comes, also from a file or a pipe (nidium run > log.txt) */
    setvbuf(stdout, NULL, _IOLBF, 0);

    return NSApplicationMain(argc, const_cast<const char **>(argv));
}
