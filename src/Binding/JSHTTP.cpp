/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSHTTP.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

#include <string>

#include "Binding/JSUtils.h"

using Nidium::Net::HTTP;
using Nidium::Net::HTTPRequest;
#ifdef NIDIUM_PRODUCT_FRONTEND
#include "Graphics/Image.h"
#include "Binding/JSImage.h"
using Nidium::Binding::JSImage;
using Nidium::Graphics::Image;
#endif

namespace Nidium {
namespace Binding {

static void getOptionsAndCallback(v8::Isolate *cx,
                                  JSCallArgs *args,
                                  int argsOffset,
                                  v8::Local<v8::Object> *options,
                                  v8::Local<v8::Value> *callback)
{
    v8::Local<v8::Value> arg1 = args->get(argsOffset);
    v8::Local<v8::Value> arg2 = args->get(argsOffset + 1);

    bool arg1Callable
        = arg1->IsObject() && JSUtils::IsCallable(JSUtils::ToObjectOrNull(arg1));
    bool arg2Callable
        = arg2->IsObject() && JSUtils::IsCallable(JSUtils::ToObjectOrNull(arg2));

    *callback = v8::Null(cx);

    if (arg1Callable) {
        // Only callback providen
        *callback = arg1;
    } else if (arg1->IsObject()) {
        // Options and maybe a callback
        *options = JSUtils::ToObjectOrNull(arg1);
        if (arg2Callable) {
            *callback = arg2;
        }
    }
}

JSHTTP *JSHTTP::Constructor(v8::Isolate *cx,
                            JSCallArgs &args,
                            v8::Local<v8::Object> obj)
{
    v8::Local<v8::String> url;

    if (!ConvertArgs(cx, args, 1, &url)) {
        return nullptr;
    }

    JSAutoByteString curl(cx, url);

    if (!curl.ptr()) {
        return nullptr;
    }

    HTTPRequest *req = new HTTPRequest(curl.ptr());

    if (!req->isValid()) {
        JSUtils::ReportError(cx, "Invalid URL");

        delete req;

        return nullptr;
    }

    JSHTTP *jshttp = new JSHTTP(curl.ptr());

    jshttp->m_HTTP
        = new HTTP(static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx)));
    jshttp->m_HTTP->setPrivate(jshttp);
    jshttp->m_HTTPRequest = req;

    // Shorthand arguments
    if (args.length() > 1) {
        v8::Local<v8::Object> options;
        v8::Local<v8::Value> callback;

        getOptionsAndCallback(cx, &args, 1, &options, &callback);

        /*
            We need to associate the object early because jshttp->request
            requires m_instance and root(). From here the JS object owns
            the native one : it's deleted with it when this fails.
        */
        AssociateObject(cx, jshttp, obj);

        if (!options.IsEmpty() && !jshttp->parseOptions(cx, options)) {
            return nullptr;
        }

        /* The options are the ones of the first request, whoever starts it */
        jshttp->m_Prepared = true;

        // Have a callback, directly execute the request
        if (!callback->IsNull()
            && !jshttp->request(cx, v8::Local<v8::Object>(), callback)) {
            return nullptr;
        }
    }

    return jshttp;
}

bool JSHTTP::JS_request(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Object> options;
    v8::Local<v8::Value> callback = v8::Null(cx);

    getOptionsAndCallback(cx, &args, 0, &options, &callback);

    if (!this->request(cx, options, callback)) {
        return false;
    }

    args.rval().setObjectOrNull(m_Instance);

    return true;
}

bool JSHTTP::JS_stop(v8::Isolate *cx, JSCallArgs &args)
{
    bool reading = m_BodyState == kBody_Reading;

    /* Nothing is told about a request that is stopped : nothing to wait for */
    m_HTTP->stopRequest();

    if (reading) {
        m_BodyState     = kBody_Failed;
        m_BodyError     = "The request was stopped";
        m_BodyErrorCode = HTTP::ERROR_NOERR;

        v8::Local<v8::Object> reader = this->takeReader();

        if (!reader.IsEmpty()) {
            JSUtils::RejectPromise(cx, reader, this->bodyError());
        }
    }

    this->unroot();

    args.rval().setObjectOrNull(m_Instance);

    return true;
}

