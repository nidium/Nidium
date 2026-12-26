/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSGlobal.h"
#include "Binding/JSWeb.h"
#include "Binding/JSCrypto.h"

#include <chrono>
#include <ape_timers_next.h>

#include "IO/Stream.h"
#include "Binding/JSUtils.h"

#include <string>
#include <vector>
#include <time.h>

using Nidium::Core::Path;
using Nidium::Core::Utils;
using Nidium::IO::Stream;
using Nidium::Core::PtrAutoDelete;
using Nidium::Binding::JSUtils;

namespace Nidium {
namespace Binding {

// {{{ Preamble


static int nidium_timerng_wrapper(void *arg);


/*
    How deep the timer that runs is (as in browsers) : a timer made by a timer is one deeper, and from the fifth
    one waits 4 ms at least, so that a timer that makes the next one at 0 doesn't keep the loop busy. One per
    thread, as the loop and the context are.
*/
static thread_local int g_TimerNesting  = 0;
static constexpr int kTimerNestingClamp = 5;
static constexpr int kTimerClampMs      = 4;

static int nidium_timer_delay(int ms, int nesting)
{
    ms = nidium_max(ms, 0);

    return nesting > kTimerNestingClamp ? nidium_max(ms, kTimerClampMs) : ms;
}

struct nidium_sm_timer
{
    v8::Isolate *cx;

    /* Roots, until the timer is deleted */
    v8::Global<v8::Object> global;
    std::vector<v8::Global<v8::Value>> argv;
    v8::Global<v8::Value> func;

    int ms;
    int nesting;

    nidium_sm_timer(v8::Isolate *cx,
                    v8::Local<v8::Object> global,
                    JSCallArgs &args,
                    unsigned firstArg)
        : cx(cx), global(cx, global), func(cx, args[0]), ms(0), nesting(0)
    {
        for (unsigned i = firstArg; i < args.length(); i++) {
            argv.emplace_back(cx, args[i]);
        }
    }
};

static int nidium_timer_deleted(void *arg)
{
    struct nidium_sm_timer *params = static_cast<struct nidium_sm_timer *>(arg);

    if (params == NULL) {
        return 0;
    }

    delete params;

    return 1;
}

static int nidium_timerng_wrapper(void *arg)
{
    struct nidium_sm_timer *params = static_cast<struct nidium_sm_timer *>(arg);
    v8::Isolate *cx                = params->cx;

    v8::HandleScope scope(cx);
    std::vector<v8::Local<v8::Value>> arr;

    arr.reserve(params->argv.size());

    for (auto &arg : params->argv) {
        arr.push_back(arg.Get(cx));
    }

    /* Its depth for this call; an interval is one deeper at each call (as in browsers) : at least 1 ms (0 would end it), then 4 */
    const int nesting = params->nesting;

    if (params->ms > 0) {
        params->nesting++;
        params->ms = nidium_max(nidium_timer_delay(params->ms, params->nesting), 1);
    }

    /* The timer can be cleared by what it calls : nothing of it is used after */
    const int ms    = params->ms;
    const int outer = g_TimerNesting;

    g_TimerNesting = nesting;
    JSUtils::CallFunctionValue(cx, params->global.Get(cx), params->func.Get(cx),
                               arr, nullptr);
    g_TimerNesting = outer;

    return ms;
}

// }}}

// {{{ Implementation

/*
    Undefined for a script that has no file (code given to VM.run() or to
    Function() without a name)
*/
bool JSGlobal::JSGetter___filename(v8::Isolate *cx, JSRval vp)
{
    char *filename = JSUtils::CurrentJSCaller(cx);

    vp.setUndefined();

    if (!filename) {
        return true;
    }

    vp.setString(JSUtils::NewString(cx, filename));
    free(filename);

    return true;
}

bool JSGlobal::JSGetter___dirname(v8::Isolate *cx, JSRval vp)
{
    char *filename = JSUtils::CurrentJSCaller(cx);

    vp.setUndefined();

    if (!filename) {
        return true;
    }

    Path path(filename, false, true);
    free(filename);

    if (!path.dir()) {
        return true;
    }

    vp.setString(JSUtils::NewString(cx, path.dir()));

    return true;
}

bool JSGlobal::JSGetter_global(v8::Isolate *cx, JSRval vp)
{
    vp.setObjectOrNull(m_Instance.get(cx));

    return true;
}

bool JSGlobal::JS_load(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> script;
    char *content;
    size_t len;

    if (!ConvertArgs(cx, args, 1, &script)) {
        return false;
    }

    JSAutoByteString scriptstr(cx, script);
    Path scriptpath(scriptstr.ptr());

    Path::schemeInfo *schemeCwd = Path::GetCwdScheme();

    if (scriptpath.path() == NULL) {
        return JSUtils::ReportError(cx, "script error : invalid file location");
    }

    /* only embed are allowed in an http context */
    if (SCHEME_MATCH(schemeCwd, "http")
        && !URLSCHEME_MATCH(scriptstr.ptr(), "embed")) {
        return JSUtils::ReportError(
            cx, "script access error : Can't load in this context");
    }

    if (!scriptpath.GetScheme()->AllowSyncStream()) {
        return JSUtils::ReportError(
            cx, "script error : \"%s\" scheme Can't load in a sync way",
            schemeCwd->str);
    }

    PtrAutoDelete<Stream *> stream(scriptpath.CreateStream());

    if (!stream.ptr() || !stream.ptr()->getContentSync(&content, &len, true)) {
        return JSUtils::ReportError(cx, "load() failed read script");
    }

    if (!m_JS->LoadScriptContent(content, len, scriptpath.path())) {
        /* What the script threw goes up to who called load() */
        if (!cx->HasPendingException()) {
            JSUtils::ReportError(cx, "load() failed to load script");
        }

        return false;
    }

    return true;
}

// {{{ Timers

bool JSGlobal::JS_setImmediate(v8::Isolate *cx, JSCallArgs &args)
{
    if (!JSUtils::ReportIfNotFunction(cx, args[0])) {
        return false;
    }

    struct nidium_sm_timer *params
        = new nidium_sm_timer(cx, m_Instance.get(cx), args, 1);

    /* No minimum, unlike setTimeout() : its nesting stays 0 */
    ape_timer_t *timer = APE_timer_create(
        static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx)), 0,
        nidium_timerng_wrapper, static_cast<void *>(params));

