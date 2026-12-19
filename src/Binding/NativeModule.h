/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_nativemodule_h__
#define binding_nativemodule_h__

/*
    A native module : C++ that gives classes and functions to JavaScript, as the modules of nidium
    do. Its source ends with

        static bool Register(v8::Isolate *cx, v8::Local<v8::Object> exports) { ...fills exports... }
        NIDIUM_JS_MODULE("name", Register)

    and is built one of two ways, without a change :

    - Linked into the application (CMake : nidium_module(), and NIDIUM_MODULES to list the
      directories of the modules ; the only way on iOS) : NIDIUM_LINKED_MODULE is defined, and
      the module registers |name| before main(). JavaScript imports it by that name
      (import name from "name"), or asks nativeModule("name") where it can't import (a Thread,
      the thread of the audio).
    - A shared library (a .dylib, a .so) : JavaScript imports it by its path.

    |Register| is called once in each context that imports the module, with the object it
    exports : what it puts there is the default export, and each property a named export.
    See docs/guide/native/native-modules.md.
*/

#include "Binding/ClassMapper.h"
#include "Binding/JSModuleLoader.h"

#define NIDIUM_JS_MODULE_CONCAT2(a, b) a##b
#define NIDIUM_JS_MODULE_CONCAT(a, b) NIDIUM_JS_MODULE_CONCAT2(a, b)

/* The name of NIDIUM_JS_MODULE() is the one nidium_module() was given (NIDIUM_MODULE_NAME) */
constexpr bool NidiumSameModuleName(const char *a, const char *b)
{
    return *a == *b && (*a == '\0' || NidiumSameModuleName(a + 1, b + 1));
}

#ifdef NIDIUM_LINKED_MODULE
#define NIDIUM_JS_MODULE(name, constructor)                                \
    static_assert(NidiumSameModuleName(name, NIDIUM_MODULE_NAME),          \
                  "NIDIUM_JS_MODULE() and nidium_module() don't give the " \
                  "module the same name");                                 \
    static const bool NIDIUM_JS_MODULE_CONCAT(nidium_module_registered_,   \
                                              __LINE__)                    \
        = Nidium::Binding::JSModuleLoader::RegisterLinked(name, constructor);
#else
#define NIDIUM_JS_MODULE(name, constructor) \
    NIDIUM_JS_REGISTER_MODULE(constructor)
#endif

#endif
