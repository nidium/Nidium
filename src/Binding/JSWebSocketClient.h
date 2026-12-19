/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jswebsocketclient_h__
#define binding_jswebsocketclient_h__

#include <cstddef>

#include "Core/Messages.h"
#include "Net/WebSocketClient.h"
#include "Binding/ClassMapper.h"

namespace Nidium {
namespace Binding {

class JSWebSocket : public ClassMapper<JSWebSocket>, public Nidium::Core::Messages
{
public:
    JSWebSocket(const char *host, unsigned short port, const char *path);
    virtual ~JSWebSocket();
    void connect(v8::Isolate *cx, bool ssl, bool verifyCertificate);
    static void RegisterObject(v8::Isolate *cx);
    void onMessage(const Nidium::Core::SharedMessages::Message &msg);

    Nidium::Net::WebSocketClient *ws() const
    {
        return m_WebSocketClient;
    }
    static JSWebSocket *Constructor(v8::Isolate *cx, JSCallArgs &args,
        v8::Local<v8::Object> obj);

    static JSFunctionSpec *ListMethods();

protected:
    NIDIUM_DECL_JSCALL(send);
    NIDIUM_DECL_JSCALL(close);
    NIDIUM_DECL_JSCALL(ping);

private:
    bool setHeaders(v8::Isolate *cx, v8::Local<v8::Value> headers);

    Nidium::Net::WebSocketClient *m_WebSocketClient;
};

} // namespace Binding
} // namespace Nidium

#endif