// {{{ Stream
void JSHTTP::clearRest()
{
    if (m_Rest) {
        buffer_destroy(m_Rest);
        m_Rest = nullptr;
    }
}

void JSHTTP::endBody(BodyState state)
{
    m_BodyState = state;

    m_Rest                = m_HTTP->m_HTTP.m_Data;
    m_HTTP->m_HTTP.m_Data = NULL;
}

v8::Local<v8::Object> JSHTTP::takeReader()
{
    v8::Local<v8::Object> reader = m_Reader.get(m_Cx);

    m_Reader.reset();

    return reader;
}

v8::Local<v8::Value> JSHTTP::bodyError()
{
    v8::Local<v8::Value> error = v8::Exception::Error(
        JSUtils::NewString(m_Cx, m_BodyError.c_str(), m_BodyError.size()));

    if (m_BodyErrorCode != HTTP::ERROR_NOERR) {
        JSUtils::SetProperty(m_Cx, error.As<v8::Object>(), "errorCode",
                             v8::Integer::New(m_Cx, m_BodyErrorCode));
    }

    return error;
}

/* All of |data|, as a Uint8Array. Empty when it threw */
static v8::Local<v8::Value> NewChunk(v8::Isolate *cx, const buffer *data)
{
    v8::Local<v8::ArrayBuffer> bytes
        = JSUtils::NewArrayBufferWithCopiedContents(cx, data->used, data->data);

    if (bytes.IsEmpty()) {
        return {};
    }

    return v8::Uint8Array::New(bytes, 0, data->used);
}

bool JSHTTP::JS_read(v8::Isolate *cx, JSCallArgs &args)
{
    if (m_BodyState == kBody_None) {
        JSUtils::ReportError(cx, "read() is for a request with stream: true");
        return false;
    }

    if (!m_Reader.get(cx).IsEmpty()) {
        JSUtils::ReportError(cx, "A read() is already pending");
        return false;
    }

    buffer *data = m_BodyState == kBody_Reading ? m_HTTP->m_HTTP.m_Data : m_Rest;
    v8::Local<v8::Value> chunk = v8::Null(cx);

    if (data && data->used) {
        chunk = NewChunk(cx, data);

        if (chunk.IsEmpty()) {
            return false;
        }
    }

    v8::Local<v8::Object> promise = JSUtils::NewPromise(cx);

    if (promise.IsEmpty()) {
        return false;
    }

    args.rval().setObject(promise);

    if (!chunk->IsNull()) {
        if (m_BodyState == kBody_Reading) {
            m_HTTP->resetData();

            m_HTTP->resume();
        } else {
            this->clearRest();
        }
    } else if (m_BodyState == kBody_Reading) {
        m_Reader = promise;
        this->root();

        return true;
    } else if (m_BodyState == kBody_Failed) {
        JSUtils::RejectPromise(cx, promise, this->bodyError());

        return true;
    }

    JSUtils::ResolvePromise(cx, promise, chunk);

    return true;
}

/*
    Something of the body came. From the headers on, the object is only rooted
    while a read() waits : if no script can call read() anymore, nobody wants
    the rest, and the object goes with its connection.
*/
void JSHTTP::onStream(HTTP::HTTPData *h)
{
    v8::HandleScope scope(m_Cx);
    v8::Isolate *cx              = m_Cx;
    v8::Local<v8::Object> self   = m_Instance;
    v8::Local<v8::Object> reader = this->takeReader();

    if (reader.IsEmpty()) {
        if (h->m_Data->used >= kMaxWaiting) {
            /* The server waits for read() */
            m_HTTP->pause();
        }

        return;
    }

    /* |self| lasts until the jobs are done : one of them can read() again */
    this->unroot();

    JSAutoEntry entry(cx);
    JSAutoCatch thrown(cx);
    v8::Local<v8::Value> chunk = NewChunk(cx, h->m_Data);

    /* The jobs of the promise run when this returns : they can stop the request */
    h->m_Data->used = 0;

    if (chunk.IsEmpty()) {
        v8::Local<v8::Value> exception = thrown.exception();

        thrown.reset();
        JSUtils::RejectPromise(cx, reader, exception);
    } else {
        JSUtils::ResolvePromise(cx, reader, chunk);
    }
}
// }}}

