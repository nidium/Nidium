/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsinstanceptr_h__
#define binding_jsinstanceptr_h__

#include "Binding/JSApi.h"

namespace Nidium {
namespace Binding {

/*
    The JS object of a native one (ClassMapper::m_Instance). It's a weak
    handle : the JS object owns the C++ one, which is deleted once the
    collector found the JS object dead.

    - Between the collection that finds it dead and the one that deletes the
      native object (the sweeping of the C++ heap, later), reading the handle
      gives nothing : such an object can't be given back to JS.
    - setStrong() makes it a root (ClassMapper::root()).

    Only for the thread of its isolate.
*/
class JSInstancePtr
{
public:
    JSInstancePtr() = default;

    void set(v8::Isolate *cx, v8::Local<v8::Object> obj)
    {
        if (obj.IsEmpty()) {
            m_Obj.Reset();
            return;
        }

        m_Obj.Reset(cx, obj);

        if (!m_Strong) {
            m_Obj.SetWeak();
        }
    }

    void reset()
    {
        m_Obj.Reset();
        m_Strong = false;
    }

    /* For the isolate of the thread */
    JSInstancePtr &operator=(v8::Local<v8::Object> obj)
    {
        this->set(v8::Isolate::GetCurrent(), obj);

        return *this;
    }

    JSInstancePtr &operator=(std::nullptr_t)
    {
        m_Obj.Reset();

        return *this;
    }

    operator v8::Local<v8::Object>() const
    {
        return this->get();
    }

    operator v8::Local<v8::Value>() const
    {
        return this->get();
    }

    explicit operator bool() const
    {
        return !m_Obj.IsEmpty();
    }

    /* An empty handle once the object is dead */
    v8::Local<v8::Object> get(v8::Isolate *cx) const
    {
        return m_Obj.Get(cx);
    }

    v8::Local<v8::Object> get() const
    {
        return m_Obj.Get(v8::Isolate::GetCurrent());
    }

    void setStrong(bool strong)
    {
        if (strong == m_Strong) {
            return;
        }

        m_Strong = strong;

        if (m_Obj.IsEmpty()) {
            return;
        }

        if (strong) {
            m_Obj.ClearWeak<void>();
        } else {
            m_Obj.SetWeak();
        }
    }

    bool isStrong() const
    {
        return m_Strong;
    }

private:
    JSInstancePtr(const JSInstancePtr &) = delete;
    JSInstancePtr &operator=(const JSInstancePtr &) = delete;

    v8::Global<v8::Object> m_Obj;
    bool m_Strong = false;
};

} // namespace Binding
} // namespace Nidium

#endif
