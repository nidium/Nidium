/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// Minimal shell, used to test SpiderMonkey without the rest of nidium.
#include <stdio.h>

#include <jsapi.h>
#include <js/Conversions.h>
#include <js/Initialization.h>

static const JSClass kGlobal_class
    = { "global",
        JSCLASS_GLOBAL_FLAGS,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        JS_GlobalObjectTraceHook };

static bool Print(JSContext *cx, unsigned argc, JS::Value *vp)
{
    JS::CallArgs args = JS::CallArgsFromVp(argc, vp);

    for (unsigned i = 0; i < args.length(); i++) {
        JS::RootedString str(cx, JS::ToString(cx, args[i]));
        if (!str) {
            return false;
        }
        JSAutoByteString bytes;
        printf("%s%s", i ? " " : "", bytes.encodeUtf8(cx, str));
    }
    printf("\n");
    args.rval().setUndefined();
    return true;
}

static bool Gc(JSContext *cx, unsigned argc, JS::Value *vp)
{
    JS_GC(JS_GetRuntime(cx));
    JS::CallArgsFromVp(argc, vp).rval().setUndefined();
    return true;
}

static void Report(JSContext *cx, const char *message, JSErrorReport *report)
{
    fprintf(stderr, "%s:%u: %s\n", report->filename ? report->filename : "?",
            report->lineno, message);
}

int main(int argc, char **argv)
{
    if (argc < 2 || !JS_Init()) {
        fprintf(stderr, "usage: jseval file.js\n");
        return 1;
    }

    JSRuntime *rt = JS_NewRuntime(128L * 1024 * 1024);
    JS_SetNativeStackQuota(rt, 4 * 1024 * 1024);
    JSContext *cx = JS_NewContext(rt, 8192);
    JS_SetErrorReporter(rt, Report);

    bool ok;
    {
        JSAutoRequest ar(cx);
        JS::CompartmentOptions options;
        options.setVersion(JSVERSION_LATEST);
        JS::RootedObject global(
            cx, JS_NewGlobalObject(cx, &kGlobal_class, nullptr,
                                   JS::FireOnNewGlobalHook, options));
        JSAutoCompartment ac(cx, global);
        JS::RootedValue rval(cx);

        JS_InitStandardClasses(cx, global);
        JS_InitCTypesClass(cx, global);
        JS_DefineFunction(cx, global, "print", Print, 0, 0);
        JS_DefineFunction(cx, global, "gc", Gc, 0, 0);

        JS::CompileOptions opts(cx);
        ok = JS::Evaluate(cx, opts, argv[1], &rval);
        if (!ok) {
            JS_ReportPendingException(cx);
        }
    }

    JS_DestroyContext(cx);
    JS_DestroyRuntime(rt);
    JS_ShutDown();

    return ok ? 0 : 1;
}