void JSHTTP::finish(const char *name, v8::Local<v8::Value> ev)
{
    v8::HandleScope scope(m_Cx);
    v8::Local<v8::Object> thisobj = m_Instance;
    v8::Local<v8::Value> callback = m_JSCallback.get(m_Cx);
    v8::Local<v8::Value> event    = ev;

    /*
        The request is over. Before the listeners are told : one of them
        can start another request, which roots the object again.
    */
    this->unroot();

    if (thisobj.IsEmpty()) {
        return;
    }

    ClassMapperWithEvents<JSHTTP>::fireJSEvent(name, event);

    if (!JSUtils::IsCallable(callback)) {
        return;
    }

    v8::Local<v8::Value> args[1];
    v8::Local<v8::Value> rval;

    args[0] = event;

    /* What the callback throws is reported, it's nobody's to catch */
    JSAutoReport report(m_Cx);

    JSUtils::CallFunctionValue(m_Cx, thisobj, callback, args, &rval);
}

bool JSHTTP::request(v8::Isolate *cx,
                     v8::Local<v8::Object> options,
                     v8::Local<v8::Value> callback)
{
    /* Before anything is changed : the request in progress goes on */
    if (!m_HTTP->canDoRequest()) {
        JSUtils::ReportError(cx, "A request is already pending.");
        return false;
    }

    if (!m_Prepared) {
        /*
            Each request is one to the URL of the constructor, with its own
            options : not to where the one before was redirected, nor with
            its method, its headers or its path.
        */
        m_HTTPRequest->recycle();
        m_HTTPRequest->resetURL(m_URL);

        /* Nor with the options of the one before (they were kept until 2026-12-20) */
        m_Eval   = true;
        m_Raw    = false;
        m_Stream = false;
        m_HTTP->setTimeout(HTTP_DEFAULT_TIMEOUT);
        m_HTTP->setFollowLocation(true);
        m_HTTP->setMaxRedirect(8);
    }

    m_Prepared = false;

    if (!options.IsEmpty() && !this->parseOptions(cx, options)) {
        return false;
    }

    /* Reading the options runs JS (a getter), which can have started one */
    if (!m_HTTP->canDoRequest()) {
        JSUtils::ReportError(cx, "A request is already pending.");
        return false;
    }

    /* Its own, or none : not the one of the request before */
    if (!callback.IsEmpty() && !callback->IsNull()) {
        m_JSCallback = callback;
    } else {
        m_JSCallback.reset();
    }

    m_ProgressSent = 0;

    this->clearRest();
    m_BodyState = m_Stream ? kBody_Reading : kBody_None;
    /* What is read isn't kept : no limit */
    m_HTTP->setMaxBody(m_Stream ? UINT64_MAX : HTTP_MAX_CL);

    this->root();

    if (!m_HTTP->request(m_HTTPRequest, this)) {
        this->unroot();
        m_BodyState = kBody_None;

        JSUtils::ReportError(cx, "Failed to exec request");
        return false;
    }

    return true;
}

/*
    The body of the request : the bytes of a buffer (or of a view of one),
    an object as JSON, anything else as text (UTF-8)
*/
bool JSHTTP::setData(v8::Isolate *cx, v8::Local<v8::Value> val)
{
    v8::Local<v8::String> str;

    if (val->IsObject()) {
        v8::Local<v8::Object> obj = val.As<v8::Object>();

        uint8_t *bytes = nullptr;
        size_t len     = 0;

        if ((obj->IsArrayBufferView() || obj->IsArrayBuffer())
            && JSUtils::GetBufferData(obj, &bytes, &len)) {
            char *data = static_cast<char *>(malloc(len + 1));

            if (!data) {
                JSUtils::ReportOutOfMemory(cx);
                return false;
            }

            /* A copy : the buffer stays the one of the script */
            if (len) {
                memcpy(data, bytes, len);
            }

            m_HTTPRequest->setDataReleaser(free);
            m_HTTPRequest->setData(data, len);

            return true;
        }

        if (!JSUtils::IsCallable(obj)) {
            v8::Local<v8::String> json;

            if (!v8::JSON::Stringify(cx->GetCurrentContext(), val)
                     .ToLocal(&json)) {
                return false;
            }

            /*
                V8 gives the text "undefined", which no JSON is, for what
                JSON can't describe (toJSON() gave undefined)
            */
            if (!json->StringEquals(JSUtils::Name(cx, "undefined"))) {
                str = json;

                if (m_HTTPRequest->getHeader("Content-Type") == nullptr) {
                    m_HTTPRequest->setHeader("Content-Type",
                                             "application/json");
                }
            }
        }
    }

    if (str.IsEmpty()) {
        str = JSUtils::ToString(cx, val);

        if (str.IsEmpty()) {
            return false;
        }
    }

    JSAutoByteString chars(cx, str);

    if (!chars.ptr()) {
        return false;
    }

    /* Not strlen() : a string can have null characters */
    size_t len = chars.length();
    char *data = static_cast<char *>(malloc(len + 1));

    if (!data) {
        JSUtils::ReportOutOfMemory(cx);
        return false;
    }

    memcpy(data, chars.ptr(), len);

    m_HTTPRequest->setDataReleaser(free);
    m_HTTPRequest->setData(data, len);

    return true;
}

