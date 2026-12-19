/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_threadlocalcontext_h__
#define binding_threadlocalcontext_h__

#include <unordered_map>
#include <utility>
#include "Binding/JSApi.h"

#include "Core/Hash.h"

namespace Nidium {
namespace Binding {

/* An object kept alive until UnrootObject(), see RootNonHeapObjectUntilShutdown() */
class nidiumRootedThingRef
{
public:
    v8::Local<v8::Object> get(v8::Isolate *cx) const
    {
        return m_Ref.Get(cx);
    }

    v8::Local<v8::Object> get() const
    {
        return m_Ref.Get(v8::Isolate::GetCurrent());
    }

    v8::Global<v8::Object> m_Ref;
    uint64_t m_Id = 0;
};

/*
    What a thread that runs JS has : its isolate, the context its scripts run in,
    and what the classes exposed with ClassMapper made for this isolate.
*/
struct NidiumLocalContext {

    NidiumLocalContext(v8::Isolate *cx) : cx(cx), ptr(nullptr) {

    }

    bool isShuttingDown() const {
        return m_IsShuttingDown;
    }

    /* Nothing is kept anymore : the isolate is about to go */
    void shutdown() {
        m_IsShuttingDown = true;
        m_MainContext.Reset();
        m_Templates.clear();
        m_RootedThingsRef.clear();
    }

    /*
        The function templates of the classes exposed with ClassMapper : one per
        class and per isolate, for every context of the isolate.
    */
    void addTemplate(const JSClass *jsclass, v8::Local<v8::FunctionTemplate> tpl)
    {
        m_Templates[jsclass].Reset(cx, tpl);
    }

    v8::Local<v8::FunctionTemplate> getTemplate(const JSClass *jsclass)
    {
        auto it = m_Templates.find(jsclass);

        return it == m_Templates.end() ? v8::Local<v8::FunctionTemplate>()
                                       : it->second.Get(cx);
    }

    uint64_t getUniqueId()
    {
        return ++m_UniqueId;
    }

    /*
        The context of the thread : the one its scripts run in.
    */
    void setMainContext(v8::Local<v8::Context> context)
    {
        m_MainContext.Reset(cx, context);
    }

    v8::Local<v8::Context> getMainContext() const
    {
        return m_MainContext.Get(cx);
    }

    /* Its global object */
    v8::Local<v8::Object> getMainGlobal() const
    {
        return m_MainContext.IsEmpty() ? v8::Local<v8::Object>()
                                       : m_MainContext.Get(cx)->Global();
    }

    static NidiumLocalContext *Get();
    static void Init();

    static void InitJSThread(v8::Isolate *cx);

    /*
        Automatically called when key is deleted by a thread
    */
    static void _destroy(void *data);

    /*
        Keeps an object alive until UnrootObject() (or the end of the thread) :
        for what goes through a task or a message as a pointer.
    */
    static nidiumRootedThingRef *
    RootNonHeapObjectUntilShutdown(v8::Local<v8::Object> obj);

    static void UnrootObject(nidiumRootedThingRef *ref)
    {
        if (!ref || ref->m_Id == 0) {
            return;
        }

        NidiumLocalContext *nlc = Get();

        nlc->m_RootedThingsRef.erase(ref->m_Id);
    }

    /////

    v8::Isolate *cx;

    void *ptr;

    bool m_IsShuttingDown = false;
    Nidium::Core::Hash64<uintptr_t> m_JSUniqueInstance{64};

    std::unordered_map<const JSClass *, v8::Global<v8::FunctionTemplate>>
        m_Templates;
    v8::Global<v8::Context> m_MainContext;
    std::unordered_map<uint64_t, nidiumRootedThingRef> m_RootedThingsRef;

    uint64_t m_UniqueId = 0;
};

}
}

#endif
