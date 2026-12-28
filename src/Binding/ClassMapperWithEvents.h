/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_classmapperwithevents_h__
#define binding_classmapperwithevents_h__

#include "Binding/JSApi.h"

#include "Binding/ClassMapper.h"
#include "Binding/JSEvents.h"

namespace Nidium {
namespace Binding {

template <typename T>
class ClassMapperWithEvents : public ClassMapper<T>
{
public:
    /*
        m_Cx and m_Instance are not visible at compilation time
        since we're extending a template.
    */
    using ClassMapper<T>::m_Cx;
    using ClassMapper<T>::m_Instance;

    typedef bool (ClassMapperWithEvents<T>::*JSCallback)(v8::Isolate *,
                                                         JSCallArgs &);

    template <JSCallback U, int minarg>
    static inline void
    JSCallInternal(const v8::FunctionCallbackInfo<v8::Value> &info)
    {
        v8::Isolate *cx = info.GetIsolate();
        JSCallArgs args(info);
        T *CppObj = ClassMapper<T>::GetThis(cx, info);

        if (!CppObj) {
            return;
        }

        /* TODO: Get the right method name */
        if (!args.requireAtLeast(cx, "method", minarg)) {
            return;
        }

        (CppObj->*U)(cx, args);
    }

    ClassMapperWithEvents() :
        m_Events(NULL)
    {

    }

    virtual ~ClassMapperWithEvents()
    {
        if (m_Events) {
            /*
                It's safe to enable again the auto delete feature from
                Nidium::Core::Hash since we are sure at this point that no event
                is currently fired.
            */
            m_Events->setAutoDelete(true);

            delete m_Events;
        }
    }

    bool JS_addEventListener(v8::Isolate *cx, JSCallArgs &args)
    {
        v8::Local<v8::String> name;

        if (!ConvertArgs(cx, args, 1, &name)) {
            return false;
        }

        if (!JSUtils::ReportIfNotFunction(cx, args[1])) {
            return false;
        }

        JSAutoByteString cname(cx, name);

        this->addJSEventListener(cname.ptr(), args[1]);
        this->onListenerAdded(cname.ptr());

        return true;
    }

    /* JS listens to |name| : for what waits until somebody does */
    virtual void onListenerAdded(const char *name)
    {
    }

    bool JS_removeEventListener(v8::Isolate *cx, JSCallArgs &args)
    {
        v8::Local<v8::String> name;

        if (!ConvertArgs(cx, args, 1, &name)) {
            return false;
        }

        JSAutoByteString cname(cx, name);

        if (args.length() == 1) {
            this->removeJSEvent(cname.ptr());
        } else {
            if (!JSUtils::ReportIfNotFunction(cx, args[1])) {
                return false;
            }

            this->removeJSEvent(cname.ptr(), args[1]);
        }

        return true;
    }

    bool JS_fireEvent(v8::Isolate *cx, JSCallArgs &args)
    {
        v8::Local<v8::String> name;
        v8::Local<v8::Object> evobj;

        if (!ConvertArgs(cx, args, 2, &name, &evobj)) {
            return false;
        }

        if (evobj.IsEmpty()) {
            return JSUtils::ReportError(cx, "Invalid event object");
        }

        JSAutoByteString cname(cx, name);

        this->fireJSEvent(cname.ptr(), evobj);

        return true;
    }

    /*
        The methods of the events are on the prototype of the class, with the
        ones of the class : ClassMapper<T>::ExposeClass() asks for them once
        per isolate.
    */
    static void CustomizeTemplate(v8::Isolate *cx,
                                  v8::Local<v8::FunctionTemplate> tpl,
                                  v8::Local<v8::Signature> sig)
    {
        v8::Local<v8::ObjectTemplate> pt = tpl->PrototypeTemplate();

        for (const JSFunctionSpec *fs = GetJSEventsFunctions(); fs->name;
             fs++) {
            pt->Set(JSUtils::Name(cx, fs->name),
                    v8::FunctionTemplate::New(
                        cx, fs->call, v8::Local<v8::Value>(), sig, fs->nargs,
                        v8::ConstructorBehavior::kThrow),
                    NIDIUM_JS_FNPROPS);
        }
    }

    static void AssociateObject(v8::Isolate *cx, T *obj,
        v8::Local<v8::Object> jsobj, bool implement = false)
    {
        ClassMapper<T>::AssociateObject(cx, obj, jsobj, implement);

        if (implement) {
            /* Not an object of the class : it has no such prototype */
            ClassMapper<T>::DefineOn(cx, jsobj, nullptr,
                                     GetJSEventsFunctions());
        }
    }

    /*
        Keep the listeners alive. Called when the JS object is traced.
    */
    void traceEvents(JSTracer *trc)
    {
        if (!m_Events) {
            return;
        }

        for (ape_htable_item_t *item = m_Events->accessCStruct()->first;
             item != NULL; item = item->lnext) {
            static_cast<JSEvents *>(item->content.addrs)->trace(trc);
        }
    }

