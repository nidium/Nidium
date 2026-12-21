/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSModuleLoader.h"
#include "Binding/JSThread.h"
#include "Binding/JSWeb.h"
#include "Binding/JSCrypto.h"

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
static bool nidium_post_message(v8::Isolate *cx, JSCallArgs &args);

static JSFunctionSpec glob_funcs_threaded[]
    = { JS_FN("send", JSNativeCall<nidium_post_message>, 1, NIDIUM_JS_FNPROPS),
        JS_FS_END };

static void nidium_thread_run(JSThread *nthread, v8::Isolate *tcx)
{
    v8::HandleScope scope(tcx);
    v8::Local<v8::Context> context = v8::Context::New(tcx);

    if (context.IsEmpty()) {
        return;
    }

    v8::Context::Scope cs(context);
    v8::Local<v8::Object> gbl = context->Global();

    NidiumLocalContext::Get()->setMainContext(context);
#ifdef NIDIUM_PRODUCT_FRONTEND
    /* What can't be imported here : the native modules linked into the application (the frontend has them) */
    JSModuleLoader::DefineNativeModule(tcx, gbl);
#endif

    v8::Local<v8::Value> rval = v8::Null(tcx);

    JSUtils::DefineFunctions(tcx, gbl, glob_funcs_threaded);
    JSConsole::RegisterObject(tcx);

    /* URL, URLSearchParams, TextEncoder, TextDecoder */
    JSWeb::RegisterObject(tcx, gbl);

    /* crypto, Crypto, SubtleCrypto, CryptoKey */
    JSCrypto::RegisterObject(tcx, gbl);

    /*
        A function is compiled from its body.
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

    v8::Local<v8::Function> cf = JSUtils::CompileFunction(
        tcx, nthread->m_CallerFileName ? nthread->m_CallerFileName : "Thread",
        scoped.c_str(), scoped.length(), {}, nthread->m_CallerLineNo);

    std::vector<v8::Local<v8::Value>> arglst(nthread->m_Params.argc);

    for (int i = 0; i < nthread->m_Params.argc; i++) {
        v8::Local<v8::Value> arg;

        if (JSUtils::ReadStructuredClone(tcx, nthread->m_Params.argv[i],
                                         nthread->m_Params.nbytes[i], &arg)) {
            arglst[i] = arg;
        } else {
            arglst[i] = v8::Undefined(tcx);
        }

        free(nthread->m_Params.argv[i]);
    }

    free(nthread->m_Params.argv);
    free(nthread->m_Params.nbytes);
    nthread->m_Params = { 0, NULL, NULL };

    /* What it throws is reported when the call ends : nothing called it */
    if (!cf.IsEmpty()) {
        JSUtils::CallFunctionValue(tcx, gbl, cf, arglst, &rval);
    }

    if (rval.IsEmpty()) {
        rval = v8::Null(tcx);
    }

    nthread->onComplete(rval);
}

static void *nidium_thread(void *arg)
{
    JSThread *nthread = static_cast<JSThread *>(arg);

    v8::Isolate *tcx = NidiumJS::CreateJSContext(nthread->m_Njs, nthread);

    if (tcx == NULL) {
        fprintf(stderr, "Failed to init JS context");
        return NULL;
    }

    nthread->m_JsCxLock.lock();
    nthread->m_JsCx = tcx;
    nthread->m_JsCxLock.unlock();

    // Otherwise stop() ended what the isolate was going to run
    if (!nthread->m_MarkedStop) {
        nidium_thread_run(nthread, tcx);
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
    : m_JsCx(NULL),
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
    v8::Local<v8::Object> self = m_Instance;
    v8::Local<v8::Value> inval = v8::Null(m_Cx);

    if (ev == kThread_Complete) {
        this->unroot();
    }

    bool read = true;

    if (ptr->data) {
        JSAutoCatch tc(m_Cx);

        read = JSUtils::ReadStructuredClone(m_Cx, ptr->data, ptr->nbytes, &inval);
    }

    if (!read) {
        ndm_log(NDM_LOG_ERROR, "JSThread", "Failed to read input data (readMessage)");

        free(ptr->data);
        delete ptr;
        return;
    }

    v8::Local<v8::Object> event = JSEvents::CreateEventObject(m_Cx);
    v8::Local<v8::Value> eventVal = event;

    NIDIUM_JSOBJ_SET_PROP(event, "data", inval);

    this->fireJSEvent(eventName[ev], eventVal);

    free(ptr->data);
    delete ptr;
}


void JSThread::onComplete(v8::Local<v8::Value> vp)
{
    /* Without data when the value can't be cloned */
    struct nidium_thread_msg *msg = new struct nidium_thread_msg{ nullptr, 0 };

    /* What can't be cloned was reported : nothing called this */
    if (!JSUtils::WriteStructuredClone(m_JsCx, vp, &msg->data, &msg->nbytes)) {
        msg->data   = nullptr;
        msg->nbytes = 0;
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
        /* The only thing another thread may ask an isolate */
        m_JsCx->TerminateExecution();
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

bool JSThread::JS_start(v8::Isolate *cx, JSCallArgs &args)
{
    int argc = args.length();

    if (m_Started) {
        JSUtils::ReportError(cx, "The thread has already been started");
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
        JSUtils::ReportError(cx, "Failed to create the thread");
        return false;
    }

    m_Started = true;
    g_StartedThreads.insert(this);

    this->root();

    return true;
}

static bool nidium_post_message(v8::Isolate *cx, JSCallArgs &args)
{
    uint64_t *datap;
    size_t nbytes;

    JSThread *nthread = static_cast<JSThread *>(NidiumJS::GetContextPrivate(cx));

    if (!args.requireAtLeast(cx, "postMessage", 1)) {
        return false;
    }

    if (nthread == NULL || nthread->m_MarkedStop) {
        JSUtils::ReportError(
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


JSThread * JSThread::Constructor(v8::Isolate *cx, JSCallArgs &args,
    v8::Local<v8::Object> obj)
{
    v8::Local<v8::String> source;

    /* The source of a bound function, or of a native one, is "[native code]" */
    if (!args[0]->IsFunction()
        || args[0].As<v8::Function>()->ScriptId() == v8::UnboundScript::kNoScriptId
        || !args[0].As<v8::Function>()->GetBoundFunction()->IsUndefined()
        || !args[0]
                .As<v8::Function>()
                ->FunctionProtoToString(cx->GetCurrentContext())
                .ToLocal(&source)) {
        if (!JSUtils::IsExceptionPending(cx)) {
            JSUtils::ReportError(cx, "Thread() expects a function (not a bound nor a native one)");
        }
        return nullptr;
    }

    JSAutoByteString csource(cx, source);

    JSThread *nthread = new JSThread();

    nthread->m_JsFunction    = csource.ptr();
    nthread->m_Njs           = NJS;

    v8::Local<v8::StackTrace> stack = v8::StackTrace::CurrentStackTrace(cx, 1);

    if (stack->GetFrameCount() > 0) {
        v8::Local<v8::StackFrame> caller = stack->GetFrame(cx, 0);
        v8::Local<v8::String> name       = caller->GetScriptName();

        if (!name.IsEmpty()) {
            JSAutoByteString cname(cx, name);

            if (cname.ptr()) {
                nthread->m_CallerFileName = strdup(cname.ptr());
            }
        }

        nthread->m_CallerLineNo = caller->GetLineNumber();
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

void JSThread::RegisterObject(v8::Isolate *cx)
{
    JSThread::ExposeClass<1>(cx, "Thread");
}
// }}}

} // namespace Binding
} // namespace Nidium
