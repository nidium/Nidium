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
using Nidium::Core::Task;
using Nidium::Graphics::Image;
using Nidium::IO::File;
using Nidium::IO::Stream;

namespace Nidium {
namespace Binding {

bool JSImage::JSObjectIs(v8::Isolate *cx, v8::Local<v8::Object> obj)
{
    return JSImage::InstanceOf(obj);
}

Image *JSImage::JSObjectToImage(v8::Local<v8::Object> obj)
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
    kImage_EncodedData = (1 << 22) | 1,
    /* A picture decoded on a worker (decodeThenLoad()) : its Image, and the load it's for */
    kImage_Decoded = (1 << 22) | 2
};

/* On a worker : the picture is decoded before "load", not when it's first drawn */
static void DecodeTask(Task *task)
{
    JSImage *self = static_cast<JSImage *>(task->getObject());
    Image *image  = static_cast<Image *>(task->m_Args[0].toPtr());
    auto *msg     = new SharedMessages::Message(kImage_Decoded);

    image->decodeAhead();

    msg->m_Args[0].set(image);
    msg->m_Args[1].set(task->m_Args[1].toInt64());

    if (!self->postMessage(msg)) {
        delete image;
    }
}

static void DisposeDecodeTask(Task *task)
{
    delete static_cast<Image *>(task->m_Args[0].toPtr());
}

static int delete_stream(void *arg)
{
    Stream *stream = (Stream *)arg;

    delete stream;

    return 0;
}

/*
    Forget what an earlier |src| was loading : its stream (whose events that
    wait are dropped too), and the bytes given to it. A load that ended late
    gave its picture to the |src| after it until 2026-12-20.
*/
void JSImage::cancelLoad()
{
    if (m_Stream) {
        ape_global *ape = (ape_global *)NidiumJS::GetContextPrivate(m_Cx);

        m_Stream->setListener(nullptr);
        timer_dispatch_async(delete_stream, m_Stream);
        m_Stream = nullptr;
    }

    /* What a stream sent, and the bytes not decoded yet (onMessageLost() frees them) */
    this->delMessages();
    m_EncodedPending = 0;
    /* A picture being decoded is dropped when it comes */
    m_LoadGeneration++;
}

void JSImage::decodeThenLoad(Image *image)
{
    Task *task = new Task();

    task->m_Args[0].set(image);
    task->m_Args[1].set(static_cast<int64_t>(m_LoadGeneration));
    task->setFunction(DecodeTask);
    task->setDisposer(DisposeDecodeTask);

    this->addTask(task);
}

/*
    The stream whose last event came : it goes, before the event is fired,
    whose listener can give another |src| (until 2026-12-20 the stream of
    that |src| was the one deleted after the event, and it never loaded)
*/
void JSImage::endStream()
{
    if (m_Stream) {
        ape_global *ape = (ape_global *)NidiumJS::GetContextPrivate(m_Cx);

        m_Stream->setListener(nullptr);
        /* Later : what it read is used until the event was fired */
        timer_dispatch_async(delete_stream, m_Stream);
        m_Stream = nullptr;
    }
}

void JSImage::onMessage(const SharedMessages::Message &msg)
{

    switch (msg.event()) {
        case Stream::kEvents_Error: {
            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);
            v8::Local<v8::Value> eventValue;
            JSObjectBuilder obj(m_Cx, eventObj);
            char err[128];

            eventValue = JSUtils::ObjectOrNullValue(m_Cx, eventObj);

            snprintf(err, 128, "Stream error. Code : %d\n",
                     msg.m_Args[0].toInt());
            obj.set("error", err);

            /* Nothing more comes : the Image was kept alive for nothing until 2026-12-20 */
            this->endStream();
            this->unroot();
            this->fireJSEvent("error", eventValue);

            break;
        }
        case kImage_EncodedData: {
            std::vector<uint8_t> *bytes = static_cast<std::vector<uint8_t> *>(msg.dataPtr());

            if (--m_EncodedPending > 0) {
                /* Other bytes were given since : theirs is the image */
                delete bytes;
                break;
            }

            Image *image = bytes->empty() ? nullptr : Image::CreateFromEncoded(bytes->data(), bytes->size());

            delete bytes;

            if (image) {
                /* Rooted until it's decoded */
                this->decodeThenLoad(image);
                break;
            }

            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);
            v8::Local<v8::Value> eventValue
                = JSUtils::ObjectOrNullValue(m_Cx, eventObj);
            JSObjectBuilder obj(m_Cx, eventObj);

            this->unroot();
            obj.set("error", "Invalid data");
            this->fireJSEvent("error", eventValue);

            break;
        }
        case kImage_Decoded: {
            Image *image = static_cast<Image *>(msg.m_Args[0].toPtr());

            if (static_cast<uint32_t>(msg.m_Args[1].toInt64())
                != m_LoadGeneration) {
                /* For a |src| before : the one of now comes later */
                delete image;
                break;
            }

            /* The picture of an earlier load (it leaked until 2026-12-20) */
            delete m_Image;
            m_Image = image;
            this->countPixels();
            this->unroot();

            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);

            this->fireJSEvent("load",
                              JSUtils::ObjectOrNullValue(m_Cx, eventObj));

            break;
        }
        case Stream::kEvents_ReadBuffer: {
            ape_global *ape = (ape_global *)NidiumJS::GetContextPrivate(m_Cx);
            v8::Local<v8::Object> eventObj = JSEvents::CreateEventObject(m_Cx);
            v8::Local<v8::Value> eventValue;
            JSObjectBuilder obj(m_Cx, eventObj);

            eventValue = JSUtils::ObjectOrNullValue(m_Cx, eventObj);

            /* The buffer is the stream's, which is deleted later */
            this->endStream();

            if (this->setupWithBuffer((buffer *)msg.m_Args[0].toPtr())) {
                /* "load" comes once it's decoded */
            } else {
                obj.set("error", "Invalid data");
                this->fireJSEvent("error", eventValue);
            }

            break;
        }
    }
}

