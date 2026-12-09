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
    pointer : the JS object owns the C++ one, and deletes it when it's
    finalized.

    - A compacting collection moves objects : the pointer is updated by
      ClassMapper::JSObjectMoved().
    - During an incremental collection, an object found dead still exists
      until its finalizer runs, possibly several slices later. Reading the
      pointer then gives null : such an object must not be given back to JS.
    - Otherwise the read barrier of JS::Heap applies : an object read during
      an incremental marking is marked.
*/
class JSInstancePtr
{
public:
    JSInstancePtr() = default;

    JSInstancePtr &operator=(JSObject *obj)
    {
        m_Obj = obj;
        return *this;
    }

    operator JSObject *() const
    {
        return this->get();
    }

    /* Doesn't use the barriers : can be used during a collection */
    explicit operator bool() const
    {
        return m_Obj.unbarrieredGet() != nullptr;
    }

    JSObject *get() const
    {
        JSObject *obj = m_Obj.unbarrieredGet();

        if (!obj) {
            return nullptr;
        }

        if (!JS::RuntimeHeapIsMinorCollecting()) {
            /* Found dead by a collection in progress, not finalized yet */
            if (js::gc::EdgeNeedsSweepUnbarriered(&obj)) {
                return nullptr;
            }

            /* Moved, and the pointer wasn't updated yet */
            if (obj != m_Obj.unbarrieredGet()) {
                m_Obj.unbarrieredSet(obj);
            }
        }

        return m_Obj.get();
    }

    JSObject *unbarrieredGet() const
    {
        return m_Obj.unbarrieredGet();
    }

    void unbarrieredSet(JSObject *obj) const
    {
        m_Obj.unbarrieredSet(obj);
    }

    /* To trace it */
    JS::Heap<JSObject *> &heap()
    {
        return m_Obj;
    }

private:
    mutable JS::Heap<JSObject *> m_Obj;
};

} // namespace Binding
} // namespace Nidium

#endif
