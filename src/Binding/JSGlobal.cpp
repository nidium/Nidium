/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSGlobal.h"
#include "Binding/JSWeb.h"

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
    JSContext *cx;

    JS::PersistentRootedObject global;
    JS::PersistentRootedValue **argv;
    JS::PersistentRootedValue func;

    int argc;
    /* What an interval waits (what the callback returns), 0 for a timeout : it ends after its call */
    int ms;
    int nesting;

    nidium_sm_timer(JSContext *cx)
        : cx(cx), global(cx), argv(NULL), func(cx), argc(0), ms(0), nesting(0)
    {
    }
    ~nidium_sm_timer()
    {
    }
};

static int nidium_timer_deleted(void *arg)
{
    struct nidium_sm_timer *params = static_cast<struct nidium_sm_timer *>(arg);

    if (params == NULL) {
        return 0;
    }

    for (int i = 0; i < params->argc; i++) {
        delete params->argv[i];
    }
    delete[] params->argv;
    delete params;

    return 1;
}

static int nidium_timerng_wrapper(void *arg)
{
    struct nidium_sm_timer *params = static_cast<struct nidium_sm_timer *>(arg);

    JS::RootedValue rval(params->cx);
    JS::RootedValueVector arr(params->cx);
    JS::RootedValue func(params->cx, params->func);
    JS::RootedObject global(params->cx, params->global);

    arr.resize(params->argc);

    for (int i = 0; i < params->argc; i++) {
        arr[i].set(params->argv[i]->get());
    }
    const int outer = g_TimerNesting;

    g_TimerNesting = params->nesting;
    JSUtils::CallFunctionValue(params->cx, global, func, arr, &rval);
    g_TimerNesting = outer;

    /* An interval is one deeper at each call (as in browsers) : at least 1 ms (0 would end it), then 4 */
    if (params->ms > 0) {
        params->nesting++;
        params->ms
            = nidium_max(nidium_timer_delay(params->ms, params->nesting), 1);
    }

    return params->ms;
}

// }}}

// {{{ Implementation

/*
    Undefined for a script that has no file (code given to VM.run() or to
    Function() without a name)
*/
bool JSGlobal::JSGetter___filename(JSContext *cx, JS::MutableHandleValue vp)
{
    char *filename = JSUtils::CurrentJSCaller(cx);

    vp.setUndefined();

    if (!filename) {
        return true;
    }

    JSString *str = JSUtils::NewString(cx, filename);
    free(filename);

    if (!str) {
        return false;
    }

    vp.setString(str);

    return true;
}

bool JSGlobal::JSGetter___dirname(JSContext *cx, JS::MutableHandleValue vp)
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

    JSString *str = JSUtils::NewString(cx, path.dir());

    if (!str) {
        return false;
    }

    vp.setString(str);

    return true;
}

bool JSGlobal::JSGetter_global(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setObjectOrNull(m_Instance);

    return true;
}

bool JSGlobal::JS_load(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedString script(cx);
    char *content;
    size_t len;

    if (!ConvertArgs(cx, args, 1, &script)) {
        return false;
    }

    JSAutoByteString scriptstr(cx, script);
    Path scriptpath(scriptstr.ptr());

    Path::schemeInfo *schemeCwd = Path::GetCwdScheme();

    if (scriptpath.path() == NULL) {
        JS_ReportErrorUTF8(cx, "script error : invalid file location");
        return false;
    }

    /* only embed are allowed in an http context */
    if (SCHEME_MATCH(schemeCwd, "http")
        && !URLSCHEME_MATCH(scriptstr.ptr(), "embed")) {
        JS_ReportErrorUTF8(cx, "script access error : Can't load in this context");
        return false;
    }

    if (!scriptpath.GetScheme()->AllowSyncStream()) {
        JS_ReportErrorUTF8(cx,
                       "script error : \"%s\" scheme Can't load in a sync way",
                       schemeCwd->str);
        return false;
    }

    PtrAutoDelete<Stream *> stream(scriptpath.CreateStream());

    if (!stream.ptr() || !stream.ptr()->getContentSync(&content, &len, true)) {
        JS_ReportErrorUTF8(cx, "load() failed read script");
        return false;
    }

    if (!m_JS->LoadScriptContent(content, len, scriptpath.path())) {
        JS_ReportErrorUTF8(cx, "load() failed to load script");
        return false;
    }

    return true;
}

// {{{ Timers

bool JSGlobal::JS_setImmediate(JSContext *cx, JS::CallArgs &args)
{
    struct nidium_sm_timer *params;
    int i;
    int argc = args.length();

    params = new nidium_sm_timer(cx);

    if (params == NULL || argc < 1) {
        if (params) delete params;
        return true;
    }

    params->cx     = cx;
    params->global = m_Instance;
    params->argc   = argc - 1;
    params->ms     = 0;

    params->argv = new JS::PersistentRootedValue *[argc - 1];

    for (i = 0; i < argc - 1; i++) {
        params->argv[i] = new JS::PersistentRootedValue(cx);
    }

    if (!JSUtils::ReportIfNotFunction(cx, args[0])) {
        delete[] params->argv;
        delete params;
        return false;
    }

    params->func = args[0];

    for (i = 0; i < static_cast<int>(argc) - 1; i++) {
        *params->argv[i] = args[i + 1];
    }

    ape_timer_async_t *async
        = APE_async(static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx)),
                    nidium_timerng_wrapper, static_cast<void *>(params));

    APE_async_setclearfunc(async, nidium_timer_deleted);

    args.rval().setNull();

    return true;
}

