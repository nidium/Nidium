/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSSocket.h"

#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#ifndef _WIN32
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#endif
#include "Binding/JSApi.h"

#include "Binding/JSUtils.h"
#include "Binding/NidiumJS.h"
#include "Core/Port.h"


namespace Nidium {
namespace Binding {

JSSocketBase::JSSocketBase(v8::Isolate *cx, const char *host,
                   unsigned short port)
    : m_Socket(NULL), m_Flags(0),
      m_FrameDelimiter('\n'), m_ParentServer(NULL), m_TCPTimeout(0), m_Cx(cx)
{
    m_Host = strdup(host);
    m_Port = port;

    m_LineBuffer.pos  = 0;
    m_LineBuffer.data = NULL;

    m_Encoding = NULL;
}

bool JSSocketBase::getEventHandler(const char *name,
                                   v8::Local<v8::Object> *receiver,
                                   v8::Local<v8::Value> *handler,
                                   bool *takesSocket) const
{
    *takesSocket = false;

    if (isClientFromOwnServer()) {
        v8::Local<v8::Object> self = this->getjsobj();

        if (JSUtils::GetProperty(m_Cx, self, name, handler)
            && (*handler)->IsFunction()) {
            *receiver = self;

            return true;
        }
    }

    v8::Local<v8::Object> server = getReceiverJSObject();

    if (!JSUtils::GetProperty(m_Cx, server, name, handler)
        || !(*handler)->IsFunction()) {
        return false;
    }

    *receiver    = server;
    *takesSocket = isClientFromOwnServer();

    return true;
}

void JSSocketBase::readFrame(const char *buf, size_t len)
{
    v8::Local<v8::Value> onread;
    v8::Local<v8::Value> rval;
    v8::Local<v8::Value> jdata[2];
    v8::Local<v8::String> tstr = JSUtils::NewStringWithEncoding(
                                    m_Cx, buf, len, this->getEncoding());
    v8::Local<v8::String> jstr;
    jstr = tstr;

    if (m_LineBuffer.pos
        && (this->getFlags() & JSSocket::kSocketType_Readline)) {
        v8::Local<v8::String> left = JSUtils::NewStringWithEncoding(
                                        m_Cx, m_LineBuffer.data,
                                        m_LineBuffer.pos, this->getEncoding());

        jstr             = v8::String::Concat(m_Cx, left, tstr);
        m_LineBuffer.pos = 0;
    }

    v8::Local<v8::Object> obj;
    bool takesSocket;

    if (!this->getEventHandler("onread", &obj, &onread, &takesSocket)) {
        return;
    }

    if (takesSocket) {
        jdata[0] = JSUtils::ObjectOrNullValue(m_Cx, this->getjsobj());
        jdata[1] = jstr;
    } else {
        jdata[0] = jstr;
    }

    /*
        What the callback writes is sent at once. It can close the
        socket : it's then released later, by a timer.
    */
    ape_socket *socket = m_Socket;

    APE_socket_cork(socket);
    JSUtils::CallFunctionValue(m_Cx, obj, onread, jdata, &rval);
    APE_socket_uncork(socket);
}

bool JSSocketBase::isAttached()
{
    return (m_Socket != NULL);
}

bool JSSocketBase::isJSCallable()
{
    if (m_ParentServer && m_ParentServer->getjsobj().IsEmpty()) {
        return false;
    }
    return !this->getjsobj().IsEmpty();
}

void JSSocketBase::dettach()
{
    if (isAttached()) {
        m_Socket->ctx = NULL;
        m_Socket      = NULL;
    }
}

int JSSocketBase::write(unsigned char *data,
                    size_t len,
                    ape_socket_data_autorelease data_type)
{
    if (!m_Socket || !m_Socket->ctx) {
        return 0;
    }

    return APE_socket_write(m_Socket, data, len, data_type);
}

void JSSocketBase::disconnect()
{
    APE_socket_shutdown_now(m_Socket);
}

void JSSocketBase::onRead(const char *data, size_t len)
{
    v8::Local<v8::Value> onread;
    v8::Local<v8::Value> rval;

    if (!isJSCallable()) {
        return;
    }

    v8::Local<v8::Value> jdata;

    if (this->getFlags() & JSSocket::kSocketType_Binary) {
        jdata = JSUtils::NewArrayBufferWithCopiedContents(m_Cx, len, data);

    } else if (this->getFlags() & JSSocket::kSocketType_Readline) {
        const char *pBuf = data;
        size_t tlen      = len;
        char *eol;

        // TODO: new style cast
        while (
            tlen > 0
            && (eol = (char *)(memchr(pBuf, this->getFrameDelimiter(), tlen)))
                   != NULL) {

            size_t pLen = eol - pBuf;
            tlen -= pLen;
            if (tlen-- > 0) {
                this->readFrame(pBuf, pLen);
                pBuf = eol + 1;
            }
        }

        if (tlen && tlen + m_LineBuffer.pos <= SOCKET_LINEBUFFER_MAX) {
            memcpy(m_LineBuffer.data + m_LineBuffer.pos, pBuf, tlen);
            m_LineBuffer.pos += tlen;
        } else if (tlen) {
            m_LineBuffer.pos = 0;
        }

        return;
    } else {
        jdata = JSUtils::NewStringWithEncoding(m_Cx, data, len,
                                               this->getEncoding());
    }

    v8::Local<v8::Object> obj;
    bool takesSocket;

    if (!this->getEventHandler("onread", &obj, &onread, &takesSocket)) {
        return;
    }

    v8::Local<v8::Value> jparams[2];

    if (takesSocket) {
        jparams[0] = JSUtils::ObjectOrNullValue(m_Cx, this->getjsobj());
        jparams[1] = jdata;
    } else {
        jparams[0] = jdata;
    }

    ape_socket *socket = m_Socket;

    APE_socket_cork(socket);
    JSUtils::CallFunctionValue(m_Cx, obj, onread, jparams, &rval);
    APE_socket_uncork(socket);
}

void JSSocketBase::shutdown()
{
    if (!m_Socket || !m_Socket->ctx) {
        return;
    }
    APE_socket_shutdown(m_Socket);
}

JSSocketBase::~JSSocketBase()
{
    if (isAttached()) {
        m_Socket->ctx = NULL;
        this->disconnect();
    }
    free(m_Host);
    if (m_LineBuffer.data) {
        free(m_LineBuffer.data);
    }

    if (m_Encoding) {
        free(m_Encoding);
    }
}


// }}}

// {{{ Socket server/client common callbacks
static void nidium_socket_wrapper_client_onmessage(ape_socket *socket_server,
                                                   ape_global *ape,
                                                   const unsigned char *packet,
                                                   size_t len,
                                                   struct sockaddr_in *addr,
                                                   void *socket_arg)
{
    v8::Isolate *cx;
    JSSocket *nsocket = static_cast<JSSocket *>(socket_server->ctx);

    if (nsocket == NULL || !nsocket->isJSCallable()) {
        return;
    }

    cx = nsocket->getJSContext();
    v8::Local<v8::Value> jparams[2];
    v8::Local<v8::Value> onmessage;
    v8::Local<v8::Value> rval;

    if (nsocket->m_Flags & JSSocket::kSocketType_Binary) {
        v8::Local<v8::Object> arrayBuffer = JSUtils::NewArrayBufferWithCopiedContents(cx, len, packet);

        jparams[0] = arrayBuffer;

    } else {
        // TODO: new style cast
        v8::Local<v8::String> jstr = JSUtils::NewStringWithEncoding(cx, (char *)(packet), len,
                                               nsocket->m_Encoding);

        jparams[0] = jstr;
    }

    v8::Local<v8::Object> obj = nsocket->getJSObject();
    if (JSUtils::GetProperty(cx, obj, "onmessage", &onmessage)
        && onmessage->IsFunction()) {

        v8::Local<v8::Object> remote = JSUtils::NewObject(cx);

        /*
            TODO: inet_ntoa is not reentrant
        */
        char *cip = inet_ntoa(addr->sin_addr);
        v8::Local<v8::String> jip = JSUtils::NewString(cx, cip);
        v8::Local<v8::Value> vip = v8::Local<v8::Value>(jip);

        JSUtils::SetProperty(cx, remote, "ip", vip);
        v8::Local<v8::Value> jport = v8::Integer::New(cx, ntohs(addr->sin_port));

        JSUtils::SetProperty(cx, remote, "port", jport);

        jparams[1] = remote;

        JSUtils::CallFunctionValue(cx, obj, onmessage, jparams, &rval);
    }
}

/*
    The socket of a client took what was written : the one of a client of our
    own server, or the one that connected. Until 2026-12-31 a server had none
    (a TODO of the initial import), because this is called with whichever of
    the two drained, and it read it as the socket of a server.
*/
static void nidium_socket_wrapper_client_ondrain(ape_socket *socket_client,
                                                 ape_global *ape,
                                                 void *socket_arg)
{
    v8::Isolate *cx;
    JSSocketBase *nsocket = static_cast<JSSocketBase *>(socket_client->ctx);

    if (nsocket == NULL || !nsocket->isJSCallable()) {
        return;
    }

    cx = nsocket->m_Cx;

    v8::Local<v8::Value> ondrain;
    v8::Local<v8::Value> rval;
    v8::Local<v8::Object> obj;
    bool takesSocket;

    if (!nsocket->getEventHandler("ondrain", &obj, &ondrain, &takesSocket)) {
        return;
    }

    v8::Local<v8::Value> jparams[1];
    JSCallValues params;

    if (takesSocket) {
        jparams[0] = JSUtils::ObjectOrNullValue(cx, nsocket->getjsobj());
        params     = JSCallValues(jparams, 1);
    }

    JSUtils::CallFunctionValue(cx, obj, ondrain, params, &rval);
}
// }}}

// {{{ Socket server callbacks
static void nidium_socket_wrapper_onaccept(ape_socket *socket_server,
                                           ape_socket *socket_client,
                                           ape_global *ape,
                                           void *socket_arg)
{
    v8::Isolate *m_Cx;

    JSSocket *nsocket = static_cast<JSSocket *>(socket_server->ctx);

    if (nsocket == NULL || !nsocket->isJSCallable()) {
        return;
    }

    m_Cx = nsocket->getJSContext();

    v8::Local<v8::Value> onaccept;
    v8::Local<v8::Value> rval;
    v8::Local<v8::Value> params[1];

    JSSocketClientConnection *sobj =
        new JSSocketClientConnection(m_Cx, APE_socket_ipv4(socket_client), 0);

    socket_client->ctx = sobj;

    v8::Local<v8::Object> jclient = JSSocketClientConnection::CreateObject(m_Cx, sobj);

    sobj->root();

    sobj->m_ParentServer = nsocket;
    sobj->m_Socket       = socket_client;

    if (sobj->getFlags() & JSSocket::kSocketType_Readline) {
        sobj->m_LineBuffer.data
            = static_cast<char *>(malloc(sizeof(char) * SOCKET_LINEBUFFER_MAX));
        sobj->m_LineBuffer.pos = 0;
    }


    NIDIUM_JSOBJ_SET_PROP_CSTR(jclient, "ip",  APE_socket_ipv4(socket_client));
    NIDIUM_JSOBJ_SET_PROP_INT(jclient, "port", APE_socket_port(socket_client));

    params[0] = jclient;

    v8::Local<v8::Object> socketjs = nsocket->getJSObject();

    if (JSUtils::GetProperty(m_Cx, socketjs, "onaccept", &onaccept)
        && onaccept->IsFunction()) {

        APE_socket_cork(socket_client);
        v8::Local<v8::Value> onacceptVal = onaccept;
        JSUtils::CallFunctionValue(m_Cx, socketjs, onacceptVal, params, &rval);
        APE_socket_uncork(socket_client);
    }
}

static void nidium_socket_wrapper_client_read(ape_socket *socket_client,
                                              const uint8_t *data,
                                              size_t len,
                                              ape_global *ape,
                                              void *socket_arg)
{
    /*
        Whichever of the two read : the socket of a client of our own server,
        or the one of the server. They're both this, and nothing else of them
        is read here (they were read as the socket of a server, which only
        worked because they begin with it)
    */
    JSSocketBase *client = static_cast<JSSocketBase *>(socket_client->ctx);

    if (client == NULL) {
        return;
    }

    client->onRead(reinterpret_cast<const char *>(data), len);
}

static void nidium_socket_wrapper_client_disconnect(ape_socket *socket_client,
                                                    ape_global *ape,
                                                    void *socket_arg)
{
    v8::Isolate *cx;

    /* The socket of the server itself is one too : it has these callbacks */
    JSSocketBase *base = static_cast<JSSocketBase *>(socket_client->ctx);

    if (!base) {
        return;
    }

    /*
        The loop frees the socket after this, whatever is done here : also the
        one of a server that is closed, which has the same callbacks
    */
    base->dettach();

    if (!base->isClientFromOwnServer()) {
        return;
    }

    /* Only a client of our own server gets here, and it's one of these */
    JSSocketClientConnection *csocket
        = static_cast<JSSocketClientConnection *>(base);

    if (!csocket->isJSCallable()) {
        return;
    }

    cx = csocket->getJSContext();

    v8::Local<v8::Value> ondisconnect;
    v8::Local<v8::Value> rval;
    v8::Local<v8::Object> obj;
    bool takesSocket;

    if (csocket->getEventHandler("ondisconnect", &obj, &ondisconnect,
                                 &takesSocket)) {
        v8::Local<v8::Value> jparams[1];
        JSCallValues params;

        if (takesSocket) {
            jparams[0] = csocket->getJSObject();
            params     = JSCallValues(jparams, 1);
        }

        JSUtils::CallFunctionValue(cx, obj, ondisconnect, params, &rval);
    }

    csocket->unroot();
}
// }}}


bool JSSocket::JSSetter_binary(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (vp->IsBoolean()) {
        m_Flags = (vp->IsTrue() == true
                   ? m_Flags | kSocketType_Binary
                   : m_Flags & ~kSocketType_Binary);

    }

    return true;
}

bool JSSocket::JSGetter_binary(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_Flags & kSocketType_Binary);

