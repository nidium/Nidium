/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_threadlocalcontext_h__
#define binding_threadlocalcontext_h__

#include <map>
#include <unordered_map>
#include <utility>
#include "Binding/JSApi.h"

#include "Core/Hash.h"

namespace Nidium {
namespace Binding {

class nidiumRootedThing
{
public:
    enum class Type {
        kHeapObj,
        kHeapValue,
        kHeapStr,
    } m_Type;

    union {
        JS::Heap<JSObject *> *heapobj = nullptr;
        JS::Heap<JS::Value> *heapvalue;
        JS::Heap<JSString *> *heapstr;
    };
};

class nidiumRootedThingRef : public nidiumRootedThing
{
public:
    JSObject *get() {
        return m_Ref;
    }

    JS::Heap<JSObject *> m_Ref;
    uint64_t m_Id = 0;
};

struct NidiumLocalContext {

    NidiumLocalContext(JSContext *cx) : cx(cx), ptr(nullptr) {
        
    }

    bool isShuttingDown() const {
        return m_IsShuttingDown;
    }

    void shutdown() {
        m_IsShuttingDown = true;
        m_MainGlobal     = nullptr;
        m_Protocache.clear();
        m_RootedThings.clear();
        m_RootedThingsRef.clear();
    }

    /*
        Prototypes of the classes exposed with ClassMapper. The same class can be
        exposed in several globals (e.g. the one of the debugger) : the key is
        the realm, the address of a global object changes when it's moved.
    */
    void addProtoCache(const JSClass *jsclass, JS::HandleObject proto)
    {
        m_Protocache[{ jsclass, JS::GetCurrentRealmOrNull(cx) }] = proto;
    }

    JSObject *getPrototypeFromJSClass(const JSClass *jsclass)
    {
        auto it = m_Protocache.find({ jsclass, JS::GetCurrentRealmOrNull(cx) });

        return it == m_Protocache.end() ? nullptr : it->second.get();
    }

    uint64_t getUniqueId()
    {
        return ++m_UniqueId;
    }

    /*
        The global object of the thread : the one its scripts run in. Never
        keep a raw pointer to a global, it can be moved by the GC.
    */
    void setMainGlobal(JSObject *global)
    {
        m_MainGlobal = global;
    }

    JSObject *getMainGlobal() const
    {
        return m_MainGlobal;
    }

    static NidiumLocalContext *Get();
    static void Init();

    static void InitJSThread(JSContext *cx);

    /*
        Automatically called when key is deleted by a thread
    */
    static void _destroy(void *data);

    static void _jstrace(JSTracer *trc, void *data);

    template<typename T>
    static void _jstraceMember(JSTracer *trc, T &data);

    /*
        Rooting API
    */
    static void RootObjectUntilShutdown(JS::Heap<JSString *> &obj);
    static void RootObjectUntilShutdown(JS::Heap<JSObject *> &obj);
    static void RootObjectUntilShutdown(JS::Heap<JS::Value> &obj);
    static nidiumRootedThingRef *RootNonHeapObjectUntilShutdown(JSObject *obj);


    static void UnrootObject(nidiumRootedThingRef *ref)
    {
        if (!ref || ref->m_Id == 0) {
            return;
        }

        NidiumLocalContext *nlc = Get();

        nlc->m_RootedThingsRef.erase(ref->m_Id);
    }

    template<typename T>
    static void UnrootObject(T &obj)
    {
        NidiumLocalContext *nlc = Get();

        uintptr_t addr = (uintptr_t)&obj;
        
        nlc->m_RootedThings.erase(addr);
        
    }

    /////

    JSContext *cx;

    void *ptr;

    bool m_IsShuttingDown = false;
    Nidium::Core::Hash64<uintptr_t> m_JSUniqueInstance{64};

    std::map<std::pair<const JSClass *, JS::Realm *>, JS::Heap<JSObject *>>
        m_Protocache;
    JS::Heap<JSObject *> m_MainGlobal;
    std::unordered_map<uintptr_t, nidiumRootedThing>m_RootedThings;
    std::unordered_map<uint64_t, nidiumRootedThingRef>m_RootedThingsRef;

    uint64_t m_UniqueId = 0;
};

}
}

#endif