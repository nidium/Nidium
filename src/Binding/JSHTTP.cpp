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

#include "Binding/JSUtils.h"

using Nidium::Net::HTTP;
using Nidium::Net::HTTPRequest;
#ifdef NIDIUM_PRODUCT_FRONTEND
#include "Graphics/Image.h"
#include "Binding/JSImage.h"
using Nidium::Graphics::Image;
using Nidium::Binding::JSImage;
#endif

namespace Nidium {
namespace Binding {

#define SET_PROP(where, name, val)                                    \
    JSUtils::DefineProperty(cx, where, (const char *)name, val, \
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE)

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

JSHTTP *JSHTTP::Constructor(v8::Isolate *cx, JSCallArgs &args,
        v8::Local<v8::Object> obj)
{
    v8::Local<v8::String> url;
    HTTP *nhttp;
    JSHTTP *jshttp;

    if (!ConvertArgs(cx, args, 1, &url)) {
        return nullptr;
    }

    JSAutoByteString curl(cx, url);

    nhttp  = new HTTP((ape_global *)NidiumJS::GetContextPrivate(cx));
    jshttp = new JSHTTP(curl.ptr());

    nhttp->setPrivate(jshttp);
    jshttp->m_HTTP  = nhttp;

    HTTPRequest *req      = new HTTPRequest(jshttp->m_URL);
    jshttp->m_HTTPRequest = req;

    if (!req->isValid()) {
        JSUtils::ReportError(cx, "Invalid URL");

        jshttp->m_HTTPRequest = nullptr;
        delete req;

        return nullptr;
    }

    // Shorthand arguments
    if (args.length() > 1) {
        v8::Local<v8::Object> options;
        v8::Local<v8::Value> callback;

        getOptionsAndCallback(cx, &args, 1, &options, &callback);

        /*
            We need to associate the object early because
            jshttp->request and parseOptions require m_instance and root()
        */
        AssociateObject(cx, jshttp, obj);

        jshttp->parseOptions(cx, options);

        if (!callback->IsNull()) {

            // Have a callback, directly execute the request
            if (!jshttp->request(cx, options, callback)) {
                return nullptr;
            }
        }
    }

    return jshttp;

}

bool JSHTTP::JS_request(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Object> options;
    v8::Local<v8::Value> callback;

    callback = v8::Null(cx);

    if (args.length() > 0 && args[0]->IsObject()) {
        options = JSUtils::ToObjectOrNull(args[0]);
    }

    if (!this->request(cx, options)) {
        return false;
    }

    args.rval().setObjectOrNull(m_Instance);

    return true;
}

bool JSHTTP::JS_stop(v8::Isolate *cx, JSCallArgs &args)
{
    m_HTTP->stopRequest();

    args.rval().setObjectOrNull(m_Instance);

    return true;
}

void JSHTTP::fireJSEvent(const char *name, v8::Local<v8::Value> ev)
{
    ClassMapperWithEvents<JSHTTP>::fireJSEvent(name, ev);

    v8::HandleScope scope(m_Cx);
    v8::Local<v8::Value> requestCallback = m_JSCallback.get(m_Cx);

    if (requestCallback.IsEmpty() || !requestCallback->IsFunction()
        || !m_Instance) {
        return;
    }

    v8::Local<v8::Object> thisobj = m_Instance;
    v8::Local<v8::Value> args[1];
    v8::Local<v8::Value> rval;

    args[0] = ev;

    /* What the callback throws is reported, it's nobody's to catch */
    JSAutoReport report(m_Cx);

    JSUtils::CallFunctionValue(m_Cx, thisobj, requestCallback, args, &rval);
}

bool JSHTTP::request(v8::Isolate *cx,
                     v8::Local<v8::Object> options,
                     v8::Local<v8::Value> callback)
{
    HTTPRequest *req = m_HTTPRequest;

    if (!m_HTTP->canDoRequest()) {
        JSUtils::ReportError(cx, "A request is already pending.");
        return false;
    }

    if (m_HTTP->getRequest() != nullptr) {
        req->recycle();
    }

    if (!options.IsEmpty()) {
        this->parseOptions(cx, options);
    }

    if (!callback.IsEmpty() && !callback->IsNull()) {
        m_JSCallback = callback;
        JSUtils::SetSlot(m_Instance, 0, callback);
    }

    this->root();

    if (!m_HTTP->request(req, this)) {
        JSUtils::ReportError(cx, "Failed to exec request");
        return false;
    }

    return true;
}

void JSHTTP::parseOptions(v8::Isolate *cx, v8::Local<v8::Object> options)
{
    NIDIUM_JS_INIT_OPT();

    NIDIUM_JS_GET_OPT_TYPE(options, "method", String)
    {
        v8::Local<v8::String> method = __curopt.As<v8::String>();
        JSAutoByteString cmethod(cx, method);
        if (strcasecmp("POST", cmethod.ptr()) == 0) {
            m_HTTPRequest->m_Method = HTTPRequest::kHTTPMethod_Post;
        } else if (strcasecmp("HEAD", cmethod.ptr()) == 0) {
            m_HTTPRequest->m_Method = HTTPRequest::kHTTPMethod_Head;
        } else if (strcasecmp("PUT", cmethod.ptr()) == 0) {
            m_HTTPRequest->m_Method = HTTPRequest::kHTTPMethod_Put;
        } else if (strcasecmp("DELETE", cmethod.ptr()) == 0) {
            m_HTTPRequest->m_Method = HTTPRequest::kHTTPMethod_Delete;
        } else {
            m_HTTPRequest->m_Method = HTTPRequest::kHTTPMethod_Get;
        }
    }

    NIDIUM_JS_GET_OPT_TYPE(options, "headers", Object)
    {
        if (__curopt->IsObject()) {
            v8::Local<v8::Object> headers = JSUtils::ToObjectOrNull(__curopt);
            v8::Local<v8::Context> context = cx->GetCurrentContext();
            v8::Local<v8::Array> ida;

            if (!JSUtils::OwnKeys(cx, headers, &ida)) {
                return;
            }

            for (uint32_t i = 0; i < ida->Length(); i++) {
                v8::Local<v8::Value> idval;

                if (!ida->Get(context, i).ToLocal(&idval)) {
                    return;
                }

                v8::Local<v8::String> idstr = JSUtils::ToString(cx, idval);

                if (idstr.IsEmpty()) {
                    return;
                }

                JSAutoByteString cidstr(cx, idstr);

                if (!JSUtils::GetProperty(cx, headers, idval, &idval)) {
                    return;
                }

                idstr = JSUtils::ToString(cx, idval);
                if (idstr.IsEmpty()) {
                    return;
                }
                JSAutoByteString cvalstr;
                cvalstr.encodeLatin1(cx, idstr);

                m_HTTPRequest->setHeader(cidstr.ptr(), cvalstr.ptr());
            }
        }
    }

    NIDIUM_JS_GET_OPT(options, "data")
    {
        v8::Local<v8::Object> obj = JSUtils::ToObjectOrNull(__curopt);
        char *data;
        size_t dataLen;

        if (__curopt->IsObject() && obj->IsArrayBuffer()) {
            /*
                TODO: Add a zeroCopy option that use
                JS_StealArrayBufferContents instead
            */

            char *dataArray    = reinterpret_cast<char *>(JSUtils::BufferData(obj));
            dataLen = obj.As<v8::ArrayBuffer>()->ByteLength();

            data = (char *)malloc(dataLen);
            memcpy(data, dataArray, dataLen);


            m_HTTPRequest->setDataReleaser(free);
        } else {
            v8::Local<v8::String> str = JSUtils::ToString(cx, __curopt);

            if (str.IsEmpty()) {
                return;
            }

            JSAutoByteString chars(cx, str);

            if (!chars.ptr()) {
                return;
            }

            dataLen = chars.length();
            data    = static_cast<char *>(malloc(dataLen + 1));
            memcpy(data, chars.ptr(), dataLen + 1);

            m_HTTPRequest->setDataReleaser(free);
        }

        m_HTTPRequest->setData(data, dataLen);

        /* A body makes a GET a POST. PUT and DELETE keep their method, and send it */
        if (m_HTTPRequest->m_Method != HTTPRequest::kHTTPMethod_Put
            && m_HTTPRequest->m_Method != HTTPRequest::kHTTPMethod_Delete) {
            m_HTTPRequest->m_Method = HTTPRequest::kHTTPMethod_Post;
        }

        char num[64];
        snprintf(num, 64, "%zu", m_HTTPRequest->getDataLength());
        m_HTTPRequest->setHeader("Content-Length", num);
    }

    NIDIUM_JS_GET_OPT_TYPE(options, "timeout", Number)
    {
        m_HTTP->m_TimeoutTimer = __curopt.As<v8::Int32>()->Value();
    }

    NIDIUM_JS_GET_OPT_TYPE(options, "maxRedirects", Number)
    {
        uint32_t max = __curopt.As<v8::Int32>()->Value();

        m_HTTP->setMaxRedirect(max);
    }

    NIDIUM_JS_GET_OPT_TYPE(options, "followLocation", Boolean)
    {
        m_HTTP->setFollowLocation(__curopt->IsTrue());
    }

    NIDIUM_JS_GET_OPT_TYPE(options, "rejectUnauthorized", Boolean)
    {
        m_HTTPRequest->setVerifyCertificate(__curopt->IsTrue());
    }

    NIDIUM_JS_GET_OPT_TYPE(options, "eval", Boolean)
    {
        m_Eval = __curopt->IsTrue();
    }

    NIDIUM_JS_GET_OPT_TYPE(options, "path", String)
    {
        JSAutoByteString cstr(cx, __curopt.As<v8::String>());
        m_HTTPRequest->setPath(cstr.ptr());
    }
}

void JSHTTP::onError(HTTP::HTTPError err)
{
    std::string description = HTTP::HTTPErrorDescription[err];

    if (err == HTTP::ERROR_CERTIFICATE) {
        description += " (" + m_HTTP->getCertificateError() + ")";
    }

    this->onError(err, description.c_str());
}

void JSHTTP::onError(const char *error)
{
    this->onError(HTTP::_ERROR_END_ + 1, error);
}

void JSHTTP::onError(int code, const char *error)
{
    v8::Local<v8::Object> eventObject = JSEvents::CreateErrorEventObject(m_Cx, code, error);
    v8::Local<v8::Value> eventValue = eventObject;

    ClassMapperWithEvents<JSHTTP>::fireJSEvent("error", eventValue);

    JSUtils::SetSlot(m_Instance, 0, v8::Null(m_Cx));
    JSUtils::SetSlot(m_Instance, 1, v8::Null(m_Cx));
    this->unroot();
}

void JSHTTP::onProgress(size_t offset,
                        size_t len,
                        HTTP::HTTPData *h,
                        HTTP::DataType type)
{
    v8::Local<v8::Object> eventObject = JSEvents::CreateEventObject(m_Cx);
    JSObjectBuilder eventBuilder(m_Cx, eventObject);
    v8::Local<v8::Value> eventValue = eventBuilder.jsval();

    eventBuilder.set("total", (double)h->m_ContentLength);
    eventBuilder.set("read", (double)(offset + len));

    switch (type) {
        case HTTP::DATA_JSON:
        case HTTP::DATA_STRING:
            eventBuilder.set("type", "string");
            eventBuilder.set("data", (const char *)&h->m_Data->data[offset]);
            break;
        default: {
            v8::Local<v8::Value> arrVal;

            arrVal = JSUtils::ObjectOrNullValue(m_Cx, JSUtils::NewArrayBufferWithCopiedContents(m_Cx,
                    len, &h->m_Data->data[offset]));

            eventBuilder.set("type", "binary");
            eventBuilder.set("data", arrVal);

            break;
        }
    }

    ClassMapperWithEvents<JSHTTP>::fireJSEvent("progress", eventValue);
}

void JSHTTP::headersToJSObject(v8::Local<v8::Object> *obj)
{
    buffer *k, *v;
    ape_array_t *headers = m_HTTP->m_HTTP.m_Headers.list;

    if (!headers) {
        return;
    }

    *obj = JSUtils::NewObject(m_Cx);

    APE_A_FOREACH(headers, k, v)
    {
        v8::Local<v8::String> jstr = JSUtils::NewStringLatin1(m_Cx, reinterpret_cast<char *>(v->data),
                                    v->used - 1);

        NIDIUM_JSOBJ_SET_PROP_FLAGS(*obj, k->data, jstr, JSPROP_ENUMERATE);
    }
}

void JSHTTP::onHeader()
{
    v8::Local<v8::Object> eventObject = JSEvents::CreateEventObject(m_Cx);
    JSObjectBuilder eventBuilder(m_Cx, eventObject);
    v8::Local<v8::Value> eventValue = eventBuilder.jsval();

    v8::Local<v8::Value> headersVal;
    v8::Local<v8::Object> headers;

    this->headersToJSObject(&headers);

    headersVal = JSUtils::ObjectOrNullValue(m_Cx, headers);

    eventBuilder.set("headers", headersVal);
    eventBuilder.set("statusCode", m_HTTP->m_HTTP.parser.status_code);

    ClassMapperWithEvents<JSHTTP>::fireJSEvent("headers", eventValue);
}

void JSHTTP::onRequest(HTTP::HTTPData *h, HTTP::DataType type)
{

    v8::Local<v8::Object> eventObject = JSEvents::CreateEventObject(m_Cx);
    JSObjectBuilder eventBuilder(m_Cx, eventObject);
    v8::Local<v8::Value> eventValue = eventBuilder.jsval();
    v8::Local<v8::Value> jsdata;

    v8::Local<v8::Value> headersVal;
    v8::Local<v8::Object> headers;

    this->headersToJSObject(&headers);

    headersVal = JSUtils::ObjectOrNullValue(m_Cx, headers);

    eventBuilder.set("headers", headersVal);
    eventBuilder.set("statusCode", h->parser.status_code);

    if (h->m_Data == NULL) {
        v8::Local<v8::Value> args[1];

        eventBuilder.set("data", v8::Null(m_Cx));
        eventBuilder.set("type", v8::Null(m_Cx));

        this->fireJSEvent("response", eventValue);

        JSUtils::SetSlot(m_Instance, 0, v8::Null(m_Cx));
        JSUtils::SetSlot(m_Instance, 1, v8::Null(m_Cx));

        this->unroot();
        return;
    }

    if (!m_Eval) {
        type = HTTP::DATA_STRING;
    }

    switch (type) {
        case HTTP::DATA_STRING:
            eventBuilder.set("type", "string");

            JSUtils::StrToJsval(m_Cx,
                                reinterpret_cast<const char *>(h->m_Data->data),
                                h->m_Data->used, &jsdata, "utf8");
            break;
        case HTTP::DATA_JSON: {

            eventBuilder.set("type", "json");
            /*
                XXX: This isnt UTF8 aware
            */
            v8::Local<v8::String> str = JSUtils::NewStringLatin1(
                          m_Cx, reinterpret_cast<const char *>(h->m_Data->data),
                          h->m_Data->used);

            if (str.IsEmpty()) {
                this->onError("Can't encode JSON string\n");
                return;
            }

            if (!JSUtils::ParseJSON(m_Cx, str, &jsdata)) {
                char *err;
                asprintf(&err, "Can't parse JSON of size %ld :\n = %.*s\n = \n",
                         static_cast<unsigned long>(h->m_Data->used),
                         static_cast<int>(h->m_Data->used), h->m_Data->data);

                this->onError(err);

                free(err);

                return;
            }

            break;
        }
#ifdef NIDIUM_PRODUCT_FRONTEND
        case HTTP::DATA_IMAGE:
        {
            Image *nimg;
            eventBuilder.set("type", "image");

            nimg = Image::CreateFromEncoded(h->m_Data->data, h->m_Data->used);
            v8::Local<v8::Object> imgObj = JSImage::BuildImageObject(m_Cx, nimg);
            jsdata = JSUtils::ObjectOrNullValue(m_Cx, imgObj);

            break;
        }
#endif
        default: {
            v8::Local<v8::Object> arr = JSUtils::NewArrayBufferWithCopiedContents(m_Cx,
                    h->m_Data->used, h->m_Data->data);

            eventBuilder.set("type", "binary");
            jsdata = JSUtils::ObjectOrNullValue(m_Cx, arr);

            break;
        }
    }

    eventBuilder.set("data", jsdata);

    this->fireJSEvent("response", eventValue);

    this->unroot();

    JSUtils::SetSlot(m_Instance, 0, v8::Null(m_Cx));
    JSUtils::SetSlot(m_Instance, 1, v8::Null(m_Cx));
}

JSHTTP::JSHTTP(char *url)

{
    m_URL = strdup(url);
}

JSHTTP::~JSHTTP()
{
    if (m_HTTP) {
        delete m_HTTP;
    }
    free(m_URL);
}

JSFunctionSpec *JSHTTP::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSHTTP, request, 0),
        CLASSMAPPER_FN(JSHTTP, stop, 0),
        JS_FS_END
    };

    return funcs;
}

void JSHTTP::RegisterObject(v8::Isolate *cx)
{
    /* TODO : canvas_props */
    JSHTTP::ExposeClass(cx, "HTTP",
        NIDIUM_JSCLASS_HAS_SLOTS(2));

}


} // namespace Binding
} // namespace Nidium
