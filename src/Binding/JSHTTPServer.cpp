/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSHTTPServer.h"
#include "Binding/JSUtils.h"


#include <stdbool.h>
#include <string.h>
#include <unistd.h>

#include "Net/HTTP.h"


using Nidium::Net::HTTPClientConnection;
using Nidium::Net::HTTPServer;

namespace Nidium {
namespace Binding {


// {{{ JSHTTPResponse
JSHTTPResponse::JSHTTPResponse(uint16_t code) : HTTPResponse(code)
{
}

void JSHTTPResponse::onRelease()
{
    /* The JS object owns the response : it goes when no script has it */
    this->unroot();
}

void JSHTTPResponse::onClose()
{
    JSContext *cx = m_Cx;
    JS::RootedObject obj(cx, m_Instance);

    if (!obj) {
        return;
    }

    JS::RootedValueArray<1> args(m_Cx);

    args[0].setObject(*obj);

    JSOBJ_CALLFUNCNAME(obj, "onclose", args);
}
// }}}

// {{{ JSHTTPServer
JSHTTPServer::JSHTTPServer(uint16_t port, const char *ip) : HTTPServer(port, ip)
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

    JS::RootedObject obj(m_Cx,
                         JSHTTPClientConnection::CreateObject(m_Cx, conn));

    /*
        The object will be deleted when the client disconnects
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

bool JSHTTPServer::onRequest(HTTPClientConnection *client)
{
    JSContext *cx = m_Cx;

    JS::RootedValue rval(cx);
    JS::RootedValue oncallback(cx);
    JS::RootedObject obj(cx, m_Instance);

    if (!obj) {
        return false;
    }

    if (!JS_GetProperty(cx, obj, "onrequest", &oncallback)) {
        JSUtils::ReportPendingException(cx);

        return false;
    }

    /* Nobody to answer : the client gets a 404 */
    if (!oncallback.isObject() || !JS::IsCallable(&oncallback.toObject())) {
        return false;
    }

    JSHTTPClientConnection *subclient
        = static_cast<JSHTTPClientConnection *>(client);
    JSHTTPResponse *response
        = static_cast<JSHTTPResponse *>(client->getResponse());

    JS::RootedObject objrequest(cx, JS_NewPlainObject(cx));
    JS::RootedObject headers(cx, JS_NewPlainObject(cx));
    JS::RootedObject jsresponse(cx, response->getJSObject());

    if (!objrequest || !headers || !jsresponse) {
        JS_ClearPendingException(cx);

        return false;
    }

    /* The names in lower case. A header that came several times : "a, b" */
    for (const auto &field : client->headers().fields()) {
        JS::RootedString jstr(
            cx, JS_NewStringCopyN(cx, field.value.c_str(), field.value.size()));

        if (!jstr
            || !JS_DefineProperty(cx, headers, field.name.c_str(), jstr,
                                  JSPROP_ENUMERATE)) {
            JS_ClearPendingException(cx);
        }
    }

    const std::string &url = client->getURL();
    const char *cmethod    = client->getMethod();

    JS::RootedString jsurl(cx, JS_NewStringCopyN(cx, url.c_str(), url.size()));
    JS::RootedString method(cx, JS_NewStringCopyZ(cx, cmethod));
    JS::RootedObject cli(cx, subclient->getJSObject());

    /*
        The body : of any request that has one, and of the ones that are
        made to send one (an empty string then, as it always was for POST)
    */
    buffer *data = client->getBody();
    bool hasData = data != NULL && data->used != 0;

    if (hasData || strcmp(cmethod, "POST") == 0 || strcmp(cmethod, "PUT") == 0
        || strcmp(cmethod, "PATCH") == 0) {
        JS::RootedValue jsdata(cx);

        if (m_Binary) {
            jsdata.setObjectOrNull(JSUtils::NewArrayBufferWithCopiedContents(
                cx, hasData ? data->used : 0, hasData ? data->data : NULL));
        } else if (!hasData) {
            jsdata.set(JS_GetEmptyStringValue(cx));
        } else if (!JSUtils::StrToJsval(
                       cx, reinterpret_cast<const char *>(data->data),
                       data->used, &jsdata, "utf8")) {
            JS_ClearPendingException(cx);
        }

        NIDIUM_JSOBJ_SET_PROP(objrequest, "data", jsdata);
    }

