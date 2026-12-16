/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSWebSocket.h"

#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "Net/HTTP.h"
#include "Binding/JSUtils.h"

using Nidium::Net::WebSocketServer;
using Nidium::Net::WebSocketClientConnection;

namespace Nidium {
namespace Binding {

// {{{ Preamble
#define SET_PROP(where, name, val)                                    \
    JSUtils::DefineProperty(cx, where, (const char *)name, val, NULL, NULL, \
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE)


// }}}

// {{{ JSWebSocketServer
JSWebSocketServer::JSWebSocketServer(const char *host,
                                     unsigned short port)
{
    m_WebSocketServer = new WebSocketServer(port, host);
    m_WebSocketServer->addListener(this);
}

JSWebSocketClientConnection *
    JSWebSocketServer::createClient(WebSocketClientConnection *client)
{

    JSWebSocketClientConnection *wscc
        = new JSWebSocketClientConnection(client, this);
    JSWebSocketClientConnection::CreateObject(m_Cx, wscc);

    wscc->root();

    m_Clients.insert(wscc);

    client->setData(wscc);

    return wscc;
}

void JSWebSocketServer::onMessage(const Core::SharedMessages::Message &msg)
{
    v8::Isolate *cx = m_Cx;

    v8::Local<v8::Value> oncallback;
    v8::Local<v8::Value> val;

    switch (msg.event()) {
        case NIDIUM_EVENT(WebSocketServer,
                          WebSocketServer::kEvents_ServerFrame): {
            v8::Local<v8::Value> arg[2];

            const char *data = static_cast<const char *>(msg.m_Args[2].toPtr());
            int len          = msg.m_Args[3].toInt();
            bool binary      = msg.m_Args[4].toBool();

            WebSocketClientConnection *client
                = static_cast<WebSocketClientConnection *>(
                    msg.m_Args[1].toPtr());

            JSWebSocketClientConnection *wscc =
                (JSWebSocketClientConnection *)client->getData();

            if (!wscc) {
                return;
            }
            v8::Local<v8::Object> obj = this->getJSObject();
            if (JSUtils::GetProperty(m_Cx, obj, "onmessage", &oncallback)
                && oncallback->IsFunction()) {

                v8::Local<v8::Value> jdata;
                v8::Local<v8::Object> event = JSUtils::NewObject(m_Cx);

                JSUtils::StrToJsval(m_Cx, data, len, &jdata,
                                    !binary ? "utf8" : NULL);
                NIDIUM_JSOBJ_SET_PROP(event, "data", jdata);

                arg[0] = JSUtils::ObjectOrNullValue(cx, wscc->getJSObject());
                arg[1] = JSUtils::ObjectOrNullValue(cx, event);

                JSUtils::CallFunctionValue(m_Cx, obj, oncallback, arg, &val);
            }

            break;
        }
        case NIDIUM_EVENT(WebSocketServer,
                          WebSocketServer::kEvents_ServerConnect): {
            v8::Local<v8::Value> arg[1];

            JSWebSocketClientConnection *wscc
                = this->createClient(static_cast<WebSocketClientConnection *>(
                    msg.m_Args[1].toPtr()));

            arg[0] = JSUtils::ObjectOrNullValue(cx, wscc->getJSObject());

            v8::Local<v8::Object> obj = this->getJSObject();

            JSOBJ_CALLFUNCNAME(obj, "onopen", arg);

            break;
        }
        case NIDIUM_EVENT(WebSocketServer,
                          WebSocketServer::kEvents_ServerClose): {
            WebSocketClientConnection *client
                = static_cast<WebSocketClientConnection *>(
                    msg.m_Args[1].toPtr());

            JSWebSocketClientConnection *wscc =
                (JSWebSocketClientConnection *)client->getData();

            if (!wscc) {
                return;
            }

            /* |client| is deleted once this returns */
            client->setData(nullptr);
            m_Clients.erase(wscc);
            wscc->connectionClosed();

            v8::Local<v8::Value> arg[1];
            v8::Local<v8::Object> jclient = wscc->getJSObject();
            v8::Local<v8::Object> obj = this->getJSObject();

            arg[0] = jclient;
            JSOBJ_CALLFUNCNAME(obj, "onclose", arg);

            wscc->unroot();

            break;
        }
        default:
            break;
    }
}

bool JSWebSocketServer::start()
{
    if (!m_WebSocketServer) return false;

    return m_WebSocketServer->start();
}

JSWebSocketServer::~JSWebSocketServer()
{
    /*
        Deleting the server deletes its connections without any event.
        This can run during a GC : the JS objects aren't used.
    */
    for (JSWebSocketClientConnection *client : m_Clients) {
        client->connectionClosed();
        client->unroot();
    }
    m_Clients.clear();

    delete m_WebSocketServer;
}

// }}}

// {{{ WebSocketServerClient implementation
JSWebSocketClientConnection::~JSWebSocketClientConnection()
{
    if (m_Server) {
        m_Server->forgetClient(this);
    }
}

bool JSWebSocketClientConnection::JS_send(v8::Isolate *cx, JSCallArgs &args)
{
    if (!m_WebSocketClientConnection) {
        /* Closed */
        args.rval().setInt32(-1);
        return true;
    }

    if (args[0]->IsString()) {
        JSAutoByteString cdata;
        v8::Local<v8::String> str = args[0].As<v8::String>();
        cdata.encodeUtf8(cx, str);

        m_WebSocketClientConnection->write(
                    reinterpret_cast<unsigned char *>(cdata.ptr()),
                    strlen(cdata.ptr()), false, APE_DATA_COPY);

        args.rval().setInt32(0);

    } else if (args[0]->IsObject()) {
        v8::Local<v8::Object> objdata = JSUtils::ToObjectOrNull(args[0]);

        if (objdata.IsEmpty() || !objdata->IsArrayBuffer()) {
            JSUtils::ReportError(cx,
                           "write() invalid data (must be either a string or "
                           "an ArrayBuffer)");
            return false;
        }
        uint32_t len  = objdata.As<v8::ArrayBuffer>()->ByteLength();

        uint8_t *data = JSUtils::BufferData(objdata);

        m_WebSocketClientConnection->write(static_cast<unsigned char *>(data),
                        len, true,
                        APE_DATA_COPY);

        args.rval().setInt32(0);

    } else {
        JSUtils::ReportError(
            cx,
            "write() invalid data (must be either a string or an ArrayBuffer)");
        return false;
    }

    return true;
}

bool JSWebSocketClientConnection::JS_close(v8::Isolate *cx, JSCallArgs &args)
{
    if (m_WebSocketClientConnection) {
        m_WebSocketClientConnection->close();
    }

    return true;
}


// }}}

// {{{ WebSocketServer implementation
JSWebSocketServer *JSWebSocketServer::Constructor(v8::Isolate *cx,
    JSCallArgs &args,
    v8::Local<v8::Object> obj)
{
    v8::Local<v8::String> url;
    v8::Local<v8::String> protocol;

    if (!ConvertArgs(cx, args, 1, &url, &protocol)) {
        return nullptr;
    }

    JSAutoByteString curl(cx, url);

    char *durl = strdup(curl.ptr());
    /* At least the final 0, for an empty URL */
    char *host = static_cast<char *>(calloc(curl.length() + 1, sizeof(char)));
    char *path = static_cast<char *>(calloc(curl.length() + 1, sizeof(char)));

    u_short port         = 80;
    u_short default_port = 80;
    bool isSSL           = false;

    const char *prefix = NULL;
    if (strncasecmp(curl.ptr(), CONST_STR_LEN("wss://")) == 0) {
        prefix       = "wss://";
        isSSL        = true;
        default_port = 443;
    } else if (strncasecmp(curl.ptr(), CONST_STR_LEN("ws://")) == 0) {
        prefix = "ws://";
    } else {
        /* No prefix provided. Assuming 'default url' => no SSL, port 80 */
        prefix = "";
    }

    if (Net::HTTP::ParseURI(durl, curl.length(), host, &port, path, prefix,
                            default_port)
        == -1) {
        JSUtils::ReportError(cx, "Invalid WebSocketServer URI : %s", durl);
        free(path);
        free(host);
        free(durl);
        return nullptr;
    }

    JSWebSocketServer *wss = new JSWebSocketServer(host, port);

    free(path);
    free(host);
    free(durl);

    if (!wss->start()) {
        JSUtils::ReportError(cx, "WebSocketServer: failed to bind on %s", curl.ptr());
        delete wss;
        return nullptr;
    }

    /* Workaround so we can call root() within ::Constructor */
    wss->m_Instance = obj;
    /*
        Server is listening at this point. Don't collect.
    */
    wss->root();

    return wss;
}

JSFunctionSpec * JSWebSocketClientConnection::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSWebSocketClientConnection, send, 1),
        CLASSMAPPER_FN(JSWebSocketClientConnection, close, 0),
        JS_FS_END
    };

    return funcs;
}

void JSWebSocketServer::RegisterObject(v8::Isolate *cx)
{
    JSWebSocketServer::ExposeClass<1>(cx, "WebSocketServer");
    JSWebSocketClientConnection::ExposeClass(cx, "WebSocketClientConnection");
}

// }}}
} // namespace Binding
} // namespace Nidium
