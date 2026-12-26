/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSWebSocketClient.h"

#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

#include "Net/HTTP.h"
#include "Binding/JSUtils.h"
#include "Binding/NidiumJS.h"

using Nidium::Net::WebSocketClient;

namespace Nidium {
namespace Binding {

// {{{ JSBinding
JSWebSocket::JSWebSocket(const char *host,
                         unsigned short port,
                         const char *path)
    : m_WebSocketClient(new WebSocketClient(port, path, host))
{
}

/* The headers of the handshake, as the ones of HTTP : null and undefined aren't sent */
bool JSWebSocket::setHeaders(v8::Isolate *cx, v8::Local<v8::Value> headers)
{
    if (!headers->IsObject()) {
        JSUtils::ReportError(cx, "The headers must be an object");
        return false;
    }

    v8::Local<v8::Object> obj      = headers.As<v8::Object>();
    v8::Local<v8::Context> context = cx->GetCurrentContext();
    v8::Local<v8::Array> ids;

    if (!JSUtils::OwnKeys(cx, obj, &ids)) {
        return false;
    }

    for (uint32_t i = 0; i < ids->Length(); i++) {
        v8::Local<v8::Value> id, value;

        if (!ids->Get(context, i).ToLocal(&id)) {
            return false;
        }

        v8::Local<v8::String> str = JSUtils::ToString(cx, id);

        if (str.IsEmpty()) {
            return false;
        }

        JSAutoByteString name(cx, str), text;

        if (!name.ptr() || !obj->Get(context, id).ToLocal(&value)) {
            return false;
        }

        if (value->IsNullOrUndefined()) {
            continue;
        }

        str = JSUtils::ToString(cx, value);

        /* The bytes of a header are the characters of its string */
        if (str.IsEmpty() || !text.encodeLatin1(cx, str)) {
            return false;
        }

        if (strlen(text.ptr()) != text.length()
            || !m_WebSocketClient->setHeader(name.ptr(), text.ptr())) {
            JSUtils::ReportError(cx, "Invalid header \"%s\"", name.ptr());
            return false;
        }
    }

    return true;
}

void JSWebSocket::connect(v8::Isolate *cx, bool ssl, bool verifyCertificate)
{
    bool ret = m_WebSocketClient->connect(
        ssl, static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx)),
        verifyCertificate);

    m_WebSocketClient->addListener(this);

    if (!ret) {
        /* Told as any connection that fails : "onclose", once the script set it */
        Core::Args args;

        args[0].set(m_WebSocketClient);
        m_WebSocketClient->fireEvent<WebSocketClient>(
            WebSocketClient::kEvents_ClientClose, args, true);
    }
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

            const char *protocol
                = m_WebSocketClient->getHeader("sec-websocket-protocol");

            /* The one the server chose */
            JSUtils::SetProperty(
                cx, obj, "protocol",
                JSUtils::NewString(cx, protocol ? protocol : ""));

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
                            cdata.length(), false);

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

    JSAutoByteString protocols;

    // new WebSocket(url [, protocols] [, options]) : the protocols as the header has them ("a, b")
    for (unsigned i = 1; i < args.length() && i < 3; i++) {
        if (args[i]->IsObject()) {
            options = args[i].As<v8::Object>();
        } else if (args[i]->IsString()
                   && !protocols.encodeUtf8(cx, args[i].As<v8::String>())) {
            return nullptr;
        }
    }

    NIDIUM_JS_INIT_OPT();
    NIDIUM_JS_GET_OPT_TYPE(options, "rejectUnauthorized", Boolean)
    {
        verifyCertificate = __curopt->IsTrue();
    }

    JSAutoByteString curl(cx, url);

    Net::HTTPURL parsed;

    /* Without a scheme : no SSL, port 80 */
    if (!curl.ptr()
        || !Net::HTTPURL::Parse(curl.ptr(), Net::HTTPURL::kFamily_WebSocket,
                                &parsed)) {
        JSUtils::ReportError(cx, "Invalid WebSocket URI : %s",
                           curl.ptr() ? curl.ptr() : "");
        return nullptr;
    }

    JSWebSocket *wss = new JSWebSocket(parsed.host.c_str(), parsed.port,
                                       parsed.path.c_str());

    if (protocols.ptr() && protocols.length() > 0
        && !wss->ws()->setProtocols(protocols.ptr())) {
        JSUtils::ReportError(cx, "Invalid protocol \"%s\"", protocols.ptr());
        delete wss;
        return nullptr;
    }

    NIDIUM_JS_GET_OPT(options, "headers")
    {
        if (!wss->setHeaders(cx, __curopt)) {
            delete wss;
            return nullptr;
        }
    }

    if (JSUtils::IsExceptionPending(cx)) {
        delete wss;
        return nullptr;
    }

    wss->connect(cx, parsed.secure, verifyCertificate);

    /* Workaround so we can call root() within ::Constructor */
    wss->m_Instance = obj;

    wss->root();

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