    NIDIUM_JSOBJ_SET_PROP(objrequest, "url", jsurl);
    NIDIUM_JSOBJ_SET_PROP(objrequest, "method", method);
    NIDIUM_JSOBJ_SET_PROP(objrequest, "headers", headers);
    NIDIUM_JSOBJ_SET_PROP(objrequest, "client", cli);

    JS::RootedValueArray<2> arg(cx);

    arg[0].setObject(*objrequest);
    arg[1].setObject(*jsresponse);

    if (!JSUtils::CallFunctionValue(cx, obj, oncallback, arg, &rval)) {
        /*
            The handler threw (it's reported) : whoever waits for this
            response is told, and doesn't wait for ever. |jsresponse| keeps
            the response alive, the connection could have let go of it.
        */
        if (response->isWritable()) {
            response->setStatusCode(500);
            response->end();
        }
    }

    return true;
}
// }}}

// {{{ Implementation
JSHTTPServer *JSHTTPServer::Constructor(JSContext *cx,
                                        JS::CallArgs &args,
                                        JS::HandleObject obj)
{
    uint16_t port;
    JS::RootedString ip_bind(cx);
    bool reuseport = false;
    bool binary    = false;
    double maxBody = -1, timeout = -1;
    JSHTTPServer *listener;
    JS::RootedObject options(cx);
    JS::RootedValue opt(cx);

    if (!ConvertArgs(cx, args, 2, &ip_bind, &port, &options)) {
        return nullptr;
    }

    if (options) {
        if (!JS_GetProperty(cx, options, "reusePort", &opt)) {
            return nullptr;
        }
        reuseport = JS::ToBoolean(opt);

        /* request.data as an ArrayBuffer : the bytes that were sent */
        if (!JS_GetProperty(cx, options, "binary", &opt)) {
            return nullptr;
        }
        binary = JS::ToBoolean(opt);

        /* How big the body of a request can be, in bytes */
        if (!JS_GetProperty(cx, options, "maxBodySize", &opt)
            || (!opt.isNullOrUndefined() && !JS::ToNumber(cx, opt, &maxBody))) {
            return nullptr;
        }

        /* How long a client that says nothing is waited for (ms, 0 : for ever) */
        if (!JS_GetProperty(cx, options, "timeout", &opt)
            || (!opt.isNullOrUndefined() && !JS::ToNumber(cx, opt, &timeout))) {
            return nullptr;
        }
    }

    if (ip_bind) {
        JSAutoByteString cip(cx, ip_bind);

        if (!cip.ptr()) {
            return nullptr;
        }

        listener = new JSHTTPServer(port, cip.ptr());
    } else {
        listener = new JSHTTPServer(port);
    }

    listener->m_Binary = binary;

    if (maxBody >= 0) {
        listener->setMaxBodySize(maxBody < static_cast<double>(HTTP_MAX_CL)
                                     ? static_cast<uint64_t>(maxBody)
                                     : HTTP_MAX_CL);
    }

    if (timeout >= 0) {
        listener->setClientTimeout(
            timeout < INT32_MAX ? static_cast<int>(timeout) : INT32_MAX);
    }

    if (!listener->start((bool)reuseport)) {
        JS_ReportErrorUTF8(cx, "HTTPServer() couldn't listener on %d", port);
        delete listener;

        return nullptr;
    }

    /* Workaround so we can call root() within ::Constructor */
    listener->m_Instance = obj;

    listener->root();

    return listener;
}

bool JSHTTPServer::JS_stop(JSContext *cx, JS::CallArgs &args)
{
    /*
        Nobody is listened to anymore, the clients are closed : nothing
        calls the object again, which can go
    */
    this->stop();
    this->unroot();

    return true;
}

/*
    The bytes of what a response is given : a string (as UTF-8), an
    ArrayBuffer or a view of one. Used before anything can collect.
*/
static bool BodyOf(JSContext *cx,
                   JS::HandleValue val,
                   const char *method,
                   JSAutoByteString &holder,
                   const char **data,
                   size_t *len,
                   const JS::AutoRequireNoGC &nogc)
{
    if (val.isString()) {
        /* Encoded by the caller : this can collect */
        *data = holder.ptr();
        *len  = holder.length();

        return true;
    }

    if (val.isObject()) {
        JSObject *obj = &val.toObject();
        bool shared;

        if (JS_IsArrayBufferViewObject(obj)) {
            *data = static_cast<const char *>(
                JS_GetArrayBufferViewData(obj, &shared, nogc));
            *len = JS_GetArrayBufferViewByteLength(obj);

            return true;
        }

        if (JS::IsArrayBufferObject(obj)) {
            *data = reinterpret_cast<const char *>(
                JS::GetArrayBufferData(obj, &shared, nogc));
            *len = JS::GetArrayBufferByteLength(obj);

            return true;
        }
    }

    return false;
}

static bool CheckBody(JSContext *cx, JS::HandleValue val, const char *method)
{
    if (val.isString()) {
        return true;
    }

    if (val.isObject()) {
        JSObject *obj = &val.toObject();

        if (JS_IsArrayBufferViewObject(obj) || JS::IsArrayBufferObject(obj)) {
            return true;
        }
    }

    JS_ReportErrorUTF8(cx,
                       "%s() invalid data (must be either a string, an "
                       "ArrayBuffer or a typed array)",
                       method);

    return false;
}

/* false (and nothing sent) once the response is ended or the client gone */
bool JSHTTPResponse::JS_write(JSContext *cx, JS::CallArgs &args)
{
    if (!CheckBody(cx, args[0], "write")) {
        return false;
    }

    JSAutoByteString holder;

    if (args[0].isString()) {
        JS::RootedString str(cx, args[0].toString());

        if (!holder.encodeUtf8(cx, str)) {
            return false;
        }
    }

    JS::AutoCheckCannotGC nogc;
    const char *data = NULL;
    size_t len       = 0;

    BodyOf(cx, args[0], "write", holder, &data, &len, nogc);

    args.rval().setBoolean(this->write(data, len));

    return true;
}

bool JSHTTPResponse::JS_end(JSContext *cx, JS::CallArgs &args)
{
    if (args.length() == 0 || args[0].isNullOrUndefined()) {
        args.rval().setBoolean(this->end());

        return true;
    }

    if (!CheckBody(cx, args[0], "end")) {
        return false;
    }

    JSAutoByteString holder;

    if (args[0].isString()) {
        JS::RootedString str(cx, args[0].toString());

        if (!holder.encodeUtf8(cx, str)) {
            return false;
        }
    }

    JS::AutoCheckCannotGC nogc;
    const char *data = NULL;
    size_t len       = 0;

    BodyOf(cx, args[0], "end", holder, &data, &len, nogc);

    args.rval().setBoolean(this->end(data, len));

    return true;
}

/*
    A header, or several of the same name when |val| is an array (Set-Cookie).
    Its bytes are the characters of the string, as for the client.
*/
bool JSHTTPResponse::setHeaderValue(JSContext *cx,
                                    const char *name,
                                    JS::HandleValue val)
{
    bool isArray = false;

    if (val.isObject() && !JS::IsArrayObject(cx, val, &isArray)) {
        return false;
    }

    JS::RootedValueVector values(cx);

    if (isArray) {
        JS::RootedObject arr(cx, &val.toObject());
        uint32_t count = 0;

        if (!JS::GetArrayLength(cx, arr, &count)) {
            return false;
        }

        for (uint32_t i = 0; i < count; i++) {
            JS::RootedValue item(cx);

            if (!JS_GetElement(cx, arr, i, &item) || !values.append(item)) {
                return false;
            }
        }
    } else if (!values.append(val)) {
        return false;
    }

    this->removeHeader(name);

    for (size_t i = 0; i < values.length(); i++) {
        /* Not a header : { "X-Trace": debug ? "1" : undefined } */
        if (values[i].isNullOrUndefined()) {
            continue;
        }

        JS::RootedString str(cx, JS::ToString(cx, values[i]));

        if (!str) {
            return false;
        }

        JSAutoByteString cval;

        if (!cval.encodeLatin1(cx, str)) {
            return false;
        }

        if (strlen(cval.ptr()) != cval.length()
            || !this->addHeader(name, cval.ptr())) {
            JS_ReportErrorUTF8(cx, "Invalid header \"%s\"", name);

            return false;
        }
    }

    return true;
}

bool JSHTTPResponse::JS_setHeader(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedString name(cx, JS::ToString(cx, args[0]));

    if (!name) {
        return false;
    }

    JSAutoByteString cname(cx, name);

    if (!cname.ptr()) {
        return false;
    }

    /* Too late : they are sent */
    if (this->isHeadersAlreadySent()) {
        args.rval().setBoolean(false);

        return true;
    }

    if (!this->setHeaderValue(cx, cname.ptr(), args[1])) {
        return false;
    }

    args.rval().setBoolean(true);

    return true;
}

bool JSHTTPResponse::JS_writeHead(JSContext *cx, JS::CallArgs &args)
{
    uint16_t statuscode;

    JS::RootedObject headers(cx);

    if (!ConvertArgs(cx, args, 1, &statuscode, &headers)) {
        return false;
    }

    if (statuscode < 100 || statuscode > 999) {
        JS_ReportErrorUTF8(cx, "Invalid status code %d", statuscode);

        return false;
    }

    if (this->isHeadersAlreadySent() || !this->isWritable()) {
        args.rval().setBoolean(false);

        return true;
    }

    this->setStatusCode(statuscode);

    if (headers) {
        JS::Rooted<JS::IdVector> ida(cx, JS::IdVector(cx));

        if (!JS_Enumerate(cx, headers, &ida)) {
            return false;
        }

        JS::RootedId id(cx);

        for (size_t i = 0; i < ida.length(); i++) {

            id = ida[i];

            if (!id.isString()) {
                continue;
            }
            JS::RootedValue idval(cx);
            JS::RootedString key(cx);
            if (!JS_IdToValue(cx, id, &idval)
                || !(key = JS::ToString(cx, idval))) {
                return false;
            }
            JS::RootedValue val(cx);

            if (!JS_GetPropertyById(cx, headers, id, &val)) {
                return false;
            }

            JSAutoByteString ckey(cx, key);

            if (!ckey.ptr() || !this->setHeaderValue(cx, ckey.ptr(), val)) {
                return false;
            }
        }
    }

    /*
        In the handler of the request the headers go with what is written
        next, or once it returned : writeHead() then end(body) is one
        message that says its length
    */
    args.rval().setBoolean(this->writeHead());

    return true;
}


// }}}

// {{{ Registration

JSFunctionSpec *JSHTTPResponse::ListMethods()
{
    static JSFunctionSpec funcs[]
        = { CLASSMAPPER_FN(JSHTTPResponse, write, 1),
            CLASSMAPPER_FN(JSHTTPResponse, writeHead, 1),
            CLASSMAPPER_FN(JSHTTPResponse, setHeader, 2),
            CLASSMAPPER_FN(JSHTTPResponse, end, 0), JS_FS_END };

    return funcs;
}

JSFunctionSpec *JSHTTPServer::ListMethods()
{
    static JSFunctionSpec funcs[]
        = { CLASSMAPPER_FN(JSHTTPServer, stop, 0), JS_FS_END };

    return funcs;
}

void JSHTTPServer::RegisterObject(JSContext *cx)
{
    JSHTTPServer::ExposeClass<1>(cx, "HTTPServer");
    JSHTTPClientConnection::ExposeClass(cx, "HTTPServerClientConnection");
    JSHTTPResponse::ExposeClass(cx, "HTTPServerResponse");
}
// }}}

} // namespace Binding
} // namespace Nidium
