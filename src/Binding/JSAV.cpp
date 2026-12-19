/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSAV.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <math.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/stat.h>

#include "Frontend/Context.h"
#include "Binding/JSConsole.h"
#include "Binding/JSUtils.h"
#include "Binding/JSAudioContext.h"
#include "Binding/JSEvents.h"

using namespace Nidium::AV;

extern "C" {
#include <libavformat/avformat.h>
}

namespace Nidium {
namespace Binding {


// TODO : Need to handle nodes GC, similar to
//        https://dvcs.w3.org/hg/audio/raw-file/tip/webaudio/specification.html#lifetime-AudioNode
// TODO : When stop/pause/kill fade out sound

// {{{ JSAVSourceEventInterface
void JSAVSourceEventInterface::listenSourceEvents(
    AV::AVSourceEventInterface *eventInterface)
{
    /*
        The source only has a handle : its threads can send an event while
        this object is finalized, or after.
    */
    eventInterface->setEventTarget(this->messagesHandle());
}

/* The events of a source own their AVSourceEvent, the other messages don't */
static bool IsSourceEvent(const SharedMessages::Message &msg)
{
    return msg.event() >= SOURCE_EVENT_PLAY && msg.event() <= SOURCE_EVENT_SEEK;
}

void JSAVSourceEventInterface::onMessageLost(const SharedMessages::Message &msg)
{
    if (IsSourceEvent(msg)) {
        delete static_cast<struct AVSourceEvent *>(msg.dataPtr());
    }
}

void JSAVSourceEventInterface::onMessage(const SharedMessages::Message &msg)
{
    if (this->isReleased()) {
        this->onMessageLost(msg);
        return;
    }

    const char *evName;
    v8::Isolate *cx = this->getJSContext();

    this->onSourceMessage(msg);

    switch (msg.event()) {
        case SOURCE_EVENT_PAUSE:
            evName = "pause";
            break;
        case SOURCE_EVENT_PLAY:
            evName = "play";
            break;
        case SOURCE_EVENT_STOP:
            evName = "stop";
            break;
        case SOURCE_EVENT_EOF:
            evName = "end";
            break;
        case SOURCE_EVENT_ERROR:
            evName = "error";
            break;
        case SOURCE_EVENT_BUFFERING:
            evName = "buffering";
            break;
        case SOURCE_EVENT_READY:
            evName = "ready";
            break;
        case SOURCE_EVENT_SEEK:
            evName = "seek";
            break;
        default:
            return;
    }

    v8::Local<v8::Value> ev;
    AVSourceEvent *cmsg = static_cast<struct AVSourceEvent *>(msg.dataPtr());

    if (cmsg->m_Ev == SOURCE_EVENT_ERROR) {
        int errorCode        = cmsg->m_Args[0].toInt();
        const char *errorStr = AV::AVErrorsStr[errorCode];
        v8::Local<v8::Object> evObj = JSEvents::CreateErrorEventObject(cx, errorCode, errorStr);
        ev = evObj;
    } else if (cmsg->m_Ev == SOURCE_EVENT_BUFFERING) {
        v8::Local<v8::Object> evObj = JSEvents::CreateEventObject(cx);
        JSObjectBuilder evBuilder(cx, evObj);

        evBuilder.set("filesize", cmsg->m_Args[0].toInt());
        evBuilder.set("startByte", cmsg->m_Args[1].toInt());
        evBuilder.set("bufferedBytes", cmsg->m_Args[2].toInt());

        ev = evBuilder.jsval();
    } else {
        v8::Local<v8::Object> evObj = JSEvents::CreateEventObject(cx);
        ev = evObj;
    }

    delete cmsg;

    this->fireJSEvent(evName, ev);
}
// }}}

// {{{ JSAVSourceBase
void CopyMetaDataToJS(AVDictionary *dict, v8::Isolate *cx, v8::Local<v8::Object> obj)
{
    AVDictionaryEntry *tag = NULL;

    if (!dict) return;

    while ((tag = av_dict_get(dict, "", tag, AV_DICT_IGNORE_SUFFIX))) {
        v8::Local<v8::String> val = JSUtils::NewString(cx, tag->value);
        v8::Local<v8::Value> value = v8::Local<v8::Value>(val);
        JSUtils::DefineProperty(cx, obj, tag->key, value, JSPROP_ENUMERATE
                                                        | JSPROP_READONLY
                                                        | JSPROP_PERMANENT);
    }
}

bool JSAVSourceBase::JS__open(v8::Isolate *cx, JSCallArgs &args)
{
    AVSource *source = this->getSource();

    v8::Local<v8::Value> src = args[0];

    int ret = -1;

    if (src->IsString()) {
        JSAutoByteString csrc(cx, src.As<v8::String>());
        ret = source->open(csrc.ptr());
    } else if (src->IsObject()) {
        v8::Local<v8::Object> arrayBuff = JSUtils::ToObjectOrNull(src);
        if (!arrayBuff->IsArrayBuffer()) {
            JSUtils::ReportError(cx, "Data is not an ArrayBuffer\n");
            return false;
        }
        /*
            The memory of the buffer is kept for the source, and the buffer is
            emptied when it can be : what plays isn't changed by the script.
        */
        v8::Local<v8::ArrayBuffer> buffer = arrayBuff.As<v8::ArrayBuffer>();

        m_ArrayContent = buffer->GetBackingStore();

        if (buffer->IsDetachable()) {
            (void)buffer->Detach(v8::Local<v8::Value>());
        }

        ret = source->open(m_ArrayContent->Data(), m_ArrayContent->ByteLength());
    } else {
        JSUtils::ReportError(cx, "Invalid argument", ret);
        return false;
    }

    if (ret < 0) {
        JSUtils::ReportError(cx, "Failed to open stream %d\n", ret);
        return false;
    }

    return true;
}

bool JSAVSourceBase::JS__play(v8::Isolate *cx, JSCallArgs &args)
{
    this->getSource()->play();

    // play() may call the JS "onready" callback in a synchronous way
    // thus, if an exception happen in the callback, we should return false
    return !JSUtils::IsExceptionPending(cx);
}

bool JSAVSourceBase::JS__pause(v8::Isolate *cx, JSCallArgs &args)
{
    this->getSource()->pause();

    return !JSUtils::IsExceptionPending(cx);
}

bool JSAVSourceBase::JS__stop(v8::Isolate *cx, JSCallArgs &args)
{
    this->getSource()->stop();

    return !JSUtils::IsExceptionPending(cx);
}

bool JSAVSourceBase::JS__close(v8::Isolate *cx, JSCallArgs &args)
{
    this->getSource()->close();

    return !JSUtils::IsExceptionPending(cx);
}

bool JSAVSourceBase::JSGetter__position(v8::Isolate *cx,
                                        JSRval vp)
{
    vp.setDouble(this->getSource()->getClock());

    return true;
}

bool JSAVSourceBase::JSSetter__position(v8::Isolate *cx,
                                        v8::Local<v8::Value> vp)
{
    if (vp->IsNumber()) {
        this->getSource()->seek(vp.As<v8::Number>()->Value());
    }

    return true;
}

bool JSAVSourceBase::JSGetter__duration(v8::Isolate *cx,
                                        JSRval vp)
{
    vp.setDouble(this->getSource()->getDuration());
    return true;
}

bool JSAVSourceBase::JSGetter__metadata(v8::Isolate *cx,
                                        JSRval vp)
{
    AVFormatContext *avctx = this->getSource()->getAVFormatContext();

    if (avctx != NULL) {
        AVDictionary *cmetadata = avctx->metadata;
        v8::Local<v8::Object> metadata = JSUtils::NewObject(cx);

        if (cmetadata) {
            CopyMetaDataToJS(cmetadata, cx, metadata);
        }

        v8::Local<v8::Object> arr = JSUtils::NewArray(cx, 0);
        JSUtils::DefineProperty(cx, metadata, "streams", arr, JSPROP_ENUMERATE
                                                            | JSPROP_READONLY
                                                            | JSPROP_PERMANENT);

        for (int i = 0; i < avctx->nb_streams; i++) {
            v8::Local<v8::Object> streamMetaData = JSUtils::NewObject(cx);

            CopyMetaDataToJS(avctx->streams[i]->metadata, cx, streamMetaData);

            JSUtils::DefineElement(cx, arr, i, streamMetaData);
        }

        /*
        for (int i = 0; i < avctx->nb_chapters; i++) {
            // TODO
        }
        */

        // XXX : Not tested
        /*
        if (avctx->nb_programs) {
            v8::Local<v8::Object> arr = JSUtils::NewArray(cx, 0);
            JSUtils::DefineProperty(cx, metadata, "programs", arr,
        JSPROP_ENUMERATE|JSPROP_READONLY|JSPROP_PERMANENT);

            for (int i = 0; i < avctx->nb_programs; i++) {
                v8::Local<v8::Object> progMetaData = JS_NewObject(cx,
        nullptr, nullptr,
        nullptr);

                CopyMetaDataToJS(avctx->programs[i]->metadata, cx,
        progMetaData);

                JSUtils::DefineElement(cx, arr, i,
        progMetaData, nullptr,
        nullptr, 0);
            }
        }
        */

        vp.setObjectOrNull(metadata);
    } else {
        vp.setUndefined();
    }

    return true;
}

bool JSAVSourceBase::JSGetter__bitrate(v8::Isolate *cx, JSRval vp)
{
    vp.setInt32(this->getSource()->getBitrate());

    return true;
}
// }}}

} // namespace Binding
} // namespace Nidium
