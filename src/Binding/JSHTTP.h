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

class JSHTTP
    : public ClassMapperWithEvents<JSHTTP>
    , public Nidium::Net::HTTPDelegate
{
public:
    static void RegisterObject(JSContext *cx);

    JSHTTP(char *url);
    virtual ~JSHTTP();

    static JSHTTP *Constructor(JSContext *cx,
                               JS::CallArgs &args,
                               JS::HandleObject obj);

    static JSFunctionSpec *ListMethods();

    bool request(JSContext *cx,
                 JS::HandleObject options,
                 JS::HandleValue callback = JS::NullHandleValue);
    void onRequest(Net::HTTP::HTTPData *h,
                   Nidium::Net::HTTP::DataType) override;
    void onProgress(size_t offset,
                    size_t len,
                    Net::HTTP::HTTPData *h,
                    Nidium::Net::HTTP::DataType) override;
    void onError(Net::HTTP::HTTPError err) override;
    void onHeader() override;

    /* false with an exception pending : an option that can't be used */
    bool parseOptions(JSContext *cx, JS::HandleObject options);

    JS::Heap<JS::Value> m_JSCallback;

    NIDIUM_DECL_JSTRACER()
    {
        JS::TraceEdge(trc, &m_JSCallback, "JSHTTP callback");
    }

protected:
    NIDIUM_DECL_JSCALL(request);
    NIDIUM_DECL_JSCALL(stop);

private:
    JSObject *headersToJSObject();
    /* The request is over : its event goes to the listeners and the callback */
    void finish(const char *name, JS::HandleValue ev);
    /* A string of the body, read with the charset of the response */
    JSString *newString(const char *data, size_t len);
    bool setData(JSContext *cx, JS::HandleValue data);

    Net::HTTP *m_HTTP = nullptr;

    bool m_Eval                     = true;
    char *m_URL                     = nullptr;
    Net::HTTPRequest *m_HTTPRequest = nullptr;
    /* The request has the options of the constructor : request() keeps them */
    bool m_Prepared = false;
    /* How much of the body the "progress" events gave as text */
    size_t m_ProgressSent = 0;
};

} // namespace Binding
} // namespace Nidium

#endif