bool JSHTTP::parseOptions(v8::Isolate *cx, v8::Local<v8::Object> options)
{
    v8::Local<v8::Value> opt;

#define GET_OPT(name)                               \
    if (!JSUtils::GetProperty(cx, options, name, &opt)) { \
        return false;                               \
    }                                               \
    if (!opt->IsNullOrUndefined())

    GET_OPT("method")
    {
        v8::Local<v8::String> method = JSUtils::ToString(cx, opt);

        if (method.IsEmpty()) {
            return false;
        }

        JSAutoByteString cmethod(cx, method);

        if (!cmethod.ptr()) {
            return false;
        }

        if (!HTTPRequest::MethodFromName(cmethod.ptr(),
                                         &m_HTTPRequest->m_Method)) {
            JSUtils::ReportError(cx,
                               "Invalid HTTP method \"%s\" (GET, POST, "
                               "HEAD, PUT, DELETE, PATCH or OPTIONS)",
                               cmethod.ptr());
            return false;
        }
    }

    GET_OPT("headers")
    {
        if (!opt->IsObject()) {
            JSUtils::ReportError(cx, "The headers must be an object");
            return false;
        }

        v8::Local<v8::Object> headers = opt.As<v8::Object>();
        v8::Local<v8::Array> ida;

        if (!JSUtils::OwnKeys(cx, headers, &ida)) {
            return false;
        }

        for (uint32_t i = 0; i < ida->Length(); i++) {
            v8::HandleScope each(cx);
            v8::Local<v8::Value> id;
            v8::Local<v8::Value> idval;

            if (!JSUtils::GetElement(cx, ida, i, &id)) {
                return false;
            }

            v8::Local<v8::String> idstr = JSUtils::ToString(cx, id);

            if (idstr.IsEmpty()) {
                return false;
            }

            JSAutoByteString cidstr(cx, idstr);

            if (!cidstr.ptr()
                || !JSUtils::GetProperty(cx, headers, id, &idval)) {
                return false;
            }

            /* Not a header : { "X-Trace": debug ? "1" : undefined } */
            if (idval->IsNullOrUndefined()) {
                continue;
            }

            idstr = JSUtils::ToString(cx, idval);
            if (idstr.IsEmpty()) {
                return false;
            }

            /* The bytes of a header are the characters of its string */
            JSAutoByteString cvalstr;

            if (!cvalstr.encodeLatin1(cx, idstr)) {
                return false;
            }

            if (strlen(cvalstr.ptr()) != cvalstr.length()
                || !m_HTTPRequest->setHeader(cidstr.ptr(), cvalstr.ptr())) {
                JSUtils::ReportError(cx, "Invalid header \"%s\"", cidstr.ptr());
                return false;
            }
        }
    }

    GET_OPT("data")
    {
        if (!this->setData(cx, opt)) {
            return false;
        }

        /* A body makes a GET a POST. The other methods are kept, and send it */
        if (m_HTTPRequest->m_Method == HTTPRequest::kHTTPMethod_Get
            || m_HTTPRequest->m_Method == HTTPRequest::kHTTPMethod_Head) {
            m_HTTPRequest->m_Method = HTTPRequest::kHTTPMethod_Post;
        }
    }

    GET_OPT("timeout")
    {
        double timeout;

        if (!JSUtils::ToNumber(cx, opt, &timeout)) {
            return false;
        }

        /* Milliseconds without anything from the server. 0 : no limit */
        m_HTTP->setTimeout(timeout > 0 && timeout < UINT32_MAX
                               ? static_cast<uint32_t>(timeout)
                               : 0);
    }

    GET_OPT("maxRedirects")
    {
        int32_t max;

        if (!JSUtils::ToInt32(cx, opt, &max)) {
            return false;
        }

        m_HTTP->setMaxRedirect(max < 0 ? 0 : max);
    }

    GET_OPT("followLocation")
    {
        m_HTTP->setFollowLocation(JSUtils::ToBoolean(cx, opt));
    }

    GET_OPT("rejectUnauthorized")
    {
        m_HTTPRequest->setVerifyCertificate(JSUtils::ToBoolean(cx, opt));
    }

    GET_OPT("eval")
    {
        m_Eval = JSUtils::ToBoolean(cx, opt);
    }

    GET_OPT("raw")
    {
        m_Raw = JSUtils::ToBoolean(cx, opt);
    }

    GET_OPT("stream")
    {
        m_Stream = JSUtils::ToBoolean(cx, opt);
    }

    GET_OPT("path")
    {
        v8::Local<v8::String> path = JSUtils::ToString(cx, opt);

        if (path.IsEmpty()) {
            return false;
        }

        JSAutoByteString cstr(cx, path);

        if (!cstr.ptr()) {
            return false;
        }

        if (!m_HTTPRequest->setPath(cstr.ptr())) {
            JSUtils::ReportError(cx, "Invalid path \"%s\"", cstr.ptr());
            return false;
        }
    }

#undef GET_OPT

    return true;
}

