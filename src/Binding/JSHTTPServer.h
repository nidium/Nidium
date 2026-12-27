/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jshttpserver_h__
#define binding_jshttpserver_h__

#include "Net/HTTPServer.h"
#include "Binding/ClassMapper.h"

namespace Nidium {
namespace Binding {

class JSHTTPClientConnection;

// {{{ JSHTTPResponse
/*
    The response object the handler of a request gets. It's the one of its
    JS object, which lasts until the response is ended or the client is
    gone, and for as long as a script keeps it : what is written to it
    once the connection let go of it returns false.
*/
class JSHTTPResponse
    : public Net::HTTPResponse
    , public ClassMapper<JSHTTPResponse>
{
public:
    friend JSHTTPClientConnection;

    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();

    NIDIUM_DECL_JSTRACER()
    {
        m_Drained.trace(trc);
    }

    virtual ~JSHTTPResponse()
    {
    }

protected:
    explicit JSHTTPResponse(uint16_t code = 200);

    /* The client left before the end : response.onclose() */
    void onClose() override;
    void onDrain() override;
    /* Deleted with its JS object, not by the connection */
    void onRelease() override;

    NIDIUM_DECL_JSCALL(write);
    NIDIUM_DECL_JSCALL(writeHead);
    NIDIUM_DECL_JSCALL(setHeader);
    NIDIUM_DECL_JSCALL(end);
    NIDIUM_DECL_JSCALL(drained);

    NIDIUM_DECL_JSGETTER(bufferedAmount);

private:
    /* The promise of drained(), if one waits */
    void settleDrained(bool writable);

    JSHeap<v8::Object> m_Drained;

    bool setHeaderValue(v8::Isolate *cx, const char *name, v8::Local<v8::Value> val);
};
// }}}

// {{{ JSHTTPClientConnection
class JSHTTPClientConnection
    : public Net::HTTPClientConnection
    , public ClassMapper<JSHTTPClientConnection>
{
public:
    JSHTTPClientConnection(Net::HTTPServer *httpserver, ape_socket *socket)
        : Net::HTTPClientConnection(httpserver, socket)
    {
    }
    virtual Net::HTTPResponse *onCreateResponse() override
    {
        JSHTTPResponse *resp = new JSHTTPResponse();
        JSHTTPResponse::CreateObject(m_Cx, resp);

        /*
            Until the connection lets go of it (JSHTTPResponse::onRelease())
        */
        resp->root();

        return resp;
    }

    virtual ~JSHTTPClientConnection() {};
};
// }}}

// {{{ JSHTTPServer
class JSHTTPServer
    : public ClassMapper<JSHTTPServer>
    , public Net::HTTPServer
{
public:
    static JSHTTPServer *Constructor(v8::Isolate *cx,
                                     JSCallArgs &args,
                                     v8::Local<v8::Object> obj);

    JSHTTPServer(uint16_t port, const char *ip = "0.0.0.0");
    virtual ~JSHTTPServer();

    virtual Net::HTTPClientConnection *onClientConnect(
        ape_socket *client,
        ape_global *ape) override;

    virtual void onClientDisconnect(Net::HTTPClientConnection *client) override;
    virtual void onData(Net::HTTPClientConnection *client,
                        const char *buf,
                        size_t len) override;
    virtual bool onRequest(Net::HTTPClientConnection *client) override;

    static JSFunctionSpec *ListMethods();
    static void RegisterObject(v8::Isolate *cx);

protected:
    NIDIUM_DECL_JSCALL(stop);

private:
    /* request.data is an ArrayBuffer, not a string */
    bool m_Binary = false;
};
// }}}

} // namespace Binding
} // namespace Nidium

#endif