    return true;
}

bool JSSocket::JSSetter_readline(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    bool isactive
        = ((vp->IsBoolean() && vp->IsTrue() == true) || vp->IsInt32());

    if (isactive) {

        m_Flags |= kSocketType_Readline;

        if (m_LineBuffer.data == NULL) {

            m_LineBuffer.data = static_cast<char *>(
                malloc(sizeof(char) * SOCKET_LINEBUFFER_MAX));
            m_LineBuffer.pos = 0;
        }

        /*
            Default delimiter is line feed.
        */
        m_FrameDelimiter
            = vp->IsBoolean() ? '\n' : vp.As<v8::Int32>()->Value() & 0xFF;

    } else {
        m_Flags &= ~kSocketType_Readline;
    }

    return true;
}

bool JSSocket::JSGetter_readline(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_Flags & kSocketType_Readline);

    return true;
}

bool JSSocket::JSSetter_encoding(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (vp->IsString()) {
        JSAutoByteString enc(cx, vp.As<v8::String>());
        if (m_Encoding) {
            free(m_Encoding);
        }
        m_Encoding = strdup(enc.ptr());
    }

    return true;
}

bool JSSocket::JSGetter_encoding(v8::Isolate *cx, JSRval vp)
{
    vp.setString(JSUtils::NewString(
                cx, m_Encoding ? m_Encoding : "ascii"));

    return true;
}

