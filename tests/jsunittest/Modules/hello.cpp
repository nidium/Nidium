/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    A native module, built both ways : a shared library that is linked with the executable
    when it's imported, so with what the executable exports (cmake/exports) ; or linked into
    the application (NIDIUM_MODULES=tests/jsunittest/Modules, the CMakeLists.txt here). It uses
    what such a module does : a class of ClassMapper, the API of SpiderMonkey, a class of nidium.
*/

#include "Binding/NativeModule.h"
#include "Binding/JSUtils.h"
#include "Core/Path.h"

using namespace Nidium::Binding;

class JSHello : public ClassMapper<JSHello>
{
public:
    static JSHello *
    Constructor(JSContext *cx, JS::CallArgs &args, JS::HandleObject obj)
    {
        JS::RootedString name(cx, JS::ToString(cx, args[0]));
        if (!name) {
            return nullptr;
        }

        return new JSHello();
    }

    static JSFunctionSpec *ListMethods()
    {
        static JSFunctionSpec funcs[] = {
            CLASSMAPPER_FN(JSHello, foobar, 1),
            CLASSMAPPER_FN(JSHello, cwd, 0),
            JS_FS_END
        };

        return funcs;
    }

protected:
    NIDIUM_DECL_JSCALL(foobar);
    NIDIUM_DECL_JSCALL(cwd);
};

bool JSHello::JS_foobar(JSContext *cx, JS::CallArgs &args)
{
    int32_t value;

    if (!JS::ToInt32(cx, args[0], &value)) {
        return false;
    }

    return true;
}

bool JSHello::JS_cwd(JSContext *cx, JS::CallArgs &args)
{
    const char *cwd = Nidium::Core::Path::GetCwd();

    JS::RootedString str(cx, JSUtils::NewString(cx, cwd ? cwd : ""));
    if (!str) {
        return false;
    }
    args.rval().setString(str);

    return true;
}

static bool RegisterHello(JSContext *cx, JS::HandleObject exports)
{
    return JSHello::ExposeClass<1>(cx, "hello", 0,
                                   JSHello::kEmpty_ExposeFlag, exports)
           != nullptr;
}

/* Imported by its path when it's a shared library, by its name ("hello") when it's linked into the application */
NIDIUM_JS_MODULE("hello", RegisterHello)
