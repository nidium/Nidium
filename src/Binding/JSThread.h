/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsthread_h__
#define binding_jsthread_h__

#include <pthread.h>

#include <atomic>
#include <mutex>
#include <string>

#include "Core/SharedMessages.h"
#include "Core/Messages.h"
#include "Binding/ClassMapperWithEvents.h"


namespace Nidium {
namespace Binding {

class NidiumJS;

class JSThread : public ClassMapperWithEvents<JSThread>,
                 public Nidium::Core::Messages
{

public:
    JSThread();
    enum Thread
    {
        kThread_Message  = 0,
        kThread_Complete = 1
    };
    virtual ~JSThread();

    /* Interrupt the thread and wait for its end */
    void stop();

    /*
        Stop every thread started by the current one. Must be called before its
        JSContext is destroyed, it's the parent of the ones of the threads.
    */
    static void StopAll();

    static void RegisterObject(JSContext *cx);
    void onComplete(JS::HandleValue vp);
    void onMessage(const Nidium::Core::SharedMessages::Message &msg) override;
    void onMessageLost(const Nidium::Core::SharedMessages::Message &msg) override;
    static JSThread *Constructor(JSContext *cx, JS::CallArgs &args,
        JS::HandleObject obj);
    static JSFunctionSpec *ListMethods();

    // Source of the function to execute
    std::string m_JsFunction;
    JSRuntime *m_ParentRuntime;
    // Context of the thread. m_JsCxLock must be held by the other threads
    JSContext *m_JsCx;
    std::mutex m_JsCxLock;
    NidiumJS *m_Njs;
    struct
    {
        int argc;
        uint64_t **argv;
        size_t *nbytes;
    } m_Params;
    std::atomic<bool> m_MarkedStop;
    bool m_Started;

    pthread_t m_ThreadHandle;

    char *m_CallerFileName;
    uint32_t m_CallerLineNo;
protected:
    NIDIUM_DECL_JSCALL(start);
};
#endif

} // namespace Binding
} // namespace Nidium
