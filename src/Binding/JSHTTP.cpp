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
#include <strings.h>

#include <string>

#include <js/JSON.h>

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

static void getOptionsAndCallback(JSContext *cx,
                                  JS::CallArgs *args,
                                  int argsOffset,
                                  JS::MutableHandleObject options,
                                  JS::MutableHandleValue callback)
{
    JS::RootedValue arg1(cx, args->get(argsOffset));
    JS::RootedValue arg2(cx, args->get(argsOffset + 1));

    bool arg1Callable
        = arg1.isObject() && JS::IsCallable(arg1.toObjectOrNull());
    bool arg2Callable
        = arg2.isObject() && JS::IsCallable(arg2.toObjectOrNull());

    callback.set(JS::NullHandleValue);

    if (arg1Callable) {
        // Only callback providen
        callback.set(arg1);
    } else if (arg1.isObject()) {
        // Options and maybe a callback
        options.set(arg1.toObjectOrNull());
        if (arg2Callable) {
            callback.set(arg2);
        }
    }
}

JSHTTP *JSHTTP::Constructor(JSContext *cx,
                            JS::CallArgs &args,
                            JS::HandleObject obj)
{
    JS::RootedString url(cx);

    if (!ConvertArgs(cx, args, 1, &url)) {
        return nullptr;
    }

    JSAutoByteString curl(cx, url);

    if (!curl.ptr()) {
        return nullptr;
    }

    HTTPRequest *req = new HTTPRequest(curl.ptr());

    if (!req->isValid()) {
        JS_ReportErrorUTF8(cx, "Invalid URL");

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
        JS::RootedObject options(cx);
        JS::RootedValue callback(cx);

        getOptionsAndCallback(cx, &args, 1, &options, &callback);

        /*
            We need to associate the object early because jshttp->request
            requires m_instance and root(). From here the JS object owns
            the native one : it's deleted with it when this fails.
        */
        AssociateObject(cx, jshttp, obj);

        if (options && !jshttp->parseOptions(cx, options)) {
            return nullptr;
        }

        /* The options are the ones of the first request, whoever starts it */
        jshttp->m_Prepared = true;

        // Have a callback, directly execute the request
        if (!callback.isNull() && !jshttp->request(cx, nullptr, callback)) {
            return nullptr;
        }
    }

    return jshttp;
}

bool JSHTTP::JS_request(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedObject options(cx);
    JS::RootedValue callback(cx, JS::NullValue());

    getOptionsAndCallback(cx, &args, 0, &options, &callback);

    if (!this->request(cx, options, callback)) {
        return false;
    }

    args.rval().setObjectOrNull(m_Instance);

    return true;
}

bool JSHTTP::JS_stop(JSContext *cx, JS::CallArgs &args)
{
    /* Nothing is told about a request that is stopped : nothing to wait for */
    m_HTTP->stopRequest();

    this->unroot();

    args.rval().setObjectOrNull(m_Instance);

    return true;
}

void JSHTTP::finish(const char *name, JS::HandleValue ev)
{
    JS::RootedObject thisobj(m_Cx, m_Instance);
    JS::RootedValue callback(m_Cx, m_JSCallback);
    JS::RootedValue event(m_Cx, ev);

    /*
        The request is over. Before the listeners are told : one of them
        can start another request, which roots the object again.
    */
    this->unroot();

    if (!thisobj) {
        return;
    }

    ClassMapperWithEvents<JSHTTP>::fireJSEvent(name, &event);

    if (!callback.isObject() || !JS::IsCallable(&callback.toObject())) {
        return;
    }

    JS::RootedValueArray<1> args(m_Cx);
    JS::RootedValue rval(m_Cx);

    args[0].set(event);

    JSUtils::CallFunctionValue(m_Cx, thisobj, callback, args, &rval);

    if (JS_IsExceptionPending(m_Cx)) {
        if (!JSUtils::ReportPendingException(m_Cx)) {
            JS_ClearPendingException(m_Cx);
        }
    }
}

bool JSHTTP::request(JSContext *cx,
                     JS::HandleObject options,
                     JS::HandleValue callback)
{
    /* Before anything is changed : the request in progress goes on */
    if (!m_HTTP->canDoRequest()) {
        JS_ReportErrorUTF8(cx, "A request is already pending.");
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
    }

    m_Prepared = false;

    if (options && !this->parseOptions(cx, options)) {
        return false;
    }

    /* Reading the options runs JS (a getter), which can have started one */
    if (!m_HTTP->canDoRequest()) {
        JS_ReportErrorUTF8(cx, "A request is already pending.");
        return false;
    }

    if (!callback.isNull()) {
        m_JSCallback = callback;
    }

    m_ProgressSent = 0;

    this->root();

    if (!m_HTTP->request(m_HTTPRequest, this)) {
        this->unroot();

        JS_ReportErrorUTF8(cx, "Failed to exec request");
        return false;
    }

    return true;
}

