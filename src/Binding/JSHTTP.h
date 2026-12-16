/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jshttp_h__
#define binding_jshttp_h__

#include <ape_netlib.h>
#include <ape_array.h>

#include "Binding/ClassMapperWithEvents.h"
#include "Net/HTTP.h"

namespace Nidium {
namespace Binding {

class JSHTTP : public ClassMapperWithEvents<JSHTTP>,
               public Nidium::Net::HTTPDelegate
{
public:
    static void RegisterObject(v8::Isolate *cx);

    JSHTTP(char *url);
    virtual ~JSHTTP();

    static JSHTTP *Constructor(v8::Isolate *cx, JSCallArgs &args,
        v8::Local<v8::Object> obj);

    static JSFunctionSpec *ListMethods();

    bool request(v8::Isolate *cx,
                 v8::Local<v8::Object> options,
                 v8::Local<v8::Value> callback = v8::Local<v8::Value>());
    void onRequest(Net::HTTP::HTTPData *h, Nidium::Net::HTTP::DataType);
    void onProgress(size_t offset,
                    size_t len,
                    Net::HTTP::HTTPData *h,
                    Nidium::Net::HTTP::DataType);
    void onError(Net::HTTP::HTTPError err);
    void onError(const char *err);
    void onError(int code, const char *err);
    void onHeader();

    void fireJSEvent(const char *name, v8::Local<v8::Value> ev);
    void parseOptions(v8::Isolate *cx, v8::Local<v8::Object> options);
    Net::HTTPRequest *getRequest(v8::Isolate *cx);

    JSHeap<v8::Value> m_JSCallback;

    NIDIUM_DECL_JSTRACER()
    {
        m_JSCallback.trace(trc);
    }

protected:

    NIDIUM_DECL_JSCALL(request);
    NIDIUM_DECL_JSCALL(stop);

private:
    void headersToJSObject(v8::Local<v8::Object> *obj);

    Net::HTTP *m_HTTP = nullptr;

    bool m_Eval                     = true;
    char *m_URL                     = nullptr;
    Net::HTTPRequest *m_HTTPRequest = nullptr;
};

} // namespace Binding
} // namespace Nidium

#endif
