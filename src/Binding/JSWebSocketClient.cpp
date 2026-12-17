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
JSWebSocket::JSWebSocket(const char *host,
                         unsigned short port,
                         const char *path)
    : m_WebSocketClient(new WebSocketClient(port, path, host))
{
}

/* The headers of the handshake, as the ones of HTTP : null and undefined aren't sent */
bool JSWebSocket::setHeaders(JSContext *cx, JS::HandleValue headers)
{
    if (!headers.isObject()) {
        JS_ReportErrorUTF8(cx, "The headers must be an object");
        return false;
    }

    JS::RootedObject obj(cx, &headers.toObject());
    JS::Rooted<JS::IdVector> ids(cx, JS::IdVector(cx));

    if (!JS_Enumerate(cx, obj, &ids)) {
        return false;
    }

    for (size_t i = 0; i < ids.length(); i++) {
        JS::RootedId id(cx, ids[i]);
        JS::RootedValue value(cx);

        if (!JS_IdToValue(cx, id, &value)) {
            return false;
        }

        JS::RootedString str(cx, JS::ToString(cx, value));

        if (!str) {
            return false;
        }

        JSAutoByteString name(cx, str), text;

        if (!name.ptr() || !JS_GetPropertyById(cx, obj, id, &value)) {
            return false;
        }

        if (value.isNullOrUndefined()) {
            continue;
        }

        str = JS::ToString(cx, value);

        /* The bytes of a header are the characters of its string */
        if (!str || !text.encodeLatin1(cx, str)) {
            return false;
        }

        if (strlen(text.ptr()) != text.length()
            || !m_WebSocketClient->setHeader(name.ptr(), text.ptr())) {
            JS_ReportErrorUTF8(cx, "Invalid header \"%s\"", name.ptr());
            return false;
        }
    }

    return true;
}

void JSWebSocket::connect(JSContext *cx, bool ssl, bool verifyCertificate)
{
    bool ret = m_WebSocketClient->connect(
        ssl, static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx)),
        verifyCertificate);

    if (!ret) {
        JS::WarnUTF8(cx, "Failed to connect to WS endpoint\n");
        return;
    }

    m_WebSocketClient->addListener(this);
}

void JSWebSocket::onMessage(const Core::SharedMessages::Message &msg)
{
    JSContext *cx = m_Cx;

    JS::RootedValue oncallback(cx);
    JS::RootedValue val(cx);

    switch (msg.event()) {
        case NIDIUM_EVENT(WebSocketClient,
                          WebSocketClient::kEvents_ClientFrame): {
            JS::RootedValueArray<1> arg(cx);

            const char *data = static_cast<const char *>(msg.m_Args[2].toPtr());
            int len          = msg.m_Args[3].toInt();
            bool binary      = msg.m_Args[4].toBool();

            JS::RootedObject obj(m_Cx, this->getJSObject());
            if (JS_GetProperty(m_Cx, obj, "onmessage", &oncallback)
                && JS_TypeOfValue(m_Cx, oncallback) == JSTYPE_FUNCTION) {

                JS::RootedValue jdata(cx);
                JS::RootedObject event(m_Cx, JS_NewPlainObject(m_Cx));

                JSUtils::StrToJsval(m_Cx, data, len, &jdata,
                                    !binary ? "utf8" : NULL);

                NIDIUM_JSOBJ_SET_PROP(event, "data", jdata);

                arg[0].setObjectOrNull(event);

                JSUtils::CallFunctionValue(m_Cx, obj, oncallback, arg, &val);
            }

            break;
        }
        case NIDIUM_EVENT(WebSocketClient,
                          WebSocketClient::kEvents_ClientConnect): {
            JS::RootedObject obj(cx, this->getJSObject());

            JSOBJ_CALLFUNCNAME(obj, "onopen", JS::HandleValueArray::empty());

            break;
        }
        case NIDIUM_EVENT(WebSocketClient,
                          WebSocketClient::kEvents_ClientClose): {
            JS::RootedObject obj(cx, this->getJSObject());

            JSOBJ_CALLFUNCNAME(obj, "onclose", JS::HandleValueArray::empty());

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

bool JSWebSocket::JS_send(JSContext *cx, JS::CallArgs &args)
{
    if (args[0].isString()) {
        JSAutoByteString cdata;
        JS::RootedString str(cx, args[0].toString());
        cdata.encodeUtf8(cx, str);

        this->ws()->write(reinterpret_cast<unsigned char *>(cdata.ptr()),
                            strlen(cdata.ptr()), false);

        args.rval().setInt32(0);

    } else if (args[0].isObject()) {
        JSObject *objdata = args[0].toObjectOrNull();

        if (!objdata || !JS::IsArrayBufferObject(objdata)) {
            JS_ReportErrorUTF8(cx,
                           "write() invalid data (must be either a string or "
                           "an ArrayBuffer)");
            return false;
        }
        uint32_t len  = JS::GetArrayBufferByteLength(objdata);

        bool shared;
        JS::AutoCheckCannotGC nogc;

        uint8_t *data = JS::GetArrayBufferData(objdata, &shared, nogc);

        this->ws()->write(static_cast<unsigned char *>(data), len, true);

        args.rval().setInt32(0);

    } else {
        JS_ReportErrorUTF8(
            cx,
            "write() invalid data (must be either a string or an ArrayBuffer)");
        return false;
    }

    return true;
}

bool JSWebSocket::JS_close(JSContext *cx, JS::CallArgs &args)
{
    this->ws()->close();

    return true;
}

bool JSWebSocket::JS_ping(JSContext *cx, JS::CallArgs &args)
{
    this->ws()->ping();

    return true;
}
JSWebSocket *JSWebSocket::Constructor(JSContext *cx, JS::CallArgs &args,
    JS::HandleObject obj)
{

    JS::RootedString url(cx);
    JS::RootedObject options(cx);
    bool verifyCertificate = true;

    if (!ConvertArgs(cx, args, 1, &url)) {
        return nullptr;
    }

    // new WebSocket(url [, protocol] [, options]). The protocol isn't used
    for (unsigned i = 1; i < args.length() && i < 3; i++) {
        if (args[i].isObject()) {
            options = &args[i].toObject();
        }
    }

    NIDIUM_JS_INIT_OPT();
    NIDIUM_JS_GET_OPT_TYPE(options, "rejectUnauthorized", Boolean)
    {
        verifyCertificate = __curopt.toBoolean();
    }

    JSAutoByteString curl(cx, url);

    Net::HTTPURL parsed;

    /* Without a scheme : no SSL, port 80 */
    if (!curl.ptr()
        || !Net::HTTPURL::Parse(curl.ptr(), Net::HTTPURL::kFamily_WebSocket,
                                &parsed)) {
        JS_ReportErrorUTF8(cx, "Invalid WebSocket URI : %s",
                           curl.ptr() ? curl.ptr() : "");
        return nullptr;
    }

    JSWebSocket *wss = new JSWebSocket(parsed.host.c_str(), parsed.port,
                                       parsed.path.c_str());

    NIDIUM_JS_GET_OPT(options, "headers")
    {
        if (!wss->setHeaders(cx, __curopt)) {
            delete wss;
            return nullptr;
        }
    }

    if (JS_IsExceptionPending(cx)) {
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

void JSWebSocket::RegisterObject(JSContext *cx)
{
    JSWebSocket::ExposeClass<1>(cx, "WebSocket");
}

} // namespace Binding
} // namespace Nidium
