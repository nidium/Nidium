/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The functions of the ICU of Windows, loaded when skunicode needs them : icu.dll is part of the
    system (from Windows 10 1903), and its functions have no version in their names.
*/
#include "include/core/SkTypes.h"
#include "modules/skunicode/src/SkUnicode_icupriv.h"

#include <windows.h>

std::unique_ptr<SkICULib> SkLoadICULib()
{
    /* Only from the system : never a file of the same name next to the application */
    HMODULE handle = LoadLibraryExW(L"icu.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);

    if (!handle) {
        SkDebugf("skunicode : no icu.dll in the system\n");
        return nullptr;
    }

    bool required = true;
    auto resolve  = [&](const char *name, bool mandatory) -> void * {
        void *address = reinterpret_cast<void *>(GetProcAddress(handle, name));

        if (!address && mandatory) {
            SkDebugf("skunicode : icu.dll has no %s\n", name);
            required = false;
        }

        return address;
    };

    SkICULib lib{};

#define SKICU_FUNC(fname) *(void **)(&lib.f_##fname) = resolve(#fname, true);
    SKICU_EMIT_FUNCS
#undef SKICU_FUNC

    *(void **)(&lib.f_ubrk_clone_) = resolve("ubrk_clone", false);
    *(void **)(&lib.f_ubrk_safeClone_) = resolve("ubrk_safeClone", false);
    *(void **)(&lib.f_ubrk_getLocaleByType) = resolve("ubrk_getLocaleByType", false);

    if (!required || (!lib.f_ubrk_clone_ && !lib.f_ubrk_safeClone_)) {
        FreeLibrary(handle);
        return nullptr;
    }

    return std::make_unique<SkICULib>(lib);
}