bool JSSocket::JSSetter_timeout(v8::Isolate *cx, v8::Local<v8::Value> vp)
{

    uint32_t timeout;

    if (!JSUtils::ToUint32(cx, vp, &timeout)) {
        return true;
    }

    m_TCPTimeout = APE_ABS(timeout);

    if (m_Socket
        && !APE_socket_setTimeout(m_Socket,
                                  m_TCPTimeout)) {

        JSUtils::ReportWarning(cx, "Couldn't set TCP timeout on socket");
    }

    return true;
}

bool JSSocket::JSGetter_timeout(v8::Isolate *cx, JSRval vp)
{
    vp.setInt32(m_TCPTimeout);

    return true;
}


JSSocket *JSSocket::Constructor(v8::Isolate *cx, JSCallArgs &args,
        v8::Local<v8::Object> obj)
{
    v8::Local<v8::String> host;

    unsigned int port;
    JSSocket *nsocket;

    if (!ConvertArgs(cx, args, 2, &host, &port)) {
        return nullptr;
    }

    JSAutoByteString chost(cx, host);

    nsocket = new JSSocket(cx, chost.ptr(), port);

    return nsocket;
}

bool JSSocket::JS_listen(v8::Isolate *cx, JSCallArgs &args)
{
    ape_socket *socket;
    ape_socket_proto protocol = APE_SOCKET_PT_TCP;

    ape_global *net = static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx));

    if (this->isAttached()) {
        return true;
    }

    if (args.length() > 0 && args[0]->IsString()) {
        v8::Local<v8::String> farg = args[0].As<v8::String>();

        JSAutoByteString cproto(cx, farg);

        if (strncasecmp("udp", cproto.ptr(), 3) == 0) {
            protocol = APE_SOCKET_PT_UDP;
        } else if (strcasecmp("tcp", cproto.ptr()) != 0) {
            /* "ssl" above all : it would listen in clear */
            JSUtils::ReportError(
                cx, "listen() : \"%s\" isn't supported (\"tcp\" or \"udp\")",
                cproto.ptr());
            return false;
        }
    }

    if ((socket = APE_socket_new(protocol, 0, net)) == NULL) {
        JSUtils::ReportError(cx, "Failed to create socket");
        return false;
    }

    socket->callbacks.on_connect    = nidium_socket_wrapper_onaccept;
    socket->callbacks.on_read       = nidium_socket_wrapper_client_read;
    socket->callbacks.on_disconnect = nidium_socket_wrapper_client_disconnect;
    socket->callbacks.on_message    = nidium_socket_wrapper_client_onmessage;
    socket->callbacks.on_drain      = nidium_socket_wrapper_client_ondrain;

    socket->ctx = this;

    m_Socket = socket;

    if (m_TCPTimeout) {
        if (!APE_socket_setTimeout(socket, m_TCPTimeout)) {
            JSUtils::ReportWarning(cx, "Couldn't set TCP timeout on socket\n");
        }
    }

    if (APE_socket_listen(socket, m_Port, m_Host, 0, 0) == -1) {
        JSUtils::ReportError(cx, "Can't listen on socket (%s:%d)", m_Host,
                       m_Port);
        /*
            The loop closed the descriptor : the socket goes now, as it does
            with this object, which can then listen() again.
        */
        this->dettach();
        APE_socket_shutdown_now(socket);

        return false;
    }

    this->root();

    args.rval().setObjectOrNull(m_Instance);

    m_Flags |= JSSocket::kSocketType_Server;

    return true;
}

