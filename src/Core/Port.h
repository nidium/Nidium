/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_port_h__
#define core_port_h__

/*
    The names of POSIX that are used everywhere, and that Windows gives otherwise or not at all.
    Files are in Core/FileSystem.h, threads in Core/Thread.h, shared libraries in Core/Library.h.
*/

#include <string.h>

#ifndef _WIN32

#include <strings.h>
#include <sys/param.h>
#include <sys/types.h>
#include <unistd.h>

#else

/* Winsock before windows.h, strcasecmp(), vasprintf(), ssize_t : what libapenetwork needs too */
#include <port/windows.h>

#include <process.h>
#include <stdlib.h>
#include <time.h>

/* Macros of windows.h with the names of ours */
#undef CreateWindow
#undef GetClassName
#undef GetCurrentTime
#undef GetObject
#undef DrawText
#undef LoadImage
#undef SendMessage
#undef PostMessage
#undef ERROR
#undef ERROR_TIMEOUT
#undef MOUSE_EVENT
/* (constants of WebGL) */
#undef NO_ERROR
#undef WAIT_FAILED
#undef DIFFERENCE
/* (16 bits pointers. FAR is still in the headers of Windows that come after) */
#undef near
#undef far
#undef NEAR
#undef FAR
#define NEAR
#define FAR

#ifndef MAXPATHLEN
#define MAXPATHLEN 4096
#endif

#define timegm _mkgmtime

inline char *strndup(const char *str, size_t max)
{
    size_t len = strnlen(str, max);
    char *copy = static_cast<char *>(malloc(len + 1));

    if (copy) {
        memcpy(copy, str, len);
        copy[len] = '\0';
    }

    return copy;
}

inline const char *strcasestr(const char *str, const char *find)
{
    size_t len = strlen(find);

    for (; *str || len == 0; str++) {
        if (_strnicmp(str, find, len) == 0) {
            return str;
        }
    }

    return nullptr;
}

inline int asprintf(char **str, const char *format, ...)
{
    va_list args;

    va_start(args, format);
    int ret = vasprintf(str, format, args);
    va_end(args);

    return ret;
}

#endif

#endif