bool JSGlobal::JS_setTimeout(JSContext *cx, JS::CallArgs &args)
{
    struct nidium_sm_timer *params;
    int ms = 0, i;
    int argc = args.length();

    if (!JSUtils::ReportIfNotFunction(cx, args[0])
        || (argc > 1 && !JS::ToInt32(cx, args[1], &ms))) {
        return false;
    }

    params = new nidium_sm_timer(cx);

    if (!params) {
        JS_ReportOutOfMemory(cx);
        return false;
    }

    params->cx     = cx;
    params->global = m_Instance;
    params->argc    = nidium_max(0, argc - 2);
    params->ms      = 0;
    params->nesting = g_TimerNesting + 1;

    params->argv = new JS::PersistentRootedValue *[params->argc];

    for (i = 0; i < argc - 2; i++) {
        params->argv[i] = new JS::PersistentRootedValue(cx);
    }


    params->func = args[0];

    for (i = 0; i < static_cast<int>(argc) - 2; i++) {
        *params->argv[i] = args[i + 2];
    }

    ape_timer_t *timer = APE_timer_create(
        static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx)),
        nidium_timer_delay(ms, params->nesting), nidium_timerng_wrapper,
        static_cast<void *>(params));

    APE_timer_unprotect(timer);
    APE_timer_setclearfunc(timer, nidium_timer_deleted);

    args.rval().setNumber(static_cast<double>(APE_timer_getid(timer)));

    return true;
}

bool JSGlobal::JS_setInterval(JSContext *cx, JS::CallArgs &args)
{
    struct nidium_sm_timer *params;
    int ms = 0, i;
    int argc = args.length();

    if (!JSUtils::ReportIfNotFunction(cx, args[0])
        || (argc > 1 && !JS::ToInt32(cx, args[1], &ms))) {
        return false;
    }

    params = new nidium_sm_timer(cx);

    if (!params) {
        JS_ReportOutOfMemory(cx);
        return false;
    }

    params->cx     = cx;
    params->global = m_Instance;
    params->argc   = nidium_max(0, argc - 2);

    params->argv = new JS::PersistentRootedValue *[params->argc];

    for (i = 0; i < argc - 2; i++) {
        params->argv[i] = new JS::PersistentRootedValue(cx);
    }

    params->func = args[0];


    params->nesting = g_TimerNesting + 1;
    params->ms      = nidium_max(nidium_timer_delay(ms, params->nesting), 1);

    for (i = 0; i < static_cast<int>(argc) - 2; i++) {
        *params->argv[i] = args.array()[i + 2];
    }

    ape_timer_t *timer = APE_timer_create(
        static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx)), params->ms,
        nidium_timerng_wrapper, static_cast<void *>(params));

    APE_timer_unprotect(timer);
    APE_timer_setclearfunc(timer, nidium_timer_deleted);

    args.rval().setNumber(static_cast<double>(APE_timer_getid(timer)));

    return true;
}

bool JSGlobal::JS_clearTimeout(JSContext *cx, JS::CallArgs &args)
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
bool JSGlobal::JS_btoa(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedString str(cx, JS::ToString(cx, args[0]));

    if (!str) {
        return false;
    }

    JS::Rooted<JSLinearString *> linear(cx, JS_EnsureLinearString(cx, str));

    if (!linear) {
        return false;
    }

    size_t len = JS::GetLinearStringLength(linear);
    std::vector<unsigned char> bytes(len);

    for (size_t i = 0; i < len; i++) {
        char16_t c = JS::GetLinearStringCharAt(linear, i);

        if (c > 0xFF) {
            return ThrowDOMException(cx, "InvalidCharacterError",
                "btoa() : the string contains characters outside of the Latin1 range");
        }

        bytes[i] = static_cast<unsigned char>(c);
    }

    char *ret = Utils::B64Encode(bytes.data(), len);

    if (!ret) {
        JS_ReportOutOfMemory(cx);
        return false;
    }

    JSString *out = JS_NewStringCopyZ(cx, ret);
    free(ret);

    if (!out) {
        return false;
    }

    args.rval().setString(out);

    return true;
}

