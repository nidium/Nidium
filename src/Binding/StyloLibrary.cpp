/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

#include "Binding/StyloLibrary.h"

#ifdef NIDIUM_STYLO
/* The host is a part of the executable */
extern "C" {
#define NIDIUM_STYLO_DECLARE(member, symbol, result, parameters) result symbol parameters;
NIDIUM_STYLO_FUNCTIONS(NIDIUM_STYLO_DECLARE)
#undef NIDIUM_STYLO_DECLARE
}
#endif

namespace Nidium {
namespace Binding {

/* Made once : the host this was built with (NIDIUM_STYLO), or the library NIDIUM_STYLO_LIB names instead */
const StyloLibrary *LoadStyloLibrary()
{
    static StyloLibrary library;
    static bool tried = false, loaded = false;

    if (tried) {
        return loaded ? &library : nullptr;
    }

    tried = true;

    const char *path = getenv("NIDIUM_STYLO_LIB");

    if (!path) {
#ifdef NIDIUM_STYLO
        /* The host this was built with */
#define NIDIUM_STYLO_LINKED(member, symbol, result, parameters) library.member = symbol;
        NIDIUM_STYLO_FUNCTIONS(NIDIUM_STYLO_LINKED)
#undef NIDIUM_STYLO_LINKED
        loaded = true;

        return &library;
#else
        return nullptr;
#endif
    }

    void *handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);

    if (!handle) {
        return nullptr;
    }

    struct
    {
        const char *name;
        void *where;
    } symbols[] = {
#define NIDIUM_STYLO_SYMBOL(member, symbol, result, parameters) { #symbol, &library.member },
        NIDIUM_STYLO_FUNCTIONS(NIDIUM_STYLO_SYMBOL)
#undef NIDIUM_STYLO_SYMBOL
    };

    for (const auto &symbol : symbols) {
        void *found = dlsym(handle, symbol.name);

        if (!found) {
            return nullptr;
        }

        *static_cast<void **>(symbol.where) = found;
    }

    loaded = true;

    return &library;
}

} // namespace Binding
} // namespace Nidium