void JSHTTP::onError(HTTP::HTTPError err)
{
    std::string description = HTTP::HTTPErrorDescription[err];

    if (err == HTTP::ERROR_CERTIFICATE) {
        description += " (" + m_HTTP->getCertificateError() + ")";
    }

    v8::Isolate *cx = m_Cx;
    v8::HandleScope scope(cx);
    /* A stream isn't always rooted : it has to last as long as this */
    v8::Local<v8::Object> self = m_Instance;

    if (self.IsEmpty()) {
        return;
    }

    v8::Local<v8::Object> eventObject
        = JSEvents::CreateErrorEventObject(cx, err, description.c_str());
    v8::Local<v8::Object> reader;
    v8::Local<v8::Value> error;

    if (m_BodyState == kBody_Reading) {
        this->endBody(kBody_Failed);
        m_BodyError     = description;
        m_BodyErrorCode = err;

        reader = this->takeReader();

        if (!reader.IsEmpty()) {
            error = this->bodyError();
        }
    }

    this->finish("error", JSUtils::ObjectOrNullValue(cx, eventObject));

    if (!reader.IsEmpty()) {
        JSAutoEntry entry(cx);

        JSUtils::RejectPromise(cx, reader, error);
    }
}

/* How much of |data| ends with a whole character of UTF-8 */
static size_t CompleteUTF8(const unsigned char *data, size_t len)
{
    for (size_t back = 1; back <= 3 && back <= len; back++) {
        unsigned char c = data[len - back];

        if ((c & 0xC0) == 0x80) {
            continue;
        }

        size_t need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;

        return need > back ? len - back : len;
    }

    return len;
}

static bool IsLatin1(const std::string &charset)
{
    return charset == "iso-8859-1" || charset == "latin1"
           || charset == "windows-1252" || charset == "us-ascii";
}

/* Empty when the engine can't have a string that long */
v8::Local<v8::String> JSHTTP::newString(const char *data, size_t len)
{
    v8::Local<v8::String> str = JSUtils::NewStringWithEncoding(
        m_Cx, data, len, IsLatin1(m_HTTP->getCharset()) ? NULL : "utf8");

    if (len && (str.IsEmpty() || str->Length() == 0)) {
        return v8::Local<v8::String>();
    }

    return str;
}

