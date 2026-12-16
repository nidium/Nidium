/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSWebSocketClient.h"

#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/socket.h>

#include "Net/HTTP.h"
#include "Binding/JSUtils.h"
#include "Binding/NidiumJS.h"

using Nidium::Net::WebSocketClient;

namespace Nidium {
namespace Binding {

// {{{ JSBinding
JSWebSocket::JSWebSocket(v8::Isolate *cx,
                         const char *host,
                         unsigned short port,
                         const char *path,
                         bool ssl,
                         bool verifyCertificate)
{
    m_WebSocketClient = new WebSocketClient(port, path, host);
    bool ret = m_WebSocketClient->connect(
        ssl, static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx)),
        verifyCertificate);

    if (!ret) {
        JSUtils::ReportWarning(cx, "Failed to connect to WS endpoint\n");
        return;
    }

    m_WebSocketClient->addListener(this);
}

void JSWebSocket::onMessage(const Core::SharedMessages::Message &msg)
{
    v8::Isolate *cx = m_Cx;

    v8::Local<v8::Value> oncallback;
    v8::Local<v8::Value> val;

    switch (msg.event()) {
        case NIDIUM_EVENT(WebSocketClient,
                          WebSocketClient::kEvents_ClientFrame): {
            v8::Local<v8::Value> arg[1];

            const char *data = static_cast<const char *>(msg.m_Args[2].toPtr());
            int len          = msg.m_Args[3].toInt();
            bool binary      = msg.m_Args[4].toBool();

            v8::Local<v8::Object> obj = this->getJSObject();
            if (JSUtils::GetProperty(m_Cx, obj, "onmessage", &oncallback)
                && oncallback->IsFunction()) {

                v8::Local<v8::Value> jdata;
                v8::Local<v8::Object> event = JSUtils::NewObject(m_Cx);

                JSUtils::StrToJsval(m_Cx, data, len, &jdata,
                                    !binary ? "utf8" : NULL);

                NIDIUM_JSOBJ_SET_PROP(event, "data", jdata);

                arg[0] = JSUtils::ObjectOrNullValue(cx, event);

                JSUtils::CallFunctionValue(m_Cx, obj, oncallback, arg, &val);
            }

            break;
        }
        case NIDIUM_EVENT(WebSocketClient,
                          WebSocketClient::kEvents_ClientConnect): {
            v8::Local<v8::Object> obj = this->getJSObject();

            JSOBJ_CALLFUNCNAME(obj, "onopen", JSCallValues());

            break;
        }
        case NIDIUM_EVENT(WebSocketClient,
                          WebSocketClient::kEvents_ClientClose): {
            v8::Local<v8::Object> obj = this->getJSObject();

            JSOBJ_CALLFUNCNAME(obj, "onclose", JSCallValues());

            this->unroot();

            break;
        }
        default:
            break;
    }
}

JSWebSocket::~JSWebSocket()
{
    delete m_WebSocketClient;
}
// }}}

// {{{ Implementation

bool JSWebSocket::JS_send(v8::Isolate *cx, JSCallArgs &args)
{
    if (args[0]->IsString()) {
        JSAutoByteString cdata;
        v8::Local<v8::String> str = args[0].As<v8::String>();
        cdata.encodeUtf8(cx, str);

        this->ws()->write(reinterpret_cast<unsigned char *>(cdata.ptr()),
                            strlen(cdata.ptr()), false);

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

        this->ws()->write(static_cast<unsigned char *>(data), len, true);

        args.rval().setInt32(0);

    } else {
        JSUtils::ReportError(
            cx,
            "write() invalid data (must be either a string or an ArrayBuffer)");
        return false;
    }

    return true;
}

bool JSWebSocket::JS_close(v8::Isolate *cx, JSCallArgs &args)
{
    this->ws()->close();

    return true;
}

bool JSWebSocket::JS_ping(v8::Isolate *cx, JSCallArgs &args)
{
    this->ws()->ping();

    return true;
}
JSWebSocket *JSWebSocket::Constructor(v8::Isolate *cx, JSCallArgs &args,
    v8::Local<v8::Object> obj)
{

    v8::Local<v8::String> url;
    v8::Local<v8::Object> options;
    bool verifyCertificate = true;

    if (!ConvertArgs(cx, args, 1, &url)) {
        return nullptr;
    }

    // new WebSocket(url [, protocol] [, options]). The protocol isn't used
    for (unsigned i = 1; i < args.length() && i < 3; i++) {
        if (args[i]->IsObject()) {
            options = args[i].As<v8::Object>();
        }
    }

    NIDIUM_JS_INIT_OPT();
    NIDIUM_JS_GET_OPT_TYPE(options, "rejectUnauthorized", Boolean)
    {
        verifyCertificate = __curopt->IsTrue();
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

    JSWebSocket *wss = new JSWebSocket(cx, host, port, path, isSSL,
                                       verifyCertificate);
    
    /* Workaround so we can call root() within ::Constructor */
    wss->m_Instance = obj;
    
    wss->root();

    free(path);
    free(host);
    free(durl);

    return wss;
}
// }}}

JSFunctionSpec * JSWebSocket::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSWebSocket, send, 1),
        CLASSMAPPER_FN(JSWebSocket, close, 0),
        CLASSMAPPER_FN(JSWebSocket, ping, 0),
        JS_FS_END
    };

    return funcs;
}

void JSWebSocket::RegisterObject(v8::Isolate *cx)
{
    JSWebSocket::ExposeClass<1>(cx, "WebSocket");
}

} // namespace Binding
} // namespace Nidium