    APE_timer_unprotect(timer);
    APE_timer_setclearfunc(timer, nidium_timer_deleted);

    args.rval().setNull();

    return true;
}

bool JSGlobal::JS_setTimeout(v8::Isolate *cx, JSCallArgs &args)
{
    int ms = 0;

    if (!JSUtils::ReportIfNotFunction(cx, args[0])
        || (args.length() > 1 && !JSUtils::ToInt32(cx, args[1], &ms))) {
        return false;
    }

    struct nidium_sm_timer *params
        = new nidium_sm_timer(cx, m_Instance.get(cx), args, 2);

    params->nesting = g_TimerNesting + 1;

    ape_timer_t *timer = APE_timer_create(
        static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx)),
        nidium_timer_delay(ms, params->nesting), nidium_timerng_wrapper,
        static_cast<void *>(params));

    APE_timer_unprotect(timer);
    APE_timer_setclearfunc(timer, nidium_timer_deleted);

    args.rval().setNumber(static_cast<double>(APE_timer_getid(timer)));

    return true;
}

bool JSGlobal::JS_setInterval(v8::Isolate *cx, JSCallArgs &args)
{
    int ms = 0;

    if (!JSUtils::ReportIfNotFunction(cx, args[0])
        || (args.length() > 1 && !JSUtils::ToInt32(cx, args[1], &ms))) {
        return false;
    }

    struct nidium_sm_timer *params
        = new nidium_sm_timer(cx, m_Instance.get(cx), args, 2);

    params->nesting = g_TimerNesting + 1;
    params->ms      = nidium_max(nidium_timer_delay(ms, params->nesting), 1);

    ape_timer_t *timer = APE_timer_create(
        static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx)), params->ms,
        nidium_timerng_wrapper, static_cast<void *>(params));

    APE_timer_unprotect(timer);
    APE_timer_setclearfunc(timer, nidium_timer_deleted);

    args.rval().setNumber(static_cast<double>(APE_timer_getid(timer)));

    return true;
}

bool JSGlobal::JS_clearTimeout(v8::Isolate *cx, JSCallArgs &args)
{
    double identifier;

    if (!ConvertArgs(cx, args, 1, &identifier)) {
        return false;
    }

    /* Not the identifier of a timer (NaN, negative...) : nothing to clear */
    if (!(identifier >= 1 && identifier < 9007199254740992.0)) {
        return true;
    }

    APE_timer_clearbyid(static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx)),
                        static_cast<uint64_t>(identifier), 0);

    return true;
}

// }}}