bool JSGlobal::JS_atob(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedString str(cx, JS::ToString(cx, args[0]));

    if (!str) {
        return false;
    }

    JS::Rooted<JSLinearString *> linear(cx, JS_EnsureLinearString(cx, str));

    if (!linear) {
        return false;
    }

    auto invalid = [cx]() {
        return ThrowDOMException(cx, "InvalidCharacterError",
            "atob() : the string to be decoded is not correctly encoded");
    };

    /* "Forgiving base64" : spaces are skipped, the padding is optional */
    size_t len = JS::GetLinearStringLength(linear);
    std::vector<unsigned char> digits;

    digits.reserve(len);

    for (size_t i = 0; i < len; i++) {
        char16_t c = JS::GetLinearStringCharAt(linear, i);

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
    JSString *ret = JS_NewStringCopyN(cx, out.data(), out.size());

    if (!ret) {
        return false;
    }

    args.rval().setString(ret);

    return true;
}
// }}}

// {{{ Tasks, clones, time
/*
    The callback runs once the current script is done, before anything else
    (it's a reaction of a resolved promise). What it throws is reported like
    a rejection nobody handles.
*/
bool JSGlobal::JS_queueMicrotask(JSContext *cx, JS::CallArgs &args)
{
    if (!args[0].isObject() || !JS::IsCallable(&args[0].toObject())) {
        return JSUtils::ThrowTypeError(cx,
            "queueMicrotask() : the argument is not a function");
    }

    JS::RootedObject callback(cx, &args[0].toObject());
    JS::RootedObject promise(cx,
        JS::CallOriginalPromiseResolve(cx, JS::UndefinedHandleValue));

    if (!promise || !JS::CallOriginalPromiseThen(cx, promise, callback, nullptr)) {
        return false;
    }

    args.rval().setUndefined();

    return true;
}

/*
    Without the callbacks of nidium (the ones of the threads, which also take
    functions) : what the web clones, and nothing else
*/
bool JSGlobal::JS_structuredClone(JSContext *cx, JS::CallArgs &args)
{
    if (!JS_StructuredClone(cx, args[0], args.rval(), nullptr, nullptr)) {
        /* What can't be cloned (a function, a native object...) */
        if (JS_IsExceptionPending(cx)) {
            JS_ClearPendingException(cx);
        }

        return ThrowDOMException(cx, "DataCloneError",
            "structuredClone() : the value could not be cloned");
    }

    return true;
}

static uint64_t g_TimeOrigin       = 0;
static double g_TimeOriginEpochMs = 0;

static void InitTimeOrigin()
{
    if (g_TimeOrigin == 0) {
        struct timespec now;

        clock_gettime(CLOCK_REALTIME, &now);

        g_TimeOrigin        = Utils::GetTick();
        g_TimeOriginEpochMs = now.tv_sec * 1000.0 + now.tv_nsec / 1000000.0;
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

static bool Performance_now(JSContext *cx, unsigned argc, JS::Value *vp)
{
    JS::CallArgs args = JS::CallArgsFromVp(argc, vp);

    args.rval().setNumber(JSGlobal::TimeSinceOrigin());

    return true;
}

bool JSGlobal::ThrowDOMException(JSContext *cx, const char *name,
                                 const char *message)
{
    JS::RootedObject global(cx, JS::CurrentGlobalOrNull(cx));
    JS::RootedValue ctor(cx);

    if (!JS_GetProperty(cx, global, "DOMException", &ctor)) {
        return false;
    }

    if (!ctor.isObject() || !JS::IsConstructor(&ctor.toObject())) {
        return JSUtils::ThrowTypeError(cx, message);
    }

    JS::RootedValueArray<2> params(cx);
    JS::RootedString jmessage(cx, JSUtils::NewString(cx, message));
    JS::RootedString jname(cx, JSUtils::NewString(cx, name));

    if (!jmessage || !jname) {
        return false;
    }

    params[0].setString(jmessage);
    params[1].setString(jname);

    JS::RootedObject exception(cx);

    if (!JS::Construct(cx, ctor, params, &exception)) {
        return false;
    }

    JS::RootedValue value(cx, JS::ObjectValue(*exception));
    JS_SetPendingException(cx, value);

    return false;
}
// }}}
// }}}

// {{{ Registration

JSClass *JSGlobal::GetJSClass()
{
    static JSClass global_class = {
        "global",
        JSCLASS_GLOBAL_FLAGS_WITH_SLOTS(16),
        &JS::DefaultGlobalClassOps
    };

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

void JSGlobal::RegisterObject(JSContext *cx,
    JS::HandleObject global, NidiumJS *njs)
{
    JSGlobal::AssociateObject(cx, new JSGlobal(njs), global, true);

    /* performance : the clock of the frames, started with the process */
    InitTimeOrigin();

    JS::RootedObject performance(cx, JS_NewPlainObject(cx));
    JS::RootedValue origin(cx, JS::NumberValue(g_TimeOriginEpochMs));

    if (performance
        && JS_DefineFunction(cx, performance, "now", Performance_now, 0,
                             JSPROP_ENUMERATE)
        && JS_DefineProperty(cx, performance, "timeOrigin", origin,
                             JSPROP_ENUMERATE | JSPROP_READONLY)) {
        JS_DefineProperty(cx, global, "performance", performance, 0);
    }

    /* URL, URLSearchParams, TextEncoder, TextDecoder */
    if (!JSWeb::RegisterObject(cx, global)) {
        JSUtils::ReportPendingException(cx);
    }
}

// }}}

} // namespace Binding
} // namespace Nidium