static bool AppendJSON(const char16_t *buf, uint32_t len, void *data)
{
    static_cast<std::u16string *>(data)->append(buf, len);

    return true;
}

/*
    The body of the request : the bytes of a buffer (or of a view of one),
    an object as JSON, anything else as text (UTF-8)
*/
bool JSHTTP::setData(JSContext *cx, JS::HandleValue val)
{
    JS::RootedString str(cx);

    if (val.isObject()) {
        JS::RootedObject obj(cx, &val.toObject());

        bool isView   = JS_IsArrayBufferViewObject(obj);
        bool isBuffer = JS::IsArrayBufferObject(obj);

        if (isView || isBuffer) {
            size_t len = isView ? JS_GetArrayBufferViewByteLength(obj)
                                : JS::GetArrayBufferByteLength(obj);
            char *data = static_cast<char *>(malloc(len + 1));

            if (data == nullptr) {
                JS_ReportOutOfMemory(cx);
                return false;
            }

            {
                /*
                    TODO: Add a zeroCopy option that use
                    JS_StealArrayBufferContents instead
                */
                JS::AutoCheckCannotGC nogc;
                bool isShared;
                void *bytes
                    = isView ? JS_GetArrayBufferViewData(obj, &isShared, nogc)
                             : JS::GetArrayBufferData(obj, &isShared, nogc);

                if (len) {
                    memcpy(data, bytes, len);
                }
            }

            m_HTTPRequest->setDataReleaser(free);
            m_HTTPRequest->setData(data, len);

            return true;
        }

        if (!JS::IsCallable(obj)) {
            std::u16string json;
            JS::RootedValue value(cx, val);

            if (!JS_Stringify(cx, &value, nullptr, JS::NullHandleValue,
                              AppendJSON, &json)) {
                return false;
            }

            /* Empty : nothing JSON can describe (toJSON() gave undefined) */
            if (!json.empty()) {
                str = JS_NewUCStringCopyN(cx, json.data(), json.size());

                if (!str) {
                    return false;
                }

                if (m_HTTPRequest->getHeader("Content-Type") == nullptr) {
                    m_HTTPRequest->setHeader("Content-Type",
                                             "application/json");
                }
            }
        }
    }

    if (!str && !(str = JS::ToString(cx, val))) {
        return false;
    }

    JSAutoByteString chars(cx, str);

    if (!chars.ptr()) {
        return false;
    }

    /* Not strlen() : a string can have null characters */
    size_t len = chars.length();
    char *data = static_cast<char *>(malloc(len + 1));

    if (data == nullptr) {
        JS_ReportOutOfMemory(cx);
        return false;
    }

    memcpy(data, chars.ptr(), len);

    m_HTTPRequest->setDataReleaser(free);
    m_HTTPRequest->setData(data, len);

    return true;
}