// {{{ Conversions
/*
    Both work on "binary strings" : each character is a byte
*/
bool JSGlobal::JS_btoa(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> str = JSUtils::ToString(cx, args[0]);

    if (str.IsEmpty()) {
        return false;
    }

    if (!str->ContainsOnlyOneByte()) {
        return ThrowDOMException(cx, "InvalidCharacterError",
            "btoa() : the string contains characters outside of the Latin1 range");
    }

    size_t len = static_cast<size_t>(str->Length());
    std::vector<unsigned char> bytes(len);

    if (len) {
        str->WriteOneByte(cx, 0, static_cast<uint32_t>(len), bytes.data());
    }

    char *ret = Utils::B64Encode(bytes.data(), len);

    if (!ret) {
        return JSUtils::ReportOutOfMemory(cx);
    }

    args.rval().setString(JSUtils::NewStringLatin1(cx, ret, strlen(ret)));
    free(ret);

    return true;
}

bool JSGlobal::JS_atob(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> str = JSUtils::ToString(cx, args[0]);

    if (str.IsEmpty()) {
        return false;
    }

    auto invalid = [cx]() {
        return ThrowDOMException(cx, "InvalidCharacterError",
            "atob() : the string to be decoded is not correctly encoded");
    };

    /* "Forgiving base64" : spaces are skipped, the padding is optional */
    size_t len = static_cast<size_t>(str->Length());
    std::vector<uint16_t> chars(len);
    std::vector<unsigned char> digits;

    if (len) {
        str->Write(cx, 0, static_cast<uint32_t>(len), chars.data());
    }

    digits.reserve(len);

    for (size_t i = 0; i < len; i++) {
        uint16_t c = chars[i];

        if (c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r') {
            continue;
        }

        if (c > 0x7F) {
            return invalid();
        }

        digits.push_back(static_cast<unsigned char>(c));
    }

    if (digits.size() % 4 == 0 && !digits.empty() && digits.back() == '=') {
        digits.pop_back();

        if (digits.back() == '=') {
            digits.pop_back();
        }
    }

    if (digits.size() % 4 == 1) {
        return invalid();
    }

    std::string out;
    uint32_t buffer = 0;
    int bits        = 0;

    out.reserve(digits.size() * 3 / 4);

    for (unsigned char c : digits) {
        int value;

        if (c >= 'A' && c <= 'Z') {
            value = c - 'A';
        } else if (c >= 'a' && c <= 'z') {
            value = c - 'a' + 26;
        } else if (c >= '0' && c <= '9') {
            value = c - '0' + 52;
        } else if (c == '+') {
            value = 62;
        } else if (c == '/') {
            value = 63;
        } else {
            return invalid();
        }

        buffer = (buffer << 6) | value;
        bits += 6;

        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((buffer >> bits) & 0xFF));
        }
    }

    /* The characters of the string are the bytes (Latin1) */
    args.rval().setString(JSUtils::NewStringLatin1(cx, out.data(), out.size()));

    return true;
}
// }}}

// {{{ Tasks, clones, time
/*
    The callback runs once the current script is done, before anything else.
    What it throws is reported like any exception nobody caught.
*/
bool JSGlobal::JS_queueMicrotask(v8::Isolate *cx, JSCallArgs &args)
{
    if (!args[0]->IsFunction()) {
        return JSUtils::ThrowTypeError(cx,
            "queueMicrotask() : the argument is not a function");
    }

    cx->EnqueueMicrotask(args[0].As<v8::Function>());

    args.rval().setUndefined();

    return true;
}

namespace {
/* What V8 clones, and nothing else */
class WebCloneDelegate : public v8::ValueSerializer::Delegate
{
public:
    explicit WebCloneDelegate(v8::Isolate *cx) : m_Cx(cx)
    {
    }

    void ThrowDataCloneError(v8::Local<v8::String> message) override
    {
        m_Cx->ThrowException(v8::Exception::Error(message));
    }

private:
    v8::Isolate *m_Cx;
};
} // namespace

/*
    Without the additions of nidium (the ones of the threads, which also take
    functions) : what the web clones, and nothing else
*/
bool JSGlobal::JS_structuredClone(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Context> context = cx->GetCurrentContext();
    v8::Local<v8::Value> out;
    bool cloned = false;

    {
        /* What can't be cloned (a function, a native object...) */
        v8::TryCatch tc(cx);
        WebCloneDelegate delegate(cx);
        v8::ValueSerializer writer(cx, &delegate);

        writer.WriteHeader();

        if (writer.WriteValue(context, args[0]).FromMaybe(false)) {
            std::pair<uint8_t *, size_t> buffer = writer.Release();
            v8::ValueDeserializer reader(cx, buffer.first, buffer.second);

            cloned = reader.ReadHeader(context).FromMaybe(false)
                     && reader.ReadValue(context).ToLocal(&out);

            free(buffer.first);
        }
    }

    if (!cloned) {
        return ThrowDOMException(cx, "DataCloneError",
            "structuredClone() : the value could not be cloned");
    }

    args.rval().set(out);

    return true;
}

static uint64_t g_TimeOrigin       = 0;
static double g_TimeOriginEpochMs = 0;