bool JSSocket::JS_write(v8::Isolate *cx, JSCallArgs &args)
{
    if (!this->isAttached()) {

        JSUtils::ReportWarning(cx, "socket.write() Invalid socket (not connected)");
        args.rval().setInt32(-1);
        return true;
    }

    uint8_t *data = nullptr;
    size_t len    = 0;

    if (args[0]->IsString()) {
        JSAutoByteString cdata;
        v8::Local<v8::String> str = args[0].As<v8::String>();
        cdata.encodeUtf8(cx, str);

        int ret = this->write(reinterpret_cast<unsigned char *>(cdata.ptr()),
                              cdata.length(), APE_DATA_COPY);

        args.rval().setInt32(ret);

    } else if (JSUtils::GetBufferData(args[0], &data, &len)) {
        int ret = this->write(data, len, APE_DATA_COPY);

        args.rval().setInt32(ret);

    } else {
        JSUtils::ReportError(
            cx,
            "write() invalid data (must be a string, an ArrayBuffer or a "
            "typed array)");
        return false;
    }

    return true;
}

bool JSSocket::JS_disconnect(v8::Isolate *cx, JSCallArgs &args)
{
    if (!this->isAttached()) {
        JSUtils::ReportWarning(cx, "socket.close() Invalid socket (not connected)");
        args.rval().setInt32(-1);
        return true;
    }

    this->shutdown();

    return true;
}