    inline void jsTraceInternal(JSTracer *trc) override
    {
        this->traceEvents(trc);
        this->jsTrace(trc);
    }

    bool fireJSEvent(const char *name, v8::Local<v8::Value> ev)
    {
        v8::HandleScope scope(m_Cx);
        v8::Local<v8::Object> thisobj = m_Instance.get(m_Cx);

        /*
            Nobody can receive the event of an object that the GC found
            dead (its native object waits to be deleted)
        */
        if (thisobj.IsEmpty()) {
            return false;
        }

        v8::Local<v8::Value> params[1] = { ev };
        v8::Local<v8::Value> callback;
        std::string onEv = "on" + std::string(name);

        {
            /*
                Whatever is thrown from here is reported, and goes no further :
                the event is fired by native code, not by who listens.
            */
            JSAutoReport report(m_Cx);

            if (ev->IsObject()) {
                v8::Local<v8::Object> evObj = ev.As<v8::Object>();
                v8::Local<v8::Value> type;

                if (JSUtils::GetProperty(m_Cx, evObj, "type", &type)
                    && type->IsUndefined()) {
                    JSUtils::SetProperty(m_Cx, evObj, "type",
                                         JSUtils::NewString(m_Cx, name));
                }
            }

            // The getter can throw
            if (JSUtils::GetProperty(m_Cx, thisobj, onEv.c_str(), &callback)
                && JSUtils::IsCallable(callback)) {
                JSUtils::CallFunctionValue(m_Cx, thisobj, callback, params,
                                           nullptr);
            }
        }

        if (!m_Events) {
            return false;
        }

        JSEvents *events = m_Events->get(name);
        if (!events) {
            return false;
        }

        events->fire(m_Cx, ev, thisobj);

        return true;
    }

    /* Somebody gets this event : a listener, or a function as the "on" property of the object */
    bool hasJSEventListener(const char *name)
    {
        if (m_Events) {
            JSEvents *events = m_Events->get(name);

            if (events && !events->isEmpty()) {
                return true;
            }
        }

        v8::HandleScope scope(m_Cx);
        v8::Local<v8::Object> thisobj = m_Instance.get(m_Cx);

        if (thisobj.IsEmpty()) {
            return false;
        }

        v8::Local<v8::Value> callback = v8::Undefined(m_Cx);
        std::string onEv              = "on" + std::string(name);
        /* The getter can throw */
        JSAutoReport report(m_Cx);

        return JSUtils::GetProperty(m_Cx, thisobj, onEv.c_str(), &callback)
               && JSUtils::IsCallable(callback);
    }

    void removeJSEvent(char *name)
    {
        if (!m_Events) {
            return;
        }

        JSEvents *events = m_Events->get(name);
        if (!events) {
            return;
        }

        m_Events->erase(name);

        events->remove();
    }

    void removeJSEvent(char *name, v8::Local<v8::Value> func)
    {
        if (!m_Events) {
            return;
        }

        JSEvents *events = m_Events->get(name);
        if (!events) {
            return;
        }

        events->remove(func);
    }

protected:
    static JSFunctionSpec *GetJSEventsFunctions()
    {
        static JSFunctionSpec funcs[] = {
            JS_FN("addEventListener",
                (T::template JSCallInternal<&T::JS_addEventListener, 2>),
                2, NIDIUM_JS_FNPROPS),
            JS_FN("removeEventListener",
                (T::template JSCallInternal<&T::JS_removeEventListener, 1>),
                1, NIDIUM_JS_FNPROPS),
            JS_FN("fireEvent",
                (T::template JSCallInternal<&T::JS_fireEvent, 2>),
                2, NIDIUM_JS_FNPROPS),
            JS_FN("on",
                (T::template JSCallInternal<&T::JS_addEventListener, 2>),
                2, NIDIUM_JS_FNPROPS),
            JS_FN("emit",
                (T::template JSCallInternal<&T::JS_fireEvent, 2>),
                2, NIDIUM_JS_FNPROPS),
            JS_FS_END
        };

        return funcs;
    }

    void initEvents()
    {
        if (m_Events) {
            return;
        }

        m_Events = new Nidium::Core::Hash<JSEvents *>(32);
        /*
            Set Nidium::Core::Hash auto delete to false, since it's possible for
            an event to be deleted while it's fired. So we don't want to
            free the underlying object when removing it from the
           Nidium::Core::Hash
            (otherwise JSEvents::fire will attempt to use a freed object)
        */
        m_Events->setAutoDelete(false);
    }

    void addJSEventListener(char *name, v8::Local<v8::Value> func)
    {
        initEvents();

        JSEvents *events = m_Events->get(name);
        if (!events) {
            events = new JSEvents(name);
            m_Events->set(name, events);
        }

        JSEventListener *ev = new JSEventListener(m_Cx, func);

        events->add(ev);
    }

    Nidium::Core::Hash<JSEvents *> *m_Events;
};

}}

#endif
