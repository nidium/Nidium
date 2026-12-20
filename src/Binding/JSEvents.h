/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsevents_h__
#define binding_jsevents_h__

#include "Binding/JSApi.h"

#include "Binding/NidiumJS.h"
#include "Binding/ThreadLocalContext.h"
#include "Binding/ClassMapper.h"

namespace Nidium {
namespace Binding {

struct JSEventListener
{
    JSEventListener(v8::Isolate *cx, v8::Local<v8::Value> func)
    {
        m_Once = false;
        next = prev = NULL;

        m_Cx = cx;
        /*
            Reset(), not the constructor of the reference : V8 takes a
            reference constructed with its value for a part of an object
            of its C++ heap that is being made, which it will trace. While
            it marks, it neither marks the function nor keeps the
            reference : a listener added to an object that was already
            traced lost its function when that collection ended.
        */
        m_Function.Reset(cx, func);
    }

    v8::Isolate *m_Cx;
    /*
        Not a root : it's traced by the object the listener was added to
        (JSEvents::trace()), and lives as long as it. As a root, a listener
        using its target would keep it alive forever.
    */
    v8::TracedReference<v8::Value> m_Function;

    bool m_Once;

    JSEventListener *next;
    JSEventListener *prev;
};

class JSEvent : public ClassMapper<JSEvent>
{
public:
    static void RegisterObject(v8::Isolate *cx);
    static JSFunctionSpec *ListMethods();
protected:

    NIDIUM_DECL_JSCALL(stopPropagation);
    NIDIUM_DECL_JSCALL(forcePropagation);
    NIDIUM_DECL_JSCALL(preventDefault);
};

class JSEvents
{
public:
    static v8::Local<v8::Object> CreateEventObject(v8::Isolate *cx);
    static v8::Local<v8::Object>
    CreateErrorEventObject(v8::Isolate *cx, int code, const char *error);

    JSEvents(char *name)
        : m_Head(NULL), m_Queue(NULL), m_Name(strdup(name)), m_Cursors(nullptr),
          m_DeleteAfterFire(false)
    {
    }

    ~JSEvents()
    {
        JSEventListener *ev, *tmpEv;
        for (ev = m_Head; ev != NULL;) {
            tmpEv = ev->next;
            delete ev;

            ev = tmpEv;
        }
        free(m_Name);
    }

    /* Called when the object owning the listeners is traced by the GC */
    void trace(JSTracer *trc)
    {
        for (JSEventListener *ev = m_Head; ev != NULL; ev = ev->next) {
            trc->Trace(ev->m_Function);
        }
    }

    /* Nobody listens (anymore) */
    bool isEmpty() const
    {
        return m_Head == NULL;
    }

    void add(JSEventListener *ev)
    {
        ev->prev = m_Queue;
        ev->next = NULL;

        if (m_Head == NULL) {
            m_Head = ev;
        }

        if (m_Queue) {
            m_Queue->next = ev;
        }

        m_Queue = ev;
    }

    bool fire(v8::Isolate *cx,
              v8::Local<v8::Value> evobj,
              v8::Local<v8::Object> obj)
    {
        /*
            A listener can emit this event again, remove listeners (itself
            included) or remove the whole list : every dispatch has its own
            cursor, that remove() keeps valid.
        */
        Cursor cursor = { m_Head, m_Cursors };
        m_Cursors     = &cursor;

        v8::Local<v8::Value> params[1] = { evobj };

        while (cursor.next != nullptr && !m_DeleteAfterFire) {
            JSEventListener *ev = cursor.next;
            cursor.next         = ev->next;

            /* What a listener makes, and what it throws, ends with it */
            v8::HandleScope scope(cx);
            JSAutoReport report(cx);

            JSUtils::CallFunctionValue(cx, obj, ev->m_Function.Get(cx), params,
                                       nullptr);
        }

        m_Cursors = cursor.outer;

        if (m_DeleteAfterFire && m_Cursors == nullptr) {
            delete this;
        }

        return false;
    }

    void remove()
    {
        if (m_Cursors != nullptr) {
            /* Deleted by the outermost fire() */
            m_DeleteAfterFire = true;
        } else {
            delete this;
        }
    }

    void remove(v8::Local<v8::Value> func)
    {
        JSEventListener *ev;
        for (ev = m_Head; ev != nullptr; ev = ev->next) {
            if (ev->m_Function == func) {
                if (ev->prev) {
                    ev->prev->next = ev->next;
                } else {
                    m_Head = ev->next;
                }

                if (ev->next) {
                    ev->next->prev = ev->prev;
                } else {
                    m_Queue = ev->prev;
                }

                /*
                    The listener deleted is the next one of a dispatch
                    in progress : move its cursor
                */
                for (Cursor *cursor = m_Cursors; cursor != nullptr;
                     cursor         = cursor->outer) {
                    if (cursor->next == ev) {
                        cursor->next = ev->next;
                    }
                }

                delete ev;

                return;
            }
        }
    }

    JSEventListener *m_Head;
    JSEventListener *m_Queue;
    char *m_Name;

private:
    /* State of a fire() in progress, they are nested when a listener
       emits the event again */
    struct Cursor {
        JSEventListener *next;
        Cursor *outer;
    };

    Cursor *m_Cursors;
    bool m_DeleteAfterFire;
};

} // namespace Binding
} // namespace Nidium

#endif