bool JSSocket::JS_sendTo(v8::Isolate *cx, JSCallArgs &args)
{
    if (!this->isAttached()) {
        return true;
    }

    if (!(m_Flags & JSSocket::kSocketType_Server)) {
        JSUtils::ReportError(cx, "sendto() is only available on listening socket");
        return false;
    }

    if (!args[0]->IsString()) {
        JSUtils::ReportError(cx, "sendto() IP must be a string");
        return false;
    }

    v8::Local<v8::String> ip = args[0].As<v8::String>();
    unsigned int port = args[1]->IsNumber() ? args[1].As<v8::Int32>()->Value() : 0;

    JSAutoByteString cip(cx, ip);

    uint8_t *data = nullptr;
    size_t len    = 0;

    if (args[2]->IsString()) {
        JSAutoByteString cdata;
        cdata.encodeUtf8(cx, args[2].As<v8::String>());

        ape_socket_write_udp(this->m_Socket, cdata.ptr(), cdata.length(),
                             cip.ptr(), static_cast<uint16_t>(port));
    } else if (JSUtils::GetBufferData(args[2], &data, &len)) {
        ape_socket_write_udp(this->m_Socket, reinterpret_cast<char *>(data),
                             len, cip.ptr(), static_cast<uint16_t>(port));

    } else {
        JSUtils::ReportError(cx,
                       "sendTo() invalid data (must be a string, an ArrayBuffer "
                       "or a typed array)");
        return false;
    }

    return true;
}
// }}}

