/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The functions of the ICU of the system, loaded when skunicode needs them
    (Linux). SpiderMonkey has an ICU of its own, without the break iterators
    (it segments text with ICU4X) : the boundaries of lines, words and graphemes
    and the bidi of the paragraphs are the ones of the system's.

    What SkUnicode_icu_runtime.cpp of Skia does, but it only opens libicuuc.so,
    the link of the development package : the library of a version is tried too.
    The symbols of ICU have the number of its version as a suffix.
*/
#include "include/core/SkString.h"
#include "include/core/SkTypes.h"
#include "modules/skunicode/src/SkUnicode_icupriv.h"

#include <dlfcn.h>

namespace {

constexpr int kMinVersion = 50, kMaxVersion = 120;

void *OpenICU()
{
    if (void *handle = dlopen("libicuuc.so", RTLD_LAZY)) {
        return handle;
    }

    for (int version = kMaxVersion; version >= kMinVersion; version--) {
        if (void *handle = dlopen(SkStringPrintf("libicuuc.so.%d", version).c_str(), RTLD_LAZY)) {
            return handle;
        }
    }

    return nullptr;
}

} // namespace

std::unique_ptr<SkICULib> SkLoadICULib()
{
    void *handle = OpenICU();

    if (!handle) {
        SkDebugf("skunicode : no libicuuc in the system\n");
        return nullptr;
    }

    int version = -1;
    bool required = true;

    /* The first symbol found gives the version, the others have the same */
    auto resolve = [&](const char *name, bool mandatory) -> void * {
        const int from = version > 0 ? version : kMinVersion;
        const int to = version > 0 ? version : kMaxVersion;

        for (int candidate = from; candidate <= to; candidate++) {
            if (void *address = dlsym(handle, SkStringPrintf("%s_%d", name, candidate).c_str())) {
                version = candidate;
                return address;
            }
        }

        if (mandatory) {
            required = false;
        }

        return nullptr;
    };

    SkICULib lib{};

#define SKICU_FUNC(fname) *(void **)(&lib.f_##fname) = resolve(#fname, true);
    SKICU_EMIT_FUNCS
#undef SKICU_FUNC

    *(void **)(&lib.f_ubrk_clone_) = resolve("ubrk_clone", false);
    *(void **)(&lib.f_ubrk_safeClone_) = resolve("ubrk_safeClone", false);
    *(void **)(&lib.f_ubrk_getLocaleByType) = resolve("ubrk_getLocaleByType", false);

    if (!required || (!lib.f_ubrk_clone_ && !lib.f_ubrk_safeClone_)) {
        SkDebugf("skunicode : the libicuuc of the system misses functions\n");
        dlclose(handle);
        return nullptr;
    }

    return std::make_unique<SkICULib>(lib);
}
