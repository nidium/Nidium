/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "JSVM.h"
#include "IO/Stream.h"
#include "Binding/JSModuleLoader.h"
#include "JSStream.h"
#include "NidiumJS.h"

#include "Binding/JSApi.h"

namespace Nidium {
namespace Binding {

// {{{ JSVM
bool JSVM::JSStatic_run(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedValue rval(cx);
    Options options(cx);
    std::string data;

    if (!JSVM::GetRunData(cx, args[0], &data)) {
        return false;
    }

    if (args.length() > 1 && !JSVM::ParseOptions(cx, args[1], &options)) {
        return false;
    }

    JSAutoByteString filename;
    if (options.filename && !filename.encodeUtf8(cx, options.filename)) {
        return false;
    }

    JS::RootedObject gbl(cx, JS::CurrentGlobalOrNull(cx));
    if (options.sandbox) {
        gbl = JSVMSandbox::CreateGlobal(cx, options.sandbox, options.debugger);
        if (!gbl) {
            return false;
        }
    }

    {
        JSAutoRealm ar(cx, gbl);
        JSAutoEntry entry(cx);

        // Variables are first resolved in the scope, then in the sandbox
        JS::EnvironmentChain envChain(cx, JS::SupportUnscopables::No);
        JS::RootedObject *scopes[] = { &options.scope, &options.sandbox };

        for (JS::RootedObject *scope : scopes) {
            if (*scope
                && (!JS_WrapObject(cx, scope) || !envChain.append(*scope))) {
                return false;
            }
        }

        JS::CompileOptions compileOptions(cx);
        compileOptions.setIsRunOnce(true)
            .setNonSyntacticScope(!envChain.empty())
            .setFileAndLine(filename.ptr() ? filename.ptr() : "VM.run()",
                            options.lineOffset);

        JS::SourceText<mozilla::Utf8Unit> source;
        if (!source.init(cx, data.c_str(), data.length(),
                         JS::SourceOwnership::Borrowed)) {
            return false;
        }

        JS::RootedScript script(cx, JS::Compile(cx, compileOptions, source));
        if (!script
            || !(envChain.empty()
                     ? JS_ExecuteScript(cx, script, &rval)
                     : JS_ExecuteScript(cx, envChain, script, &rval))) {
            return false;
        }
    }

    if (!JS_WrapValue(cx, &rval)) {
        return false;
    }

    args.rval().set(rval);

    return true;
}

bool JSVM::ParseOptions(JSContext *cx,
                        JS::HandleValue optionsValue,
                        Options *out)
{
    if (!optionsValue.isObject()) {
        JS_ReportErrorUTF8(cx, "run() second argument must be an object");
        return false;
    }

    JS::RootedObject options(cx, optionsValue.toObjectOrNull());

    NIDIUM_JS_INIT_OPT();

    NIDIUM_JS_GET_OPT_TYPE(options, "scope", Object)
    {
        out->scope = __curopt.toObjectOrNull();

        if (JS_IsGlobalObject(out->scope)) {
            JS_ReportErrorUTF8(cx, "scope options can't be a global object");
            return false;
        }
    }

    NIDIUM_JS_GET_OPT_TYPE(options, "filename", String)
    {
        out->filename = __curopt.toString();
    }

    NIDIUM_JS_GET_OPT_TYPE(options, "debugger", Boolean)
    {
        out->debugger = __curopt.toBoolean();
    }

    NIDIUM_JS_GET_OPT_TYPE(options, "sandbox", Object)
    {
        out->sandbox = __curopt.toObjectOrNull();
    }

    NIDIUM_JS_GET_OPT_TYPE(options, "lineOffset", Int32)
    {
        out->lineOffset = __curopt.toInt32();
    }

    if (out->debugger && !out->sandbox) {
        JS_ReportErrorUTF8(cx, "debugger can only be enabled within a sandbox");
        return false;
    }

    return true;
}

bool JSVM::GetRunData(JSContext *cx, JS::HandleValue arg, std::string *data)
{
    if (arg.isString()) {
        JS::RootedString str(cx, arg.toString());
        JSAutoByteString code;

        if (!code.encodeUtf8(cx, str)) {
            return false;
        }

        data->assign(code.ptr(), code.length());

        return true;
    }

    if (!arg.isObject()) {
        JS_ReportErrorUTF8(cx, "First argument must be a String or Stream instance");
        return false;
    }

    JS::RootedObject obj(cx, arg.toObjectOrNull());
    if (!JSStream::InstanceOf(obj)) {
        JS_ReportErrorUTF8(cx, "First argument is not a Stream instance");
        return false;
    }

    JSStream *jsStream = JSStream::GetInstance(obj);
    IO::Stream *stream = jsStream ? jsStream->getStream() : nullptr;
    if (!stream) {
        JS_ReportErrorUTF8(cx, "run() invalid Stream object");
        return false;
    }

    size_t length;
    char *chars;
    if (!stream->getContentSync(&chars, &length)) {
        JS_ReportErrorUTF8(cx, "Failed to get Stream content");
        return false;
    }

    data->assign(chars, length);
    free(chars);

    return true;
}

JSFunctionSpec *JSVM::ListStaticMethods()
{
    static JSFunctionSpec funcs[]
        = { CLASSMAPPER_FN_STATIC(JSVM, run, 1), JS_FS_END };

    return funcs;
}

void JSVM::RegisterObject(JSContext *cx)
{
    JSModuleLoader::RegisterNative("VM", JSVM::RegisterModule);
}

JSObject *JSVM::RegisterModule(JSContext *cx)
{
    JS::RootedObject vm(cx, JSVM::ExposeObject(cx, "VM"));

    return vm;
}
// }}}

// {{{ JSVMSandbox
const JSClass *JSVMSandbox::GetJSClass()
{
    static const JSClassOps ops = {
        JSVMSandbox::AddProperty, // addProperty
        nullptr,                  // delProperty
        nullptr,                  // enumerate
        nullptr,                  // newEnumerate
        nullptr,                  // resolve
        nullptr,                  // mayResolve
        nullptr,                  // finalize
        nullptr,                  // call
        nullptr,                  // construct
        JS_GlobalObjectTraceHook  // trace
    };
    static const JSClass sandboxClass
        = { "SandboxGlobal", JSCLASS_GLOBAL_FLAGS, &ops };

    return &sandboxClass;
}

JSObject *JSVMSandbox::CreateGlobal(JSContext *cx,
                                    JS::HandleObject userObject,
                                    bool debugger)
{
    JS::RealmOptions options;
    options.creationOptions().setNewCompartmentAndZone();

    JS::RootedObject gbl(
        cx, JS_NewGlobalObject(cx, JSVMSandbox::GetJSClass(), nullptr,
                               JS::DontFireOnNewGlobalHook, options));
    if (!gbl) {
        return nullptr;
    }

    JSAutoRealm ar(cx, gbl);

    if (!JS::InitRealmStandardClasses(cx)
        || (debugger && !JS_DefineDebuggerObject(cx, gbl))) {
        return nullptr;
    }
#ifdef JS_HAS_CTYPES
    /* An engine without it (iOS, where nothing loads a library) has no ctypes */
    if (!JS::InitCTypesClass(cx, gbl)) {
        return nullptr;
    }
#endif

    // From now on, the new properties are also set on the object of the user
    JS::RootedObject wrapped(cx, userObject);
    if (!JS_WrapObject(cx, &wrapped)) {
        return nullptr;
    }
    JSUtils::SetSlot(gbl, kUserObjectSlot, JS::ObjectValue(*wrapped));

    JS_FireOnNewGlobalObject(cx, gbl);

    return gbl;
}

bool JSVMSandbox::AddProperty(JSContext *cx,
                              JS::HandleObject global,
                              JS::HandleId id,
                              JS::HandleValue val)
{
    JS::RootedValue userObject(cx, JSUtils::GetSlot(global, kUserObjectSlot));

    // Standard classes are still being created
    if (!userObject.isObject()) {
        return true;
    }

    JS::RootedObject obj(cx, &userObject.toObject());

    return JS_SetPropertyById(cx, obj, id, val);
}
// }}}

} // namespace Binding
} // namespace Nidium