// {{{ Socket client callbacks
static void nidium_socket_wrapper_onconnected(ape_socket *s,
                                              ape_global *ape,
                                              void *socket_arg)
{
    v8::Isolate *cx;

    JSSocket *nsocket = static_cast<JSSocket *>(s->ctx);

    if (nsocket == NULL || !nsocket->isJSCallable()) {
        return;
    }

    cx = nsocket->getJSContext();
    v8::Local<v8::Value> onconnect;
    v8::Local<v8::Value> rval;

    v8::Local<v8::Object> obj = nsocket->getJSObject();

    if (JSUtils::GetProperty(cx, obj, "onconnect", &onconnect)
        && onconnect->IsFunction()) {

        APE_socket_cork(s);
        JSUtils::CallFunctionValue(cx, obj, onconnect, JSCallValues(),
                             &rval);
        APE_socket_uncork(s);
    }
}

static void nidium_socket_wrapper_read(ape_socket *s,
                                       const uint8_t *data,
                                       size_t len,
                                       ape_global *ape,
                                       void *socket_arg)
{
    JSSocket *nsocket = static_cast<JSSocket *>(s->ctx);

    if (nsocket == NULL || !nsocket->isJSCallable()) {
        return;
    }

    nsocket->onRead(reinterpret_cast<const char *>(data), len);
}