void JSHTTP::onProgress(size_t offset,
                        size_t len,
                        HTTP::HTTPData *h,
                        HTTP::DataType type)
{
    if (m_Stream) {
        this->onStream(h);

        return;
    }

    v8::HandleScope scope(m_Cx);
    v8::Local<v8::Object> eventObject = JSEvents::CreateEventObject(m_Cx);
    JSObjectBuilder eventBuilder(m_Cx, eventObject);
    v8::Local<v8::Value> eventValue = eventBuilder.jsval();
    v8::Local<v8::Value> data;

    eventBuilder.set("total", static_cast<double>(h->m_ContentLength));
    eventBuilder.set("read", static_cast<double>(offset + len));

    switch (type) {
        case HTTP::DATA_JSON:
        case HTTP::DATA_STRING: {
            /*
                The text that came, up to its last whole character : a
                character cut by the network is given with the next event
            */
            size_t end = offset + len;

            if (m_ProgressSent > end) {
                m_ProgressSent = end;
            }

            size_t count = end - m_ProgressSent;

            if (!IsLatin1(m_HTTP->getCharset())) {
                count = CompleteUTF8(&h->m_Data->data[m_ProgressSent], count);
            }

            data = v8::String::Empty(m_Cx);

            if (count) {
                v8::Local<v8::String> str
                    = this->newString(reinterpret_cast<const char *>(
                                          &h->m_Data->data[m_ProgressSent]),
                                      count);

                if (!str.IsEmpty()) {
                    data = str;
                }

                m_ProgressSent += count;
            }

            eventBuilder.set("type", "string");
            break;
        }
        default:
            data = JSUtils::ObjectOrNullValue(
                m_Cx, JSUtils::NewArrayBufferWithCopiedContents(
                          m_Cx, len, &h->m_Data->data[offset]));

            eventBuilder.set("type", "binary");
            break;
    }

    eventBuilder.set("data", data);

    ClassMapperWithEvents<JSHTTP>::fireJSEvent("progress", eventValue);
}

/* The names in lower case. A header that came several times : "a, b" */
v8::Local<v8::Object> JSHTTP::headersToJSObject()
{
    v8::Local<v8::Object> obj = JSUtils::NewObject(m_Cx);

    if (obj.IsEmpty()) {
        return obj;
    }

    for (const auto &field : m_HTTP->headers().fields()) {
        v8::Local<v8::String> jstr = JSUtils::NewStringLatin1(
            m_Cx, field.value.c_str(), field.value.size());

        if (!jstr.IsEmpty()) {
            JSUtils::DefineProperty(m_Cx, obj, field.name.c_str(), jstr,
                                    JSPROP_ENUMERATE);
        }
    }

    return obj;
}

void JSHTTP::onHeader()
{
    v8::HandleScope scope(m_Cx);
    v8::Local<v8::Object> self = m_Instance;

    if (m_Stream && !m_Reader) {
        /* See onStream(). Before the listeners, which can read() */
        this->unroot();
    }

    v8::Local<v8::Object> eventObject = JSEvents::CreateEventObject(m_Cx);
    JSObjectBuilder eventBuilder(m_Cx, eventObject);
    v8::Local<v8::Value> eventValue = eventBuilder.jsval();

    v8::Local<v8::Value> headersVal
        = JSUtils::ObjectOrNullValue(m_Cx, this->headersToJSObject());

    m_ProgressSent = 0;

    eventBuilder.set("headers", headersVal);
    eventBuilder.set("statusCode", m_HTTP->getStatusCode());
    this->setResponseProperties(eventBuilder);

    ClassMapperWithEvents<JSHTTP>::fireJSEvent("headers", eventValue);
}

void JSHTTP::setResponseProperties(JSObjectBuilder &builder)
{
    const std::string &text = m_HTTP->getStatusText();

    builder.set("statusText",
                JSUtils::NewString(m_Cx, text.c_str(), text.size()));
    builder.set("url", m_HTTP->getPath());
    builder.set("redirected", m_HTTP->getRedirectCount() > 0);
}

