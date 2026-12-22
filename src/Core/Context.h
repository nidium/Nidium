/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_context_h__
#define core_context_h__

#include "Binding/NidiumJS.h"
#include <string>
#include <assert.h>

typedef struct _ape_timer_t ape_timer_t;
typedef struct _ape_global ape_global;

namespace Nidium {

namespace Binding {
class NidiumJS;
}

namespace Core  {


class Context : public Nidium::Core::Messages
{
public:
    Context(ape_global *ape);
    virtual ~Context();

    template <typename T>
    static T *GetObject(v8::Isolate *cx)
    {
        return static_cast<T *>(Binding::NidiumJS::GetObject(cx)->getContext());
    }

    template <typename T>
    static T *GetObject(Binding::NidiumJS *njs)
    {
        return static_cast<T *>(njs->getContext());
    }
    template <typename T>
    static T *GetObject()
    {
        return static_cast<T *>(Binding::NidiumJS::GetObject(NULL)->getContext());
    }

    ape_global *getAPE() const
    {
        return m_APECtx;
    }

    Binding::NidiumJS *getNJS() const
    {
        return m_JS;
    }

    virtual void onMessage(const SharedMessages::Message &msg) override;
    virtual void onMessageLost(const SharedMessages::Message &msg) override;

    /* Can be called from any thread. Call it once per line, they could be interleaved */
    virtual void log(const char *str);
    virtual void vlog(const char *format, ...);
    // Not an overload of vlog() : va_list is a "char *" on arm64 macOS, hence
    // vlog("%s", str) would be ambiguous
    virtual void vlogArgs(const char *format, va_list args);
    virtual void logClear(){};
    virtual void logShow(){};
    virtual void logHide(){};

protected:

    enum ContextMessage
    {
        kContextMessage_log,
        /* Frontend only : calls made by other threads, see Frontend::Context::log() */
        kContextMessage_threadLog,
        kContextMessage_threadLogClear,
        kContextMessage_threadLogShow,
        kContextMessage_threadLogHide
    };

    static int Ping(void *arg);

    void destroyJS()
    {
        if (m_JS) {
            delete m_JS;
            m_JS = NULL;
        }
    }
    Binding::NidiumJS *m_JS;
    ape_global *m_APECtx;
    ape_timer_t *m_PingTimer;

};

} // namespace Core
} // namespace Nidium

#endif
