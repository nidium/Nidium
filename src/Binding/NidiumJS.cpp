/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/Utils.h"
#include "Binding/NidiumJS.h"
#include "Binding/LoopPlatform.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

#include <sys/stat.h>
#include <sys/types.h>

#include <pthread.h>

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <libplatform/libplatform.h>

#include <ape_netlib.h>
#include <ape_timers_next.h>

#include "Binding/JSApi.h"
#include "Binding/NativeProfile.h"

#include "Binding/JSConsole.h"
#include "Binding/JSGlobal.h"
#include "Binding/JSEvents.h"
#include "Binding/JSUtils.h"
#include "Binding/ThreadLocalContext.h"

#include "Binding/JSThread.h"
#include "Binding/JSVM.h"
#include "Binding/JSSocket.h"
#include "Binding/JSHTTP.h"
#include "Binding/JSFile.h"
#include "Binding/JSModuleLoader.h"
#include "Binding/JSStream.h"
#include "Binding/JSWebSocket.h"
#include "Binding/JSWebSocketClient.h"
#include "Binding/JSHTTPServer.h"
#ifdef NIDIUM_CTYPES
#include "Binding/JSCTypes.h"
#endif
#include "Binding/JSDebug.h"
#include "Binding/JSFS.h"
#include "Binding/JSDB.h"
#include "Binding/JSOS.h"

#include "Core/Context.h"
#include "IO/File.h"

using namespace Nidium::Core;
using namespace Nidium::IO;

extern class Nidium::Binding::NidiumJS *g_nidiumjs;

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
/*
    V8 isn't built with the sanitizer, and has the containers of the C++
    library nidium has : of the two copies of an inline function of std::vector
    the linker keeps one, so a vector of V8 is sometimes told to the sanitizer
    and sometimes not, which it reports as an overflow in code that is all V8's
    (its parser, at the first script). The annotations of the containers are
    therefore not checked. ASAN_OPTIONS is read after this.
*/
extern "C" __attribute__((used, visibility("default"))) const char *
__asan_default_options()
{
    return "detect_container_overflow=0";
}
#endif
#endif

namespace Nidium {
namespace Binding {

// {{{ Preamble
static pthread_key_t gAPE;
static pthread_key_t gJS;

/* The platform of V8 : LoopPlatform.h */
static LoopPlatform *g_Platform = nullptr;

/* The slot of v8::Isolate::SetData() that has the ContextPrivate */
static const uint32_t kPrivateSlot = 0;

/*
    Private data of an isolate
*/
struct ContextPrivate
{
    ContextPrivate(NidiumJS *njs, void *data) : njs(njs), data(data)
    {
    }

    struct Rejection
    {
        v8::Global<v8::Promise> promise;
        v8::Global<v8::Value> reason;
    };

    NidiumJS *njs;
    void *data;
    /* The promises rejected while they have no handler */
    std::vector<Rejection> rejections;