bool JSHTTP::parseOptions(JSContext *cx, JS::HandleObject options)
{
    JS::RootedValue opt(cx);

#define GET_OPT(name)                               \
    if (!JS_GetProperty(cx, options, name, &opt)) { \
        return false;                               \
    }                                               \
    if (!opt.isNullOrUndefined())

    GET_OPT("method")
    {
        JS::RootedString method(cx, JS::ToString(cx, opt));

        if (!method) {
            return false;
        }

        JSAutoByteString cmethod(cx, method);

        if (!cmethod.ptr()) {
            return false;
        }

        if (!HTTPRequest::MethodFromName(cmethod.ptr(),
                                         &m_HTTPRequest->m_Method)) {
            JS_ReportErrorUTF8(cx,
                               "Invalid HTTP method \"%s\" (GET, POST, "
                               "HEAD, PUT, DELETE, PATCH or OPTIONS)",
                               cmethod.ptr());
            return false;
        }
    }

    GET_OPT("headers")
    {
        if (!opt.isObject()) {
            JS_ReportErrorUTF8(cx, "The headers must be an object");
            return false;
        }

        JS::RootedObject headers(cx, &opt.toObject());
        JS::Rooted<JS::IdVector> ida(cx, JS::IdVector(cx));

        if (!JS_Enumerate(cx, headers, &ida)) {
            return false;
        }

        for (size_t i = 0; i < ida.length(); i++) {
            JS::RootedId id(cx, ida[i]);
            JS::RootedValue idval(cx);

            if (!JS_IdToValue(cx, id, &idval)) {
                return false;
            }

            JS::RootedString idstr(cx, JS::ToString(cx, idval));

            if (idstr == nullptr) {
                return false;
            }

            JSAutoByteString cidstr(cx, idstr);

            if (!cidstr.ptr() || !JS_GetPropertyById(cx, headers, id, &idval)) {
                return false;
            }

            /* Not a header : { "X-Trace": debug ? "1" : undefined } */
            if (idval.isNullOrUndefined()) {
                continue;
            }

            idstr = JS::ToString(cx, idval);
            if (idstr == nullptr) {
                return false;
            }

            /* The bytes of a header are the characters of its string */
            JSAutoByteString cvalstr;

            if (!cvalstr.encodeLatin1(cx, idstr)) {
                return false;
            }

            if (strlen(cvalstr.ptr()) != cvalstr.length()
                || !m_HTTPRequest->setHeader(cidstr.ptr(), cvalstr.ptr())) {
                JS_ReportErrorUTF8(cx, "Invalid header \"%s\"", cidstr.ptr());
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

        if (!JS::ToNumber(cx, opt, &timeout)) {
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

        if (!JS::ToInt32(cx, opt, &max)) {
            return false;
        }

        m_HTTP->setMaxRedirect(max < 0 ? 0 : max);
    }

    GET_OPT("followLocation")
    {
        m_HTTP->setFollowLocation(JS::ToBoolean(opt));
    }

    GET_OPT("rejectUnauthorized")
    {
        m_HTTPRequest->setVerifyCertificate(JS::ToBoolean(opt));
    }

    GET_OPT("eval")
    {
        m_Eval = JS::ToBoolean(opt);
    }

    GET_OPT("path")
    {
        JS::RootedString path(cx, JS::ToString(cx, opt));

        if (!path) {
            return false;
        }

        JSAutoByteString cstr(cx, path);

        if (!cstr.ptr()) {
            return false;
        }

        if (!m_HTTPRequest->setPath(cstr.ptr())) {
            JS_ReportErrorUTF8(cx, "Invalid path \"%s\"", cstr.ptr());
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

    JS::RootedObject eventObject(
        m_Cx, JSEvents::CreateErrorEventObject(m_Cx, err, description.c_str()));
    JS::RootedValue eventValue(m_Cx, JS::ObjectOrNullValue(eventObject));

    this->finish("error", eventValue);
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

JSString *JSHTTP::newString(const char *data, size_t len)
{
    return JSUtils::NewStringWithEncoding(
        m_Cx, data, len, IsLatin1(m_HTTP->getCharset()) ? NULL : "utf8");
}

void JSHTTP::onProgress(size_t offset,
                        size_t len,
                        HTTP::HTTPData *h,
                        HTTP::DataType type)
{
    JS::RootedObject eventObject(m_Cx, JSEvents::CreateEventObject(m_Cx));
    JSObjectBuilder eventBuilder(m_Cx, eventObject);
    JS::RootedValue eventValue(m_Cx, eventBuilder.jsval());
    JS::RootedValue data(m_Cx);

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

            data.setString(JS_GetEmptyString(m_Cx));

            if (count) {
                JSString *str
                    = this->newString(reinterpret_cast<const char *>(
                                          &h->m_Data->data[m_ProgressSent]),
                                      count);

                if (str) {
                    data.setString(str);
                } else {
                    JS_ClearPendingException(m_Cx);
                }

                m_ProgressSent += count;
            }

            eventBuilder.set("type", "string");
            break;
        }
        default:
            data.setObjectOrNull(JSUtils::NewArrayBufferWithCopiedContents(
                m_Cx, len, &h->m_Data->data[offset]));

            eventBuilder.set("type", "binary");
            break;
    }

    eventBuilder.set("data", data);

    ClassMapperWithEvents<JSHTTP>::fireJSEvent("progress", &eventValue);
}

/* The names in lower case. A header that came several times : "a, b" */
JSObject *JSHTTP::headersToJSObject()
{
    JS::RootedObject obj(m_Cx, JS_NewPlainObject(m_Cx));

    if (!obj) {
        return nullptr;
    }

    for (const auto &field : m_HTTP->headers().fields()) {
        JS::RootedString jstr(m_Cx, JS_NewStringCopyN(m_Cx, field.value.c_str(),
                                                      field.value.size()));

        if (!jstr
            || !JS_DefineProperty(m_Cx, obj, field.name.c_str(), jstr,
                                  JSPROP_ENUMERATE)) {
            JS_ClearPendingException(m_Cx);
        }
    }

    return obj;
}

void JSHTTP::onHeader()
{
    JS::RootedObject eventObject(m_Cx, JSEvents::CreateEventObject(m_Cx));
    JSObjectBuilder eventBuilder(m_Cx, eventObject);
    JS::RootedValue eventValue(m_Cx, eventBuilder.jsval());

    JS::RootedValue headersVal(
        m_Cx, JS::ObjectOrNullValue(this->headersToJSObject()));

    m_ProgressSent = 0;

    eventBuilder.set("headers", headersVal);
    eventBuilder.set("statusCode", m_HTTP->getStatusCode());

    ClassMapperWithEvents<JSHTTP>::fireJSEvent("headers", &eventValue);
}

void JSHTTP::onRequest(HTTP::HTTPData *h, HTTP::DataType type)
{
    JS::RootedObject eventObject(m_Cx, JSEvents::CreateEventObject(m_Cx));
    JSObjectBuilder eventBuilder(m_Cx, eventObject);
    JS::RootedValue eventValue(m_Cx, eventBuilder.jsval());
    JS::RootedValue jsdata(m_Cx);

    JS::RootedValue headersVal(
        m_Cx, JS::ObjectOrNullValue(this->headersToJSObject()));

    eventBuilder.set("headers", headersVal);
    eventBuilder.set("statusCode", h->m_StatusCode);

    if (h->m_Data == NULL || h->m_Data->used == 0) {
        eventBuilder.set("data", JS::NullHandleValue);
        eventBuilder.set("type", JS::NullHandleValue);

        this->finish("response", eventValue);

        return;
    }

    const char *body = reinterpret_cast<const char *>(h->m_Data->data);
    size_t len       = h->m_Data->used;
    const char *name = "binary";

    if (!m_Eval) {
        type = HTTP::DATA_STRING;
    }

    switch (type) {
        case HTTP::DATA_STRING:
        case HTTP::DATA_JSON: {
            JS::RootedString str(m_Cx, this->newString(body, len));

            if (!str) {
                /* Too big for a string : the bytes are given instead */
                JS_ClearPendingException(m_Cx);
                break;
            }

            name = "string";
            jsdata.setString(str);

            if (type == HTTP::DATA_JSON) {
                JS::RootedValue parsed(m_Cx);

                if (JS_ParseJSON(m_Cx, str, &parsed)) {
                    name = "json";
                    jsdata.set(parsed);
                } else {
                    /* Not JSON whatever its type says : it stays a string */
                    JS_ClearPendingException(m_Cx);
                }
            }
            break;
        }
#ifdef NIDIUM_PRODUCT_FRONTEND
        case HTTP::DATA_IMAGE: {
            Image *nimg = Image::CreateFromEncoded(h->m_Data->data, len);

            /* Bytes that aren't an image stay bytes */
            if (nimg) {
                JS::RootedObject imgObj(m_Cx,
                                        JSImage::BuildImageObject(m_Cx, nimg));

                if (imgObj) {
                    name = "image";
                    jsdata.setObject(*imgObj);
                }
            }
            break;
        }
#endif
        default:
            break;
    }

    if (jsdata.isUndefined()) {
        jsdata.setObjectOrNull(
            JSUtils::NewArrayBufferWithCopiedContents(m_Cx, len, body));
    }

    eventBuilder.set("type", name);
    eventBuilder.set("data", jsdata);

    this->finish("response", eventValue);
}

JSHTTP::JSHTTP(char *url) : m_JSCallback(JS::NullValue())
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
    free(m_URL);
}

JSFunctionSpec *JSHTTP::ListMethods()
{
    static JSFunctionSpec funcs[]
        = { CLASSMAPPER_FN(JSHTTP, request, 0), CLASSMAPPER_FN(JSHTTP, stop, 0),
            JS_FS_END };

    return funcs;
}

void JSHTTP::RegisterObject(JSContext *cx)
{
    /* TODO : canvas_props */
    JSHTTP::ExposeClass(cx, "HTTP");
}


} // namespace Binding
} // namespace Nidium
