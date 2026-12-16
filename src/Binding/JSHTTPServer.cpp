/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSHTTPServer.h"
#include "Binding/JSUtils.h"


#include <stdbool.h>
#include <unistd.h>


using Nidium::Net::HTTPServer;
using Nidium::Net::HTTPClientConnection;

namespace Nidium {
namespace Binding {


// {{{ JSHTTPResponse
JSHTTPResponse::JSHTTPResponse(uint16_t code)
    : HTTPResponse(code)
{

}
// }}}

// {{{ JSHTTPServer
JSHTTPServer::JSHTTPServer(uint16_t port,
                           const char *ip)
    : HTTPServer(port, ip)
{
}

JSHTTPServer::~JSHTTPServer()
{
}

HTTPClientConnection *JSHTTPServer::onClientConnect(ape_socket *client,
    ape_global *ape)
{
    JSHTTPClientConnection *conn;
    conn = new JSHTTPClientConnection(this, client);

    v8::Local<v8::Object> obj = JSHTTPClientConnection::CreateObject(m_Cx, conn);

    /*
        The object will be deleted during onClientDisconnect
    */
    conn->root();

    NIDIUM_JSOBJ_SET_PROP_CSTR(obj, "ip", APE_socket_ipv4(client));

    HTTPServer::onClientConnect(conn);

    return conn;
}

void JSHTTPServer::onClientDisconnect(HTTPClientConnection *client)
{

}

void JSHTTPServer::onData(HTTPClientConnection *client,
                          const char *buf,
                          size_t len)
{
    // on progress
}

bool JSHTTPServer::onEnd(HTTPClientConnection *client)
{
    buffer *k, *v;

    v8::Local<v8::Value> rval;
    v8::Local<v8::Value> oncallback;

    JSHTTPClientConnection *subclient
        = reinterpret_cast<JSHTTPClientConnection *>(client);

    v8::Local<v8::Object> objrequest = JSUtils::NewObject(m_Cx);
    v8::Local<v8::Object> headers = JSUtils::NewObject(m_Cx);

    if (client->getHTTPState()->headers.list) {
        APE_A_FOREACH(client->getHTTPState()->headers.list, k, v)
        {
            v8::Local<v8::String> jstr = JSUtils::NewStringLatin1(m_Cx, (char *)v->data, v->used - 1);
            NIDIUM_JSOBJ_SET_PROP_FLAGS(headers, k->data, jstr,
                                        JSPROP_ENUMERATE);
        }
    }

    buffer *url = client->getHTTPState()->url;
    if (url) {
        v8::Local<v8::String> jsurl = JSUtils::NewStringLatin1(m_Cx, (char *)url->data, url->used);
        NIDIUM_JSOBJ_SET_PROP(objrequest, "url", jsurl);
    }

    buffer *data = client->getHTTPState()->data;
    if (client->getHTTPState()->parser.method == HTTP_POST) {
        v8::Local<v8::Value> strdata;
        if (data == NULL || data->used == 0) {
            strdata = v8::String::Empty(m_Cx);
        } else {
            JSUtils::StrToJsval(m_Cx, (const char *)data->data, data->used,
                                &strdata, "utf8");
        }

        NIDIUM_JSOBJ_SET_PROP(objrequest, "data", strdata);
    }

    v8::Local<v8::Value> method;
    v8::Local<v8::Object> cli = subclient->getJSObject();

    switch (client->getHTTPState()->parser.method) {
        case HTTP_POST:
            method = JSUtils::NewStringLatin1(m_Cx, CONST_STR_LEN("POST"));
            break;
        case HTTP_GET:
            method = JSUtils::NewStringLatin1(m_Cx, CONST_STR_LEN("GET"));
            break;
        case HTTP_PUT:
            method = JSUtils::NewStringLatin1(m_Cx, CONST_STR_LEN("PUT"));
            break;
        default:
            method = JSUtils::NewStringLatin1(m_Cx, CONST_STR_LEN("UNKOWN"));
            break;
    }

    NIDIUM_JSOBJ_SET_PROP(objrequest, "method", method);
    NIDIUM_JSOBJ_SET_PROP(objrequest, "headers", headers);
    NIDIUM_JSOBJ_SET_PROP(objrequest, "client", cli);
    v8::Local<v8::Object> obj = m_Instance;
    if (JSUtils::GetProperty(m_Cx, obj, "onrequest", &oncallback)
        && oncallback->IsFunction()) {

        v8::Local<v8::Value> arg[2];
        arg[0] = JSUtils::ObjectOrNullValue(m_Cx, objrequest);
        arg[1] = JSUtils::ObjectOrNullValue(m_Cx, static_cast<JSHTTPResponse *>(client->getResponse())
                ->getJSObject());
        JSUtils::CallFunctionValue(m_Cx, obj, oncallback, arg, &rval);
    }

    return false;
}
// }}}

// {{{ Implementation
JSHTTPServer *JSHTTPServer::Constructor(v8::Isolate *cx, JSCallArgs &args,
        v8::Local<v8::Object> obj)
{
    uint16_t port;
    v8::Local<v8::String> ip_bind;
    bool reuseport = false;
    JSHTTPServer *listener;
    v8::Local<v8::Object> options;

    NIDIUM_JS_INIT_OPT();

    if (!ConvertArgs(cx, args, 2, &ip_bind, &port, &options)) {
        return nullptr;
    }

    NIDIUM_JS_GET_OPT_TYPE(options, "reusePort", Boolean)
    {
        reuseport = __curopt->IsTrue();
    }

    if (!ip_bind.IsEmpty()) {
        JSAutoByteString cip(cx, ip_bind);
        listener = new JSHTTPServer(port, cip.ptr());
    } else {
        listener = new JSHTTPServer(port);
    }

    if (!listener->start((bool)reuseport)) {
        JSUtils::ReportError(cx, "HTTPServer() couldn't listener on %d", port);
        delete listener;
        
        return nullptr;
    }

    /* Workaround so we can call root() within ::Constructor */
    listener->m_Instance = obj;

    listener->root();

    return listener;
}


bool JSHTTPResponse::JS_write(v8::Isolate *cx, JSCallArgs &args)
{
    if (args[0]->IsString()) {
        JSAutoByteString jsdata;
        v8::Local<v8::String> str = args[0].As<v8::String>();
        jsdata.encodeUtf8(cx, str);

        this->sendChunk(jsdata.ptr(), jsdata.length(), APE_DATA_COPY);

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

        this->sendChunk((char *)data, len, APE_DATA_COPY);
    } else {
        JSUtils::ReportError(cx, "write() only accepts String or ArrayBuffer");
        return false;
    }

    return true;
}

bool JSHTTPResponse::JS_end(v8::Isolate *cx, JSCallArgs &args)
{
    if (args.length() > 0) {
        if (args[0]->IsString()) {
            JSAutoByteString jsdata;
            v8::Local<v8::String> str = args[0].As<v8::String>();
            jsdata.encodeUtf8(cx, str);

            this->sendChunk(jsdata.ptr(), jsdata.length(), APE_DATA_COPY, true);
        } else if (args[0]->IsObject()) {
            v8::Local<v8::Object> objdata = JSUtils::ToObjectOrNull(args[0]);
            if (objdata.IsEmpty() || !objdata->IsArrayBuffer()) {
                JSUtils::ReportError(cx,
                               "end() invalid data (must be either a string or "
                               "an ArrayBuffer)");
                return false;
            }
            uint32_t len  = objdata.As<v8::ArrayBuffer>()->ByteLength();
            uint8_t *data = JSUtils::BufferData(objdata);

            this->sendChunk((char *)data, len, APE_DATA_COPY, true);
        }
    }

    this->end();

    return true;
}

bool JSHTTPResponse::JS_writeHead(v8::Isolate *cx, JSCallArgs &args)
{
    uint16_t statuscode;

    v8::Local<v8::Object> headers;

    if (!ConvertArgs(cx, args, 1, &statuscode, &headers)) {
        return false;
    }

    if (this->isHeadersAlreadySent()) {
        return true;
    }

    this->setStatusCode(statuscode);

    if (args.length() >= 2 && args[1]->IsObject()) {

        v8::Local<v8::Context> context = cx->GetCurrentContext();
        v8::Local<v8::Array> ida;

        if (!JSUtils::OwnKeys(cx, headers, &ida)) {
            return false;
        }

        for (uint32_t i = 0; i < ida->Length(); i++) {
            v8::Local<v8::Value> idval;

            if (!ida->Get(context, i).ToLocal(&idval)) {
                return false;
            }

            if (!idval->IsString()) {
                continue;
            }

            v8::Local<v8::String> key = idval.As<v8::String>();
            v8::Local<v8::Value> val;

            if (!JSUtils::GetProperty(cx, headers, idval, &val)
                || !val->IsString()) {
                continue;
            }

            JSAutoByteString ckey(cx, key);
            JSAutoByteString cval;
            cval.encodeLatin1(cx, val.As<v8::String>());

            this->setHeader(ckey.ptr(), cval.ptr());
        }
    }

    this->sendHeaders(true);

    return true;
}


// }}}

// {{{ Registration

JSFunctionSpec *JSHTTPResponse::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSHTTPResponse, write, 1),
        CLASSMAPPER_FN(JSHTTPResponse, writeHead, 1),
        CLASSMAPPER_FN(JSHTTPResponse, end, 0),
        JS_FS_END
    };

    return funcs;
}

void JSHTTPServer::RegisterObject(v8::Isolate *cx)
{
    JSHTTPServer::ExposeClass<1>(cx, "HTTPServer");
    JSHTTPClientConnection::ExposeClass(cx, "HTTPServerClientConnection");
    JSHTTPResponse::ExposeClass(cx, "HTTPServerResponse");
}
// }}}

} // namespace Binding
} // namespace Nidium
