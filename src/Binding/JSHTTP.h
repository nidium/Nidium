/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jshttp_h__
#define binding_jshttp_h__

#include <string>

#include <ape_netlib.h>

#include "Binding/ClassMapperWithEvents.h"
#include "Net/HTTP.h"

namespace Nidium {
namespace Binding {

class JSHTTP
    : public ClassMapperWithEvents<JSHTTP>
    , public Nidium::Net::HTTPDelegate
{
public:
    static void RegisterObject(v8::Isolate *cx);

    JSHTTP(char *url);
    virtual ~JSHTTP();

    static JSHTTP *Constructor(v8::Isolate *cx,
                               JSCallArgs &args,
                               v8::Local<v8::Object> obj);

    static JSFunctionSpec *ListMethods();

    bool request(v8::Isolate *cx,
                 v8::Local<v8::Object> options,
                 v8::Local<v8::Value> callback = v8::Local<v8::Value>());
    void onRequest(Net::HTTP::HTTPData *h,
                   Nidium::Net::HTTP::DataType) override;
    void onProgress(size_t offset,
                    size_t len,
                    Net::HTTP::HTTPData *h,
                    Nidium::Net::HTTP::DataType) override;
    void onError(Net::HTTP::HTTPError err) override;
    void onHeader() override;

    /* false with an exception pending : an option that can't be used */
    bool parseOptions(v8::Isolate *cx, v8::Local<v8::Object> options);

    JSHeap<v8::Value> m_JSCallback;

    NIDIUM_DECL_JSTRACER()
    {
        m_JSCallback.trace(trc);
        m_Reader.trace(trc);
    }

protected:
    NIDIUM_DECL_JSCALL(request);
    NIDIUM_DECL_JSCALL(stop);
    NIDIUM_DECL_JSCALL(read);

private:
    v8::Local<v8::Object> headersToJSObject();
    /* The request is over : its event goes to the listeners and the callback */
    void finish(const char *name, v8::Local<v8::Value> ev);
    /* A string of the body, read with the charset of the response. Empty
       when it's too long for one */
    v8::Local<v8::String> newString(const char *data, size_t len);
    bool setData(v8::Isolate *cx, v8::Local<v8::Value> data);

    Net::HTTP *m_HTTP = nullptr;

    bool m_Eval                     = true;
    /* The body as it came, an ArrayBuffer whatever its Content-Type (fetch()) */
    bool m_Raw = false;
    /* What the events of a response have : statusText, url, redirected */
    void setResponseProperties(JSObjectBuilder &builder);
    char *m_URL                     = nullptr;
    Net::HTTPRequest *m_HTTPRequest = nullptr;
    /* The request has the options of the constructor : request() keeps them */
    bool m_Prepared = false;
    /* How much of the body the "progress" events gave as text */
    size_t m_ProgressSent = 0;

    // {{{ stream: true, the body is taken with read()
    enum BodyState {
        /* Not a request with a stream */
        kBody_None,
        kBody_Reading,
        /* What was received and not read yet is in m_Rest, for these two */
        kBody_Ended,
        kBody_Failed
    };

    /* What waits to be read before the server has to wait */
    static const size_t kMaxWaiting = 1024 * 1024;

    void onStream(Net::HTTP::HTTPData *h);
    /* The promise of the read() that waits, which doesn't anymore */
    v8::Local<v8::Object> takeReader();
    /* Why the body can't be read : an Error with its errorCode */
    v8::Local<v8::Value> bodyError();
    void clearRest();
    /* The body ends : m_Rest takes what wasn't read */
    void endBody(BodyState state);

    bool m_Stream         = false;
    BodyState m_BodyState = kBody_None;
    /* A promise, when read() was called before there was something to read */
    JSHeap<v8::Object> m_Reader;
    buffer *m_Rest = nullptr;
    std::string m_BodyError;
    int m_BodyErrorCode = 0;
    // }}}
};

} // namespace Binding
} // namespace Nidium

#endif
