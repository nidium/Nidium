/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSConsole.h"
#include "Core/Context.h"

#include <string.h>
#include <math.h>

namespace Nidium {
namespace Binding {

// {{{ Implementation

bool JSConsole::JS_hide(JSContext *cx, JS::CallArgs &args)
{

    NidiumJS::GetObject(cx)->getContext()->logHide();

    return true;
}

bool JSConsole::JS_show(JSContext *cx, JS::CallArgs &args)
{

    NidiumJS::GetObject(cx)->getContext()->logShow();

    return true;
}

bool JSConsole::JS_clear(JSContext *cx, JS::CallArgs &args)
{

    NidiumJS::GetObject(cx)->getContext()->logClear();

    return true;
}

bool JSConsole::JS_log(JSContext *cx, JS::CallArgs &args)
{
    // Also used by threads, and toString() could log something else
    std::string line;

    for (unsigned i = 0; i < args.length(); i++) {
        JS::RootedString str(cx, JS::ToString(cx, args[i]));
        if (!str) {
            return false;
        }

        JSAutoByteString bytes(cx, str);
        if (!bytes) {
            return false;
        }

        if (i) {
            line += " ";
        }

        line += bytes.ptr();
    }

    line += "\n";

    NidiumJS::GetObject()->getContext()->log(line.c_str());

    return true;
}

bool JSConsole::JS_write(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedString str(cx, JS::ToString(cx, args[0]));
    if (!str) {
        return false;
    }

    JSAutoByteString cstr(cx, str);
    if (!cstr) {
        return false;
    }

    NidiumJS::GetObject(cx)->getContext()->log(cstr.ptr());

    args.rval().setUndefined();
    return true;
}
// }}}

JSFunctionSpec *JSConsole::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSConsole, log, 0),
        CLASSMAPPER_FN(JSConsole, write, 1),
        CLASSMAPPER_FN(JSConsole, hide, 0),
        CLASSMAPPER_FN(JSConsole, clear, 0),
        CLASSMAPPER_FN(JSConsole, show, 0),
        CLASSMAPPER_FN_ALIAS(JSConsole, info, 0, log),
        CLASSMAPPER_FN_ALIAS(JSConsole, error, 0, log),
        CLASSMAPPER_FN_ALIAS(JSConsole, warn, 0, log),
        JS_FS_END
    };

    return funcs;
}

void JSConsole::RegisterObject(JSContext *cx)
{
    JSConsole::ExposeClass(cx, "Console");
    JSConsole::CreateUniqueInstance(cx, new JSConsole(), "console");
}

} // namespace Binding
} // namespace Nidium