static void nidium_socket_wrapper_disconnect(ape_socket *s,
                                             ape_global *ape,
                                             void *socket_arg)
{
    v8::Isolate *cx;
    JSSocket *nsocket = static_cast<JSSocket *>(s->ctx);

    if (nsocket == NULL) {
        return;
    }

    /* The loop frees the socket after this, whatever is done here */
    nsocket->dettach();

    if (!nsocket->isJSCallable()) {
        return;
    }

    if (const char *error = APE_socket_get_verify_error(s)) {
        ndm_logf(NDM_LOG_ERROR, "Socket", "Invalid certificate : %s", error);
    }

    cx = nsocket->getJSContext();

    v8::Local<v8::Value> ondisconnect;
    v8::Local<v8::Value> rval;

    v8::Local<v8::Object> obj = nsocket->getJSObject();
    if (JSUtils::GetProperty(cx, obj, "ondisconnect", &ondisconnect)
        && ondisconnect->IsFunction()) {
        JSUtils::CallFunctionValue(cx, obj, ondisconnect,
                             JSCallValues(), &rval);
    }

    nsocket->unroot();
}

// }}}

// {{{ Socket client implementation
bool JSSocket::JS_connect(v8::Isolate *cx, JSCallArgs &args)
{
    ape_socket *socket;
    ape_socket_proto protocol = APE_SOCKET_PT_TCP;
    uint16_t localport        = 0;

    ape_global *net = static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx));

    if (this->isAttached()) {
        return false;
    }

    if (args.length() > 0 && args[0]->IsString()) {
        v8::Local<v8::String> farg = args[0].As<v8::String>();

        JSAutoByteString cproto(cx, farg);

        if (strncasecmp("udp", cproto.ptr(), 3) == 0) {
            protocol = APE_SOCKET_PT_UDP;
        } else if (strncasecmp("ssl", cproto.ptr(), 3) == 0) {
            protocol = APE_SOCKET_PT_SSL;
        } else if (strncasecmp("unix", cproto.ptr(), 4) == 0) {
            protocol = APE_SOCKET_PT_UNIX;
        } else if (strcasecmp("tcp", cproto.ptr()) != 0) {
            /* It would speak in clear, or something else than what is asked */
            JSUtils::ReportError(
                cx, "connect() : \"%s\" isn't supported (\"tcp\", \"ssl\", \"udp\" or \"unix\")",
                cproto.ptr());
            return false;
        }

        localport = (args.length() > 1 && args[1]->IsNumber()
                         ? static_cast<uint16_t>(args[1].As<v8::Int32>()->Value())
                         : 0);
    }

    if ((socket = APE_socket_new(protocol, 0, net)) == NULL) {
        JSUtils::ReportError(cx, "Failed to create socket");
        return false;
    }

    socket->callbacks.on_connected  = nidium_socket_wrapper_onconnected;
    socket->callbacks.on_read       = nidium_socket_wrapper_read;
    socket->callbacks.on_disconnect = nidium_socket_wrapper_disconnect;
    socket->callbacks.on_message    = nidium_socket_wrapper_client_onmessage;
    socket->callbacks.on_drain      = nidium_socket_wrapper_client_ondrain;

    socket->ctx = this;

    m_Socket = socket;

    if (m_TCPTimeout) {
        if (!APE_socket_setTimeout(socket, m_TCPTimeout)) {
            JSUtils::ReportWarning(cx, "Couldn't set TCP timeout on socket\n");
        }
    }

    // connect([protocol] [, localport] [, options])
    if (args.length() > 0 && args[args.length() - 1]->IsObject()) {
        v8::Local<v8::Object> options = args[args.length() - 1].As<v8::Object>();

        NIDIUM_JS_INIT_OPT();
        NIDIUM_JS_GET_OPT_TYPE(options, "rejectUnauthorized", Boolean)
        {
            APE_socket_set_verify(socket, __curopt->IsTrue());
        }
    }

    if (APE_socket_connect(socket, m_Port, m_Host, localport)
        == -1) {
        JSUtils::ReportError(cx, "Can't connect on socket (%s:%d)", m_Host,
                       m_Port);
        return false;
    }

    this->root();

    args.rval().setObjectOrNull(m_Instance);

    return true;
}

