/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
  Subset of NSPR's prlink.h & prerror.h on top of dlopen(). js-ctypes is the only
  part of SpiderMonkey needing it when NSPR is not used (JS_POSIX_NSPR).
*/
#ifndef nidium_prlink_h__
#define nidium_prlink_h__

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#define PR_LD_LAZY 0x1
#define PR_LD_NOW 0x2

struct PRLibrary;
typedef void (*PRFuncPtr)(void);

enum PRLibSpecType
{
    PR_LibSpec_Pathname
};

struct PRLibSpec
{
    PRLibSpecType type;
    union {
        const char *pathname;
    } value;
};

static inline const char *PR_DLError_()
{
    static thread_local char buf[512];
    const char *err = dlerror();

    if (err) {
        // Not strlcpy() : glibc only has it since 2.38
        snprintf(buf, sizeof(buf), "%s", err);
    }

    return buf;
}

static inline PRLibrary *PR_LoadLibraryWithFlags(PRLibSpec spec, int flags)
{
    return reinterpret_cast<PRLibrary *>(
        dlopen(spec.value.pathname,
               ((flags & PR_LD_NOW) ? RTLD_NOW : RTLD_LAZY) | RTLD_LOCAL));
}

static inline void PR_UnloadLibrary(PRLibrary *lib)
{
    dlclose(reinterpret_cast<void *>(lib));
}

static inline void *PR_FindSymbol(PRLibrary *lib, const char *name)
{
    return dlsym(reinterpret_cast<void *>(lib), name);
}

static inline PRFuncPtr PR_FindFunctionSymbol(PRLibrary *lib, const char *name)
{
    return reinterpret_cast<PRFuncPtr>(PR_FindSymbol(lib, name));
}

static inline int PR_GetErrorTextLength()
{
    return static_cast<int>(strlen(PR_DLError_()));
}

static inline int PR_GetErrorText(char *text)
{
    const char *err = PR_DLError_();

    strcpy(text, err);

    return static_cast<int>(strlen(err));
}

#endif
