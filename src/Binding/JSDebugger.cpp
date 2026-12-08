/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <stdio.h>
#include <stdbool.h>
#include <string.h>

#include <string>

#include "Binding/JSApi.h"

#include "Binding/JSDebugger.h"
#include "Binding/JSConsole.h"
#include "Binding/NidiumJS.h"

namespace Nidium {
namespace Binding {


JSDebuggerCompartment *JSDebuggerCompartment::Constructor(JSContext *cx,
                                                          JS::CallArgs &args,
                                                          JS::HandleObject obj)
{
    JSDebuggerCompartment *debuggerCpt = new JSDebuggerCompartment(cx);

    if (JS_IsExceptionPending(cx)) {
        delete debuggerCpt;
        return nullptr;
    }

    return debuggerCpt;
}

JSDebuggerCompartment::~JSDebuggerCompartment()
{
    NidiumLocalContext::UnrootObject(m_Debugger);
    NidiumLocalContext::UnrootObject(m_Global);
}

JSDebuggerCompartment::JSDebuggerCompartment(JSContext *cx)
{
    JS::RootedObject mainGbl(cx, JS::CurrentGlobalOrNull(cx));
    if (!mainGbl) {
        JS_ReportErrorUTF8(cx, "Can't get current global");
        return;
    }

    // New global object & compartment for the Debugger
    JS::RootedObject gbl(cx, NidiumJS::CreateJSGlobal(cx));
    if (!gbl) {
        JS_ReportErrorUTF8(cx, "Can't create global for Debugger compartment");
        return;
    }

    m_Global = gbl;
    NidiumLocalContext::RootObjectUntilShutdown(m_Global);

    {
        JSAutoRealm ar(cx, gbl);

        // Expose the Debugger object & console inside the compartment
        JS_DefineDebuggerObject(cx, gbl);
        JSConsole::RegisterObject(cx);
    }

    JS::RootedValue rval(cx);
    JS::RootedValueArray<1> params(cx);
    params[0].setObjectOrNull(mainGbl);

    this->run(cx, "return (new Debugger(arguments[0]));", params, &rval);

    if (JS_IsExceptionPending(cx)) {
        return;
    }

    if (!rval.isObject()) {
        JS_ReportErrorUTF8(
            cx,
            "Failed to initialize the Debugger : Debugger is not an object");
        return;
    }

    // This is a wrapper, the Debugger lives in its own compartment
    m_Debugger = rval.toObjectOrNull();

    NidiumLocalContext::RootObjectUntilShutdown(m_Debugger);
}

bool JSDebuggerCompartment::JS_run(JSContext *cx, JS::CallArgs &args)
{
    unsigned int argc = args.length();

    if (!args[0].isObject()
        || !JS::IsCallable(args[0].toObjectOrNull())) {
        JS_ReportErrorUTF8(cx, "First argument must be a function.");
        return false;
    }

    JS::RootedFunction fun(cx, JS_ValueToFunction(cx, args[0]));
    JS::RootedString funStr(cx, fun ? JS_DecompileFunction(cx, fun) : nullptr);
    JSAutoByteString source;

    if (!funStr || !source.encodeUtf8(cx, funStr)) {
        JS_ReportErrorUTF8(cx, "Invalid function");
        return false;
    }

    std::string scoped
        = "return (" + std::string(source.ptr())
          + ").apply(this, Array.prototype.slice.apply(arguments));";

    JS::RootedValueVector params(cx);
    if (!params.resize(argc)) {
        return false;
    }

    // The function is replaced by the debugger
    params[0].setObjectOrNull(m_Debugger);
    for (unsigned int i = 1; i < argc; i++) {
        params[i].set(args[i]);
    }

    return this->run(cx, scoped.c_str(), params, args.rval());
}

/*
    Execute |funStr| in the compartment of the debugger. |args| and |rval| belong to
    the current one.
*/
bool JSDebuggerCompartment::run(JSContext *cx,
                                const char *funStr,
                                const JS::HandleValueArray &args,
                                JS::MutableHandleValue rval)
{
    {
        JSAutoRealm ar(cx, m_Global);

        JS::RootedObject gbl(cx, m_Global);
        JS::RootedValueVector params(cx);
        JS::CompileOptions options(cx);

        options.setFileAndLine("Debugger.run", 1);

        for (size_t i = 0; i < args.length(); i++) {
            JS::RootedValue arg(cx, args[i]);

            if (!JS_WrapValue(cx, &arg) || !params.append(arg)) {
                return false;
            }
        }

        JS::RootedFunction fn(
            cx, JSUtils::CompileFunction(cx, options, funStr, strlen(funStr)));

        if (!fn || !JSUtils::CallFunction(cx, gbl, fn, params, rval)) {
            return false;
        }
    }

    return JS_WrapValue(cx, rval);
}

JSFunctionSpec *JSDebuggerCompartment::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSDebuggerCompartment, run, 1),
        JS_FS_END
    };

    return funcs;
}


} // namespace Binding
} // namespace Nidium