void JSImage::onMessageLost(const SharedMessages::Message &msg)
{
    if (msg.event() == kImage_EncodedData) {
        delete static_cast<std::vector<uint8_t> *>(msg.dataPtr());
    } else if (msg.event() == kImage_Decoded) {
        delete static_cast<Image *>(msg.m_Args[0].toPtr());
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

    /* Rooted until it's decoded */
    this->decodeThenLoad(ImageObject);

    return true;
}

v8::Local<v8::Object> JSImage::BuildImageObject(v8::Isolate *cx, Image *image, const char name[])
{
    if (!image) {
        return {};
    }

    JSImage *nimg = new JSImage();

    nimg->m_Image = image;
    nimg->countPixels();

    v8::Local<v8::Object> ret = JSImage::CreateObject(cx, nimg);

    return ret;
}

bool JSImage::JSSetter_src(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (m_Path) {
        delete(m_Path);
        m_Path = nullptr;
    }
    if (vp->IsString()) {
        v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
        JSAutoByteString imgPath(cx, vpStr);

        this->cancelLoad();
        m_Path = new Path(imgPath.ptr());

        Stream *stream = Stream::Create(*m_Path);

        if (stream == NULL) {
            JSUtils::ReportError(cx, "Invalid path");
            /* The next |src| deleted it again until 2026-12-20 (a double free) */
            delete m_Path;
            m_Path = nullptr;
            this->unroot();
            return false;
        }

        /* Alive until the picture comes, or the error */
        this->root();
        m_Stream = stream;

        stream->setListener(this);
        stream->getContent();
    } else if (vp->IsObject() && vp.As<v8::Object>()->IsArrayBuffer()) {
        /* The bytes of an image file (PNG, JPEG...) : what a data: URL has */
        v8::Local<v8::Object> buffer = vp.As<v8::Object>();
        std::vector<uint8_t> *bytes = new std::vector<uint8_t>();

        {
            size_t length       = buffer.As<v8::ArrayBuffer>()->ByteLength();
            const uint8_t *data = JSUtils::BufferData(buffer);

            if (data != nullptr && length > 0) {
                bytes->assign(data, data + length);
            }
        }

        this->cancelLoad();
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
    } else if (vp->IsObject()) {
        v8::Local<v8::Object> fileObj = JSUtils::ToObjectOrNull(vp);
        JSFile *jsfile = JSFile::GetInstance(fileObj);
        File *file = jsfile ? jsfile->getFile() : nullptr;

        if (!file) {

            return true;
        }

        /*
            The stream reads the file by its path : the File isn't needed (it
            was rooted for ever until 2026-12-20), the Image is, until the
            picture comes
        */
        this->cancelLoad();

        Stream *stream = Stream::Create(file->getFullPath());
        if (stream == NULL) {
            this->unroot();
            return true;
        }
        this->root();
        m_Stream = stream;
        stream->setListener(this);
        stream->getContent();

    } else {

        return true;
    }
    return true;
}

bool JSImage::JSGetter_width(v8::Isolate *cx, JSRval vp)
{
    uint32_t dim = 0;
    if (m_Image) {
        dim = m_Image->getWidth();
    }
    v8::Local<v8::Value> dimVal = v8::Integer::New(cx, dim);
    vp.set(dimVal);

    return true;
}

bool JSImage::JSGetter_height(v8::Isolate *cx, JSRval vp)
{
    uint32_t dim = 0;

    if (m_Image) {
        dim = m_Image->getHeight();
    }
    v8::Local<v8::Value> dimVal = v8::Integer::New(cx, dim);
    vp.set(dimVal);

    return true;
}

bool JSImage::JSGetter_src(v8::Isolate *cx, JSRval vp)
{

    if (!m_Image) {
        v8::Local<v8::String> jStr = v8::String::Empty(cx);
        vp.setString(jStr);
    } else if (m_Path) {
        v8::Local<v8::String> jStr = JSUtils::NewString(cx, m_Path->path());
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

/*
    What its decoded pixels take (four bytes each), told to V8 : it collects the images no JS refers
    to sooner when they weigh (a JSImage is a small JS object)
*/
void JSImage::countPixels()
{
    v8::Isolate *cx = v8::Isolate::TryGetCurrent();
    size_t bytes    = m_Image ? static_cast<size_t>(m_Image->getWidth())
                                 * static_cast<size_t>(m_Image->getHeight()) * 4
                              : 0;

    if (!cx || bytes == m_PixelBytes) {
        return;
    }

    m_PixelMemory.Update(cx, static_cast<int64_t>(bytes)
                                 - static_cast<int64_t>(m_PixelBytes));
    m_PixelBytes = bytes;
}

JSImage::~JSImage()
{
    /* A decode on a worker ends first : its message is lost (onMessageLost()) */
    this->cancelTasks();

    if (m_PixelBytes) {
        if (v8::Isolate *cx = v8::Isolate::TryGetCurrent()) {
            m_PixelMemory.Decrease(cx, m_PixelBytes);
        }
    }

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


JSImage *JSImage::Constructor(v8::Isolate *cx, JSCallArgs &args,
        v8::Local<v8::Object> obj)
{
    return new JSImage();
}

void JSImage::RegisterObject(v8::Isolate *cx)
{
    JSImage::ExposeClass(cx, "Image");
}

} // namespace Binding
} // namespace Nidium
