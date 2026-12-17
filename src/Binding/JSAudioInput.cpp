/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSAudioInput.h"

#include <math.h>
#include <string.h>

#include "Binding/JSGlobal.h"

using Nidium::AV::AudioCapture;
using Nidium::AV::AudioDevice;
using Nidium::AV::AudioError;
using Nidium::AV::AudioInput;
using Nidium::Core::SharedMessages;
using Nidium::Core::Task;

namespace Nidium {
namespace Binding {

// {{{ Promises
static bool JSAudio_Reject(JSContext *cx, JS::HandleObject promise)
{
    JS::RootedValue exception(cx);

    if (!JS_GetPendingException(cx, &exception)) {
        return false;
    }

    JS_ClearPendingException(cx);

    return JS::RejectPromise(cx, promise, exception);
}

bool JSAudio_ReturnRejected(JSContext *cx, JS::CallArgs &args)
{
    /* Not an exception : what can't be caught */
    if (!JS_IsExceptionPending(cx)) {
        return false;
    }

    JS::RootedValue exception(cx);

    if (!JS_GetPendingException(cx, &exception)) {
        return false;
    }

    JS_ClearPendingException(cx);

    JS::RootedObject promise(cx, JS::NewPromiseObject(cx, nullptr));

    if (!promise || !JS::RejectPromise(cx, promise, exception)) {
        return false;
    }

    args.rval().setObject(*promise);

    return true;
}

void JSAudio_Throw(JSContext *cx, AudioError error, bool input)
{
    switch (error) {
        case AudioError::kNotFound:
            JSGlobal::ThrowDOMException(cx, "NotFoundError",
                input ? "There is no such microphone" : "There is no such audio output");
            break;
        case AudioError::kDenied:
            JSGlobal::ThrowDOMException(cx, "NotAllowedError",
                "The application isn't allowed to use the microphone");
            break;
        case AudioError::kNoReason:
            JSGlobal::ThrowDOMException(cx, "NotAllowedError",
                "The application doesn't say why it wants the microphone "
                "(NSMicrophoneUsageDescription in its Info.plist)");
            break;
        default:
            JSGlobal::ThrowDOMException(cx, "NotReadableError",
                input ? "The microphone can't be started" : "The audio output can't be started");
            break;
    }
}
// }}}

// {{{ Options
/* A whole number, left as it is when the option isn't there */
static bool JSAudioInput_Number(JSContext *cx,
                                JS::HandleObject options,
                                const char *name,
                                int lowest,
                                int highest,
                                int *value)
{
    JS::RootedValue given(cx);

    if (!JS_GetProperty(cx, options, name, &given)) {
        return false;
    }

    if (given.isUndefined()) {
        return true;
    }

    double number = given.isNumber() ? given.toNumber() : NAN;

    if (!(number >= lowest && number <= highest) || floor(number) != number) {
        JS_ReportErrorUTF8(cx, "openInput() : %s must be a whole number between %d and %d",
                           name, lowest, highest);
        return false;
    }

    *value = static_cast<int>(number);

    return true;
}
// }}}

// {{{ JSAudioInput
bool JSAudioInput::Open(JSContext *cx, JS::CallArgs &args)
{
    std::unique_ptr<JSAudioInput> input(new JSAudioInput());

    if (args.length() > 0 && !args[0].isUndefined()) {
        if (!args[0].isObject()) {
            JS_ReportErrorUTF8(cx, "openInput() : the options must be an object");
            return JSAudio_ReturnRejected(cx, args);
        }

        JS::RootedObject options(cx, &args[0].toObject());
        JS::RootedValue device(cx);

        if (!JS_GetProperty(cx, options, "device", &device)
            || !JSAudioInput_Number(cx, options, "channels", 1, 8, &input->m_Channels)
            || !JSAudioInput_Number(cx, options, "sampleRate", 8000, 96000, &input->m_SampleRate)
            || !JSAudioInput_Number(cx, options, "frames", 16, 96000, &input->m_Frames)) {
            return JSAudio_ReturnRejected(cx, args);
        }

        if (device.isString()) {
            JS::RootedString string(cx, device.toString());
            JSAutoByteString id;

            if (!id.encodeUtf8(cx, string)) {
                return false;
            }

            input->m_Device = id.ptr();
        } else if (!device.isNullOrUndefined()) {
            JS_ReportErrorUTF8(cx, "openInput() : device must be the id of one of Audio.getInputs()");
            return JSAudio_ReturnRejected(cx, args);
        }
    }

    JS::RootedObject promise(cx, JS::NewPromiseObject(cx, nullptr));

    if (!promise) {
        return false;
    }

    JSAudioInput *self = input.release();

    JSAudioInput::CreateObject(cx, self);
    self->root();
    self->m_Promise.init(cx, promise);
    self->run(&JSAudioInput::Find);

    args.rval().setObject(*promise);

    return true;
}

JSAudioInput::~JSAudioInput()
{
    /* A worker may be opening it */
    this->cancelTasks();
    m_Capture.reset();
    this->cleanupMessages();
}

void JSAudioInput::run(Task::task_func function)
{
    Task *task = new Task();

    task->setFunction(function);
    this->addTask(task);
}

/* Worker : which one it is, and what it's at when nothing was asked */
void JSAudioInput::Find(Task *task)
{
    JSAudioInput *self = static_cast<JSAudioInput *>(task->getObject());
    AudioDevice found;
    bool there = false;

    if (AudioInput::IsTest(self->m_Device)) {
        found.id = found.name = self->m_Device;
        there                 = true;
    } else {
        for (const AudioDevice &device : AudioDevice::List(true)) {
            /* The default one, or the first when none says it is */
            if (self->m_Device.empty() ? (!there || device.isDefault) : device.id == self->m_Device) {
                found = device;
                there = true;
            }
        }

        /* What an output plays, with PulseAudio : not in the list, see AudioDevice::List() */
        size_t size = self->m_Device.size();

        if (!there && size > 8 && self->m_Device.compare(size - 8, 8, ".monitor") == 0) {
            found.id = found.name = self->m_Device;
            there                 = true;
        }
    }

    self->m_Name = found.name;

    if (self->m_SampleRate == 0) {
        self->m_SampleRate = found.sampleRate >= 8000 && found.sampleRate <= 96000 ? found.sampleRate : 48000;
    }

    /* 20 ms */
    if (self->m_Frames == 0) {
        self->m_Frames = self->m_SampleRate / 50;
    }

    self->postMessage(static_cast<uint64_t>(there ? AudioError::kNone : AudioError::kNotFound),
                      kMessage_Found);
}

/* Worker */
void JSAudioInput::Start(Task *task)
{
    JSAudioInput *self = static_cast<JSAudioInput *>(task->getObject());

    self->m_Capture.reset(new AudioCapture(self->m_Channels, self->m_SampleRate, self->m_Frames,
                                           self->messagesHandle()));

    self->postMessage(static_cast<uint64_t>(self->m_Capture->open(self->m_Device)), kMessage_Opened);
}

void JSAudioInput::onMessage(const SharedMessages::Message &msg)
{
    /* A listener can close it, and what follows still needs the object */
    JS::RootedObject kept(m_Cx, this->getJSObject());
    AudioError error = AudioError::kNone;

    if (msg.event() >= kMessage_Found) {
        error = static_cast<AudioError>(msg.dataUInt());

        if (error != AudioError::kNone) {
            this->settle(error);
            return;
        }
    }

    switch (msg.event()) {
        case kMessage_Found:
            if (AudioInput::IsTest(m_Device)) {
                this->run(&JSAudioInput::Start);
                break;
            }

            /* The answer can come long after, from any thread, when this is gone */
            AudioInput::RequestPermission(
                [](void *user, AudioError allowed) {
                    Core::Messages::Handle *handle = static_cast<Core::Messages::Handle *>(user);

                    handle->postMessage(static_cast<uint64_t>(allowed), kMessage_Allowed);
                    delete handle;
                },
                new Core::Messages::Handle(this->messagesHandle()));
            break;
        case kMessage_Allowed:
            this->run(&JSAudioInput::Start);
            break;
        case kMessage_Opened:
            m_Opened = true;
            m_Block.resize(static_cast<size_t>(m_Frames) * m_Channels);
            this->settle(error);
            /* What was heard before there was somebody to tell */
            this->fireData();
            break;
        case AudioCapture::kEvent_Data:
            this->fireData();
            break;
        case AudioCapture::kEvent_Lost:
            if (m_Opened && m_Capture) {
                JS::RootedValue event(m_Cx, JS::ObjectOrNullValue(JSEvents::CreateEventObject(m_Cx)));

                this->stop();
                this->fireJSEvent("lost", &event);
            }
            break;
    }
}

/* The promise of openInput() : this, or why not */
void JSAudioInput::settle(AudioError error)
{
    JSContext *cx = m_Cx;
    JSAutoEntry entry(cx);
    JS::RootedObject promise(cx, m_Promise);

    m_Promise.reset();

    if (error == AudioError::kNone) {
        JS::RootedValue self(cx, JS::ObjectOrNullValue(this->getJSObject()));

        JS::ResolvePromise(cx, promise, self);
    } else {
        JSAudio_Throw(cx, error, true);
        JSAudio_Reject(cx, promise);
        this->stop();
    }
}

void JSAudioInput::fireData()
{
    JSContext *cx = m_Cx;

    /* Before it's opened for JS, it waits in the capture */
    if (!m_Opened || !m_Capture) {
        return;
    }

    m_Capture->told();

    while (m_Capture && m_Capture->read(m_Block.data())) {
        JS::RootedObject samples(cx, JS_NewFloat32Array(cx, m_Block.size()));
        JS::RootedObject event(cx, JSEvents::CreateEventObject(cx));

        if (!samples || !event) {
            JSUtils::ReportPendingException(cx);
            return;
        }

        {
            JS::AutoCheckCannotGC nogc;
            bool shared;

            memcpy(JS_GetFloat32ArrayData(samples, &shared, nogc), m_Block.data(),
                   m_Block.size() * sizeof(float));
        }

        JSObjectBuilder(cx, event).set("samples", samples);

        JS::RootedValue value(cx, JS::ObjectValue(*event));

        this->fireJSEvent("data", &value);
    }
}

void JSAudioInput::stop()
{
    if (m_Capture) {
        m_Dropped = m_Capture->dropped();
        m_Capture.reset();
    }

    this->unroot();
}

bool JSAudioInput::JS_close(JSContext *cx, JS::CallArgs &args)
{
    this->stop();

    return true;
}

bool JSAudioInput::JSGetter_device(JSContext *cx, JS::MutableHandleValue vp)
{
    return JSUtils::StrToJsval(cx, m_Device.c_str(), m_Device.size(), vp, "utf8");
}

bool JSAudioInput::JSGetter_name(JSContext *cx, JS::MutableHandleValue vp)
{
    return JSUtils::StrToJsval(cx, m_Name.c_str(), m_Name.size(), vp, "utf8");
}

bool JSAudioInput::JSGetter_channels(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setInt32(m_Channels);

    return true;
}

bool JSAudioInput::JSGetter_sampleRate(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setInt32(m_SampleRate);

    return true;
}

bool JSAudioInput::JSGetter_frames(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setInt32(m_Frames);

    return true;
}

bool JSAudioInput::JSGetter_latency(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setDouble(m_Capture ? m_Capture->latency() : 0);

    return true;
}

bool JSAudioInput::JSGetter_dropped(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setDouble(static_cast<double>(m_Capture ? m_Capture->dropped() : m_Dropped));

    return true;
}

bool JSAudioInput::JSGetter_closed(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(!m_Capture);

    return true;
}

JSPropertySpec *JSAudioInput::ListProperties()
{
    static JSPropertySpec props[]
        = { CLASSMAPPER_PROP_G(JSAudioInput, device),
            CLASSMAPPER_PROP_G(JSAudioInput, name),
            CLASSMAPPER_PROP_G(JSAudioInput, channels),
            CLASSMAPPER_PROP_G(JSAudioInput, sampleRate),
            CLASSMAPPER_PROP_G(JSAudioInput, frames),
            CLASSMAPPER_PROP_G(JSAudioInput, latency),
            CLASSMAPPER_PROP_G(JSAudioInput, dropped),
            CLASSMAPPER_PROP_G(JSAudioInput, closed),
            JS_PS_END };

    return props;
}

JSFunctionSpec *JSAudioInput::ListMethods()
{
    static JSFunctionSpec funcs[]
        = { CLASSMAPPER_FN(JSAudioInput, close, 0),
            JS_FS_END };

    return funcs;
}

void JSAudioInput::RegisterObject(JSContext *cx)
{
    JSAudioInput::ExposeClass<0>(cx, "AudioInput");
}
// }}}

} // namespace Binding
} // namespace Nidium