    /*
        The handles made by what the loop calls (a timer, a socket, a
        message : C++ that no JS called) last until the end of the turn of the
        loop, see TurnBegin(). The ones made out of the loop, when the
        application starts, last as long as the isolate.
    */
    std::optional<v8::HandleScope> baseScope;
    std::optional<v8::HandleScope> turnScope;
    int turnDepth = 0;
};

static ContextPrivate *PrivateOf(v8::Isolate *cx)
{
    return static_cast<ContextPrivate *>(cx->GetData(kPrivateSlot));
}

NidiumJS *NidiumJS::GetObject(v8::Isolate *cx)
{
    if (cx == NULL) {
        return g_nidiumjs;
    }

    ContextPrivate *priv = PrivateOf(cx);

    return priv ? priv->njs : nullptr;
}

void *NidiumJS::GetContextPrivate(v8::Isolate *cx)
{
    ContextPrivate *priv = PrivateOf(cx);

    return priv ? priv->data : nullptr;
}

void NidiumJS::SetContextPrivate(v8::Isolate *cx, void *data)
{
    PrivateOf(cx)->data = data;
}

bool NidiumJS::RunPlatformTasks(v8::Isolate *cx)
{
    bool ran = false;

    /*
        What V8 wants this thread to do (a step of a collection, the callbacks
        of what was collected...) waits in its platform until it's asked for.
    */
    while (v8::platform::PumpMessageLoop(g_Platform->defaultPlatform(), cx)) {
        ran = true;
    }

    /*
        A task can settle a promise (the timeout of Atomics.waitAsync()) : its
        jobs run now, not at the next call into JS
    */
    if (ran) {
        JSAutoEntry::RunJobs(cx);
    }

    return ran;
}

void NidiumJS::gc()
{
    m_Cx->LowMemoryNotification();
}

/*
    Called by the main loop at each of its ticks.

    The objects of nidium own memory V8 doesn't see in its heap. What weighs most is told to it (the
    pixels of the contexts of the canvases and of the images : ExternalMemoryAccounter), so it collects
    them as it collects anything. What isn't (the textures of WebGL, sockets, files) is released by a
    collection asked for every NIDIUM_GC_PERIOD_MS while JS runs : one that reduces the memory, the only
    one the API of V8 gives (it was every 3 seconds : a whole collection, and the heap given back then
    grown again each time).

    V8 runs its collections in steps, when the application allocates and from the tasks it gives its
    platform : this also runs them. Returns true when some ran : call it again soon.

    Once the application stayed idle for NIDIUM_GC_SHRINK_IDLE_MS, one more collection gives back the
    memory it can, in steps too (LowMemoryNotification() runs several collections at once : for a
    warning of the system, gc()).

    NIDIUM_NO_PERIODIC_GC=1 leaves the collections to V8 alone.
*/
bool NidiumJS::maybeGC()
{
    static const bool periodic = getenv("NIDIUM_NO_PERIODIC_GC") == nullptr;

    bool ran = RunPlatformTasks(m_Cx);

    if (!periodic) {
        return ran;
    }

    uint64_t entryCount = JSAutoEntry::Count();
    uint64_t now        = Core::Utils::GetTick(true);

    if (entryCount != m_GCEntryCount) {
        m_GCShrunk     = false;
        m_GCEntryCount = entryCount;
        m_GCIdleSince  = now;

        if (now - m_GCTime < NIDIUM_GC_PERIOD_MS) {
            return ran;
        }

        m_GCTime = now;

        /* Starts an incremental collection, unless one is in progress */
        m_Cx->MemoryPressureNotification(v8::MemoryPressureLevel::kModerate);
        m_Cx->MemoryPressureNotification(v8::MemoryPressureLevel::kNone);

        return true;
    }

    if (!m_GCShrunk && now - m_GCIdleSince >= NIDIUM_GC_SHRINK_IDLE_MS) {
        m_GCShrunk = true;
        m_GCTime   = now;

        m_Cx->MemoryPressureNotification(v8::MemoryPressureLevel::kModerate);
        m_Cx->MemoryPressureNotification(v8::MemoryPressureLevel::kNone);

        return true;
    }

    return ran;
}

// {{{ Errors and promises
/*
    Called by V8 with what nobody caught : an exception that reached C++ called
    by the loop, or one caught by a JSAutoReport, and its warnings.
*/
static void messageListener(v8::Local<v8::Message> message,
                            v8::Local<v8::Value> error)
{
    v8::Isolate *cx = v8::Isolate::GetCurrent();

    if (message->ErrorLevel() != v8::Isolate::kMessageError) {
        v8::HandleScope scope(cx);
        JSAutoByteString text(cx, message->Get());
        v8::Local<v8::Value> name = message->GetScriptResourceName();
        std::string filename;

        if (!name.IsEmpty() && name->IsString()) {
            JSAutoByteString cname(cx, name.As<v8::String>());
            filename = cname.ptr() ? cname.ptr() : "";
        }

        reportError(cx, text.ptr() ? text.ptr() : "",
                    filename.empty() ? nullptr : filename.c_str(),
                    message->GetLineNumber(cx->GetCurrentContext()).FromMaybe(0),
                    nullptr, true);
        return;
    }

    JSUtils::ReportUncaught(cx, error, message);
}

/*
    Called when a Promise is rejected while it has no handler, and when a handler
    is added to such Promise.
*/
/*
    NIDIUM_NATIVE_PROFILE : the time of the GC is a row of its own, and isn't counted in the
    self time of the JS that was running when it happened (what V8 tells of : a collection of
    the young generation, the end of a major one; the steps of its incremental marking aren't)
*/
static void profileGCStart(v8::Isolate *cx, v8::GCType type, v8::GCCallbackFlags flags)
{
    NativeProfile::Begin(type == v8::kGCTypeScavenge || type == v8::kGCTypeMinorMarkSweep
                             ? "the GC: the young generation"
                             : "the GC: a major one");
}

static void profileGCEnd(v8::Isolate *cx, v8::GCType type, v8::GCCallbackFlags flags)
{
    NativeProfile::End();
}

static void promiseRejectCallback(v8::PromiseRejectMessage message)
{
    v8::Isolate *cx      = v8::Isolate::GetCurrent();
    ContextPrivate *priv = PrivateOf(cx);

    if (!priv) {
        return;
    }

    v8::Local<v8::Promise> promise = message.GetPromise();

    switch (message.GetEvent()) {
        case v8::kPromiseRejectWithNoHandler: {
            ContextPrivate::Rejection rejection;

            rejection.promise.Reset(cx, promise);
            rejection.reason.Reset(cx, message.GetValue());

            priv->rejections.push_back(std::move(rejection));
            break;
        }
        case v8::kPromiseHandlerAddedAfterReject:
            for (auto &rejection : priv->rejections) {
                if (rejection.promise == promise) {
                    rejection.promise.Reset();
                    rejection.reason.Reset();
                }
            }
            break;
        default:
            break;
    }
}

void NidiumJS::ReportUnhandledRejections(v8::Isolate *cx)
{
    ContextPrivate *priv = PrivateOf(cx);

    if (!priv || priv->rejections.empty()) {
        return;
    }

    v8::HandleScope scope(cx);

    // The list may grow while an error is reported
    for (size_t i = 0; i < priv->rejections.size(); i++) {
        if (priv->rejections[i].promise.IsEmpty()) {
            continue;
        }

        v8::Local<v8::Promise> promise = priv->rejections[i].promise.Get(cx);
        v8::Local<v8::Value> reason    = priv->rejections[i].reason.Get(cx);

        priv->rejections[i].promise.Reset();
        priv->rejections[i].reason.Reset();

        JSUtils::ReportUncaught(cx, reason, v8::Local<v8::Message>(), promise);
    }

    priv->rejections.clear();
}
// }}}

ape_global *NidiumJS::GetNet()
{
    return static_cast<ape_global *>(pthread_getspecific(gAPE));
}

void NidiumJS::InitNet(ape_global *net)
{
    if (pthread_key_create(&gAPE, NULL) != 0) {
        printf("pthread_key_create() error\n");
        exit(1);
        return;
    }

    pthread_setspecific(gAPE, net);
}

v8::Local<v8::Context> NidiumJS::CreateJSGlobal(v8::Isolate *cx, NidiumJS *njs)
{
    v8::EscapableHandleScope scope(cx);
    v8::Local<v8::Context> context = v8::Context::New(cx);

    if (context.IsEmpty()) {
        return v8::Local<v8::Context>();
    }

    {
        v8::Context::Scope cs(context);

        JSGlobal::RegisterObject(cx, context->Global(), njs);
    }

#ifdef NIDIUM_PRODUCT_FRONTEND
    {
        /* (import works here : nativeModule() is there for the code that runs in a Thread too) */
        v8::Context::Scope cs(context);

        JSModuleLoader::DefineNativeModule(cx, context->Global());
    }
#endif

    return scope.Escape(context);
}

v8::Isolate *NidiumJS::CreateJSContext(NidiumJS *njs, void *data)
{
    NidiumJS::Init();

    v8::Isolate::CreateParams params;

    /* The limits of its heap for the memory of this device (a phone, a Raspberry Pi), not for a desktop */
    params.constraints.ConfigureDefaults(Core::Utils::PhysicalMemory(), 0);

    params.array_buffer_allocator_shared
        = std::shared_ptr<v8::ArrayBuffer::Allocator>(
            v8::ArrayBuffer::Allocator::NewDefaultAllocator());

    /*
        The native objects are traced through their cells (ClassMapper.h), which
        are in the C++ heap of V8. They aren't written to be read by another
        thread while the application runs : this heap is only marked by the
        thread of the isolate, in steps. (The JS heap is still marked by the
        threads of V8.)
    */
    v8::CppHeapCreateParams heapParams({});
    heapParams.marking_support = cppgc::Heap::MarkingType::kIncremental;

    /* The isolate owns it */
    params.cpp_heap = v8::CppHeap::Create(g_Platform, heapParams).release();

    v8::Isolate *cx = v8::Isolate::New(params);
    if (!cx) {
        return nullptr;
    }

    /* A JS thread never leaves its isolate */
    cx->Enter();

#ifdef __APPLE__
    {
        // Only 512KB by default for the secondary threads : V8 expects 1MB
        size_t threadStackSize = pthread_get_stacksize_np(pthread_self());
        uintptr_t here         = reinterpret_cast<uintptr_t>(&params);

        if (threadStackSize < 2 * 1024 * 1024) {
            cx->SetStackLimit(here - threadStackSize / 2);
        }
    }
#endif

    if (NativeProfile::s_Enabled) {
        cx->AddGCPrologueCallback(profileGCStart);
        cx->AddGCEpilogueCallback(profileGCEnd);
    }

    ContextPrivate *priv = new ContextPrivate(njs, data);

    cx->SetData(kPrivateSlot, priv);

    /* The jobs of the promises are run by JSAutoEntry */
    cx->SetMicrotasksPolicy(v8::MicrotasksPolicy::kExplicit);
    cx->SetCaptureStackTraceForUncaughtExceptions(true, 16);
    cx->AddMessageListenerWithErrorLevel(
        messageListener,
        v8::Isolate::kMessageError | v8::Isolate::kMessageWarning);
    cx->SetPromiseRejectCallback(promiseRejectCallback);

    JSModuleLoader::InstallHooks(cx);

    NidiumLocalContext::InitJSThread(cx);

    return cx;
}

void NidiumJS::DestroyJSContext(v8::Isolate *cx)
{
    NidiumLocalContext::Get()->shutdown();

    ContextPrivate *priv = PrivateOf(cx);

    // The native objects are deleted with the isolate, they may use the
    // private data but nothing must be rooted anymore.
    cx->SetPromiseRejectCallback(nullptr);
    priv->rejections.clear();
    priv->turnScope.reset();
    priv->baseScope.reset();

    g_Platform->forget(cx);
    v8::platform::NotifyIsolateShutdown(g_Platform->defaultPlatform(), cx);

    cx->Exit();
    cx->Dispose();

    delete priv;
}



void NidiumJS::Init()
{
    static std::once_flag once;

    std::call_once(once, []() {
        /*
            NIDIUM_NO_JIT=1 : the engine compiles nothing to machine code, as where a process
            can't have memory it both writes and runs (iOS). No compiler, no compiled regular
            expressions, no WebAssembly : the interpreter of bytecode alone. To see what an
            application costs there.
        */
        if (getenv("NIDIUM_NO_JIT")) {
            v8::V8::SetFlagsFromString("--jitless");
        }

        /* NIDIUM_NO_INCREMENTAL_GC=1 : each collection marks in one go, to compare */
        if (getenv("NIDIUM_NO_INCREMENTAL_GC")) {
            v8::V8::SetFlagsFromString("--no-incremental-marking");
        }

        /* NIDIUM_V8_FLAGS="--stress-compaction --gc-interval=500" : any flag of V8 */
        const char *flags = getenv("NIDIUM_V8_FLAGS");
        if (flags) {
            v8::V8::SetFlagsFromString(flags);
        }

        /* Never freed : the threads of V8 use it until the process ends */
        g_Platform = new LoopPlatform(v8::platform::NewDefaultPlatform());

        v8::V8::InitializePlatform(g_Platform);
        v8::V8::Initialize();
    });
}

void reportError(v8::Isolate *cx,
                 const char *message,
                 const char *filename,
                 int line,
                 const char *stack,
                 bool warning)
{
    NidiumJS *js  = NidiumJS::GetObject(cx);
    Context *nctx = nullptr;

    if (js == nullptr) {
        printf("Error reporter failed (wrong isolate?) (%s:%d > %s)\n",
               filename ? filename : "", line, message);
        return;
    }

    nctx = js->getContext();

    // Errors can be reported by several threads : log everything at once
    std::string out;

    std::string prefix;
    if (filename) {
        prefix = std::string(filename) + ":";
    }

    if (line) {
        prefix += std::to_string(line) + " ";
    } else if (filename) {
        prefix += " ";
    }

    if (warning) {
        prefix += "warning: ";
    }

    /* embedded newlines -- argh! */
    const char *ctmp;
    while ((ctmp = strchr(message, '\n')) != 0) {
        ctmp++;
        out += prefix;
        out.append(message, ctmp - message);

        message = ctmp;
    }

    out += prefix;
    out += message;
    out += "\n";

    /*
        The stack of V8 starts with the message : only what follows it, the
        lines of the calls
    */
    if (stack) {
        const char *calls = strstr(stack, "\n    at ");

        if (calls) {
            out += calls + 1;
            out += "\n";
        }
    }

    nctx->log(out.c_str());
}

// {{{ The turns of the loop
static void turnBegin(ape_global *ape, void *arg)
{
    v8::Isolate *cx      = static_cast<v8::Isolate *>(arg);
    ContextPrivate *priv = PrivateOf(cx);

    /* A loop run by a callback of the loop : its handles are the ones of the first */
    if (priv->turnDepth++ == 0) {
        priv->turnScope.emplace(cx);
    }
}

static void turnEnd(ape_global *ape, void *arg)
{
    v8::Isolate *cx      = static_cast<v8::Isolate *>(arg);
    ContextPrivate *priv = PrivateOf(cx);

    if (--priv->turnDepth == 0) {
        NidiumJS::RunPlatformTasks(cx);
        /* A timer for the next delayed task, if V8 has one (LoopPlatform) */
        g_Platform->armDelayed(cx);

        priv->turnScope.reset();
    }
}
// }}}

NidiumJS::NidiumJS(ape_global *net, Context *context)
    : m_JSStrictMode(false), m_Context(context)
{
    m_StructuredCloneAddition.read  = NULL;
    m_StructuredCloneAddition.write = NULL;

    m_Net = NULL;

    NidiumJS::InitNet(net);

    pthread_key_create(&gJS, NULL);
    pthread_setspecific(gJS, this);

    NidiumJS::Init();
    NidiumLocalContext::Init();

    if ((m_Cx = NidiumJS::CreateJSContext(this, net)) == NULL) {
        printf("Failed to init JS context\n");
        exit(1);
    }

    PrivateOf(m_Cx)->baseScope.emplace(m_Cx);

    v8::Local<v8::Context> jscontext = NidiumJS::CreateJSGlobal(m_Cx, this);
    if (jscontext.IsEmpty()) {
        printf("Failed to init JS context\n");
        exit(1);
    }

    NidiumLocalContext::Get()->setMainContext(jscontext);

    /* For good, as the isolate : a JS thread has one context its code runs in */
    jscontext->Enter();

    this->bindNetObject(net);
}


NidiumJS::~NidiumJS()
{
    ape_global *net
        = static_cast<ape_global *>(NidiumJS::GetContextPrivate(m_Cx));

    if (net) {
        net->turn.begin = nullptr;
        net->turn.end   = nullptr;
        net->turn.arg   = nullptr;
    }

    /* Their isolates don't depend on this one, but they post messages to it */
    JSThread::StopAll();

    delete m_ModuleLoader;
    m_ModuleLoader = nullptr;

    {
        v8::HandleScope scope(m_Cx);
        v8::Local<v8::Context> context
            = NidiumLocalContext::Get()->getMainContext();

        // Nothing must be rooted by the timers
        NidiumLocalContext::Get()->shutdown();

        /* clear all non protected timers */
        APE_timers_destroy_unprotected(net);

        if (!context.IsEmpty()) {
            context->Exit();
        }
    }

    NidiumJS::DestroyJSContext(m_Cx);

    pthread_setspecific(gJS, NULL);
}


void NidiumJS::bindNetObject(ape_global *net)
{
    NidiumJS::SetContextPrivate(m_Cx, net);
    m_Net = net;

    if (net) {
        net->turn.begin = turnBegin;
        net->turn.end   = turnEnd;
        net->turn.arg   = m_Cx;

        /* What V8 posts for this isolate wakes the loop up */
        g_Platform->attach(m_Cx, net);
    }
}

void NidiumJS::CopyProperties(v8::Isolate *cx,
                              v8::Local<v8::Object> source,
                              v8::Local<v8::Object> into)
{
    v8::HandleScope scope(cx);
    v8::Local<v8::Context> context = cx->GetCurrentContext();
    v8::Local<v8::Array> ida;

    if (!source->GetOwnPropertyNames(context).ToLocal(&ida)) {
        return;
    }

    for (uint32_t i = 0; i < ida->Length(); i++) {
        v8::Local<v8::Value> id, val;

        if (!ida->Get(context, i).ToLocal(&id)
            || !source->Get(context, id).ToLocal(&val)) {
            break;
        }

        if (val->IsObject() && !val->IsFunction()) {
            v8::Local<v8::Value> oldval;

            if (!into->Get(context, id).ToLocal(&oldval)
                || !oldval->IsObject()) {
                (void)into->Set(context, id, val);
            } else {
                NidiumJS::CopyProperties(cx, val.As<v8::Object>(),
                                         oldval.As<v8::Object>());
            }
        } else {
            (void)into->Set(context, id, val);
        }
    }
}

int NidiumJS::LoadScriptReturn(v8::Isolate *cx,
                               const char *data,
                               size_t len,
                               const char *filename,
                               v8::Local<v8::Value> *ret)
{
    std::string func = "return (" + std::string(data, len) + ");";

    v8::Local<v8::Function> cf
        = JSUtils::CompileFunction(cx, filename, func.c_str(), func.length());

    if (cf.IsEmpty()) {
        ndm_logf(NDM_LOG_ERROR, "Nidium", "Can't load script %s", filename);
        return 0;
    }

    if (JSUtils::CallFunctionValue(cx, cx->GetCurrentContext()->Global(), cf,
                                   {}, ret)
        == false) {
        ndm_log(NDM_LOG_ERROR, "Nidium", "Got an error?"); /* or thread has ended */

        return 0;
    }

    return 1;
}

int NidiumJS::LoadScriptReturn(v8::Isolate *cx,
                               const char *filename,
                               v8::Local<v8::Value> *ret)
{
    int err;
    char *data;
    size_t len;

    File file(filename);

    if (!file.openSync("r", &err)) {
        return 0;
    }

    if ((len = file.readSync(file.getFileSize(), &data, &err)) <= 0) {
        return 0;
    }

    int r = NidiumJS::LoadScriptReturn(cx, data, len, filename, ret);

    free(data);

    return r;
}

int NidiumJS::LoadScriptContent(const char *data,
                                size_t len,
                                const char *filename)
{
    if (!len) {
        /* silently success */
        return 1;
    }

    v8::HandleScope scope(m_Cx);

    return this->evaluate(data, len, filename, nullptr) ? 1 : 0;
}

bool NidiumJS::evaluate(const char *data,
                        size_t len,
                        const char *filename,
                        v8::Local<v8::Value> *rval)
{
    JSAutoEntry entry(m_Cx);

    v8::Local<v8::Context> context = m_Cx->GetCurrentContext();
    v8::Local<v8::String> source;

    if (len > static_cast<size_t>(v8::String::kMaxLength)) {
        return JSUtils::ReportError(m_Cx, "%s is too long", filename);
    }

    /*
        V8 has a flag for this, which must be set before it starts. On the
        same line, for the lines of the errors.
    */
    if (m_JSStrictMode) {
        std::string strict = "'use strict';" + std::string(data, len);

        if (!v8::String::NewFromUtf8(m_Cx, strict.c_str(),
                                     v8::NewStringType::kNormal,
                                     static_cast<int>(strict.length()))
                 .ToLocal(&source)) {
            return JSUtils::ReportError(m_Cx, "%s is too long", filename);
        }
    } else if (!v8::String::NewFromUtf8(m_Cx, data, v8::NewStringType::kNormal,
                                        static_cast<int>(len))
                    .ToLocal(&source)) {
        return JSUtils::ReportError(m_Cx, "%s is too long", filename);
    }

    v8::ScriptOrigin origin(JSUtils::NewString(m_Cx, filename));
    v8::Local<v8::Script> script;
    v8::Local<v8::Value> result;

    /* V8 reports what is thrown here, when no JS is there to catch it */
    if (!v8::Script::Compile(context, source, &origin).ToLocal(&script)
        || !script->Run(context).ToLocal(&result)) {
        return false;
    }

    if (rval) {
        *rval = result;
    }

    return true;
}

char *NidiumJS::LoadScriptContentAndGetResult(const char *data,
                                              size_t len,
                                              const char *filename)
{
    if (!len) {
        return NULL;
    }

    v8::HandleScope scope(m_Cx);
    v8::Local<v8::Value> rval;

    if (!this->evaluate(data, len, filename, &rval)) {
        return NULL;
    }

    // e.g. Symbols & objects without toString()
    v8::Local<v8::String> rvalstr = JSUtils::ToString(m_Cx, rval);
    if (rvalstr.IsEmpty()) {
        return NULL;
    }

    JSAutoByteString cstr(m_Cx, rvalstr);

    return cstr.ptr() ? strdup(cstr.ptr()) : NULL;
}

bool NidiumJS::isCompilableUnit(const char *data, size_t len)
{
    v8::HandleScope scope(m_Cx);
    v8::TryCatch tc(m_Cx);
    v8::Local<v8::String> source;
    v8::Local<v8::Script> script;

    if (len > static_cast<size_t>(v8::String::kMaxLength)
        || !v8::String::NewFromUtf8(m_Cx, data, v8::NewStringType::kNormal,
                                    static_cast<int>(len))
                .ToLocal(&source)) {
        return true;
    }

    if (v8::Script::Compile(m_Cx->GetCurrentContext(), source)
            .ToLocal(&script)
        || tc.Message().IsEmpty()) {
        return true;
    }

    /* V8 doesn't tell an error at the end from the others, but by its message */
    JSAutoByteString message(m_Cx, tc.Message()->Get());

    if (!message.ptr()) {
        return true;
    }

    return strstr(message.ptr(), "Unexpected end of input") == nullptr
           && strstr(message.ptr(), "Unterminated template") == nullptr
           && strstr(message.ptr(), "missing ) after argument list") == nullptr;
}

int NidiumJS::LoadScript(const char *filename)
{
    int err;
    char *data;
    size_t len;

    File file(filename);

    if (!file.openSync("r", &err)) {
        return 0;
    }

    if ((len = file.readSync(file.getFileSize(), &data, &err)) <= 0) {
        return 0;
    }

    int ret = this->LoadScriptContent(data, len, filename);

    free(data);

    return ret;
}

int NidiumJS::LoadModule(const char *filename)
{
    return m_ModuleLoader && m_ModuleLoader->evaluateFile(filename) ? 1 : 0;
}

int NidiumJS::LoadModuleContent(const char *data,
                                size_t len,
                                const char *filename,
                                bool isInline)
{
    if (!len) {
        return 1;
    }

    return m_ModuleLoader
                   && m_ModuleLoader->evaluate(data, len, filename, isInline)
               ? 1
               : 0;
}

void NidiumJS::loadGlobalObjects()
{
    v8::HandleScope scope(m_Cx);

    JSFile::RegisterObject(m_Cx);
    JSSocket::RegisterObject(m_Cx);
    JSThread::RegisterObject(m_Cx);
    JSHTTP::RegisterObject(m_Cx);
    JSStream::RegisterObject(m_Cx);
    JSWebSocketServer::RegisterObject(m_Cx);
    JSWebSocket::RegisterObject(m_Cx);
    JSHTTPServer::RegisterObject(m_Cx);
    JSConsole::RegisterObject(m_Cx);
    JSFS::RegisterObject(m_Cx);
    JSDebug::RegisterObject(m_Cx);
#ifdef NIDIUM_CTYPES
    JSCTypes::RegisterObject(m_Cx);
#endif
    JSDB::RegisterObject(m_Cx);
    JSOS::RegisterObject(m_Cx);
    JSVM::RegisterObject(m_Cx);
    JSEvent::RegisterObject(m_Cx);

    m_ModuleLoader = new JSModuleLoader(m_Cx);
}


// }}}
} // namespace Binding
} // namespace Nidium
