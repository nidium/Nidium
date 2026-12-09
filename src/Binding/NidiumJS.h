/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_nidiumjs_h__
#define binding_nidiumjs_h__

/* Time between two collections started by NidiumJS::maybeGC() */
#define NIDIUM_GC_PERIOD_MS 3000
/* Time given to each slice of a collection */
#define NIDIUM_GC_SLICE_MS 2
/* A collection that also compacts the heap runs after this idle time */
#define NIDIUM_GC_SHRINK_IDLE_MS 10000

#include <stdint.h>
#include <stddef.h>
#include <unordered_map>

#include "Binding/JSApi.h"

#include "Core/Hash.h"
#include "Core/Messages.h"
#include "Core/SharedMessages.h"


struct _ape_htable;

namespace Nidium {
namespace Core {
class Context;
}
namespace Binding {

class JSModules;
class JSModuleLoader;
template<typename T>class ClassMapper;

typedef struct _ape_global ape_global;

class NidiumJSDelegate;

void reportError(JSContext *cx, const char *message, JSErrorReport *report);

class NidiumJS
{
public:
    explicit NidiumJS(ape_global *net, Core::Context *context);
    ~NidiumJS();

    enum Sctag
    {
        kSctag_Function = JS_SCTAG_USER_MIN + 1,
        kSctag_Hidden,
        kSctag_Max
    };

    JSContext *m_Cx;

    Nidium::Core::Hash<JSObject *> m_JsObjects;

    struct _ape_htable *m_RootedObj;
    struct _ape_global *m_Net;

    static NidiumJS *GetObject(JSContext *cx = NULL);
    static ape_global *GetNet();
    static void InitNet(ape_global *net);

    static void Init();

    Core::Context *getContext()
    {
        return m_Context;
    }

    JSContext *getJSContext() const
    {
        return this->m_Cx;
    }

    void setStrictMode(bool val)
    {
        m_JSStrictMode = val;
    }

    void loadGlobalObjects();

    static void CopyProperties(JSContext *cx,
                               JS::HandleObject source,
                               JS::MutableHandleObject into);
    static int LoadScriptReturn(JSContext *cx,
                                const char *data,
                                size_t len,
                                const char *filename,
                                JS::MutableHandleValue ret);
    static int LoadScriptReturn(JSContext *cx,
                                const char *filename,
                                JS::MutableHandleValue ret);
    int LoadScriptContent(const char *data, size_t len, const char *filename,
        JS::HandleObject scope = nullptr);

    char *LoadScriptContentAndGetResult(const char *data,
                                        size_t len,
                                        const char *filename);
    int LoadScript(const char *filename);

    /* The same for ES modules (Binding/JSModuleLoader.h) */
    int LoadModule(const char *filename);
    int LoadModuleContent(const char *data,
                          size_t len,
                          const char *filename,
                          bool isInline = false);

    JSModuleLoader *getModuleLoader() const
    {
        return m_ModuleLoader;
    }

    void gc();
    bool maybeGC();
    void bindNetObject(ape_global *net);

    static JSStructuredCloneCallbacks *m_JsScc;
    static JSObject *readStructuredCloneOp(JSContext *cx,
                                           JSStructuredCloneReader *r,
                                           const JS::CloneDataPolicy &policy,
                                           uint32_t tag,
                                           uint32_t data,
                                           void *closure);

    static bool writeStructuredCloneOp(JSContext *cx,
                                       JSStructuredCloneWriter *w,
                                       JS::HandleObject obj,
                                       bool *sameProcessScopeRequired,
                                       void *closure);

    void logf(const char *format, ...);
    void log(const char *format);
    void logclear();

    void setStructuredCloneAddition(WriteStructuredCloneOp write,
                                    ReadStructuredCloneOp read)
    {
        m_StructuredCloneAddition.write = write;
        m_StructuredCloneAddition.read  = read;
    }

    ReadStructuredCloneOp getReadStructuredCloneAddition() const
    {
        return m_StructuredCloneAddition.read;
    }
    
    WriteStructuredCloneOp getWriteStructuredCloneAddition() const
    {
        return m_StructuredCloneAddition.write;
    }

    static JSObject *CreateJSGlobal(JSContext *cx, NidiumJS *njs = nullptr);

    /*
        Create the JS context of the current thread.
        |priv| is the value returned by GetContextPrivate().
    */
    static JSContext *CreateJSContext(NidiumJS *njs, void *priv,
                                      JSRuntime *parent = nullptr);
    static void DestroyJSContext(JSContext *cx);
    static void *GetContextPrivate(JSContext *cx);
    static void SetContextPrivate(JSContext *cx, void *priv);

    static void ReportUnhandledRejections(JSContext *cx);

private:
    /*
        Compile & execute some UTF-8 encoded JS. Errors are reported.
    */
    bool evaluate(const char *data,
                  size_t len,
                  const char *filename,
                  JS::HandleObject scope,
                  JS::MutableHandleValue *rval);

    JSModules *m_Modules;
    JSModuleLoader *m_ModuleLoader = nullptr;
    JS::Realm *m_OldRealm;
    bool m_JSStrictMode;
    /* State of the last collection asked by maybeGC() */
    uint64_t m_GCEntryCount = 0;
    uint64_t m_GCTime       = 0;
    /* The heap was compacted since the last time some JS ran */
    bool m_GCShrunk         = true;
    Core::Context *m_Context;

    struct
    {
        WriteStructuredCloneOp write;
        ReadStructuredCloneOp read;
    } m_StructuredCloneAddition;
};

} // namespace Binding
} // namespace Nidium

#endif
