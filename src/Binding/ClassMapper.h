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

/* Methods and accessors can be listed, and not deleted */
#define NIDIUM_JS_FNPROPS v8::DontDelete

namespace Nidium {
namespace Binding {


#define CLASSMAPPER_FN(cclass, name, argc) \
    { #name, (cclass::template JSCall<&cclass::JS_##name, argc>), argc }

/*
    A typed native : the arguments are converted to the types of the
    parameters of cclass::JS_name(), see Binding/JSArgs.h
*/
#define CLASSMAPPER_FN_TYPED(cclass, name) \
    CLASSMAPPER_FN_TYPED_ALIAS(cclass, name, name)

#define CLASSMAPPER_FN_TYPED_ALIAS(cclass, name, alias)                    \
    { #name, (cclass::template JSCallTyped<&cclass::JS_##alias>),          \
      static_cast<int>(                                                    \
          Nidium::Binding::typednative::Argc(&cclass::JS_##alias)) }

#define CLASSMAPPER_FN_STATIC(cclass, name, argc)                          \
    { #name, (cclass::template JSCallStatic<&cclass::JSStatic_##name, argc>), \
      argc }

#define CLASSMAPPER_FN_ALIAS(cclass, name, argc, alias) \
    { #name, (cclass::template JSCall<&cclass::JS_##alias, argc>), argc }


#define CLASSMAPPER_PROP_G_ALIAS(cclass, name, alias) \
    { #name, (cclass::template JSGetter<&cclass::JSGetter_##alias>), nullptr }

#define CLASSMAPPER_PROP_GS_ALIAS(cclass, name, alias)                \
    { #name, (cclass::template JSGetter<&cclass::JSGetter_##alias>),  \
      (cclass::template JSSetter<&cclass::JSSetter_##alias>) }

#define CLASSMAPPER_PROP_GS(cclass, name) \
    CLASSMAPPER_PROP_GS_ALIAS(cclass, name, name)
#define CLASSMAPPER_PROP_G(cclass, name) \
    CLASSMAPPER_PROP_G_ALIAS(cclass, name, name)

/*
    A native : it returns false after it threw (JSUtils::ReportError()...),
    true otherwise.
*/
#define NIDIUM_DECL_JSCALL(name) \
    bool JS_##name(v8::Isolate *cx, JSCallArgs &args)

#define NIDIUM_DECL_JSCALL_STATIC(name) \
    static bool JSStatic_##name(v8::Isolate *cx, JSCallArgs &args)

#define NIDIUM_DECL_JSGETTER(name) \
    bool JSGetter_##name(v8::Isolate *cx, JSRval vp)

#define NIDIUM_DECL_JSSETTER(name) \
    bool JSSetter_##name(v8::Isolate *cx, v8::Local<v8::Value> vp)

#define NIDIUM_DECL_JSGETTERSETTER(name) \
    NIDIUM_DECL_JSGETTER(name); \
    NIDIUM_DECL_JSSETTER(name)

/*
    Shows the collector the JS values the object keeps : m_Value.trace(trc)
    for each of its JSHeap. Called by the thread of the isolate, as the C++
    heap is only marked by it (NidiumJS::CreateJSContext()), at any time it
    allocates : it only reads.
*/
#define NIDIUM_DECL_JSTRACER() \
    inline void jsTrace(JSTracer *trc) override

#define NIDIUM_JS_REGISTER_MODULE(constructor)                              \
    extern "C" __attribute__((__visibility__("default"))) bool              \
    __NidiumRegisterModule(v8::Isolate *cx, v8::Local<v8::Object> exports)  \
    {                                                                       \
        return constructor(cx, exports);                                    \
    }

// {{{ JSCell
/*
    What ties a native object to its JS one.

    A native object is plain C++ (new, delete). The collector of V8 only knows
    objects of its C++ heap : each native object has one there, its cell, which
    is what the JS object wraps. The JS object keeps the cell alive, the
    collector asks the cell what the native object refers to (jsTrace()), and
    the native object is deleted with its cell, some time after its JS object
    was found dead.

    A native object deleted by hand takes itself out of its cell
    (|m_Private| is null) : its JS object is then nothing's.
*/
class JSCell final : public v8::Object::Wrappable
{
public:
    typedef void (*TraceOp)(void *priv, cppgc::Visitor *visitor);
    typedef void (*DeleteOp)(void *priv);

    JSCell(const JSClass *jsclass, void *priv, TraceOp trace, DeleteOp del)
        : m_Class(jsclass), m_Private(priv), m_Trace(trace), m_Delete(del)
    {
    }

    ~JSCell() override
    {
        if (m_Private) {
            m_Delete(m_Private);
        }
    }

    void Trace(cppgc::Visitor *visitor) const override
    {
        v8::Object::Wrappable::Trace(visitor);

        if (m_Private) {
            m_Trace(m_Private, visitor);
        }
    }

    const char *GetHumanReadableName() const override
    {
        return m_Class->name ? m_Class->name : "nidium";
    }

    /*
        The tag of the pointer to a cell in its JS object : V8 gives null to
        Unwrap() with another tag (the objects of a module that wraps its own),
        where it compresses its pointers (not on iOS, where only the internal
        field below tells)
    */
    static constexpr v8::CppHeapPointerTag kTag
        = static_cast<v8::CppHeapPointerTag>(0x4e44);

    /*
        The cell of an object, null if it has none : it's not an object of a
        class of nidium, or its constructor didn't end.
    */
    static inline JSCell *From(v8::Local<v8::Object> obj, v8::Isolate *cx)
    {
        /*
            Only the objects of our classes have internal fields : unwrapping
            anything else would read what isn't there.
        */
        if (obj.IsEmpty() || obj->InternalFieldCount() < 1) {
            return nullptr;
        }

        return FromInstance(obj, cx);
    }

    /* For an object known to be one of a class of nidium */
    static inline JSCell *FromInstance(v8::Local<v8::Object> obj,
                                       v8::Isolate *cx)
    {
        return v8::Object::Unwrap<kTag, JSCell>(
            cx ? cx : v8::Isolate::GetCurrent(), obj);
    }

    const JSClass *m_Class;
    /* What T::Wrap() made of the native object */
    void *m_Private;

private:
    TraceOp m_Trace;
    DeleteOp m_Delete;
};
// }}}

template <typename T>
class ClassMapper
{
public:

    enum ExposeFlags {
        kEmpty_ExposeFlag           = 0,
        kJSTracer_ExposeFlag        = 1 << 0
    };

    /**
     *  Expose an instantiable JS class |name| to the global namespace.
     *  |slots| is NIDIUM_JSCLASS_HAS_SLOTS(n) for a class whose objects have
     *  slots. Returns its prototype.
     */
    template<int ctor_minarg = 0>
    static v8::Local<v8::Object> ExposeClass(v8::Isolate *cx, const char *name,
        int slots = 0, ExposeFlags flags = kEmpty_ExposeFlag,
        v8::Local<v8::Object> parent = v8::Local<v8::Object>())
    {
        JSClass *jsclass = T::GetJSClass();

        InitJSClass(jsclass, name, slots);

        v8::EscapableHandleScope scope(cx);
        v8::Local<v8::Context> context  = cx->GetCurrentContext();
        NidiumLocalContext *nlc         = NidiumLocalContext::Get();
        v8::Local<v8::String> className = JSUtils::Name(cx, jsclass->name);

        /* One template for the isolate, a constructor for each of its contexts */
        v8::Local<v8::FunctionTemplate> tpl = nlc->getTemplate(jsclass);

        if (tpl.IsEmpty()) {
            tpl = v8::FunctionTemplate::New(
                cx, ClassMapper<T>::template JSConstructor<ctor_minarg>,
                v8::Local<v8::Value>(), v8::Local<v8::Signature>(),
                ctor_minarg);

            tpl->SetClassName(className);
            tpl->InstanceTemplate()->SetInternalFieldCount(1 + jsclass->slots);

            /*
                With a signature, V8 only calls a method or an accessor on an
                object made by this template : the natives don't have to check
                what |this| is.
            */
            v8::Local<v8::Signature> sig     = v8::Signature::New(cx, tpl);
            v8::Local<v8::ObjectTemplate> pt = tpl->PrototypeTemplate();

            for (const JSPropertySpec *ps = T::ListProperties();
                 ps && ps->name; ps++) {
                v8::Local<v8::FunctionTemplate> setter;

                if (ps->setter) {
                    setter = v8::FunctionTemplate::New(
                        cx, ps->setter, v8::Local<v8::Value>(), sig, 1,
                        v8::ConstructorBehavior::kThrow);
                }

                pt->SetAccessorProperty(
                    JSUtils::Name(cx, ps->name),
                    v8::FunctionTemplate::New(cx, ps->getter,
                                              v8::Local<v8::Value>(), sig, 0,
                                              v8::ConstructorBehavior::kThrow),
                    setter, NIDIUM_JS_FNPROPS);
            }

            for (const JSFunctionSpec *fs = T::ListMethods(); fs && fs->name;
                 fs++) {
                v8::Local<v8::String> fname = JSUtils::Name(cx, fs->name);

                /* The name of a method is the data of its function */
                pt->Set(fname,
                        v8::FunctionTemplate::New(
                            cx, fs->call, fname, sig, fs->nargs,
                            v8::ConstructorBehavior::kThrow),
                        NIDIUM_JS_FNPROPS);
            }

            for (const JSFunctionSpec *fs = T::ListStaticMethods();
                 fs && fs->name; fs++) {
                tpl->Set(JSUtils::Name(cx, fs->name),
                         v8::FunctionTemplate::New(
                             cx, fs->call, v8::Local<v8::Value>(),
                             v8::Local<v8::Signature>(), fs->nargs,
                             v8::ConstructorBehavior::kThrow),
                         NIDIUM_JS_FNPROPS);
            }

            T::CustomizeTemplate(cx, tpl, sig);

            nlc->addTemplate(jsclass, tpl);
        }

        v8::Local<v8::Function> ctor;
        if (!tpl->GetFunction(context).ToLocal(&ctor)) {
            return v8::Local<v8::Object>();
        }

        v8::Local<v8::Object> sparent
            = parent.IsEmpty() ? context->Global() : parent;

        if (sparent->DefineOwnProperty(context, className, ctor, v8::DontEnum)
                .IsNothing()) {
            return v8::Local<v8::Object>();
        }

        v8::Local<v8::Value> proto;
        if (!ctor->Get(context, JSUtils::Name(cx, "prototype")).ToLocal(&proto)
            || !proto->IsObject()) {
            return v8::Local<v8::Object>();
        }

        return scope.Escape(proto.As<v8::Object>());
    }

    /*
        Create a simple object (without any instance).
        Only static methods are implemented
    */
    static v8::Local<v8::Object> ExposeObject(v8::Isolate *cx, const char *name,
        v8::Local<v8::Object> parent = v8::Local<v8::Object>())
    {
        JSClass *jsclass = T::GetJSClass();

        InitJSClass(jsclass, name, 0);

        v8::EscapableHandleScope scope(cx);
        v8::Local<v8::Context> context    = cx->GetCurrentContext();
        v8::Local<v8::ObjectTemplate> tpl = v8::ObjectTemplate::New(cx);

        tpl->SetInternalFieldCount(1 + jsclass->slots);

        for (const JSFunctionSpec *fs = T::ListStaticMethods(); fs && fs->name;
             fs++) {
            tpl->Set(JSUtils::Name(cx, fs->name),
                     v8::FunctionTemplate::New(
                         cx, fs->call, v8::Local<v8::Value>(),
                         v8::Local<v8::Signature>(), fs->nargs,
                         v8::ConstructorBehavior::kThrow),
                     NIDIUM_JS_FNPROPS);
        }

        v8::Local<v8::Object> ret;
        if (!tpl->NewInstance(context).ToLocal(&ret)) {
            return v8::Local<v8::Object>();
        }

        if (!parent.IsEmpty()) {
            JSUtils::SetProperty(cx, parent, name, ret);
        }

        return scope.Escape(ret);
    }

    /*
        Makes |jsobj| the JS object of |obj|, which it owns from now on.

        |implement| is for an object that isn't one of the class of T (a
        global object) : it gets the properties and the methods of the class,
        and the native object lasts as long as the isolate.
    */
    static void AssociateObject(v8::Isolate *cx, T *obj,
        v8::Local<v8::Object> jsobj, bool implement = false)
    {
        v8::HandleScope scope(cx);

        /* A constructor that rooted its object keeps its root : see root() */
        obj->m_Instance.set(cx, jsobj);
        obj->m_Cx = cx;

        if (T::kTracedByOthers) {
            obj->m_Traced.set(cx, jsobj);
        }

        if (!obj->m_Cell && (implement || !JSCell::From(jsobj, cx))) {
            JSCell *cell = cppgc::MakeGarbageCollected<JSCell>(
                cx->GetCppHeap()->GetAllocationHandle(), T::GetJSClass(),
                T::Wrap(obj), ClassMapper<T>::CellTrace,
                ClassMapper<T>::CellDelete);

            obj->m_Cell = cell;

            if (implement) {
                /* Nothing wraps this cell : it's a root */
                obj->m_CellRoot = new cppgc::Persistent<JSCell>(cell);
            } else {
                v8::Object::Wrap<JSCell::kTag>(cx, jsobj, cell);
            }
        }

        if (implement) {
            obj->root();

            DefineOn(cx, jsobj, T::ListProperties(), T::ListMethods());
        }
    }

    /**
     *  Create an instance of an object (that is, not from the JS).
     *  Empty if the class wasn't exposed in this isolate.
     */
    static inline v8::Local<v8::Object> CreateObject(v8::Isolate *cx, T *obj)
    {
        v8::EscapableHandleScope scope(cx);
        NidiumLocalContext *nlc = NidiumLocalContext::Get();

        v8::Local<v8::FunctionTemplate> tpl
            = nlc->getTemplate(T::GetJSClass());
        v8::Local<v8::Object> ret;

        assert(!tpl.IsEmpty());

        /* The constructor of the class isn't called */
        if (tpl.IsEmpty()
            || !tpl->InstanceTemplate()
                    ->NewInstance(cx->GetCurrentContext())
                    .ToLocal(&ret)) {
            return v8::Local<v8::Object>();
        }

        ClassMapper<T>::AssociateObject(cx, obj, ret);

        return scope.Escape(ret);
    }

    static inline v8::Local<v8::Object> CreateObject(v8::Isolate *cx)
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
    static v8::Local<v8::Object> CreateUniqueInstance(v8::Isolate *cx, T *obj,
        const char *name = nullptr)
    {
        v8::EscapableHandleScope scope(cx);
        v8::Local<v8::Object> ret = CreateObject(cx, obj);

        /* CX doesn't match local thread CX */
        assert(NidiumLocalContext::Get()->cx == cx);

        if (ret.IsEmpty()) {
            return ret;
        }

        obj->setUniqueInstance();

        if (name == nullptr) {
            name = GetClassName();
        }

        JSUtils::SetProperty(cx, cx->GetCurrentContext()->Global(), name, ret);

        return scope.Escape(ret);
    }

    static inline const char *GetClassName()
    {
        JSClass *ret = T::GetJSClass();

        assert(ret->name != NULL);

        return ret->name;
    }

    /*
        Derived class can override this to control how to resolve the orifinal
        ptr when looked up inside the cell of the JS object
    */
    static T *UnWrap(void *ptr)
    {
        return (T *)ptr;
    }

    /*
        Derived class can override this to control what's stored
        inside the cell of the JS object
    */
    static void *Wrap(T *obj)
    {
        return (void *)obj;
    }

    void *getWrappedPtr()
    {
        return m_Cell ? m_Cell->m_Private : nullptr;
    }

    /**
     *  Get a ClassMapper<T> object given its JS object.
     *  Return NULL if wrong source object
     *  This is the opposite of this->m_Instance
     */
    static inline T *GetInstance(v8::Local<v8::Object> obj,
        v8::Isolate *cx = nullptr)
    {
        JSCell *cell = JSCell::From(obj, cx);

        if (!cell || cell->m_Class != T::GetJSClass() || !cell->m_Private) {
            return nullptr;
        }

        return T::UnWrap(cell->m_Private);
    }

    static inline T *GetInstance(v8::Local<v8::Value> val,
        v8::Isolate *cx = nullptr)
    {
        if (val.IsEmpty() || !val->IsObject()) {
            return nullptr;
        }

        return T::GetInstance(val.As<v8::Object>(), cx);
    }

    /* The same for an object that is known to be one of this class */
    /* Of what a native keeps and traces */
    static inline T *GetInstance(const JSHeap<v8::Object> &held,
        v8::Isolate *cx = nullptr)
    {
        if (held.isEmpty()) {
            return nullptr;
        }

        return GetInstance(held.get(cx ? cx : v8::Isolate::GetCurrent()), cx);
    }

    static inline T *GetInstanceUnsafe(v8::Local<v8::Object> obj,
        v8::Isolate *cx = nullptr)
    {
        JSCell *cell = JSCell::From(obj, cx);

        if (!cell || !cell->m_Private) {
            return nullptr;
        }

        return T::UnWrap(cell->m_Private);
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

    static inline bool InstanceOf(v8::Local<v8::Object> obj)
    {
        JSCell *cell = JSCell::From(obj, nullptr);

        return cell && cell->m_Class == T::GetJSClass();
    }

    static inline bool InstanceOf(v8::Local<v8::Value> val)
    {
        if (val.IsEmpty() || !val->IsObject()) {
            return false;
        }

        return InstanceOf(val.As<v8::Object>());
    }

    /**
     *  Get the underlying mapped JS object : empty once it's dead
     */
    v8::Local<v8::Object> inline getJSObject() const
    {
        return m_Instance.get(m_Cx);
    }

    v8::Isolate inline *getJSContext() const
    {
        return m_Cx;
    }

    /**
     *  Protect the object against the Garbage collector.
     *  By default, |this| is tied to its JS object life, meaning it's delete'd
     *  when m_Instance becomes unreachable to the JS engine.
     *
     *  When root()'d, it's up to the C++ code to delete the object or unroot()
     *  when needed.
     *
     *  A constructor can root its object before it returns : it gives it to
     *  m_Instance first.
     */
    void root()
    {
        /*
            Assert if root() was called before the object has a JS object.
            Once found dead it's too late : it will be deleted anyway.
        */
        if (!m_Instance) {
            return;
        }

        m_Instance.setStrong(true);
    }

    /**
     *  unroot a root()'d object.
     *  Give back control to the GC.
     */
    void unroot()
    {
        /* The one of a global object lasts as long as its isolate */
        if (m_CellRoot) {
            return;
        }

        m_Instance.setStrong(false);
    }

    bool isRooted() const
    {
        return m_Instance.isStrong();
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
        /*
            Deleted by hand, or by the destructor of its owner (itself called
            by the collector) : the cell, that exists as long as it has a
            native object, has none anymore.
        */
        if (m_Cell) {
            m_Cell->m_Private = nullptr;
            m_Cell            = nullptr;
        }

        delete m_CellRoot;
    }

    virtual inline void jsTrace(JSTracer *trc) {}

    /* What the mapper itself has to trace, then jsTrace() */
    virtual inline void jsTraceInternal(JSTracer *trc)
    {
        this->jsTrace(trc);
    }

protected:
    /*
        True for the class of a global object, which overrides GetInstance() :
        its native object is the one of the context that runs, whatever |this| is
        (a function of the global object is called without it).
    */
    static constexpr bool kInstanceOfContext = false;

    /*
        True for a class whose JS objects are kept alive by other natives (a
        node by the nodes of its tree) : m_Instance is weak and can't be
        traced, so such an object also has a traced reference to its JS
        object, which the others trace with traceInstance(). Its own cell
        traces it too : the engine drops a reference nobody traces.
    */
    static constexpr bool kTracedByOthers = false;

    void traceInstance(JSTracer *trc)
    {
        m_Traced.trace(trc);
    }

    /*
        To call when this object got a link to another native object that its
        jsTrace() follows (a child appended to it) : V8 marks while JS runs,
        and a cell it already traced isn't traced again, so an object only
        reachable through that new link would be collected. This makes V8
        trace the cell again if it's marking (what a JSHeap does by itself
        when it's set).
    */
    void nativeLinked()
    {
        using cppgc::subtle::HeapConsistency;

        HeapConsistency::WriteBarrierParams params;

        if (m_Cell
            && HeapConsistency::GetWriteBarrierType(m_Cell, params)
                   == HeapConsistency::WriteBarrierType::kMarking) {
            HeapConsistency::SteeleWriteBarrier(params, m_Cell);
        }
    }

    typedef bool (T::*JSCallback)(v8::Isolate *, JSCallArgs &);
    typedef bool (*JSCallbackStatic)(v8::Isolate *, JSCallArgs &);
    typedef bool (T::*JSGetterCallback)(v8::Isolate *, JSRval);
    typedef bool (T::*JSSetterCallback)(v8::Isolate *, v8::Local<v8::Value>);

    /*
        The native object a method was called on, null (and an exception) if
        there is none.
    */
    static inline T *GetThis(v8::Isolate *cx,
                             const v8::FunctionCallbackInfo<v8::Value> &info)
    {
        T *CppObj;

        if (T::kInstanceOfContext) {
            /* The classes of the global objects find theirs otherwise */
            CppObj = T::GetInstance(v8::Local<v8::Object>(), cx);
        } else {
            /* The signature of the function says what |this| is */
            JSCell *cell = JSCell::FromInstance(info.This(), cx);

            CppObj = cell && cell->m_Private ? T::UnWrap(cell->m_Private)
                                             : nullptr;
        }

        if (__builtin_expect(!CppObj, 0)) {
            JSUtils::ReportError(cx, "Illegal invocation");
        }

        return CppObj;
    }

    template <JSCallback U, int minarg>
    static inline void JSCall(const v8::FunctionCallbackInfo<v8::Value> &info)
    {
        NIDIUM_PROFILE_NATIVE();
        v8::Isolate *cx = info.GetIsolate();
        JSCallArgs args(info);
        T *CppObj = GetThis(cx, info);

        if (!CppObj) {
            return;
        }

        /* TODO: Get the right method name */
        if (!args.requireAtLeast(cx, "method", minarg)) {
            return;
        }

        JSNativeScope scope(cx);

        scope.returned((CppObj->*U)(cx, args));
    }

    template <auto U>
    static inline void
    JSCallTyped(const v8::FunctionCallbackInfo<v8::Value> &info)
    {
        NIDIUM_PROFILE_NATIVE();
        v8::Isolate *cx = info.GetIsolate();
        JSCallArgs args(info);
        T *CppObj = GetThis(cx, info);

        if (!CppObj) {
            return;
        }

        JSNativeScope scope(cx);

        typednative::Call(cx, CppObj, U, args);
    }

    template <JSCallbackStatic U, int minarg>
    static inline void
    JSCallStatic(const v8::FunctionCallbackInfo<v8::Value> &info)
    {
        NIDIUM_PROFILE_NATIVE();
        v8::Isolate *cx = info.GetIsolate();
        JSCallArgs args(info);

        if (!args.requireAtLeast(cx, "method", minarg)) {
            return;
        }

        JSNativeScope scope(cx);

        scope.returned((*U)(cx, args));
    }

    template <JSGetterCallback U>
    static inline void JSGetter(const v8::FunctionCallbackInfo<v8::Value> &info)
    {
        NIDIUM_PROFILE_NATIVE();
        v8::Isolate *cx = info.GetIsolate();
        T *CppObj       = GetThis(cx, info);

        if (!CppObj) {
            return;
        }

        JSNativeScope scope(cx);

        scope.returned((CppObj->*U)(cx, JSRval(info.GetReturnValue())));
    }

    template <JSSetterCallback U>
    static inline void JSSetter(const v8::FunctionCallbackInfo<v8::Value> &info)
    {
        NIDIUM_PROFILE_NATIVE();
        v8::Isolate *cx = info.GetIsolate();
        T *CppObj       = GetThis(cx, info);

        if (!CppObj) {
            return;
        }

        JSNativeScope scope(cx);

        /* undefined without argument */
        scope.returned((CppObj->*U)(cx, info[0]));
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

    /*
        What a class adds to its template, once per isolate : |sig| is the
        signature of the functions that are called on its objects.
    */
    static void CustomizeTemplate(v8::Isolate *cx,
                                  v8::Local<v8::FunctionTemplate> tpl,
                                  v8::Local<v8::Signature> sig)
    {
    }

    static inline T *Constructor(v8::Isolate *cx, JSCallArgs &args,
        v8::Local<v8::Object> obj)
    {
        JSUtils::ReportError(cx, "Illegal constructor");

        return nullptr;
    }

    template<int ctor_minarg = 0>
    static void JSConstructor(const v8::FunctionCallbackInfo<v8::Value> &info)
    {
        T *obj;
        v8::Isolate *cx = info.GetIsolate();
        JSCallArgs args(info);

        if (!args.isConstructing()) {
            JSUtils::ReportError(cx, "Bad constructor");
            return;
        }

        if (!args.requireAtLeast(cx, "constructor", ctor_minarg)) {
            return;
        }

        /* An object of the class, or of the one that extends it in JS */
        v8::Local<v8::Object> ret = info.This();

        if ((obj = T::Constructor(cx, args, ret)) == nullptr) {
            return;
        }

        ClassMapper<T>::AssociateObject(cx, obj, ret);

        args.rval().setObject(ret);
    }

    /* Defines accessors and methods on an object that isn't one of the class */
    static void DefineOn(v8::Isolate *cx, v8::Local<v8::Object> jsobj,
        const JSPropertySpec *props, const JSFunctionSpec *funcs)
    {
        v8::Local<v8::Context> context = cx->GetCurrentContext();

        for (const JSPropertySpec *ps = props; ps && ps->name; ps++) {
            v8::Local<v8::Function> getter, setter;

            if (!v8::Function::New(context, ps->getter, v8::Local<v8::Value>(),
                                   0, v8::ConstructorBehavior::kThrow)
                     .ToLocal(&getter)) {
                return;
            }

            if (ps->setter
                && !v8::Function::New(context, ps->setter,
                                      v8::Local<v8::Value>(), 1,
                                      v8::ConstructorBehavior::kThrow)
                        .ToLocal(&setter)) {
                return;
            }

            jsobj->SetAccessorProperty(JSUtils::Name(cx, ps->name), getter,
                                       setter, NIDIUM_JS_FNPROPS);
        }

        for (const JSFunctionSpec *fs = funcs; fs && fs->name; fs++) {
            v8::Local<v8::Function> fn;
            v8::Local<v8::String> fname = JSUtils::Name(cx, fs->name);

            if (!v8::Function::New(context, fs->call, v8::Local<v8::Value>(),
                                   fs->nargs, v8::ConstructorBehavior::kThrow)
                     .ToLocal(&fn)) {
                return;
            }

            fn->SetName(fname);

            if (jsobj->DefineOwnProperty(context, fname, fn, NIDIUM_JS_FNPROPS)
                    .IsNothing()) {
                return;
            }
        }
    }

    /* Called by the cell of the object */
    static void CellTrace(void *priv, cppgc::Visitor *visitor)
    {
        T *CppObj = T::UnWrap(priv);

        if (CppObj) {
            CppObj->m_Traced.trace(visitor);
            CppObj->jsTraceInternal(visitor);
        }
    }

    static void CellDelete(void *priv)
    {
        // The JS object is gone, make sure nobody use it
        T *cppObj = T::UnWrap(priv);
        if (cppObj) {
            cppObj->m_Instance.reset();
            cppObj->m_Cell = nullptr;
        }

        T::Delete(priv);
    }

    static void Delete(void *ptr) {
        delete T::UnWrap(ptr);
    }

    /*
        The class is shared by all the isolates : each Thread exposes it
        again, possibly at the same time.
    */
    static void InitJSClass(JSClass *jsclass, const char *name, int slots)
    {
        if (jsclass != ClassMapper<T>::GetJSClass()) {
            /* A class that has its own says what it is */
            return;
        }

        static std::once_flag initialized;

        std::call_once(initialized, [&]() {
            jsclass->name  = name;
            jsclass->slots = slots;
        });

        assert(strcmp(jsclass->name, name) == 0);
    }

    static inline JSClass *GetJSClass()
    {
        static JSClass jsclass = { NULL, 0 };

        return &jsclass;
    }

    /* Weak : empty once the JS object is dead, before this object is deleted */
    JSInstancePtr m_Instance;
    /* The same object, for other natives to trace : see kTracedByOthers */
    JSHeap<v8::Object> m_Traced;
    v8::Isolate *m_Cx = nullptr;
    /* The cell of the JS object, while it exists */
    JSCell *m_Cell = nullptr;
    /* Only for the native object of a global object */
    cppgc::Persistent<JSCell> *m_CellRoot = nullptr;
};


} // namespace Binding
} // namespace Nidium

#endif
