/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_nidiumjs_h__
#define binding_nidiumjs_h__

/*
    Time between two collections started by NidiumJS::maybeGC() while JS runs : what the native objects
    V8 isn't told about weigh (the textures of WebGL, sockets, files), see maybeGC()
*/
#define NIDIUM_GC_PERIOD_MS 10000
/* Time given to each slice of a collection */
#define NIDIUM_GC_SLICE_MS 2
/* A collection that gives back the memory it can runs after this idle time */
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

class JSModuleLoader;
template<typename T>class ClassMapper;

typedef struct _ape_global ape_global;

class NidiumJSDelegate;

/*
    Writes an error on the console of the context : the message, where it was
    thrown and its stack, when they are known.
*/
void reportError(v8::Isolate *cx,
                 const char *message,
                 const char *filename = nullptr,
                 int line             = 0,
                 const char *stack    = nullptr,
                 bool warning         = false);

/*
    What a structured clone does with the objects of the classes of nidium
    (see JSUtils::WriteStructuredClone()). The one that writes says it wrote
    nothing by returning false : the object is then an empty one. What it
    writes starts with a tag (WriteUint32()), NidiumJS::kSctag_Max or more,
    which the one that reads is given.
*/
typedef bool (*WriteStructuredCloneOp)(v8::Isolate *cx,
                                       v8::ValueSerializer *w,
                                       v8::Local<v8::Object> obj,
                                       void *closure);
typedef v8::Local<v8::Object> (*ReadStructuredCloneOp)(v8::Isolate *cx,
                                                       v8::ValueDeserializer *r,
                                                       uint32_t tag,
                                                       void *closure);

class NidiumJS
{
public:
    explicit NidiumJS(ape_global *net, Core::Context *context);
    ~NidiumJS();

    enum Sctag
    {
        kSctag_Function = 1,
        kSctag_Hidden,
        kSctag_Max
    };

    /* The isolate : |cx| everywhere, as it was a v8::Isolate */
    v8::Isolate *m_Cx;

    struct _ape_global *m_Net;

    static NidiumJS *GetObject(v8::Isolate *cx = NULL);
    static ape_global *GetNet();
    static void InitNet(ape_global *net);

    /* Starts V8, once for the process */
    static void Init();

    Core::Context *getContext()
    {
        return m_Context;
    }

    v8::Isolate *getJSContext() const
    {
        return this->m_Cx;
    }

    void setStrictMode(bool val)
    {
        m_JSStrictMode = val;
    }

    void loadGlobalObjects();

    static void CopyProperties(v8::Isolate *cx,
                               v8::Local<v8::Object> source,
                               v8::Local<v8::Object> into);
    static int LoadScriptReturn(v8::Isolate *cx,
                                const char *data,
                                size_t len,
                                const char *filename,
                                v8::Local<v8::Value> *ret);
    static int LoadScriptReturn(v8::Isolate *cx,
                                const char *filename,
                                v8::Local<v8::Value> *ret);
    int LoadScriptContent(const char *data, size_t len, const char *filename);

    char *LoadScriptContentAndGetResult(const char *data,
                                        size_t len,
                                        const char *filename);
    int LoadScript(const char *filename);

    /*
        Whether this is a whole script, or one that only misses its end : what
        a prompt asks to know if it waits for another line.
    */
    bool isCompilableUnit(const char *data, size_t len);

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

    /*
        Makes a context with the global object of nidium. It's not entered.
        The caller has a handle scope.
    */
    static v8::Local<v8::Context>
    CreateJSGlobal(v8::Isolate *cx, NidiumJS *njs = nullptr);

    /*
        Create the isolate of the current thread, which enters it for good.
        |priv| is the value returned by GetContextPrivate().
    */
    static v8::Isolate *CreateJSContext(NidiumJS *njs, void *priv);
    static void DestroyJSContext(v8::Isolate *cx);
    static void *GetContextPrivate(v8::Isolate *cx);
    static void SetContextPrivate(v8::Isolate *cx, void *priv);

    static void ReportUnhandledRejections(v8::Isolate *cx);

    /* Runs what V8 asked the thread of this isolate to run. True if something ran */
    static bool RunPlatformTasks(v8::Isolate *cx);

private:
    /*
        Compile & execute some UTF-8 encoded JS. What it throws is reported, or
        goes up to the JS that asked. |rval| can be null.
    */
    bool evaluate(const char *data,
                  size_t len,
                  const char *filename,
                  v8::Local<v8::Value> *rval);

    JSModuleLoader *m_ModuleLoader = nullptr;
    bool m_JSStrictMode;
    /* State of the last collection asked by maybeGC() */
    uint64_t m_GCEntryCount = 0;
    uint64_t m_GCTime       = 0;
    /* When JS ran last (maybeGC()) */
    uint64_t m_GCIdleSince  = 0;
    /* The memory was given back since the last time some JS ran */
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
