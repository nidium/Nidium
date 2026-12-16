/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSStream.h"
#include "Binding/NidiumJS.h"

#include <string.h>
#include <string>

using Nidium::IO::Stream;

namespace Nidium {
namespace Binding {


// {{{ JSStream
JSStream::JSStream(ape_global *net,
                   const char *url)
{
    std::string str = url;
    // str += NidiumJS::getNidiumClass(cx)->getPath();

    m_Stream = Stream::Create(Core::Path(str.c_str()));

    if (!m_Stream) {
        return;
    }

    m_Stream->setListener(this);
}

JSStream::~JSStream()
{
    delete m_Stream;
}


void JSStream::onMessage(const Core::SharedMessages::Message &msg)
{
    v8::Local<v8::Value> onavailable_callback;
    v8::Local<v8::Value> onerror_callback;
    v8::Local<v8::Value> rval;
    v8::Local<v8::Object> obj = m_Instance;

    switch (msg.event()) {
        case Stream::kEvents_AvailableData:
            if (JSUtils::GetProperty(m_Cx, obj, "onavailabledata",
                               &onavailable_callback)
                && onavailable_callback->IsFunction()) {

                JSUtils::CallFunctionValue(m_Cx, obj, onavailable_callback,
                                     JSCallValues(), &rval);
            }
            break;
        case Stream::kEvents_Error: {
            Stream::Errors err
                = static_cast<Stream::Errors>(msg.m_Args[0].toInt());
            int code = msg.m_Args[1].toInt();
            switch (err) {
                case Stream::kErrors_Open:
                    break;
                case Stream::kErrors_Read:
                    break;
                case Stream::kErrors_Seek:

                    break;
                default:
                    break;
            }
            if (JSUtils::GetProperty(m_Cx, obj, "onerror", &onerror_callback)
                && onerror_callback->IsFunction()) {
                v8::Local<v8::Value> args[1];

                args[0] = v8::Integer::New(m_Cx, code);
                JSUtils::CallFunctionValue(m_Cx, obj, onerror_callback, args, &rval);
            }
        } break;
        default:
            break;
    }
}
// }}}

// {{{ Implementation
bool JSStream::JSGetter_filesize(v8::Isolate *cx, JSRval vp)
{
    vp.setInt32(this->getStream()->getFileSize());

    return true;
}

bool JSStream::JS_stop(v8::Isolate *cx, JSCallArgs &args)
{
    this->getStream()->stop();

    return true;
}

bool JSStream::JS_seek(v8::Isolate *cx, JSCallArgs &args)
{
    uint32_t pos;
    if (!ConvertArgs(cx, args, 1, &pos)) {
        return false;
    }

    this->getStream()->seek(pos);

    return true;
}

bool JSStream::JS_start(v8::Isolate *cx, JSCallArgs &args)
{
    size_t packetlen = 4096;

    if (args.length() > 0 && args[0]->IsInt32()) {
        packetlen = args[0].As<v8::Int32>()->Value();
        if (packetlen < 1) {
            JSUtils::ReportError(cx,
                           "Invalid packet size (must be greater than zero)");
            return false;
        }
    }

    this->getStream()->start(packetlen);
    this->root();

    return true;
}

bool JSStream::JS_getNextPacket(v8::Isolate *cx, JSCallArgs &args)
{
    size_t len;
    int err;
    const unsigned char *ret;

    ret = this->getStream()->getNextPacket(&len, &err);

    if (ret == NULL) {
        switch (err) {
            case Stream::Stream::kDataStatus_End:
                JSUtils::ReportError(cx, "Stream has ended");
                return false;
            case Stream::Stream::kDataStatus_Error:
                JSUtils::ReportError(cx, "Stream error (unknown)");
                return false;
            case Stream::Stream::kDataStatus_Again:
                args.rval().setNull();
                return true;
        }
    }

    if (len == 0 || ret == NULL) {
        args.rval().setNull();
        return true;
    }

    v8::Local<v8::Object> arrayBuffer = JSUtils::NewArrayBufferWithCopiedContents(cx, len, ret);

    args.rval().setObject(arrayBuffer);

    return true;
}

JSStream * JSStream::Constructor(v8::Isolate *cx,  JSCallArgs &args,
    v8::Local<v8::Object> obj)
{
    v8::Local<v8::String> url;
    if (!ConvertArgs(cx, args, 1, &url)) {
        return nullptr;
    }

    JSAutoByteString curl(cx, url);

    JSStream *jstream = new JSStream(
        static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx)), curl.ptr());

    if (jstream->getStream() == NULL) {
        JSUtils::ReportError(cx, "Failed to create stream");
        return nullptr;
    }

    return jstream;
}
JSPropertySpec *JSStream::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_G(JSStream, filesize),

        JS_PS_END
    };

    return props;
}
JSFunctionSpec *JSStream::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSStream, seek, 1),
        CLASSMAPPER_FN(JSStream, start, 0),
        CLASSMAPPER_FN(JSStream, stop, 0),
        CLASSMAPPER_FN(JSStream, getNextPacket, 0),
        JS_FS_END
    };

    return funcs;
}
void JSStream::RegisterObject(v8::Isolate *cx)
{
    JSStream::ExposeClass<1>(cx, "Stream");
}

// }}}

} // namespace Binding
} // namespace Nidium
