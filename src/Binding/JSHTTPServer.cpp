/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSHTTPServer.h"
#include "Binding/JSUtils.h"


#include <stdbool.h>
#include <string.h>

#include <vector>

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
    /* Found dead (the end of the engine) : no JS, the promise may be gone */
    if (!m_Instance) {
        return;
    }

    v8::HandleScope scope(m_Cx);
    /* The jobs of the promise can run before this returns */
    v8::Local<v8::Object> self = m_Instance;

    /* The JS object owns the response : it goes when no script has it */
    this->unroot();

    this->settleDrained(false);
}

void JSHTTPResponse::onDrain()
{
    if (!m_Instance) {
        return;
    }

    v8::HandleScope scope(m_Cx);
    v8::Local<v8::Object> self = m_Instance;

    this->settleDrained(true);
}

void JSHTTPResponse::settleDrained(bool writable)
{
    v8::Local<v8::Object> promise = m_Drained.get(m_Cx);

    if (promise.IsEmpty()) {
        return;
    }

    m_Drained.reset();

    /* The jobs run when it goes, if this was called from the loop */
    JSAutoEntry entry(m_Cx);

    JSUtils::ResolvePromise(m_Cx, promise, v8::Boolean::New(m_Cx, writable));
}

void JSHTTPResponse::onClose()
{
    v8::Isolate *cx = m_Cx;
    v8::HandleScope scope(cx);
    v8::Local<v8::Object> obj = m_Instance;

    if (obj.IsEmpty()) {
        return;
    }

    v8::Local<v8::Value> args[1];

    args[0] = obj;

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

    v8::Local<v8::Object> obj = JSHTTPClientConnection::CreateObject(m_Cx, conn);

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
    v8::Isolate *cx = m_Cx;
    v8::HandleScope scope(cx);

    v8::Local<v8::Value> rval;
    v8::Local<v8::Value> oncallback;
    v8::Local<v8::Object> obj = m_Instance;

    if (obj.IsEmpty()) {
        return false;
    }

    /* What a getter throws is reported : no JS runs that could catch it */
    if (!JSUtils::GetProperty(cx, obj, "onrequest", &oncallback)) {
        return false;
    }

    /* Nobody to answer : the client gets a 404 */
    if (!JSUtils::IsCallable(oncallback)) {
        return false;
    }

    JSHTTPClientConnection *subclient
        = static_cast<JSHTTPClientConnection *>(client);
    JSHTTPResponse *response
        = static_cast<JSHTTPResponse *>(client->getResponse());

    v8::Local<v8::Object> objrequest = JSUtils::NewObject(cx);
    v8::Local<v8::Object> headers = JSUtils::NewObject(cx);
    v8::Local<v8::Object> jsresponse = response->getJSObject();

    if (objrequest.IsEmpty() || headers.IsEmpty() || jsresponse.IsEmpty()) {
        return false;
    }

    /* The names in lower case. A header that came several times : "a, b" */
    for (const auto &field : client->headers().fields()) {
        v8::Local<v8::String> jstr = JSUtils::NewStringLatin1(
            cx, field.value.c_str(), field.value.size());

        if (!jstr.IsEmpty()) {
            JSUtils::DefineProperty(cx, headers, field.name.c_str(), jstr,
                                    JSPROP_ENUMERATE);
        }
    }

    const std::string &url = client->getURL();
    const char *cmethod    = client->getMethod();

    v8::Local<v8::String> jsurl
        = JSUtils::NewStringLatin1(cx, url.c_str(), url.size());
    v8::Local<v8::String> method = JSUtils::NewString(cx, cmethod);
    v8::Local<v8::Object> cli = subclient->getJSObject();

    /*
        The body : of any request that has one, and of the ones that are
        made to send one (an empty string then, as it always was for POST)
    */
    buffer *data = client->getBody();
    bool hasData = data != NULL && data->used != 0;

    if (hasData || strcmp(cmethod, "POST") == 0 || strcmp(cmethod, "PUT") == 0
        || strcmp(cmethod, "PATCH") == 0) {
        v8::Local<v8::Value> jsdata;

        if (m_Binary) {
            jsdata = JSUtils::ObjectOrNullValue(
                cx, JSUtils::NewArrayBufferWithCopiedContents(
                        cx, hasData ? data->used : 0,
                        hasData ? data->data : NULL));
        } else if (!hasData) {
            jsdata = v8::String::Empty(cx);
        } else {
            JSUtils::StrToJsval(cx, reinterpret_cast<const char *>(data->data),
                                data->used, &jsdata, "utf8");
        }

        if (jsdata.IsEmpty()) {
            jsdata = v8::Undefined(cx);
        }

        NIDIUM_JSOBJ_SET_PROP(objrequest, "data", jsdata);
    }

    NIDIUM_JSOBJ_SET_PROP(objrequest, "url", jsurl);
    NIDIUM_JSOBJ_SET_PROP(objrequest, "method", method);
    NIDIUM_JSOBJ_SET_PROP(objrequest, "headers", headers);
    NIDIUM_JSOBJ_SET_PROP(objrequest, "client", cli);

    v8::Local<v8::Value> arg[2];

    arg[0] = objrequest;
    arg[1] = jsresponse;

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
JSHTTPServer *JSHTTPServer::Constructor(v8::Isolate *cx,
                                        JSCallArgs &args,
                                        v8::Local<v8::Object> obj)
{
    uint16_t port;
    v8::Local<v8::String> ip_bind;
    bool reuseport = false;
    bool binary    = false;
    double maxBody = -1, timeout = -1;
    JSHTTPServer *listener;
    v8::Local<v8::Object> options;
    v8::Local<v8::Value> opt;

    if (!ConvertArgs(cx, args, 2, &ip_bind, &port, &options)) {
        return nullptr;
    }

    if (!options.IsEmpty()) {
        if (!JSUtils::GetProperty(cx, options, "reusePort", &opt)) {
            return nullptr;
        }
        reuseport = JSUtils::ToBoolean(cx, opt);

        /* request.data as an ArrayBuffer : the bytes that were sent */
        if (!JSUtils::GetProperty(cx, options, "binary", &opt)) {
            return nullptr;
        }
        binary = JSUtils::ToBoolean(cx, opt);

        /* How big the body of a request can be, in bytes */
        if (!JSUtils::GetProperty(cx, options, "maxBodySize", &opt)
            || (!opt->IsNullOrUndefined()
                && !JSUtils::ToNumber(cx, opt, &maxBody))) {
            return nullptr;
        }

        /* How long a client that says nothing is waited for (ms, 0 : for ever) */
        if (!JSUtils::GetProperty(cx, options, "timeout", &opt)
            || (!opt->IsNullOrUndefined()
                && !JSUtils::ToNumber(cx, opt, &timeout))) {
            return nullptr;
        }
    }

    if (!ip_bind.IsEmpty()) {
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
        JSUtils::ReportError(cx, "HTTPServer() couldn't listen on %d", port);
        delete listener;

        return nullptr;
    }

    /* Workaround so we can call root() within ::Constructor */
    listener->m_Instance = obj;

    listener->root();

    return listener;
}

bool JSHTTPServer::JS_stop(v8::Isolate *cx, JSCallArgs &args)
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
    The bytes of what a response is given : a string (as UTF-8, encoded by
    the caller in |holder|), an ArrayBuffer or a view of one.
*/
static bool BodyOf(v8::Local<v8::Value> val,
                   JSAutoByteString &holder,
                   const char **data,
                   size_t *len)
{
    if (val->IsString()) {
        *data = holder.ptr();
        *len  = holder.length();

        return true;
    }

    uint8_t *bytes = nullptr;

    if (val->IsObject() && (val->IsArrayBufferView() || val->IsArrayBuffer())
        && JSUtils::GetBufferData(val, &bytes, len)) {
        *data = reinterpret_cast<const char *>(bytes);

        return true;
    }

    return false;
}

static bool CheckBody(v8::Isolate *cx, v8::Local<v8::Value> val, const char *method)
{
    if (val->IsString()) {
        return true;
    }

    if (val->IsObject()) {
        v8::Local<v8::Object> obj = val.As<v8::Object>();

        if (obj->IsArrayBufferView() || obj->IsArrayBuffer()) {
            return true;
        }
    }

    JSUtils::ReportError(cx,
                       "%s() invalid data (must be either a string, an "
                       "ArrayBuffer or a typed array)",
                       method);

    return false;
}

/* false (and nothing sent) once the response is ended or the client gone */
bool JSHTTPResponse::JS_write(v8::Isolate *cx, JSCallArgs &args)
{
    if (!CheckBody(cx, args[0], "write")) {
        return false;
    }

    JSAutoByteString holder;

    if (args[0]->IsString()) {
        v8::Local<v8::String> str = args[0].As<v8::String>();

        if (!holder.encodeUtf8(cx, str)) {
            return false;
        }
    }

    const char *data = NULL;
    size_t len       = 0;

    BodyOf(args[0], holder, &data, &len);

    args.rval().setBoolean(this->write(data, len));

    return true;
}

bool JSHTTPResponse::JS_end(v8::Isolate *cx, JSCallArgs &args)
{
    if (args.length() == 0 || args[0]->IsNullOrUndefined()) {
        args.rval().setBoolean(this->end());

        return true;
    }

    if (!CheckBody(cx, args[0], "end")) {
        return false;
    }

    JSAutoByteString holder;

    if (args[0]->IsString()) {
        v8::Local<v8::String> str = args[0].As<v8::String>();

        if (!holder.encodeUtf8(cx, str)) {
            return false;
        }
    }

    const char *data = NULL;
    size_t len       = 0;

    BodyOf(args[0], holder, &data, &len);

    args.rval().setBoolean(this->end(data, len));

    return true;
}

/*
    A promise : true once nothing waits to be sent, false when the response is
    over. The same one for all who wait.
*/
bool JSHTTPResponse::JS_drained(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Object> promise = m_Drained.get(cx);

    if (promise.IsEmpty()) {
        promise = JSUtils::NewPromise(cx);

        if (promise.IsEmpty()) {
            return false;
        }

        /* The socket only tells when something had to wait */
        if (this->getBufferedAmount() > 0) {
            m_Drained = promise;
        } else {
            JSUtils::ResolvePromise(cx, promise,
                                    v8::Boolean::New(cx, this->isWritable()));
        }
    }

    args.rval().setObject(promise);

    return true;
}

bool JSHTTPResponse::JSGetter_bufferedAmount(v8::Isolate *cx, JSRval rval)
{
    rval.setNumber(static_cast<double>(this->getBufferedAmount()));

    return true;
}

/*
    A header, or several of the same name when |val| is an array (Set-Cookie).
    Its bytes are the characters of the string, as for the client.
*/
bool JSHTTPResponse::setHeaderValue(v8::Isolate *cx,
                                    const char *name,
                                    v8::Local<v8::Value> val)
{
    /* Read first : getting an element can run JS, and throw */
    std::vector<v8::Local<v8::Value>> values;

    if (val->IsArray()) {
        v8::Local<v8::Array> arr = val.As<v8::Array>();
        uint32_t count           = arr->Length();

        for (uint32_t i = 0; i < count; i++) {
            v8::Local<v8::Value> item;

            if (!JSUtils::GetElement(cx, arr, i, &item)) {
                return false;
            }

            values.push_back(item);
        }
    } else {
        values.push_back(val);
    }

    this->removeHeader(name);

    for (size_t i = 0; i < values.size(); i++) {
        /* Not a header : { "X-Trace": debug ? "1" : undefined } */
        if (values[i]->IsNullOrUndefined()) {
            continue;
        }

        v8::Local<v8::String> str = JSUtils::ToString(cx, values[i]);

        if (str.IsEmpty()) {
            return false;
        }

        JSAutoByteString cval;

        if (!cval.encodeLatin1(cx, str)) {
            return false;
        }

        if (strlen(cval.ptr()) != cval.length()
            || !this->addHeader(name, cval.ptr())) {
            JSUtils::ReportError(cx, "Invalid header \"%s\"", name);

            return false;
        }
    }

    return true;
}

bool JSHTTPResponse::JS_setHeader(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> name = JSUtils::ToString(cx, args[0]);

    if (name.IsEmpty()) {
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

bool JSHTTPResponse::JS_writeHead(v8::Isolate *cx, JSCallArgs &args)
{
    uint16_t statuscode;

    v8::Local<v8::Object> headers;

    if (!ConvertArgs(cx, args, 1, &statuscode, &headers)) {
        return false;
    }

    if (statuscode < 100 || statuscode > 999) {
        JSUtils::ReportError(cx, "Invalid status code %d", statuscode);

        return false;
    }

    if (this->isHeadersAlreadySent() || !this->isWritable()) {
        args.rval().setBoolean(false);

        return true;
    }

    this->setStatusCode(statuscode);

    if (!headers.IsEmpty()) {
        v8::Local<v8::Array> ida;

        if (!JSUtils::OwnKeys(cx, headers, &ida)) {
            return false;
        }

        for (uint32_t i = 0; i < ida->Length(); i++) {
            v8::HandleScope each(cx);
            v8::Local<v8::Value> id;
            v8::Local<v8::Value> val;

            if (!JSUtils::GetElement(cx, ida, i, &id)) {
                return false;
            }

            /* An index isn't the name of a header */
            if (!id->IsString()) {
                continue;
            }

            if (!JSUtils::GetProperty(cx, headers, id, &val)) {
                return false;
            }

            JSAutoByteString ckey(cx, id.As<v8::String>());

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
            CLASSMAPPER_FN(JSHTTPResponse, end, 0),
            CLASSMAPPER_FN(JSHTTPResponse, drained, 0), JS_FS_END };

    return funcs;
}

JSPropertySpec *JSHTTPResponse::ListProperties()
{
    static JSPropertySpec props[]
        = { CLASSMAPPER_PROP_G(JSHTTPResponse, bufferedAmount), JS_PS_END };

    return props;
}

JSFunctionSpec *JSHTTPServer::ListMethods()
{
    static JSFunctionSpec funcs[]
        = { CLASSMAPPER_FN(JSHTTPServer, stop, 0), JS_FS_END };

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
