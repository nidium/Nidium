/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSModuleLoader.h"
#include "Binding/JSThread.h"
#include "Binding/JSWeb.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <set>
#include <string.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/types.h>


#include "Binding/JSConsole.h"
#include "Binding/JSApi.h"

namespace Nidium {
namespace Binding {

struct nidium_thread_msg
{
    uint64_t *data;
    size_t nbytes;
};

// {{{ Thread management
#define NJS (NidiumJS::GetObject(cx))
static bool nidium_post_message(JSContext *cx, unsigned argc, JS::Value *vp);

static JSClass global_Thread_class
    = { "_GLOBALThread", JSCLASS_GLOBAL_FLAGS, &JS::DefaultGlobalClassOps };

static JSFunctionSpec glob_funcs_threaded[]
    = { JS_FN("send", nidium_post_message, 1, NIDIUM_JS_FNPROPS), JS_FS_END };

static bool JSThreadCallback(JSContext *cx)
{
    JSThread *nthread;

    if ((nthread = static_cast<JSThread *>(NidiumJS::GetContextPrivate(cx))) == NULL
        || nthread->m_MarkedStop) {
        return false;
    }
    return true;
}

JSObject *_CreateJSGlobal(JSContext *cx)
{
    JS::RealmOptions options;

    JS::RootedObject glob(
        cx, JS_NewGlobalObject(cx, &global_Thread_class, nullptr,
                               JS::DontFireOnNewGlobalHook, options));
    JSAutoRealm ac(cx, glob);
    JS::InitRealmStandardClasses(cx);
    JS_DefineDebuggerObject(cx, glob);
    JS_DefineFunctions(cx, glob, glob_funcs_threaded);
#ifdef NIDIUM_PRODUCT_FRONTEND
    /* What can't be imported here : the native modules linked into the application (the frontend has them) */
    JSModuleLoader::DefineNativeModule(cx, glob);
#endif
    JS_FireOnNewGlobalObject(cx, glob);

    return glob;
}

static void *nidium_thread(void *arg)
{
    JSThread *nthread = static_cast<JSThread *>(arg);

    JSContext *tcx = NidiumJS::CreateJSContext(nthread->m_Njs, nthread,
                                               nthread->m_ParentRuntime);

    if (tcx == NULL) {
        fprintf(stderr, "Failed to init JS context");
        return NULL;
    }

    JS_AddInterruptCallback(tcx, JSThreadCallback);

    nthread->m_JsCxLock.lock();
    nthread->m_JsCx = tcx;
    nthread->m_JsCxLock.unlock();

    // Otherwise stop() will interrupt the context
    if (!nthread->m_MarkedStop) {
        JS::RootedObject gbl(tcx, _CreateJSGlobal(tcx));
        if (gbl) {
            NidiumLocalContext::Get()->setMainGlobal(gbl);

            JSAutoRealm ar(tcx, gbl);
            JS::RootedValue rval(tcx, JS::NullValue());

            JSConsole::RegisterObject(tcx);

            /* URL, URLSearchParams, TextEncoder, TextDecoder */
            if (!JSWeb::RegisterObject(tcx, gbl)) {
                JSUtils::ReportPendingException(tcx);
            }

            /*
                JS::CompileFunction takes a function body.
                This is a hack in order to catch the arguments name, etc...

                function() {
                    (function (a) {
                        this.send("hello" + a);
                    }).apply(this, Array.prototype.slice.apply(arguments));
                };
            */
            std::string scoped
                = "return (" + nthread->m_JsFunction
                  + ").apply(this, Array.prototype.slice.apply(arguments));";

            JS::CompileOptions options(tcx);
            options.setFileAndLine(
                nthread->m_CallerFileName ? nthread->m_CallerFileName : "Thread",
                nthread->m_CallerLineNo);

            JS::RootedFunction cf(tcx,
                                  JSUtils::CompileFunction(tcx, options,
                                                           scoped.c_str(),
                                                           scoped.length()));

            JS::RootedValueVector arglst(tcx);
            bool ok = arglst.resize(nthread->m_Params.argc);

            for (int i = 0; i < nthread->m_Params.argc; i++) {
                JS::RootedValue arg(tcx);

                if (ok && JSUtils::ReadStructuredClone(
                              tcx, nthread->m_Params.argv[i],
                              nthread->m_Params.nbytes[i], &arg)) {
                    arglst[i].set(arg);
                }

                free(nthread->m_Params.argv[i]);
            }

            free(nthread->m_Params.argv);
            free(nthread->m_Params.nbytes);
            nthread->m_Params = { 0, NULL, NULL };

            if (cf && ok) {
                JSUtils::CallFunction(tcx, gbl, cf, arglst, &rval);
            } else {
                JSUtils::ReportPendingException(tcx);
            }

            nthread->onComplete(rval);
        }
    }

    nthread->m_JsCxLock.lock();
    nthread->m_JsCx = NULL;
    nthread->m_JsCxLock.unlock();

    NidiumJS::DestroyJSContext(tcx);

    return NULL;
}
// }}}

// {{{ JSThread
JSThread::JSThread()
    : m_ParentRuntime(NULL), m_JsCx(NULL),
      m_Njs(NULL), m_Params({ 0, NULL, NULL }),
      m_MarkedStop(false), m_Started(false), m_CallerFileName(NULL),
      m_CallerLineNo(0)
{
    /* cx hold the main context (caller) */
    /* jsCx hold the newly created context */
    m_Cx = NULL;
}

void JSThread::onMessage(const Core::SharedMessages::Message &msg)
{
    struct nidium_thread_msg *ptr;
    char prop[16];
    int ev = msg.event();
    static const char *eventName[2] = {"message", "complete"};

    ptr = static_cast<struct nidium_thread_msg *>(msg.dataPtr());
    memset(prop, 0, sizeof(prop));

    // unroot() may be called below
    JS::RootedObject self(m_Cx, m_Instance);
    JS::RootedValue inval(m_Cx, JS::NullValue());

    if (ev == kThread_Complete) {
        this->unroot();
    }

    if (ptr->data && !JSUtils::ReadStructuredClone(m_Cx, ptr->data, ptr->nbytes,
                                                   &inval)) {

        ndm_log(NDM_LOG_ERROR, "JSThread", "Failed to read input data (readMessage)");
        JS_ClearPendingException(m_Cx);

        free(ptr->data);
        delete ptr;
        return;
    }

    JS::RootedObject event(m_Cx, JSEvents::CreateEventObject(m_Cx));
    JS::RootedValue eventVal(m_Cx, JS::ObjectValue(*event));

    NIDIUM_JSOBJ_SET_PROP(event, "data", inval);

    this->fireJSEvent(eventName[ev], &eventVal);

    free(ptr->data);
    delete ptr;
}


void JSThread::onComplete(JS::HandleValue vp)
{
    /* Without data when the value can't be cloned */
    struct nidium_thread_msg *msg = new struct nidium_thread_msg{ nullptr, 0 };

    if (!JSUtils::WriteStructuredClone(m_JsCx, vp, &msg->data, &msg->nbytes)) {
        JSUtils::ReportPendingException(m_JsCx);
    }

    this->postMessage(msg, JSThread::kThread_Complete);
}


// Only used by the thread that owns the JSThread objects
static thread_local std::set<JSThread *> g_StartedThreads;

void JSThread::stop()
{
    m_MarkedStop = true;

    if (g_StartedThreads.erase(this) == 0) {
        return;
    }

    m_JsCxLock.lock();
    if (m_JsCx) {
        JS_RequestInterruptCallback(m_JsCx);
    }
    m_JsCxLock.unlock();

    pthread_join(m_ThreadHandle, NULL);

    // Not freed by the thread if it was stopped before its execution
    for (int i = 0; i < m_Params.argc; i++) {
        free(m_Params.argv[i]);
    }
    free(m_Params.argv);
    free(m_Params.nbytes);
    m_Params = { 0, NULL, NULL };
}

void JSThread::StopAll()
{
    while (!g_StartedThreads.empty()) {
        (*g_StartedThreads.begin())->stop();
    }
}

void JSThread::onMessageLost(const Core::SharedMessages::Message &msg)
{
    struct nidium_thread_msg *ptr
        = static_cast<struct nidium_thread_msg *>(msg.dataPtr());

    free(ptr->data);
    delete ptr;
}

JSThread::~JSThread()
{
    this->stop();
    /* What the thread sent and nobody will read */
    this->cleanupMessages();

    if (m_CallerFileName) {
        free(m_CallerFileName);
    }
}

bool JSThread::JS_start(JSContext *cx, JS::CallArgs &args)
{
    int argc = args.length();

    if (m_Started) {
        JS_ReportErrorUTF8(cx, "The thread has already been started");
        return false;
    }

    this->m_Params.argv
        = (argc ? (uint64_t **)malloc(sizeof(*this->m_Params.argv) * argc)
                : NULL);
    this->m_Params.nbytes
        = (argc ? (size_t *)malloc(sizeof(*this->m_Params.nbytes) * argc)
                : NULL);

    for (int i = 0; i < static_cast<int>(argc); i++) {
        if (!JSUtils::WriteStructuredClone(cx, args[i], &this->m_Params.argv[i],
                                           &this->m_Params.nbytes[i])) {

            return false;
        }
    }

    this->m_Params.argc = argc;

    if (pthread_create(&this->m_ThreadHandle, NULL, nidium_thread, this) != 0) {
        JS_ReportErrorUTF8(cx, "Failed to create the thread");
        return false;
    }

    m_Started = true;
    g_StartedThreads.insert(this);

    this->root();

    return true;
}

static bool nidium_post_message(JSContext *cx, unsigned argc, JS::Value *vp)
{
    uint64_t *datap;
    size_t nbytes;

    JSThread *nthread = static_cast<JSThread *>(NidiumJS::GetContextPrivate(cx));

    JS::CallArgs args = JS::CallArgsFromVp(argc, vp);

    if (!args.requireAtLeast(cx, "postMessage", 1)) {
        return false;
    }

    if (nthread == NULL || nthread->m_MarkedStop) {
        JS_ReportErrorUTF8(
            cx,
            "thread.send() Could not retrieve thread (or marked for stopping)");
        return false;
    }

    struct nidium_thread_msg *msg;

    if (!JSUtils::WriteStructuredClone(cx, args[0], &datap, &nbytes)) {
        return false;
    }

    msg = new struct nidium_thread_msg;

    msg->data   = datap;
    msg->nbytes = nbytes;

    nthread->postMessage(msg, JSThread::kThread_Message);

    return true;
}


JSThread * JSThread::Constructor(JSContext *cx, JS::CallArgs &args,
    JS::HandleObject obj)
{
    JS::RootedFunction nfn(cx, JS_ValueToFunction(cx, args[0]));
    JS::RootedString source(cx, nfn ? JS_DecompileFunction(cx, nfn) : nullptr);
    JSAutoByteString csource;

    if (!source || !csource.encodeUtf8(cx, source)) {
        if (!JS_IsExceptionPending(cx)) {
            JS_ReportErrorUTF8(cx, "Thread() expects a function (not a bound one)");
        }
        return nullptr;
    }

    JSThread *nthread = new JSThread();

    nthread->m_JsFunction    = csource.ptr();
    nthread->m_ParentRuntime = JS_GetRuntime(cx);
    nthread->m_Njs           = NJS;

    JS::AutoFilename af;
    if (JS::DescribeScriptedCaller(&af, cx, &nthread->m_CallerLineNo)
        && af.get()) {
        nthread->m_CallerFileName = strdup(af.get());
    }

    return nthread;
}

JSFunctionSpec *JSThread::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSThread, start, 0),
        JS_FS_END
    };

    return funcs;
}

void JSThread::RegisterObject(JSContext *cx)
{
    JSThread::ExposeClass<1>(cx, "Thread");
}
// }}}

} // namespace Binding
} // namespace Nidium
