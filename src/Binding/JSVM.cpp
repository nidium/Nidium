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
bool JSVM::JSStatic_run(v8::Isolate *cx, JSCallArgs &args)
{
    Options options;
    std::string data;

    if (!JSVM::GetRunData(cx, args[0], &data)) {
        return false;
    }

    if (args.length() > 1 && !JSVM::ParseOptions(cx, args[1], &options)) {
        return false;
    }

    v8::Local<v8::Context> context = cx->GetCurrentContext();

    if (!options.sandbox.IsEmpty()) {
        context = JSVMSandbox::CreateContext(cx, options.sandbox);
        if (context.IsEmpty()) {
            return false;
        }
    }

    v8::Context::Scope cs(context);
    v8::Local<v8::Value> filename = options.filename;
    v8::Local<v8::Value> rval;

    if (filename.IsEmpty()) {
        filename = JSUtils::NewString(cx, "VM.run()");
    }

    if (options.scope.IsEmpty()) {
        v8::ScriptOrigin origin(filename, options.lineOffset - 1);
        v8::Local<v8::String> source
            = JSUtils::NewString(cx, data.c_str(), data.length());
        v8::Local<v8::Script> script;

        if (source.IsEmpty()
            || !v8::Script::Compile(context, source, &origin).ToLocal(&script)
            || !script->Run(context).ToLocal(&rval)) {
            return false;
        }
    } else {
        /*
            Names are first resolved in the scope : the code is evaluated by a
            function that has the object in its chain of scopes, as "with"
            does. What it declares with "var" is the function's.
        */
        std::string code;
        JSAutoByteString cfilename(cx, filename.As<v8::String>());

        if (options.lineOffset > 1 && options.lineOffset < 100000) {
            code.append(options.lineOffset - 1, '\n');
        }

        code += data;

        if (cfilename.ptr() && !strpbrk(cfilename.ptr(), "\r\n")) {
            code += "\n//# sourceURL=";
            code += cfilename.ptr();
        }

        v8::ScriptCompiler::Source source(
            JSUtils::NewString(cx, "return eval(arguments[0]);"));
        v8::Local<v8::Object> scopes[] = { options.scope };
        v8::Local<v8::Function> fn;
        v8::Local<v8::Value> argv[]
            = { JSUtils::NewString(cx, code.c_str(), code.length()) };

        if (argv[0].IsEmpty()
            || !v8::ScriptCompiler::CompileFunction(context, &source, 0,
                                                    nullptr, 1, scopes)
                    .ToLocal(&fn)
            || !fn->Call(context, context->Global(), 1, argv).ToLocal(&rval)) {
            return false;
        }
    }

    args.rval().set(rval);

    return true;
}

bool JSVM::ParseOptions(v8::Isolate *cx,
                        v8::Local<v8::Value> optionsValue,
                        Options *out)
{
    if (!optionsValue->IsObject()) {
        JSUtils::ReportError(cx, "run() second argument must be an object");
        return false;
    }

    v8::Local<v8::Object> options = JSUtils::ToObjectOrNull(optionsValue);

    NIDIUM_JS_INIT_OPT();

    NIDIUM_JS_GET_OPT_TYPE(options, "scope", Object)
    {
        out->scope = JSUtils::ToObjectOrNull(__curopt);

        if (out->scope->StrictEquals(cx->GetCurrentContext()->Global())) {
            JSUtils::ReportError(cx, "scope options can't be a global object");
            return false;
        }
    }

    NIDIUM_JS_GET_OPT_TYPE(options, "filename", String)
    {
        out->filename = __curopt.As<v8::String>();
    }

    /* The Debugger object was the one of SpiderMonkey */
    NIDIUM_JS_GET_OPT_TYPE(options, "debugger", Boolean)
    {
        if (__curopt->IsTrue()) {
            JSUtils::ReportError(cx, "The debugger option isn't supported anymore");
            return false;
        }
    }

    NIDIUM_JS_GET_OPT_TYPE(options, "sandbox", Object)
    {
        out->sandbox = JSUtils::ToObjectOrNull(__curopt);
    }

    NIDIUM_JS_GET_OPT_TYPE(options, "lineOffset", Int32)
    {
        out->lineOffset = __curopt.As<v8::Int32>()->Value();
    }

    return true;
}

