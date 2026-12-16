/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsfs_h__
#define binding_jsfs_h__

#include "Core/Messages.h"
#include "Core/TaskManager.h"
#include "Binding/ClassMapper.h"

namespace Nidium {
namespace Binding {

// {{{ JSAsyncHandler
#define NIDIUM_ASYNC_MAXCALLBACK 4
class JSAsyncHandler : public Nidium::Core::Managed
{
public:
    JSAsyncHandler(v8::Isolate *ctx) : m_Ctx(ctx)
    {
    }

    virtual ~JSAsyncHandler()
    {
    }

    void setCallback(int idx, v8::Local<v8::Object> callback)
    {
        if (idx >= NIDIUM_ASYNC_MAXCALLBACK || m_Ctx == NULL) {
            return;
        }

        if (!m_CallBack[idx].initialized()) {
            m_CallBack[idx].init(m_Ctx);
        }

        m_CallBack[idx] = callback;
    }

    v8::Local<v8::Object> getCallback(int idx) const
    {
        if (idx >= NIDIUM_ASYNC_MAXCALLBACK || m_Ctx == NULL
            || !m_CallBack[idx].initialized()) {
            return {};
        }

        return m_CallBack[idx];
    }

    v8::Isolate *getJSContext() const
    {
        return m_Ctx;
    }

    virtual void onMessage(const Nidium::Core::SharedMessages::Message &msg)
        = 0;

private:
    v8::Isolate *m_Ctx;
    /* The callbacks are used after the tasks are done : keep them alive */
    JSPersistent<v8::Object> m_CallBack[NIDIUM_ASYNC_MAXCALLBACK];
};
// }}}

class JSFS : public ClassMapper<JSFS>, public Nidium::Core::Managed
{
public:
    static void RegisterObject(v8::Isolate *cx);
    static JSFunctionSpec *ListMethods();
protected:
    NIDIUM_DECL_JSCALL(readDir);
};

} // namespace Binding
} // namespace Nidium

#endif
