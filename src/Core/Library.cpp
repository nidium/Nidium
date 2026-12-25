/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/Library.h"

#include "Core/Port.h"

#ifdef _WIN32
#include <system_error>
#else
#include <dlfcn.h>
#endif

namespace Nidium {
namespace Core {
namespace Library {

#ifdef _WIN32

void *Open(const char *path, std::string *error)
{
    HMODULE module = nullptr;

    if (!path) {
        GetModuleHandleExW(0, nullptr, &module);
    } else if (strpbrk(path, "/\\")) {
        /* The ones it needs are looked for next to it too. That takes backslashes */
        std::string native(path);

        for (char &c : native) {
            c = c == '/' ? '\\' : c;
        }

        module = LoadLibraryExA(native.c_str(), nullptr,
                                LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    } else {
        /* Next to the executable, or of the system : never from the current directory */
        module = LoadLibraryExA(path, nullptr, LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    }

    if (!module && error) {
        *error = std::system_category().message(static_cast<int>(GetLastError()));
    }

    return module;
}

void *Symbol(void *library, const char *name)
{
    return reinterpret_cast<void *>(GetProcAddress(static_cast<HMODULE>(library), name));
}

void Close(void *library)
{
    FreeLibrary(static_cast<HMODULE>(library));
}

#else

void *Open(const char *path, std::string *error)
{
    void *library = dlopen(path, RTLD_LAZY | RTLD_LOCAL);

    if (!library && error) {
        const char *reason = dlerror();

        *error = reason ? reason : "";
    }

    return library;
}

void *Symbol(void *library, const char *name)
{
    return dlsym(library, name);
}

void Close(void *library)
{
    dlclose(library);
}

#endif

} // namespace Library
} // namespace Core
} // namespace Nidium