void JSHTTP::onRequest(HTTP::HTTPData *h, HTTP::DataType type)
{
    v8::HandleScope scope(m_Cx);
    /* A stream isn't always rooted : it has to last as long as this */
    v8::Local<v8::Object> self = m_Instance;

    if (self.IsEmpty()) {
        return;
    }

    v8::Local<v8::Object> eventObject = JSEvents::CreateEventObject(m_Cx);
    JSObjectBuilder eventBuilder(m_Cx, eventObject);
    v8::Local<v8::Value> eventValue = eventBuilder.jsval();
    v8::Local<v8::Value> jsdata;

    v8::Local<v8::Value> headersVal
        = JSUtils::ObjectOrNullValue(m_Cx, this->headersToJSObject());

    eventBuilder.set("headers", headersVal);
    eventBuilder.set("statusCode", h->m_StatusCode);
    this->setResponseProperties(eventBuilder);

    v8::Local<v8::Object> reader;

    if (m_BodyState == kBody_Reading) {
        /* read() gives what is left, the event has none of it */
        this->endBody(kBody_Ended);

        /* It waited : nothing is left */
        reader = this->takeReader();
    }

    if (h->m_Data == NULL || h->m_Data->used == 0) {
        v8::Isolate *cx = m_Cx;

        eventBuilder.set("data", v8::Null(cx));
        eventBuilder.set("type", v8::Null(cx));

        this->finish("response", eventValue);

        if (!reader.IsEmpty()) {
            JSAutoEntry entry(cx);

            JSUtils::ResolvePromise(cx, reader, v8::Null(cx));
        }

        return;
    }

    const char *body = reinterpret_cast<const char *>(h->m_Data->data);
    size_t len       = h->m_Data->used;
    const char *name = "binary";

    if (m_Raw) {
        type = HTTP::DATA_BINARY;
    } else if (!m_Eval) {
        type = HTTP::DATA_STRING;
    }

    switch (type) {
        case HTTP::DATA_STRING:
        case HTTP::DATA_JSON: {
            v8::Local<v8::String> str = this->newString(body, len);

            if (str.IsEmpty()) {
                /* Too big for a string : the bytes are given instead */
                break;
            }

            name = "string";
            jsdata = str;

            if (type == HTTP::DATA_JSON) {
                v8::Local<v8::Value> parsed;

                if (JSUtils::ParseJSON(m_Cx, str, &parsed)) {
                    name = "json";
                    jsdata = parsed;
                }
                /* Not JSON whatever its type says : it stays a string */
            }
            break;
        }
#ifdef NIDIUM_PRODUCT_FRONTEND
        case HTTP::DATA_IMAGE: {
            Image *nimg = Image::CreateFromEncoded(h->m_Data->data, len);

            /* Bytes that aren't an image stay bytes */
            if (nimg) {
                v8::Local<v8::Object> imgObj
                    = JSImage::BuildImageObject(m_Cx, nimg);

                if (!imgObj.IsEmpty()) {
                    name = "image";
                    jsdata = imgObj;
                }
            }
            break;
        }
#endif
        default:
            break;
    }

    if (jsdata.IsEmpty()) {
        jsdata = JSUtils::ObjectOrNullValue(
            m_Cx, JSUtils::NewArrayBufferWithCopiedContents(m_Cx, len, body));
    }

    eventBuilder.set("type", name);
    eventBuilder.set("data", jsdata);

    this->finish("response", eventValue);
}

JSHTTP::JSHTTP(char *url)
{
    m_URL = strdup(url);
}

JSHTTP::~JSHTTP()
{
    /* A request that was never sent is still ours */
    if (m_HTTPRequest && (!m_HTTP || m_HTTP->getRequest() != m_HTTPRequest)) {
        delete m_HTTPRequest;
    }

    if (m_HTTP) {
        delete m_HTTP;
    }
    this->clearRest();
    free(m_URL);
}

JSFunctionSpec *JSHTTP::ListMethods()
{
    static JSFunctionSpec funcs[]
        = { CLASSMAPPER_FN(JSHTTP, request, 0), CLASSMAPPER_FN(JSHTTP, stop, 0),
            CLASSMAPPER_FN(JSHTTP, read, 0),
            JS_FS_END };

    return funcs;
}

void JSHTTP::RegisterObject(v8::Isolate *cx)
{
    /* TODO : canvas_props */
    JSHTTP::ExposeClass(cx, "HTTP");
}


} // namespace Binding
} // namespace Nidium