bool JSSocketClientConnection::JS_sendFile(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> file;

    if (!this->isAttached()) {
        JSUtils::ReportWarning(cx,
                         "socket.sendFile() Invalid socket (not connected)");
        args.rval().setInt32(-1);
        return true;
    }
    if (!ConvertArgs(cx, args, 1, &file)) {
        return false;
    }

    JSAutoByteString cfile(cx, file);

    APE_sendfile(this->m_Socket, cfile.ptr());

    return true;
}

bool JSSocketClientConnection::JS_write(v8::Isolate *cx, JSCallArgs &args)
{

    if (!this->isAttached()) {

        JSUtils::ReportWarning(cx, "socket.write() Invalid socket (not connected)");
        args.rval().setInt32(-1);
        return true;
    }

    uint8_t *data = nullptr;
    size_t len    = 0;

    if (args[0]->IsString()) {

        JSAutoByteString cdata;
        v8::Local<v8::String> str = args[0].As<v8::String>();
        cdata.encodeUtf8(cx, str);

        int ret = this->write(reinterpret_cast<unsigned char *>(cdata.ptr()),
                              cdata.length(), APE_DATA_COPY);

        args.rval().setInt32(ret);

    } else if (JSUtils::GetBufferData(args[0], &data, &len)) {
        int ret = this->write(data, len, APE_DATA_COPY);

        args.rval().setInt32(ret);

    } else {
        JSUtils::ReportError(
            cx,
            "write() invalid data (must be a string, an ArrayBuffer or a "
            "typed array)");
        return false;
    }

    return true;
}

bool JSSocketClientConnection::JS_disconnect(v8::Isolate *cx, JSCallArgs &args)
{
    if (!this->isAttached()) {
        JSUtils::ReportWarning(cx, "socket.close() Invalid socket (not connected)");
        args.rval().setInt32(-1);
        return true;
    }

    this->shutdown();

    return true;
}
// }}}



JSFunctionSpec *JSSocket::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSSocket, listen, 0),
        CLASSMAPPER_FN(JSSocket, connect, 0),
        CLASSMAPPER_FN(JSSocket, write, 1),
        CLASSMAPPER_FN(JSSocket, disconnect, 0),
        CLASSMAPPER_FN(JSSocket, sendTo, 3),

        JS_FS_END
    };

    return funcs;
}

JSPropertySpec *JSSocket::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_GS(JSSocket, binary),
        CLASSMAPPER_PROP_GS(JSSocket, readline),
        CLASSMAPPER_PROP_GS(JSSocket, encoding),
        CLASSMAPPER_PROP_GS(JSSocket, timeout),

        JS_PS_END
    };

    return props;
}

void JSSocket::RegisterObject(v8::Isolate *cx)
{
    JSSocket::ExposeClass<2>(cx, "Socket");
    JSSocketClientConnection::ExposeClass(cx, "SocketClientConnection");
}


JSFunctionSpec *JSSocketClientConnection::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSSocketClientConnection, sendFile, 1),
        CLASSMAPPER_FN(JSSocketClientConnection, write, 1),
        CLASSMAPPER_FN(JSSocketClientConnection, disconnect, 0),
        JS_FS_END
    };

    return funcs;
}


} // namespace Binding
} // namespace Nidium