static void InitTimeOrigin()
{
    if (g_TimeOrigin == 0) {
        /* (not clock_gettime() : Windows doesn't have it) */
        const auto now = std::chrono::system_clock::now().time_since_epoch();

        g_TimeOrigin        = Utils::GetTick();
        g_TimeOriginEpochMs = std::chrono::duration<double, std::milli>(now).count();
    }
}

double JSGlobal::TimeSinceOrigin(uint64_t ns)
{
    InitTimeOrigin();

    if (ns == 0) {
        ns = Utils::GetTick();
    }

    return ns > g_TimeOrigin ? (ns - g_TimeOrigin) / 1000000.0 : 0;
}

static void Performance_now(const v8::FunctionCallbackInfo<v8::Value> &info)
{
    info.GetReturnValue().Set(JSGlobal::TimeSinceOrigin());
}

bool JSGlobal::ThrowDOMException(v8::Isolate *cx, const char *name,
                                 const char *message)
{
    v8::Local<v8::Context> context = cx->GetCurrentContext();
    v8::Local<v8::Value> ctor;

    if (!JSUtils::GetProperty(cx, context->Global(), "DOMException", &ctor)) {
        return false;
    }

    if (!ctor->IsFunction() || !ctor.As<v8::Function>()->IsConstructor()) {
        return JSUtils::ThrowTypeError(cx, message);
    }

    v8::Local<v8::Value> params[2] = { JSUtils::NewString(cx, message),
                                       JSUtils::NewString(cx, name) };
    v8::Local<v8::Object> exception;

    if (!ctor.As<v8::Function>()
             ->NewInstance(context, 2, params)
             .ToLocal(&exception)) {
        return false;
    }

    return JSUtils::Throw(cx, exception);
}
// }}}
// }}}

// {{{ Registration

JSClass *JSGlobal::GetJSClass()
{
    static JSClass global_class = { "global", 0 };

    return &global_class;
}

JSPropertySpec *JSGlobal::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_G(JSGlobal, __filename),
        CLASSMAPPER_PROP_G(JSGlobal, __dirname),
        CLASSMAPPER_PROP_G(JSGlobal, global),
        CLASSMAPPER_PROP_G_ALIAS(JSGlobal, self, global),
#ifndef NIDIUM_DISABLE_WINDOW_GLOBAL
        CLASSMAPPER_PROP_G_ALIAS(JSGlobal, window, global),
#endif
        JS_PS_END
    };

    return props;
}

JSFunctionSpec *JSGlobal::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSGlobal, load, 1),
        CLASSMAPPER_FN(JSGlobal, setTimeout, 1),
        CLASSMAPPER_FN(JSGlobal, setImmediate, 1),
        CLASSMAPPER_FN(JSGlobal, setInterval, 1),
        CLASSMAPPER_FN(JSGlobal, clearTimeout, 1),
        CLASSMAPPER_FN_ALIAS(JSGlobal, clearInterval, 1, clearTimeout),
        CLASSMAPPER_FN_ALIAS(JSGlobal, clearImmediate, 1, clearTimeout),
        CLASSMAPPER_FN(JSGlobal, btoa, 1),
        CLASSMAPPER_FN(JSGlobal, atob, 1),
        CLASSMAPPER_FN(JSGlobal, queueMicrotask, 1),
        CLASSMAPPER_FN(JSGlobal, structuredClone, 1),
        JS_FS_END
    };

    return funcs;
}

void JSGlobal::RegisterObject(v8::Isolate *cx,
    v8::Local<v8::Object> global, NidiumJS *njs)
{
    JSGlobal *jsglobal = new JSGlobal(njs);

    cx->GetCurrentContext()->SetAlignedPointerInEmbedderDataV2(
        kEmbedderIndex, jsglobal, kEmbedderTag);

    JSGlobal::AssociateObject(cx, jsglobal, global, true);

    /* performance : the clock of the frames, started with the process */
    InitTimeOrigin();

    v8::Local<v8::Object> performance = v8::Object::New(cx);

    if (JSUtils::DefineFunction(cx, performance, "now", Performance_now, 0)
        && JSUtils::DefineProperty(cx, performance, "timeOrigin",
                                   g_TimeOriginEpochMs,
                                   JSPROP_ENUMERATE | JSPROP_READONLY)) {
        JSUtils::DefineProperty(cx, global, "performance", performance, 0);
    }

    /* URL, URLSearchParams, TextEncoder, TextDecoder */
    JSWeb::RegisterObject(cx, global);

    /* crypto, Crypto, SubtleCrypto, CryptoKey */
    JSCrypto::RegisterObject(cx, global);
}

// }}}

} // namespace Binding
} // namespace Nidium
