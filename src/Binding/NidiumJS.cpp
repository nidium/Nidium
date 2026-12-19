/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/Utils.h"
#include "Binding/NidiumJS.h"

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
#include <string>
#include <thread>


#include "Binding/JSApi.h"
#include "Binding/NativeProfile.h"
#include "js/HelperThreadAPI.h"


#include "Binding/JSSocket.h"
#include "Binding/JSThread.h"
#include "Binding/JSHTTP.h"
#include "Binding/JSFile.h"
#include "Binding/JSModuleLoader.h"
#include "Binding/JSStream.h"
#include "Binding/JSWebSocket.h"
#include "Binding/JSWebSocketClient.h"
#include "Binding/JSHTTPServer.h"
#include "Binding/JSDebug.h"
#include "Binding/JSConsole.h"
#include "Binding/JSFS.h"
#include "Binding/JSDebugger.h"
#include "Binding/JSGlobal.h"
#include "Binding/JSDB.h"
#include "Binding/JSOS.h"
#include "Binding/JSVM.h"
#include "Binding/JSEvents.h"


#include "Binding/ThreadLocalContext.h"

#ifndef NIDIUM_DISABLE_WINDOW_GLOBAL
  #include "Binding/JSWindow.h"
#endif

#include "Core/Context.h"

#if defined(MOZ_ASAN) || (defined(DEBUG) && !defined(XP_WIN))
static const size_t gMaxStackSize = 2 * 128 * sizeof(size_t) * 1024;
#else
static const size_t gMaxStackSize = 128 * sizeof(size_t) * 1024;
#endif

using namespace Nidium::Core;
using namespace Nidium::IO;

extern class Nidium::Binding::NidiumJS *g_nidiumjs;

namespace Nidium {
namespace Binding {

// {{{ Preamble

static pthread_key_t gAPE;
static pthread_key_t gJS;

JSStructuredCloneCallbacks *NidiumJS::m_JsScc = NULL;

/*
    Used by SpiderMonkey to report the exceptions thrown by the hooks of a Debugger
*/
struct ScriptEnvironmentPreparer : public js::ScriptEnvironmentPreparer
{
    void invoke(JS::HandleObject global, Closure &closure) override
    {
        JSContext *cx = NidiumLocalContext::Get()->cx;
        JSAutoRealm ar(cx, global);

        closure(cx);

        JSUtils::ReportPendingException(cx);
    }
};

/*
    Private data of a JSContext
*/
struct ContextPrivate
{
    ContextPrivate(JSContext *cx, NidiumJS *njs, void *data)
        : njs(njs), data(data), rejections(new JS::PersistentRootedObjectVector(cx))
    {
    }

