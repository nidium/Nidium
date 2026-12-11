/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSImage.h"

#include <stdio.h>
#include <vector>

#include <ape_netlib.h>

#include "Binding/JSFile.h"
#include "Binding/JSUtils.h"

#include "Graphics/Image.h"

using Nidium::Core::SharedMessages;
using Nidium::Graphics::Image;
using Nidium::IO::Stream;
using Nidium::IO::File;

namespace Nidium {
namespace Binding {

bool JSImage::JSObjectIs(JSContext *cx, JS::HandleObject obj)
{
    return JSImage::InstanceOf(obj);
}

Image *JSImage::JSObjectToImage(JS::HandleObject obj)
{
    JSImage *jsimage = GetInstance(obj);
    if (jsimage == nullptr) {
        return nullptr;
    }

    return jsimage->m_Image;
}

/*
    The bytes of a file given as an ArrayBuffer (src = buffer) : a message of
    the image to itself, so that "load" comes later as it does for a file
*/
enum {
    kImage_EncodedData = (1 << 22) | 1
};

static int delete_stream(void *arg)
{
    Stream *stream = (Stream *)arg;

    delete stream;

    return 0;
}

void JSImage::onMessage(const SharedMessages::Message &msg)
{

    switch (msg.event()) {
        case Stream::kEvents_Error: {
            JS::RootedObject eventObj(m_Cx, JSEvents::CreateEventObject(m_Cx));
            JS::RootedValue eventValue(m_Cx);
            JSObjectBuilder obj(m_Cx, eventObj);
            char err[128];

            eventValue.setObjectOrNull(eventObj);

            snprintf(err, 128, "Stream error. Code : %d\n",
                     msg.m_Args[0].toInt());
            obj.set("error", err);

            this->fireJSEvent("error", &eventValue);

            // XXX : Should we delete the stream here ?

            break;
        }
        case kImage_EncodedData: {
            std::vector<uint8_t> *bytes = static_cast<std::vector<uint8_t> *>(msg.dataPtr());

            if (--m_EncodedPending > 0) {
                /* Other bytes were given since : theirs is the image */
                delete bytes;
                break;
            }

            JS::RootedObject eventObj(m_Cx, JSEvents::CreateEventObject(m_Cx));
            JS::RootedValue eventValue(m_Cx, JS::ObjectOrNullValue(eventObj));
            Image *image = bytes->empty() ? nullptr : Image::CreateFromEncoded(bytes->data(), bytes->size());

            delete bytes;

            if (image) {
                delete m_Image;
                m_Image = image;
            }

            this->unroot();

            if (image) {
                this->fireJSEvent("load", &eventValue);
            } else {
                JSObjectBuilder obj(m_Cx, eventObj);

                obj.set("error", "Invalid data");
                this->fireJSEvent("error", &eventValue);
            }

            break;
        }
        case Stream::kEvents_ReadBuffer: {
            ape_global *ape = (ape_global *)NidiumJS::GetContextPrivate(m_Cx);
            JS::RootedObject eventObj(m_Cx, JSEvents::CreateEventObject(m_Cx));
            JS::RootedValue eventValue(m_Cx);
            JSObjectBuilder obj(m_Cx, eventObj);

            eventValue.setObjectOrNull(eventObj);

            if (this->setupWithBuffer((buffer *)msg.m_Args[0].toPtr())) {
                this->fireJSEvent("load", &eventValue);
            } else {
                obj.set("error", "Invalid data");
                this->fireJSEvent("error", &eventValue);
            }

            timer_dispatch_async(delete_stream, m_Stream);
            m_Stream = NULL;

            break;
        }
    }
}

void JSImage::onMessageLost(const SharedMessages::Message &msg)
{
    if (msg.event() == kImage_EncodedData) {
        delete static_cast<std::vector<uint8_t> *>(msg.dataPtr());
    }
}

bool JSImage::setupWithBuffer(buffer *buf)
{
    if (buf->used == 0) {
        this->unroot();

        return false;
    }

    Image *ImageObject = Image::CreateFromEncoded(buf->data, buf->used);

    if (!ImageObject) {
        this->unroot();

        return false;
    }

    m_Image = ImageObject;

    this->unroot();

    return true;
}

JSObject * JSImage::BuildImageObject(JSContext *cx, Image *image, const char name[])
{
    if (!image) {
        return nullptr;
    }

    JSImage *nimg = new JSImage();

    nimg->m_Image = image;

    JS::RootedObject ret(cx, JSImage::CreateObject(cx, nimg));

    return ret;
}

bool JSImage::JSSetter_src(JSContext *cx, JS::MutableHandleValue vp)
{
    if (m_Path) {
        delete(m_Path);
        m_Path = nullptr;
    }
    if (vp.isString()) {
        JS::RootedString vpStr(cx, JS::ToString(cx, vp));
        JSAutoByteString imgPath(cx, vpStr);

        this->root();
        m_Path = new Path(imgPath.ptr());

        Stream *stream = Stream::Create(*m_Path);

        if (stream == NULL) {
            JS_ReportErrorUTF8(cx, "Invalid path");
            delete(m_Path);
            return false;
        }

        m_Stream = stream;

        stream->setListener(this);
        stream->getContent();
    } else if (vp.isObject() && JS::IsArrayBufferObject(&vp.toObject())) {
        /* The bytes of an image file (PNG, JPEG...) : what a data: URL has */
        JS::RootedObject buffer(cx, &vp.toObject());
        std::vector<uint8_t> *bytes = new std::vector<uint8_t>();

        {
            bool shared;
            JS::AutoCheckCannotGC nogc;
            size_t length       = JS::GetArrayBufferByteLength(buffer);
            const uint8_t *data = JS::GetArrayBufferData(buffer, &shared, nogc);

            if (data != nullptr && length > 0) {
                bytes->assign(data, data + length);
            }
        }

        this->root();
        m_EncodedPending++;

        if (!this->postMessage(bytes, kImage_EncodedData, true)) {
            /* Not accepted : the bytes are still ours */
            delete bytes;

            if (--m_EncodedPending == 0) {
                this->unroot();
            }
        }

        return true;
    } else if (vp.isObject()) {
        JS::RootedObject fileObj(cx, vp.toObjectOrNull());
        JSFile *jsfile = JSFile::GetInstance(fileObj);
        File *file = jsfile ? jsfile->getFile() : nullptr;

        if (!file) {
            vp.setNull();
            return true;
        }

        jsfile->root();

        Stream *stream = Stream::Create(file->getFullPath());
        if (stream == NULL) {
            return true;
        }
        m_Stream = stream;
        stream->setListener(this);
        stream->getContent();

    } else {
        vp.setNull();
        return true;
    }
    return true;
}

bool JSImage::JSGetter_width(JSContext *cx, JS::MutableHandleValue vp)
{
    uint32_t dim = 0;
    if (m_Image) {
        dim = m_Image->getWidth();
    }
    JS::RootedValue dimVal(m_Cx, JS::Int32Value(dim));
    vp.set(dimVal);

    return true;
}

bool JSImage::JSGetter_height(JSContext *cx, JS::MutableHandleValue vp)
{
    uint32_t dim = 0;

    if (m_Image) {
        dim = m_Image->getHeight();
    }
    JS::RootedValue dimVal(m_Cx, JS::Int32Value(dim));
    vp.set(dimVal);

    return true;
}

bool JSImage::JSGetter_src(JSContext *cx, JS::MutableHandleValue vp)
{

    if (!m_Image) {
        JS::RootedString jStr(cx, JS_GetEmptyString(cx));
        vp.setString(jStr);
    } else if (m_Path) {
        JS::RootedString jStr(cx, JSUtils::NewString(cx, m_Path->path()));
        vp.setString(jStr);
    } else {
        vp.setUndefined();
    }

    return true;
}

JSImage::JSImage()
    : m_Image(NULL), m_Stream(NULL), m_Path(NULL)
{
}

JSImage::~JSImage()
{
    /* The bytes of the messages that weren't delivered are deleted (onMessageLost()) */
    this->cleanupMessages();

    if (m_Path) {
        delete(m_Path);
    }
    if (m_Image != NULL) {
        delete m_Image;
    }
    if (m_Stream) {
        m_Stream->setListener(NULL);
        delete m_Stream;
    }
}


JSPropertySpec *JSImage::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_GS(JSImage, src),
        CLASSMAPPER_PROP_G(JSImage, width),
        CLASSMAPPER_PROP_G(JSImage, height),
        JS_PS_END
    };

    return props;
}


JSImage *JSImage::Constructor(JSContext *cx, JS::CallArgs &args,
        JS::HandleObject obj)
{
    return new JSImage();
}

void JSImage::RegisterObject(JSContext *cx)
{
    JSImage::ExposeClass(cx, "Image");
}

} // namespace Binding
} // namespace Nidium
