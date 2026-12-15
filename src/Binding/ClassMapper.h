/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_classmapper_h__
#define binding_classmapper_h__

#include "Binding/JSApi.h"
#include <assert.h>
#include <mutex>
#include <string>

#include "Binding/JSMacros.h"
#include "Binding/JSUtils.h"
#include "Binding/ThreadLocalContext.h"
#include "Binding/JSInstancePtr.h"
#include "Binding/NativeProfile.h"

#define NIDIUM_JS_FNPROPS JSPROP_ENUMERATE | JSPROP_PERMANENT

namespace Nidium {
namespace Binding {


#define CLASSMAPPER_FN(cclass, name, argc) \
    JS_FN(#name, (cclass::JSCall<&cclass::JS_##name, argc>), \
        argc, NIDIUM_JS_FNPROPS)

/*
    A typed native : the arguments are converted to the types of the
    parameters of cclass::JS_name(), see Binding/JSArgs.h
*/
#define CLASSMAPPER_FN_TYPED(cclass, name) \
    CLASSMAPPER_FN_TYPED_ALIAS(cclass, name, name)

#define CLASSMAPPER_FN_TYPED_ALIAS(cclass, name, alias)                \
    JS_FN(#name, (cclass::JSCallTyped<&cclass::JS_##alias>),           \
          Nidium::Binding::typednative::Argc(&cclass::JS_##alias),     \
          NIDIUM_JS_FNPROPS)

#define CLASSMAPPER_FN_STATIC(cclass, name, argc) \
    JS_FN(#name, (cclass::JSCallStatic<&cclass::JSStatic_##name, argc>), \
        argc, NIDIUM_JS_FNPROPS)

#define CLASSMAPPER_FN_ALIAS(cclass, name, argc, alias) \
    JS_FN(#name, (cclass::JSCall<&cclass::JS_##alias, argc>), \
        argc, NIDIUM_JS_FNPROPS)


#define CLASSMAPPER_PROP_G_ALIAS(cclass, name, alias)                       \
    JSPropertySpec::nativeAccessors(                                        \
        #name, NIDIUM_JS_FNPROPS,                                           \
        (cclass::JSGetter<&cclass::JSGetter_##alias>), nullptr)

#define CLASSMAPPER_PROP_GS_ALIAS(cclass, name, alias)                      \
    JSPropertySpec::nativeAccessors(                                        \
        #name, NIDIUM_JS_FNPROPS,                                           \
        (cclass::JSGetter<&cclass::JSGetter_##alias>), nullptr,             \
        (cclass::JSSetter<&cclass::JSSetter_##alias>), nullptr)

#define CLASSMAPPER_PROP_GS(cclass, name) \
    CLASSMAPPER_PROP_GS_ALIAS(cclass, name, name)
#define CLASSMAPPER_PROP_G(cclass, name) \
    CLASSMAPPER_PROP_G_ALIAS(cclass, name, name)

#define NIDIUM_DECL_JSCALL(name) \
    bool JS_##name(JSContext *cx, JS::CallArgs &args)

#define NIDIUM_DECL_JSCALL_STATIC(name) \
    static bool JSStatic_##name(JSContext *cx, JS::CallArgs &args)

#define NIDIUM_DECL_JSGETTER(name) \
    bool JSGetter_##name(JSContext *cx, JS::MutableHandleValue vp)

#define NIDIUM_DECL_JSSETTER(name) \
    bool JSSetter_##name(JSContext *cx, JS::MutableHandleValue vp)

#define NIDIUM_DECL_JSGETTERSETTER(name) \
    NIDIUM_DECL_JSGETTER(name); \
    NIDIUM_DECL_JSSETTER(name)

#define NIDIUM_DECL_JSTRACER() \
    inline void jsTrace(class JSTracer *trc) override

#define CLASSMAPPER_PROLOGUE_NO_RET()                          \
    JS::CallArgs args = JS::CallArgsFromVp(argc, vp);          \
    JS::RootedObject thisobj(cx);                              \
    if (T::GetInstance == ClassMapper<T>::GetInstance) {       \
        if (!args.thisv().isObject()) {                        \
            JS_ReportErrorUTF8(cx, "Illegal invocation");          \
            return false;                                      \
        }                                                      \
        thisobj = &args.thisv().toObject();                    \
    }

#define CLASSMAPPER_PROLOGUE_CLASS_NO_RET(ofclass) \
    CLASSMAPPER_PROLOGUE_NO_RET()                          \
    ofclass *CppObj = T::GetInstance(thisobj, cx);         \
    if (!CppObj) {                                         \
        JS_ReportErrorUTF8(cx, "Illegal invocation");          \
        return false;                                      \
    }

#define CLASSMAPPER_PROLOGUE_CLASS(ofclass)    \
    CLASSMAPPER_PROLOGUE_CLASS_NO_RET(ofclass) \
    args.rval().setUndefined();

#define NIDIUM_JS_REGISTER_MODULE(constructor)                      \
    extern "C" __attribute__((__visibility__("default"))) bool      \
    __NidiumRegisterModule(JSContext *cx, JS::HandleObject exports) \
    {                                                               \
        return constructor(cx, exports);                            \
    }

template <typename T>
class ClassMapper
{
public:

    enum ExposeFlags {
        kEmpty_ExposeFlag           = 0,
        kJSTracer_ExposeFlag        = 1 << 0
    };

    /**
     *  Expose an instantiable JS class |name| to the global namespace
     */
    template<int ctor_minarg = 0>
    static JSObject *ExposeClass(JSContext *cx, const char *name,
        int jsflags = 0, ExposeFlags flags = kEmpty_ExposeFlag,
        JS::HandleObject parent = nullptr)
    {
        JSClass *jsclass = T::GetJSClass();

        /*
            Classes overriding GetJSClass() have to declare their own JSClassOps,
            see JSFinalizer() & JSTrace().
        */
        if (jsclass == ClassMapper<T>::GetJSClass()) {
            JSClassOps *ops = ClassMapper<T>::GetJSClassOps();

            /*
                The class is shared by all the contexts : each Thread exposes
                it again, possibly at the same time.
            */
            static std::once_flag initialized;

            std::call_once(initialized, [&]() {
                jsclass->name   = name;
                jsclass->flags |= jsflags | JSCLASS_FOREGROUND_FINALIZE;
                /* m_Instance has to follow the object when it's moved */
                jsclass->ext    = ClassMapper<T>::GetJSClassExtension();

                ops->finalize = ClassMapper<T>::JSFinalizer;
                /* Always : jsTrace() does nothing by default */
                ops->trace    = ClassMapper<T>::JSTrace;
            });

            assert(strcmp(jsclass->name, name) == 0);
        }

        JS::RootedObject sparent(cx);

        sparent = !parent.get() ? JS::CurrentGlobalOrNull(cx) : parent;

        /*
            TODO: Should we root the proto?
        */
        JS::RootedObject proto(cx, JS_InitClass(cx, sparent, nullptr, nullptr,
                    jsclass->name,
                    ClassMapper<T>::template JSConstructor<ctor_minarg>,
                    ctor_minarg, T::ListProperties(),
                    T::ListMethods(), NULL,
                    T::ListStaticMethods()));

        NidiumLocalContext *nlc = NidiumLocalContext::Get();

        nlc->addProtoCache(jsclass, proto);

        return proto;
    }

    /*
        Create a simple object (without any instance).
        Only static methods are implemented
    */
    static JSObject *ExposeObject(JSContext *cx, const char *name,
        JS::HandleObject parent = nullptr)
    {
        JSClass *jsclass = T::GetJSClass();

        /* Shared by all the contexts, see ExposeClass() */
        static std::once_flag initialized;

        std::call_once(initialized, [&]() {
            jsclass->name = name;
        });

        JS::RootedObject ret(cx, JS_NewObject(cx, jsclass));

        if (T::ListStaticMethods()) {
            JS_DefineFunctions(cx, ret, T::ListStaticMethods());
        }

        if (parent) {
            JS::RootedValue rval(cx, JS::ObjectValue(*ret));
            JS_SetProperty(cx, parent, name, rval);
        }

        return ret;
    }

    static void AssociateObject(JSContext *cx, T *obj, JS::HandleObject jsobj,
        bool implement = false)
    {
        /*
            A constructor that needs its object (to root it : something is
            already waited for) sets m_Instance, or associates it, itself:
            its root must not be forgotten when the object is associated
            again after it, or unroot() would never give it back to the GC.
        */
        if (obj->m_Instance.get() != jsobj.get()) {
            obj->m_Rooted = false;
        }

        obj->m_Instance = jsobj;
        obj->m_Cx = cx;

        if (JSUtils::GetPrivate(jsobj) == NULL) {
            JSUtils::SetPrivate(jsobj, T::Wrap(obj));
        }

        if (implement) {
            /*
                |jsobj| isn't an object of the class of T (it's a global) :
                JSObjectMoved() isn't called for it. As a root, m_Instance
                is updated when the object is moved. Such a native object is
                never deleted by the GC anyway.
            */
            obj->root();

            JS_DefineProperties(cx, jsobj, T::ListProperties());
            JS_DefineFunctions(cx, jsobj, T::ListMethods());
        }
    }

    /**
     *  Create an instance of an object (that is, not from the JS)
     */
    static inline JSObject *CreateObject(JSContext *cx, T *obj)
    {
#ifdef DEBUG
        JSClass *jsclass = T::GetJSClass();
        assert(jsclass->name != NULL);
#endif
        NidiumLocalContext *nlc = NidiumLocalContext::Get();

        JS::RootedObject proto(cx,
            nlc->getPrototypeFromJSClass(T::GetJSClass()));

        JS::RootedObject ret(cx,
                JS_NewObjectWithGivenProto(cx,
                T::GetJSClass(), proto));

        ClassMapper<T>::AssociateObject(cx, obj, ret);

        return ret;
    }

    static inline JSObject *CreateObject(JSContext *cx)
    {
        return CreateObject(cx, new T());
    }

    void setUniqueInstance()
    {
        /* Always root singleton since they might be replaced
           by the user on the global namespace
        */
        this->root();

        NidiumLocalContext *nlc = NidiumLocalContext::Get();

        nlc->m_JSUniqueInstance.set((uintptr_t)T::GetJSClass(),
            (uintptr_t)this);
    }

    /**
     *  Create a singleton and expose the instance to the global object
     */
    static JSObject *CreateUniqueInstance(JSContext *cx, T *obj,
        const char *name = nullptr)
    {
        JS::RootedObject ret(cx, CreateObject(cx, obj));

#ifdef DEBUG
        JSClass *jsclass = T::GetJSClass();
        assert(jsclass->name != NULL);
        /* CX doesn't match local thread CX */
        assert(NidiumLocalContext::Get()->cx == cx);
#endif

        obj->setUniqueInstance();

        JS::RootedValue val(cx);
        val.setObject(*ret);

        if (name == nullptr) {
            name = GetClassName();
        }

        JS::RootedObject global(cx, JS::CurrentGlobalOrNull(cx));

        JS_SetProperty(cx, global, name, val);

        return ret;
    }

    static inline const char *GetClassName()
    {
        JSClass *ret = T::GetJSClass();

        assert(ret->name != NULL);

        return ret->name;
    }

    /*
        Derived class can override this to control how to resolve the orifinal
        ptr when looked up inside the JSObject's private
    */
    static T *UnWrap(void *ptr)
    {
        return (T *)ptr;
    }

    /*
        Derived class can override this to control what's stored
        inside the JSObject's private
    */
    static void *Wrap(T *obj)
    {
        return (void *)obj;
    }

    void *getWrappedPtr()
    {
        if (!m_Instance) {
            return nullptr;
        }

        return JSUtils::GetPrivate(m_Instance);
    }

    /**
     *  Get a ClassMapper<T> object given its JSObject.
     *  Return NULL if wrong source object
     *  This is the opposite of this->m_Instance
     */
    static inline T *GetInstance(JSObject *obj,
        JSContext *cx = nullptr)
    {
        if (obj == nullptr || JS::GetClass(obj) != T::GetJSClass()) {
            return nullptr;
        }

        return T::UnWrap(JSUtils::GetPrivate(obj));
    }

    static inline T *GetInstanceUnsafe(JSObject *obj,
        JSContext *cx = nullptr)
    {
        if (obj == nullptr) {
            return nullptr;
        }

        return T::UnWrap(JSUtils::GetPrivate(obj));
    }

    /**
     *  Get a singleton ClassMapper<T> object.
     *  It's used for object created with CreateUniqueInstance()
     */
    static inline T *GetInstanceSingleton()
    {
        NidiumLocalContext *nlc = NidiumLocalContext::Get();

        return reinterpret_cast<T *>(nlc->m_JSUniqueInstance.get(
            (uintptr_t)T::GetJSClass()));
    }

    static inline bool InstanceOf(JSObject *obj)
    {
        if (obj == nullptr) {
            return false;
        }

        return (JS::GetClass(obj) == T::GetJSClass());
    }

    static inline bool InstanceOf(JS::Value val)
    {
        if (val.isNullOrUndefined() || !val.isObject()) {
            return false;
        }

        return (JS::GetClass(&val.toObject()) == T::GetJSClass());
    }

    /**
     *  Get the underlying mapped JSObject
     */
    JSObject inline *getJSObject() const
    {
        return m_Instance;
    }

    JSContext inline *getJSContext() const
    {
        return m_Cx;
    }

    /**
     *  Protect the object against the Garbage collector.
     *  By default, |this| is tied to its JSObject life, meaning it's delete'd
     *  when m_Instance becomes unreachable to the JS engine.
     *
     *  When root()'d, it's up to the C++ code to delete the object or unroot()
     *  when needed.
     */
    void root()
    {
#ifdef DEBUG
        /*
            Assert if root() was called in ::Constructor() or
            before CreateObject().
            (That is, before an AssociateObject internal call)
        */
        assert(m_Instance.unbarrieredGet() != nullptr);
#endif
        if (m_Rooted) {
            return;
        }

        /*
            Reading it marks the object if a collection is marking the heap.
            Once found dead it's too late : it will be finalized anyway.
        */
        if (!JS::RuntimeHeapIsCollecting() && !m_Instance.get()) {
            return;
        }

        NidiumLocalContext::RootObjectUntilShutdown(m_Instance.heap());
        m_Rooted = true;
    }

    /**
     *  unroot a root()'d object.
     *  Give back control to the GC.
     */
    void unroot()
    {
        if (!m_Rooted) {
            return;
        }

        NidiumLocalContext::UnrootObject(m_Instance.heap());
        m_Rooted = false;
    }

    /**
     *  It's automatically called by default by the JS engine during GC.
     *  In such case, m_Instance is null : the object can't be used anymore.
     *
     *  If called manually, remaning reachable JS instance would trigger an
     *  Illegal instance upon method call.
     */
    virtual ~ClassMapper()
    {
        if (!m_Instance) {
            return;
        }

        /*
            It can also be deleted by the destructor of its owner, itself called by
            the GC. |m_Instance| is possibly about to be finalized but still exists
            (otherwise it would be null), only the barriers can't be used.
        */
        JSUtils::SetPrivate(m_Instance.unbarrieredGet(), nullptr);

        this->unroot();

        if (JS::RuntimeHeapIsCollecting()) {
            m_Instance.unbarrieredSet(nullptr);
        }
    }

    virtual inline void jsTrace(class JSTracer *trc) {}

    /*
        The JS object was moved by a compacting collection, m_Instance is
        up to date : for the classes keeping another copy of the pointer.
        Called during the collection, nothing else can be done.
    */
    virtual inline void jsObjectMoved(JSObject *obj) {}

    /* What the mapper itself has to trace, then jsTrace() */
    virtual inline void jsTraceInternal(class JSTracer *trc)
    {
        this->jsTrace(trc);
    }

protected:
    typedef bool (T::*JSCallback)(JSContext *, JS::CallArgs &);
    typedef bool (*JSCallbackStatic)(JSContext *, JS::CallArgs &);
    typedef bool (T::*JSGetterCallback)(JSContext *, JS::MutableHandleValue);
    typedef bool (T::*JSSetterCallback)(JSContext *, JS::MutableHandleValue);

    template <JSCallback U, int minarg>
    static inline bool JSCall(JSContext *cx, unsigned argc, JS::Value *vp)
    {
        NIDIUM_PROFILE_NATIVE();
        CLASSMAPPER_PROLOGUE_CLASS(T);

        /* TODO: Get the right method name */
        if (!args.requireAtLeast(cx, "method", minarg)) {
            return false;
        }

        return (CppObj->*U)(cx, args);
    }

    template <auto U>
    static inline bool JSCallTyped(JSContext *cx, unsigned argc, JS::Value *vp)
    {
        NIDIUM_PROFILE_NATIVE();
        CLASSMAPPER_PROLOGUE_CLASS(T);

        return typednative::Call(cx, CppObj, U, args);
    }

    template <JSCallbackStatic U, int minarg>
    static inline bool JSCallStatic(JSContext *cx, unsigned argc, JS::Value *vp)
    {
        NIDIUM_PROFILE_NATIVE();
        CLASSMAPPER_PROLOGUE_NO_RET()

        if (!args.requireAtLeast(cx, "method", minarg)) {
            return false;
        }

        args.rval().setUndefined();

        return (*U)(cx, args);
    }

    template <JSGetterCallback U>
    static inline bool JSGetter(JSContext *cx, unsigned argc, JS::Value *vp)
    {
        NIDIUM_PROFILE_NATIVE();
        CLASSMAPPER_PROLOGUE_CLASS(T);

        return (CppObj->*U)(cx, args.rval());
    }

    template <JSSetterCallback U>
    static inline bool JSSetter(JSContext *cx, unsigned argc, JS::Value *vp)
    {
        NIDIUM_PROFILE_NATIVE();
        CLASSMAPPER_PROLOGUE_CLASS(T);

        JS::RootedValue val(cx, args.get(0));

        bool ret = (CppObj->*U)(cx, &val);

        args.rval().set(val);

        return ret;
    }

    static inline void JSTrace(class JSTracer *trc, JSObject *obj)
    {
        T *CppObj = T::UnWrap(JSUtils::GetPrivate(obj));

        if (CppObj) {
            CppObj->jsTraceInternal(trc);
        }
    }

    /* js::ClassExtension::objectMovedOp, see JSInstancePtr */
    static size_t JSObjectMoved(JSObject *obj, JSObject *old)
    {
        T *CppObj = T::UnWrap(JSUtils::GetPrivate(obj));

        if (CppObj && CppObj->m_Instance.unbarrieredGet() == old) {
            CppObj->m_Instance.unbarrieredSet(obj);
            CppObj->jsObjectMoved(obj);
        }

        return 0;
    }

    static inline js::ClassExtension *GetJSClassExtension()
    {
        static js::ClassExtension ext = { ClassMapper<T>::JSObjectMoved };

        return &ext;
    }

    static JSFunctionSpec *ListMethods()
    {
        return nullptr;
    }

    static JSFunctionSpec *ListStaticMethods()
    {
        return nullptr;
    }

    static JSPropertySpec *ListProperties()
    {
        return nullptr;
    }

    static inline T *Constructor(JSContext *cx, JS::CallArgs &args,
        JS::HandleObject obj)
    {
        JS_ReportErrorUTF8(cx, "Illegal constructor");

        return nullptr;
    }

    template<int ctor_minarg = 0>
    static  bool JSConstructor(JSContext *cx, unsigned argc, JS::Value *vp)
    {
        T *obj;
        JSClass *jsclass = T::GetJSClass();

        JS::CallArgs args = JS::CallArgsFromVp(argc, vp);

        if (!args.isConstructing()) {
            JS_ReportErrorUTF8(cx, "Bad constructor");
            return false;
        }

        if (!args.requireAtLeast(cx, "constructor", ctor_minarg)) {
            return false;
        }

        JS::RootedObject ret(cx, JS_NewObjectForConstructor(cx, jsclass, args));
        if (!ret) {
            return false;
        }

        if ((obj = T::Constructor(cx, args, ret)) == nullptr) {
            return false;
        }

        ClassMapper<T>::AssociateObject(cx, obj, ret);

        args.rval().setObjectOrNull(ret);

        return true;
    }

    static inline void JSFinalizer(JS::GCContext *gcx, JSObject *obj)
    {
        void *ptr = JSUtils::GetPrivate(obj);

        if (ptr) {
            // |obj| is being destroyed, make sure nobody use it
            T *cppObj = T::UnWrap(ptr);
            if (cppObj) {
                cppObj->m_Instance = nullptr;
                cppObj->m_Rooted   = false;
            }

            T::Delete(ptr);
        }
    }

    static void Delete(void *ptr) {
        delete T::UnWrap(ptr);
    }

    static inline JSClassOps *GetJSClassOps()
    {
        static JSClassOps ops = {};

        return &ops;
    }

    static inline JSClass *GetJSClass()
    {
        static JSClass jsclass
            = { NULL, NIDIUM_JSCLASS_HAS_PRIVATE, GetJSClassOps() };

        return &jsclass;
    }

    JSInstancePtr m_Instance;
    JSContext *m_Cx = nullptr;
    bool m_Rooted = false;
};


} // namespace Binding
} // namespace Nidium

#endif