    NidiumJS *njs;
    void *data;
    std::unique_ptr<JS::PersistentRootedObjectVector> rejections;
    ScriptEnvironmentPreparer preparer;
};


void NidiumJS::gc()
{
    JS_GC(m_Cx);
}

/*
    Called by the main loop at each of its ticks.

    The objects of nidium own things the engine knows nothing about (surfaces
    on the GPU, sockets, files...) : they are only released by a collection,
    which the engine wouldn't start before the JS heap itself grows a lot.
    So one is started regularly, unless no JS code ran since the last one : an
    idle application has nothing new to collect.

    Collections are incremental : each call runs a slice of at most
    NIDIUM_GC_SLICE_MS, whoever started the collection (the engine does when
    the heap grows). Returns true while one is in progress : call it again
    soon.

    Once the application stayed idle for NIDIUM_GC_SHRINK_IDLE_MS, one
    shrinking collection runs : it compacts the heap and gives the free
    memory back, but also discards the compiled code, hence not while the
    application runs.

    NIDIUM_NO_INCREMENTAL_GC=1 runs each collection in one go, as before.
*/
bool NidiumJS::maybeGC()
{
    JS::SliceBudget budget{JS::TimeBudget(NIDIUM_GC_SLICE_MS)};

    if (JS::IsIncrementalGCInProgress(m_Cx)) {
        /* Nothing to do while it waits for its background threads */
        if (JS::IncrementalGCHasForegroundWork(m_Cx)) {
            JS::PrepareForIncrementalGC(m_Cx);
            JS::IncrementalGCSlice(m_Cx, JS::GCReason::INTER_SLICE_GC, budget);
        }

        return JS::IsIncrementalGCInProgress(m_Cx);
    }

    uint64_t entryCount = JSAutoEntry::Count();
    uint64_t now        = Core::Utils::GetTick(true);
    JS::GCOptions options;

    if (entryCount != m_GCEntryCount) {
        if (now - m_GCTime < NIDIUM_GC_PERIOD_MS) {
            return false;
        }

        options    = JS::GCOptions::Normal;
        m_GCShrunk = false;
    } else if (!m_GCShrunk && now - m_GCTime >= NIDIUM_GC_SHRINK_IDLE_MS) {
        options    = JS::GCOptions::Shrink;
        m_GCShrunk = true;
    } else {
        return false;
    }

    m_GCTime       = now;
    m_GCEntryCount = entryCount;

    JS::PrepareForFullGC(m_Cx);
    /* Runs it all at once when incremental collections are disabled */
    JS::StartIncrementalGC(m_Cx, options, JS::GCReason::API, budget);

    return JS::IsIncrementalGCInProgress(m_Cx);
}


// Max size of the source of a function in a structured clone
static const uint32_t kMaxFunctionSize = 64 * 1024 * 1024;

JSObject *NidiumJS::readStructuredCloneOp(JSContext *cx,
                                          JSStructuredCloneReader *r,
                                          const JS::CloneDataPolicy &policy,
                                          uint32_t tag,
                                          uint32_t data,
                                          void *closure)
{
    NidiumJS *js = static_cast<NidiumJS *>(closure);

    switch (tag) {
        case kSctag_Function: {
            const char pre[] = "return (";
            const char end[]
                = ").apply(this, Array.prototype.slice.apply(arguments));";

            // |data| can be anything if the serialized data is corrupted
            if (data > kMaxFunctionSize) {
                JS_ReportErrorUTF8(cx, "Invalid function in serialized data");
                return NULL;
            }

            std::string source(data, '\0');
            if (!JS_ReadBytes(r, &source[0], data)) {
                return NULL;
            }

            source = pre + source + end;

            JS::CompileOptions options(cx);
            JS::RootedFunction cf(cx,
                JSUtils::CompileFunction(cx, options, source.c_str(), source.length()));

            if (!cf) {
                /*
                    We don't want "JS_CompileFunction" to repport error
                */
                if (JS_IsExceptionPending(cx)) {
                    JS_ClearPendingException(cx);
                }
                return JS_NewPlainObject(cx);
            }

            return JS_GetFunctionObject(cf);
        }
        case kSctag_Hidden: {
            uint8_t nullbyte;
            if (data != 1) {
                JS_ReportErrorUTF8(cx, "Invalid object in serialized data");
                return NULL;
            }
            if (!JS_ReadBytes(r, &nullbyte, 1)) {
                return NULL;
            }
            return JS_NewPlainObject(cx);
        }
        default: {
            ReadStructuredCloneOp op;
            if (js && (op = js->getReadStructuredCloneAddition())) {
                return op(cx, r, policy, tag, data, closure);
            }
        }
    }

    return JS_NewPlainObject(cx);
}

bool NidiumJS::writeStructuredCloneOp(JSContext *cx,
                                      JSStructuredCloneWriter *w,
                                      JS::HandleObject obj,
                                      bool *sameProcessScopeRequired,
                                      void *closure)
{
    JS::RootedValue vobj(cx, JS::ObjectValue(*obj));
    JSType type  = JS_TypeOfValue(cx, vobj);
    NidiumJS *js = static_cast<NidiumJS *>(closure);

    switch (type) {
        /* Serialize function into a string */
        case JSTYPE_FUNCTION: {

            // Bound functions and proxies are callable, but have no source
            JS::RootedFunction fun(cx, JS_GetObjectFunction(obj));
            if (!fun) {
                JS_ReportErrorUTF8(cx, "Bound functions and proxies can't be cloned");
                return false;
            }

            JS::RootedString func(cx, JS_DecompileFunction(cx, fun));
            if (!func) {
                return false;
            }

            JSAutoByteString cfunc;
            if (!cfunc.encodeUtf8(cx, func)) {
                return false;
            }
            size_t flen = cfunc.length();
            if (flen > kMaxFunctionSize) {
                JS_ReportErrorUTF8(cx, "The function is too big to be cloned");
                return false;
            }

            return JS_WriteUint32Pair(w, kSctag_Function, flen)
                   && JS_WriteBytes(w, cfunc.ptr(), flen);
        }
        default: {
            if (js && type == JSTYPE_OBJECT) {

                WriteStructuredCloneOp op;
                if ((op = js->getWriteStructuredCloneAddition())
                    && op(cx, w, obj, sameProcessScopeRequired, closure)) {

                    return true;
                }
            }
            const uint8_t nullbyte = '\0';

            return JS_WriteUint32Pair(w, kSctag_Hidden, 1)
                   && JS_WriteBytes(w, &nullbyte, 1);
        }
    }
}


NidiumJS *NidiumJS::GetObject(JSContext *cx)
{
    if (cx == NULL) {
        return g_nidiumjs;
    }

    ContextPrivate *priv
        = static_cast<ContextPrivate *>(JS_GetContextPrivate(cx));

    return priv ? priv->njs : nullptr;
}

void *NidiumJS::GetContextPrivate(JSContext *cx)
{
    ContextPrivate *priv
        = static_cast<ContextPrivate *>(JS_GetContextPrivate(cx));

    return priv ? priv->data : nullptr;
}

void NidiumJS::SetContextPrivate(JSContext *cx, void *data)
{
    static_cast<ContextPrivate *>(JS_GetContextPrivate(cx))->data = data;
}

// {{{ Promises
/*
    Called when a Promise is rejected while it has no handler, and when a handler
    is added to such Promise.
*/
/*
    NIDIUM_NATIVE_PROFILE : the time of the GC is a row of its own, and isn't counted in the
    self time of the JS that was running when it happened (a slice of a major GC, a collection
    of the nursery)
*/
static void profileGCSlice(JSContext *cx,
                           JS::GCProgress progress,
                           const JS::GCDescription &desc)
{
    if (progress == JS::GC_SLICE_BEGIN) {
        NativeProfile::Begin("the GC: a slice of a major one");
    } else if (progress == JS::GC_SLICE_END) {
        NativeProfile::End();
    }
}

static void profileGCNursery(JSContext *cx,
                             JS::GCNurseryProgress progress,
                             JS::GCReason reason,
                             void *data)
{
    if (progress == JS::GCNurseryProgress::GC_NURSERY_COLLECTION_START) {
        NativeProfile::Begin("the GC: the nursery");
    } else {
        NativeProfile::End();
    }
}

static void promiseRejectionTracker(JSContext *cx,
                                    bool mutedErrors,
                                    JS::HandleObject promise,
                                    JS::PromiseRejectionHandlingState state,
                                    void *data)
{
    ContextPrivate *priv = static_cast<ContextPrivate *>(data);

    if (state == JS::PromiseRejectionHandlingState::Unhandled) {
        (void)priv->rejections->append(promise);
        return;
    }

    for (size_t i = 0; i < priv->rejections->length(); i++) {
        if ((*priv->rejections)[i] == promise) {
            (*priv->rejections)[i].set(nullptr);
        }
    }
}

void NidiumJS::ReportUnhandledRejections(JSContext *cx)
{
    ContextPrivate *priv
        = static_cast<ContextPrivate *>(JS_GetContextPrivate(cx));

    if (!priv) {
        return;
    }

    // The list may grow while an error is converted to a string
    for (size_t i = 0; i < priv->rejections->length(); i++) {
        JS::RootedObject promise(cx, (*priv->rejections)[i]);
        if (!promise) {
            continue;
        }

        JSAutoRealm ar(cx, promise);
        JS::RootedValue reason(cx, JS::GetPromiseResult(promise));

        JS_SetPendingException(cx, reason);
        JSUtils::ReportPendingException(cx, promise);
    }

    priv->rejections->clear();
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

JSObject *NidiumJS::CreateJSGlobal(JSContext *cx, NidiumJS *njs)
{
    JS::RealmOptions options;
    /*
        A collection keeps the compiled code of this realm. The engine throws it
        away at each collection that isn't started from JS (all the ones of
        maybeGC(), every few seconds), with what it learned about each script :
        everything then runs interpreted until it's compiled again. The
        shrinking collection of an idle application still discards it.
    */
    options.creationOptions().setPreserveJitCode(true);
    JSClass *jsglobal;

    // The debugger can't be in the compartment of its debuggee
    options.creationOptions().setNewCompartmentAndZone();

#ifndef NIDIUM_DISABLE_WINDOW_GLOBAL
    jsglobal = JSWindow::GetJSClass();
#else
    jsglobal = JSGlobal::GetJSClass();
#endif

    JS::RootedObject glob(cx,
        JS_NewGlobalObject(cx, jsglobal, nullptr,
                                                 JS::DontFireOnNewGlobalHook,
                                                 options));

    JSAutoRealm ac(cx, glob);

    JS::InitRealmStandardClasses(cx);
#ifdef JS_HAS_CTYPES
    /* An engine without it (iOS, where nothing loads a library) has no ctypes */
    JS::InitCTypesClass(cx, glob);
#endif

    JSGlobal::RegisterObject(cx, glob, njs);
#ifdef NIDIUM_PRODUCT_FRONTEND
    /* (import works here : nativeModule() is there for the code that runs in a Thread too) */
    JSModuleLoader::DefineNativeModule(cx, glob);
#endif

    JS_FireOnNewGlobalObject(cx, glob);

    return glob;
}

JSContext *NidiumJS::CreateJSContext(NidiumJS *njs, void *data, JSRuntime *parent)
{
    NidiumJS::Init();

    JSContext *cx = JS_NewContext(JS::DefaultHeapMaxBytes, parent);
    if (!cx) {
        return nullptr;
    }

    size_t stackSize = gMaxStackSize;
#ifdef __APPLE__
    // Only 512KB by default for the secondary threads
    size_t threadStackSize = pthread_get_stacksize_np(pthread_self());
    if (stackSize > threadStackSize / 2) {
        stackSize = threadStackSize / 2;
    }
#endif

    JS_SetNativeStackQuota(cx, stackSize);

#ifdef ENABLE_PORTABLE_BASELINE_INTERP
    /*
        An engine without JIT (NIDIUM_JS_PBL, iOS) : what is called often is run by its portable
        baseline interpreter, which keeps the inline caches. It's off unless asked.
        NIDIUM_NO_PBL=1 leaves everything to the interpreter, to compare.
    */
    if (!getenv("NIDIUM_NO_PBL")) {
        JS_SetGlobalJitCompilerOption(
            cx, JSJITCOMPILER_PORTABLE_BASELINE_ENABLE, 1);
    }
#endif

    // Let the hooks of a Debugger call the functions of its debuggee
    JS::ContextOptionsRef(cx).setThrowOnDebuggeeWouldRun(false);
    JS_SetGCParameter(cx, JSGC_MAX_BYTES, 0xffffffff);
    JS_SetGCParameter(cx, JSGC_PER_ZONE_GC_ENABLED, 1);
    JS_SetGCParameter(cx, JSGC_SLICE_TIME_BUDGET_MS, 5);
    if (NativeProfile::s_Enabled) {
        JS::SetGCSliceCallback(cx, profileGCSlice);
        JS::AddGCNurseryCollectionCallback(cx, profileGCNursery, nullptr);
    }

    if (!js::UseInternalJobQueues(cx) || !JS::InitSelfHostedCode(cx)) {
        JS_DestroyContext(cx);
        return nullptr;
    }

    ContextPrivate *priv = new ContextPrivate(cx, njs, data);

    JS_SetContextPrivate(cx, priv);
    js::SetScriptEnvironmentPreparer(cx, &priv->preparer);
    JS::SetPromiseRejectionTrackerCallback(cx, promiseRejectionTracker, priv);
    JSModuleLoader::InstallHooks(cx);
    JS::SetWarningReporter(cx, [](JSContext *cx, JSErrorReport *report) {
        reportError(cx, report->message().c_str(), report);
    });

    NidiumLocalContext::InitJSThread(cx);

    return cx;
}

void NidiumJS::DestroyJSContext(JSContext *cx)
{
    NidiumLocalContext::Get()->shutdown();

    ContextPrivate *priv
        = static_cast<ContextPrivate *>(JS_GetContextPrivate(cx));

    // Objects are finalized by JS_DestroyContext(), they may use the private
    // data but nothing must be rooted anymore.
    JS::SetPromiseRejectionTrackerCallback(cx, nullptr);
    priv->rejections.reset();

    JS_DestroyContext(cx);

    delete priv;
}


// {{{ Helper threads
/*
    The threads the engine does its work in the background with (parsing,
    collections, compilations) are nidium's, not the pool of the engine : its
    threads ask for a stack of 2 MB minus 8 KB, which iOS refuses (a stack is a
    whole number of its pages, of 16 KB), and Gecko gives its own threads too.
    The engine calls Dispatch() with its lock held : the task is only queued.
*/
class HelperThreadPool
{
public:
    static void Start()
    {
        unsigned count = std::max(2u, std::thread::hardware_concurrency());

        for (unsigned i = 0; i < count; i++) {
            pthread_attr_t attrs;
            pthread_t thread;

            pthread_attr_init(&attrs);
            pthread_attr_setstacksize(&attrs, kStackSize);

            if (pthread_create(&thread, &attrs, HelperThreadPool::Run, nullptr) == 0) {
                pthread_detach(thread);
            } else {
                count = i;
            }

            pthread_attr_destroy(&attrs);
        }

        if (count > 0) {
            JS::SetHelperThreadTaskCallback(HelperThreadPool::Dispatch, count, kStackSize);
        }
    }

private:
    /* A whole number of pages, whatever their size */
    static const size_t kStackSize = 2048 * 1024;

    static std::mutex &Lock()
    {
        static std::mutex lock;
        return lock;
    }
    static std::condition_variable &Waiting()
    {
        static std::condition_variable waiting;
        return waiting;
    }
    static std::deque<JS::HelperThreadTask *> &Tasks()
    {
        static std::deque<JS::HelperThreadTask *> tasks;
        return tasks;
    }

    static void Dispatch(JS::HelperThreadTask *task)
    {
        {
            std::lock_guard<std::mutex> lock(Lock());
            Tasks().push_back(task);
        }
        Waiting().notify_one();
    }

    static void *Run(void *arg)
    {
#ifdef __APPLE__
        pthread_setname_np("JS Helper");
#else
        pthread_setname_np(pthread_self(), "JS Helper");
#endif
        for (;;) {
            JS::HelperThreadTask *task;
            {
                std::unique_lock<std::mutex> lock(Lock());
                Waiting().wait(lock, [] { return !Tasks().empty(); });
                task = Tasks().front();
                Tasks().pop_front();
            }
            JS::RunHelperThreadTask(task);
        }

        return nullptr;
    }
};
// }}}

void NidiumJS::Init()
{
    static bool _alreadyInit = false;
    if (!_alreadyInit) {
        /*
            NIDIUM_NO_JIT=1 : the engine compiles nothing to machine code, as where a process
            can't have memory it both writes and runs (iOS). No baseline interpreter, no
            compiler, no compiled regular expressions, no WebAssembly : the interpreter of
            bytecode alone. To see what an application costs there.
        */
        if (getenv("NIDIUM_NO_JIT")) {
            JS::DisableJitBackend();
        }

        if (!JS_Init()) {
            fprintf(stderr, "Failed to init JSAPI (JS_Init())\n");
            return;
        }

        /* Before the first context, which starts them */
        HelperThreadPool::Start();

        _alreadyInit = true;
    }
}

void reportError(JSContext *cx, const char *message, JSErrorReport *report)
{
    NidiumJS *js  = NidiumJS::GetObject(cx);
    Context *nctx = nullptr;
    JS::RootedObject global(cx, JS::CurrentGlobalOrNull(cx));

    if (js == nullptr) {
        printf("Error reporter failed (wrong JSContext?) (%s:%d > %s)\n",
               report ? report->filename.c_str() : "", report ? report->lineno : 0,
               message);
        return;
    }

    nctx = js->getContext();

    if (!report) {
        nctx->vlog("%s\n", message);
        return;
    }

    // Errors can be reported by several threads : log everything at once
    std::string out;

    std::string prefix;
    if (report->filename) {
        prefix = std::string(report->filename.c_str()) + ":";
    }

    if (report->lineno) {
        prefix += std::to_string(report->lineno) + ":"
                  + std::to_string(report->column.oneOriginValue()) + " ";
    }

    if (report->isWarning()) {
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

    if (const char16_t* linebuf = report->linebuf()) {
        size_t n = report->linebufLength();

        out += ":\n";
        out += prefix;

        JS::UniqueChars line(
            JS::CharsToNewUTF8CharsZ(cx, mozilla::Range<const char16_t>(linebuf, n)).c_str());
        out += line ? line.get() : "";

        // linebuf usually ends with a newline. If not, add one here.
        if (n == 0 || linebuf[n-1] != '\n')
            out += "\n";

        out += prefix;

        n = report->tokenOffset();
        for (size_t i = 0, j = 0; i < n; i++) {
            if (linebuf[i] == '\t') {
                for (size_t k = (j + 8) & ~7; j < k; j++)
                    out += ".";
                continue;
            }
            out += ".";
            j++;
        }
        out += "^";
    }

    out += "\n";

    nctx->log(out.c_str());
}

NidiumJS::NidiumJS(ape_global *net, Context *context)
    : m_JSStrictMode(false), m_Context(context)
{
    m_StructuredCloneAddition.read  = NULL;
    m_StructuredCloneAddition.write = NULL;

    m_Net = NULL;

    m_RootedObj = hashtbl_init(APE_HASH_INT);

    NidiumJS::InitNet(net);

    pthread_key_create(&gJS, NULL);
    pthread_setspecific(gJS, this);

    NidiumJS::Init();
    NidiumLocalContext::Init();

    if ((m_Cx = NidiumJS::CreateJSContext(this, net)) == NULL) {
        printf("Failed to init JS context\n");
        exit(1);
    }

    /*
        Collections run in slices, see maybeGC(). Only for this context : it's
        the one whose slices are run by the loop (the engine alone only runs
        them when the script allocates).
    */
    JS_SetGCParameter(m_Cx, JSGC_INCREMENTAL_GC_ENABLED,
                      getenv("NIDIUM_NO_INCREMENTAL_GC") == nullptr);

    JS::RootedObject gbl(m_Cx, NidiumJS::CreateJSGlobal(m_Cx, this));

    NidiumLocalContext::Get()->setMainGlobal(gbl);

    m_OldRealm = JS::EnterRealm(m_Cx, gbl);

    if (NidiumJS::m_JsScc == NULL) {
        NidiumJS::m_JsScc              = new JSStructuredCloneCallbacks();
        NidiumJS::m_JsScc->read        = NidiumJS::readStructuredCloneOp;
        NidiumJS::m_JsScc->write       = NidiumJS::writeStructuredCloneOp;
        NidiumJS::m_JsScc->reportError = NULL;
    }

    this->bindNetObject(net);
}


NidiumJS::~NidiumJS()
{
    ape_global *net
        = static_cast<ape_global *>(NidiumJS::GetContextPrivate(m_Cx));

    // Nothing must be rooted by the timers
    NidiumLocalContext::Get()->shutdown();

    /* clear all non protected timers */
    APE_timers_destroy_unprotected(net);

    JSThread::StopAll();

    /* It has roots */
    delete m_ModuleLoader;
    m_ModuleLoader = nullptr;

    JS::LeaveRealm(m_Cx, m_OldRealm);

    NidiumJS::DestroyJSContext(m_Cx);

    pthread_setspecific(gJS, NULL);

    hashtbl_free(m_RootedObj);
}


void NidiumJS::bindNetObject(ape_global *net)
{
    NidiumJS::SetContextPrivate(m_Cx, net);
    m_Net = net;

    // NidiumFileIO *io = new NidiumFileIO("/tmp/foobar", this, net);
    // io->open();
}

void NidiumJS::CopyProperties(JSContext *cx,
                              JS::HandleObject source,
                              JS::MutableHandleObject into)
{

    JS::Rooted<JS::IdVector> ida(cx, JS::IdVector(cx));

    JS_Enumerate(cx, source, &ida);

    for (size_t i = 0; i < ida.length(); i++) {
        JS::RootedId id(cx, ida[i]);

        JS::RootedValue val(cx);
        if (!JS_GetPropertyById(cx, source, id, &val)) {
            break;
        }
        /* TODO : has own property */
        switch (JS_TypeOfValue(cx, val)) {
            case JSTYPE_OBJECT: {
                JS::RootedValue oldval(cx);

                if (!JS_GetPropertyById(cx, into, id, &oldval)
                    || oldval.isNullOrUndefined() || oldval.isPrimitive()) {
                    JS_SetPropertyById(cx, into, id, val);
                } else {
                    JS::RootedObject oldvalobj(cx, &oldval.toObject());
                    JS::RootedObject newvalobj(cx, &val.toObject());
                    NidiumJS::CopyProperties(cx, newvalobj, &oldvalobj);
                }
                break;
            }
            default:
                JS_SetPropertyById(cx, into, id, val);
                break;
        }
    }
}

int NidiumJS::LoadScriptReturn(JSContext *cx,
                               const char *data,
                               size_t len,
                               const char *filename,
                               JS::MutableHandleValue ret)
{
    JS::RootedObject gbl(cx, JS::CurrentGlobalOrNull(cx));

    std::string func = "return (" + std::string(data, len) + ");";

    JS::CompileOptions options(cx);
    options.setFileAndLine(filename, 1);

    JS::RootedFunction cf(
        cx, JSUtils::CompileFunction(cx, options, func.c_str(), func.length()));

    if (!cf) {
        JSUtils::ReportPendingException(cx);
        ndm_logf(NDM_LOG_ERROR, "Nidium", "Can't load script %s", filename);
        return 0;
    }

    if (JSUtils::CallFunction(cx, gbl, cf, JS::HandleValueArray::empty(), ret)
        == false) {
        ndm_log(NDM_LOG_ERROR, "Nidium", "Got an error?"); /* or thread has ended */

        return 0;
    }

    return 1;
}

int NidiumJS::LoadScriptReturn(JSContext *cx,
                               const char *filename,
                               JS::MutableHandleValue ret)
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
                                const char *filename,
                                JS::HandleObject scope)
{
    if (!len) {
        /* silently success */
        return 1;
    }
    return this->evaluate(data, len, filename, scope, nullptr) ? 1 : 0;
}

bool NidiumJS::evaluate(const char *data,
                        size_t len,
                        const char *filename,
                        JS::HandleObject scope,
                        JS::MutableHandleValue *rval)
{
    JSAutoEntry entry(m_Cx);

    JS::CompileOptions options(m_Cx);
    options.setFileAndLine(filename, 1)
        .setNoScriptRval(rval == nullptr)
        .setNonSyntacticScope(scope != nullptr);

    if (m_JSStrictMode) {
        options.setForceStrictMode();
    }

    JS::EnvironmentChain envChain(m_Cx, JS::SupportUnscopables::No);
    if (scope && !envChain.append(scope)) {
        return false;
    }

    JS::SourceText<mozilla::Utf8Unit> source;
    if (!source.init(m_Cx, data, len, JS::SourceOwnership::Borrowed)) {
        JSUtils::ReportPendingException(m_Cx);
        return false;
    }

    JS::RootedScript script(m_Cx, JS::Compile(m_Cx, options, source));
    JS::RootedValue ignored(m_Cx);
    JS::MutableHandleValue result = rval ? *rval : &ignored;

    // An empty EnvironmentChain is not allowed
    if (!script
        || !(envChain.empty()
                 ? JS_ExecuteScript(m_Cx, script, result)
                 : JS_ExecuteScript(m_Cx, envChain, script, result))) {
        JSUtils::ReportPendingException(m_Cx);
        return false;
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

    JS::RootedValue rval(m_Cx);
    JS::MutableHandleValue rvalHandle(&rval);

    if (!this->evaluate(data, len, filename, nullptr, &rvalHandle)) {
        return NULL;
    }

    JS::RootedString rvalstr(m_Cx, JS::ToString(m_Cx, rval));
    JSAutoByteString cstr;

    // e.g. Symbols & objects without toString()
    if (!rvalstr || !cstr.encodeUtf8(m_Cx, rvalstr)) {
        JSUtils::ReportPendingException(m_Cx);
        return NULL;
    }

    return strdup(cstr.ptr());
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
    JSDebuggerCompartment::RegisterObject(m_Cx);
    JSDB::RegisterObject(m_Cx);
    JSOS::RegisterObject(m_Cx);
    JSVM::RegisterObject(m_Cx);
    JSEvent::RegisterObject(m_Cx);

    m_ModuleLoader = new JSModuleLoader(m_Cx);
}


// }}}
} // namespace Binding
} // namespace Nidium
