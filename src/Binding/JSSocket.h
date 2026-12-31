/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jssocket_h__
#define binding_jssocket_h__

#include <ape_netlib.h>

#include "Binding/ClassMapper.h"

namespace Nidium {
namespace Binding {

#define SOCKET_LINEBUFFER_MAX 8192

class JSSocketBase
{
protected:
    JSSocketBase(v8::Isolate *cx, const char *host,
             unsigned short port);
    virtual ~JSSocketBase();

public:
    enum SocketType
    {
        kSocketType_Binary          = 1 << 0,
        kSocketType_Readline        = 1 << 1,
        kSocketType_Server          = 1 << 2,
        kSocketType_ConnectedClient = 1 << 3
    };
    int write(unsigned char *data,
              size_t len,
              ape_socket_data_autorelease data_type);

    void disconnect();
    void shutdown();

    void dettach();
    bool isAttached();

    bool isJSCallable();

    void onRead(const char *data, size_t len);

    /*
        What handles the event |name| of this socket, and whether the handler
        is given the socket as its first argument.

        A client of our own server handles its own events when it has a
        handler of its own, and the server that accepted it does otherwise :
        it's then given the client, as onread(client, data). Until 2026-12-31
        the server handled every event of its clients, whatever they had
        (issue 76).

        False when neither of them has a handler.
    */
    bool getEventHandler(const char *name,
                         v8::Local<v8::Object> *receiver,
                         v8::Local<v8::Value> *handler,
                         bool *takesSocket) const;

    JSSocketBase *getParentServer() const
    {
        return m_ParentServer;
    }

    void setParentServer(JSSocketBase *parent)
    {
        m_ParentServer = parent;
        m_Flags |= JSSocketBase::kSocketType_ConnectedClient;
    }

    int getFlags() const
    {
        return m_ParentServer ? m_ParentServer->m_Flags : m_Flags;
    }

    const char *getEncoding() const
    {
        return m_ParentServer ? m_ParentServer->m_Encoding : m_Encoding;
    }

    uint8_t getFrameDelimiter() const
    {
        return m_ParentServer ? m_ParentServer->m_FrameDelimiter
                              : m_FrameDelimiter;
    }

    bool isClientFromOwnServer() const
    {
        return (m_ParentServer != NULL);
    }

    v8::Local<v8::Object> getReceiverJSObject() const
    {
        return m_ParentServer ? m_ParentServer->getjsobj()
                              : this->getjsobj();
    }

    virtual v8::Local<v8::Object> getjsobj() const=0;
    void readFrame(const char *buf, size_t len);

    /*
        These need to be public because we don't forward APE_socket callbacks
        to the class directly.

        We will need to implement a C++ APE_Socket wrapper in order to fix this
    */
    char *m_Host;
    unsigned short m_Port;
    ape_socket *m_Socket;
    int m_Flags;

    char *m_Encoding;

    struct
    {
        char *data;
        size_t pos;
    } m_LineBuffer;

    uint8_t m_FrameDelimiter;

    JSSocketBase *m_ParentServer;

    int m_TCPTimeout;

    v8::Isolate *m_Cx;
};

class JSSocket : public JSSocketBase,
                 public ClassMapper<JSSocket>
{
public:
    using ClassMapper<JSSocket>::m_Cx;

    JSSocket(v8::Isolate *cx, const char *host, unsigned short port) :
        JSSocketBase(cx, host, port)
    {

    }

    v8::Local<v8::Object> getjsobj() const
    {
        return m_Instance;
    }

    virtual ~JSSocket(){};

    static void RegisterObject(v8::Isolate *cx);
    static JSSocket *Constructor(v8::Isolate *cx, JSCallArgs &args,
        v8::Local<v8::Object> obj);
    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();




protected:
    NIDIUM_DECL_JSCALL(listen);
    NIDIUM_DECL_JSCALL(connect);
    NIDIUM_DECL_JSCALL(write);
    NIDIUM_DECL_JSCALL(disconnect);
    NIDIUM_DECL_JSCALL(sendTo);

    NIDIUM_DECL_JSGETTERSETTER(binary);
    NIDIUM_DECL_JSGETTERSETTER(readline);
    NIDIUM_DECL_JSGETTERSETTER(encoding);
    NIDIUM_DECL_JSGETTERSETTER(timeout);

};

class JSSocketClientConnection : public JSSocketBase,
                                 public ClassMapper<JSSocketClientConnection>
{
public:
    using ClassMapper<JSSocketClientConnection>::m_Cx;

    JSSocketClientConnection(v8::Isolate *cx,
        const char *host, unsigned short port) :
        JSSocketBase(cx, host, port)
    {
    }

    v8::Local<v8::Object> getjsobj() const
    {
        return m_Instance;
    }

    virtual ~JSSocketClientConnection(){};

    static JSFunctionSpec *ListMethods();
protected:

    NIDIUM_DECL_JSCALL(write);
    NIDIUM_DECL_JSCALL(disconnect);
    NIDIUM_DECL_JSCALL(sendFile);
};

} // namespace Binding
} // namespace Nidium

#endif