bool JSVM::GetRunData(v8::Isolate *cx, v8::Local<v8::Value> arg, std::string *data)
{
    if (arg->IsString()) {
        v8::Local<v8::String> str = arg.As<v8::String>();
        JSAutoByteString code;

        if (!code.encodeUtf8(cx, str)) {
            return false;
        }

        data->assign(code.ptr(), code.length());

        return true;
    }

    if (!arg->IsObject()) {
        JSUtils::ReportError(cx, "First argument must be a String or Stream instance");
        return false;
    }

    v8::Local<v8::Object> obj = JSUtils::ToObjectOrNull(arg);
    if (!JSStream::InstanceOf(obj)) {
        JSUtils::ReportError(cx, "First argument is not a Stream instance");
        return false;
    }

    JSStream *jsStream = JSStream::GetInstance(obj);
    IO::Stream *stream = jsStream ? jsStream->getStream() : nullptr;
    if (!stream) {
        JSUtils::ReportError(cx, "run() invalid Stream object");
        return false;
    }

    size_t length;
    char *chars;
    if (!stream->getContentSync(&chars, &length)) {
        JSUtils::ReportError(cx, "Failed to get Stream content");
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

void JSVM::RegisterObject(v8::Isolate *cx)
{
    JSModuleLoader::RegisterNative("VM", JSVM::RegisterModule);
}

v8::Local<v8::Object> JSVM::RegisterModule(v8::Isolate *cx)
{
    v8::Local<v8::Object> vm = JSVM::ExposeObject(cx, "VM");

    return vm;
}
// }}}

// {{{ JSVMSandbox
static v8::Local<v8::Object> SandboxOf(v8::Local<v8::Value> data)
{
    return data.As<v8::Object>();
}

/* The context of the object of the user : what is asked to it is asked there */
static v8::Local<v8::Context> SandboxContext(v8::Isolate *cx,
                                              v8::Local<v8::Object> sandbox)
{
    v8::Local<v8::Context> context;

    if (!sandbox->GetCreationContext(cx).ToLocal(&context)) {
        context = cx->GetCurrentContext();
    }

    return context;
}

static v8::Intercepted
Sandbox_get(v8::Local<v8::Name> name, const v8::PropertyCallbackInfo<v8::Value> &info)
{
    v8::Isolate *cx               = info.GetIsolate();
    v8::Local<v8::Object> sandbox = SandboxOf(info.DataV2().As<v8::Value>());
    v8::Local<v8::Context> context = SandboxContext(cx, sandbox);
    v8::Local<v8::Value> value;

    if (!sandbox->Has(context, name).FromMaybe(false)
        || !sandbox->Get(context, name).ToLocal(&value)) {
        return v8::Intercepted::kNo;
    }

    info.GetReturnValue().Set(value);

    return v8::Intercepted::kYes;
}

static v8::Intercepted
Sandbox_set(v8::Local<v8::Name> name, v8::Local<v8::Value> value,
            const v8::PropertyCallbackInfo<v8::Boolean> &info)
{
    v8::Isolate *cx               = info.GetIsolate();
    v8::Local<v8::Object> sandbox = SandboxOf(info.DataV2().As<v8::Value>());

    if (!sandbox->Set(SandboxContext(cx, sandbox), name, value).FromMaybe(false)) {
        /* What a setter of the user threw is the error of the assignment */
        return v8::Intercepted::kYes;
    }

    info.GetReturnValue().Set(true);

    return v8::Intercepted::kYes;
}

static v8::Intercepted
Sandbox_query(v8::Local<v8::Name> name,
              const v8::PropertyCallbackInfo<v8::Integer> &info)
{
    v8::Isolate *cx               = info.GetIsolate();
    v8::Local<v8::Object> sandbox = SandboxOf(info.DataV2().As<v8::Value>());

    if (!sandbox->Has(SandboxContext(cx, sandbox), name).FromMaybe(false)) {
        return v8::Intercepted::kNo;
    }

    info.GetReturnValue().Set(static_cast<int32_t>(v8::None));

    return v8::Intercepted::kYes;
}

static v8::Intercepted
Sandbox_delete(v8::Local<v8::Name> name,
               const v8::PropertyCallbackInfo<v8::Boolean> &info)
{
    v8::Isolate *cx                = info.GetIsolate();
    v8::Local<v8::Object> sandbox  = SandboxOf(info.DataV2().As<v8::Value>());
    v8::Local<v8::Context> context = SandboxContext(cx, sandbox);

    if (!sandbox->Has(context, name).FromMaybe(false)) {
        return v8::Intercepted::kNo;
    }

    info.GetReturnValue().Set(sandbox->Delete(context, name).FromMaybe(false));

    return v8::Intercepted::kYes;
}

static void Sandbox_enumerate(const v8::PropertyCallbackInfo<v8::Array> &info)
{
    v8::Isolate *cx               = info.GetIsolate();
    v8::Local<v8::Object> sandbox = SandboxOf(info.DataV2().As<v8::Value>());
    v8::Local<v8::Array> names;

    if (sandbox->GetPropertyNames(SandboxContext(cx, sandbox)).ToLocal(&names)) {
        info.GetReturnValue().Set(names);
    }
}

/* What the code declares (var, function) */
static v8::Intercepted
Sandbox_define(v8::Local<v8::Name> name, const v8::PropertyDescriptor &desc,
               const v8::PropertyCallbackInfo<v8::Boolean> &info)
{
    v8::Isolate *cx                = info.GetIsolate();
    v8::Local<v8::Object> sandbox  = SandboxOf(info.DataV2().As<v8::Value>());
    v8::Local<v8::Context> context = SandboxContext(cx, sandbox);

    if (desc.has_get() || desc.has_set()) {
        v8::PropertyDescriptor accessor(
            desc.has_get() ? desc.get() : v8::Undefined(cx).As<v8::Value>(),
            desc.has_set() ? desc.set() : v8::Undefined(cx).As<v8::Value>());

        if (desc.has_enumerable()) {
            accessor.set_enumerable(desc.enumerable());
        }
        if (desc.has_configurable()) {
            accessor.set_configurable(desc.configurable());
        }

        if (sandbox->DefineProperty(context, name, accessor).FromMaybe(false)) {
            info.GetReturnValue().Set(true);
        }

        return v8::Intercepted::kYes;
    }

    /* A variable that is declared again keeps its value */
    if (!desc.has_value()
        && sandbox->Has(context, name).FromMaybe(false)) {
        info.GetReturnValue().Set(true);
        return v8::Intercepted::kYes;
    }

    v8::Local<v8::Value> value
        = desc.has_value() ? desc.value() : v8::Undefined(cx).As<v8::Value>();

    if (sandbox->Set(context, name, value).FromMaybe(false)) {
        info.GetReturnValue().Set(true);
    }

    return v8::Intercepted::kYes;
}

v8::Local<v8::Context> JSVMSandbox::CreateContext(v8::Isolate *cx,
                                                  v8::Local<v8::Object> userObject)
{
    v8::EscapableHandleScope scope(cx);
    v8::Local<v8::Context> current = cx->GetCurrentContext();
    v8::Local<v8::ObjectTemplate> global = v8::ObjectTemplate::New(cx);

    global->SetHandler(v8::NamedPropertyHandlerConfiguration(
        Sandbox_get, Sandbox_set, Sandbox_query, Sandbox_delete,
        Sandbox_enumerate, Sandbox_define, nullptr, userObject));

    v8::Local<v8::Context> context = v8::Context::New(cx, nullptr, global);

    if (context.IsEmpty()) {
        JSUtils::ReportError(cx, "Failed to create the sandbox");
        return {};
    }

    /* Objects go both ways between the two */
    context->SetSecurityToken(current->GetSecurityToken());

    return scope.Escape(context);
}
// }}}

} // namespace Binding
} // namespace Nidium
