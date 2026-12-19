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
/* Rejects |promise| with what |thrown| caught (V8 has no exception that waits to be looked at) */
static bool JSAudio_Reject(v8::Isolate *cx, v8::Local<v8::Object> promise, JSAutoCatch &thrown)
{
    if (!thrown.caught()) {
        return false;
    }

    v8::Local<v8::Value> exception = thrown.exception();

    thrown.reset();

    return JSUtils::RejectPromise(cx, promise, exception);
}

/* A promise rejected with what |thrown| caught : what a native that returns a promise gives for an error */
bool JSAudio_ReturnRejected(v8::Isolate *cx, JSCallArgs &args, JSAutoCatch &thrown)
{
    if (!thrown.caught()) {
        return false;
    }

    /* Taken before the promise is made : nothing may be thrown while V8 makes it */
    v8::Local<v8::Value> exception = thrown.exception();

    thrown.reset();

    v8::Local<v8::Object> promise = JSUtils::NewPromise(cx);

    if (promise.IsEmpty() || !JSUtils::RejectPromise(cx, promise, exception)) {
        return false;
    }

    args.rval().setObject(promise);

    return true;
}

void JSAudio_Throw(v8::Isolate *cx, AudioError error, bool input)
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
static bool JSAudioInput_Number(v8::Isolate *cx,
                                v8::Local<v8::Object> options,
                                const char *name,
                                int lowest,
                                int highest,
                                int *value)
{
    v8::Local<v8::Value> given;

    if (!JSUtils::GetProperty(cx, options, name, &given)) {
        return false;
    }

    if (given->IsUndefined()) {
        return true;
    }

    double number = given->IsNumber() ? given.As<v8::Number>()->Value() : NAN;

    if (!(number >= lowest && number <= highest) || floor(number) != number) {
        JSUtils::ReportError(cx, "openInput() : %s must be a whole number between %d and %d",
                           name, lowest, highest);
        return false;
    }

    *value = static_cast<int>(number);

    return true;
}

/* A boolean, left as it is when the option isn't there */
static bool JSAudioInput_Boolean(v8::Isolate *cx,
                                 v8::Local<v8::Object> options,
                                 const char *name,
                                 bool *value)
{
    v8::Local<v8::Value> given;

    if (!JSUtils::GetProperty(cx, options, name, &given)) {
        return false;
    }

    if (!given->IsUndefined()) {
        *value = given->BooleanValue(cx);
    }

    return true;
}
// }}}

// {{{ JSAudioInput
bool JSAudioInput::Open(v8::Isolate *cx, JSCallArgs &args)
{
    /* What the options throw rejects the promise */
    JSAutoCatch thrown(cx);
    std::unique_ptr<JSAudioInput> input(new JSAudioInput());

    if (args.length() > 0 && !args[0]->IsUndefined()) {
        if (!args[0]->IsObject()) {
            JSUtils::ReportError(cx, "openInput() : the options must be an object");
            return JSAudio_ReturnRejected(cx, args, thrown);
        }

        v8::Local<v8::Object> options = args[0].As<v8::Object>();
        v8::Local<v8::Value> device;

        if (!JSUtils::GetProperty(cx, options, "device", &device)
            || !JSAudioInput_Number(cx, options, "channels", 1, 8,
                                    &input->m_Channels)
            || !JSAudioInput_Number(cx, options, "sampleRate", 8000, 96000,
                                    &input->m_SampleRate)
            || !JSAudioInput_Number(cx, options, "frames", 16, 96000,
                                    &input->m_Frames)
            || !JSAudioInput_Boolean(cx, options, "echoCancellation",
                                     &input->m_Processing.echoCancellation)
            || !JSAudioInput_Boolean(cx, options, "noiseSuppression",
                                     &input->m_Processing.noiseSuppression)
            || !JSAudioInput_Boolean(cx, options, "autoGainControl",
                                     &input->m_Processing.autoGainControl)) {
            return JSAudio_ReturnRejected(cx, args, thrown);
        }

        /* The processing works on blocks of 10 ms */
        if (input->m_Processing.any() && input->m_SampleRate != 0
            && !AV::InputProcessing::CanProcess(input->m_SampleRate)) {
            JSUtils::ReportError(cx,
                                 "openInput() : echoCancellation, "
                                 "noiseSuppression and autoGainControl "
                                 "need a sampleRate that is a multiple of 100");
            return JSAudio_ReturnRejected(cx, args, thrown);
        }

        if (device->IsString()) {
            v8::Local<v8::String> string = device.As<v8::String>();
            JSAutoByteString id;

            if (!id.encodeUtf8(cx, string)) {
                return false;
            }

            input->m_Device = id.ptr();
        } else if (!device->IsNullOrUndefined()) {
            JSUtils::ReportError(cx, "openInput() : device must be the id of one of Audio.getInputs()");
            return JSAudio_ReturnRejected(cx, args, thrown);
        }
    }

    v8::Local<v8::Object> promise = JSUtils::NewPromise(cx);

    if (promise.IsEmpty()) {
        return false;
    }

    JSAudioInput *self = input.release();

    JSAudioInput::CreateObject(cx, self);
    self->root();
    self->m_Promise.set(cx, promise);
    self->run(&JSAudioInput::Find);

    args.rval().setObject(promise);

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

        if (self->m_Processing.any()
            && !AV::InputProcessing::CanProcess(self->m_SampleRate)) {
            self->m_SampleRate = 48000;
        }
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

    self->m_Capture.reset(
        new AudioCapture(self->m_Channels, self->m_SampleRate, self->m_Frames,
                         self->messagesHandle(), self->m_Processing));

    self->postMessage(static_cast<uint64_t>(self->m_Capture->open(self->m_Device)), kMessage_Opened);
}

void JSAudioInput::onMessage(const SharedMessages::Message &msg)
{
    /* A listener can close it, and what follows still needs the object */
    v8::Local<v8::Object> kept = this->getJSObject();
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
                v8::Local<v8::Value> event = JSUtils::ObjectOrNullValue(m_Cx, JSEvents::CreateEventObject(m_Cx));

                this->stop();
                this->fireJSEvent("lost", event);
            }
            break;
    }
}

/* The promise of openInput() : this, or why not */
void JSAudioInput::settle(AudioError error)
{
    v8::Isolate *cx = m_Cx;
    JSAutoEntry entry(cx);
    v8::Local<v8::Object> promise = m_Promise.get(cx);

    m_Promise.reset();

    if (error == AudioError::kNone) {
        v8::Local<v8::Value> self = JSUtils::ObjectOrNullValue(cx, this->getJSObject());

        JSUtils::ResolvePromise(cx, promise, self);
    } else {
        JSAutoCatch thrown(cx);

        JSAudio_Throw(cx, error, true);
        JSAudio_Reject(cx, promise, thrown);
        this->stop();
    }
}

void JSAudioInput::fireData()
{
    v8::Isolate *cx = m_Cx;

    /* Before it's opened for JS, it waits in the capture */
    if (!m_Opened || !m_Capture) {
        return;
    }

    m_Capture->told();

    while (m_Capture && m_Capture->read(m_Block.data())) {
        v8::Local<v8::Object> samples = v8::Float32Array::New(v8::ArrayBuffer::New(cx, (m_Block.size()) * 4), 0, m_Block.size());
        v8::Local<v8::Object> event = JSEvents::CreateEventObject(cx);

        if (samples.IsEmpty() || event.IsEmpty()) {
            return;
        }

        {
            memcpy(static_cast<float *>(JSUtils::ViewData(samples)), m_Block.data(),
                   m_Block.size() * sizeof(float));
        }

        JSObjectBuilder(cx, event).set("samples", samples);

        v8::Local<v8::Value> value = event;

        this->fireJSEvent("data", value);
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

bool JSAudioInput::JS_close(v8::Isolate *cx, JSCallArgs &args)
{
    this->stop();

    return true;
}

bool JSAudioInput::JSGetter_device(v8::Isolate *cx, JSRval vp)
{
    vp.setString(JSUtils::NewStringWithEncoding(cx, m_Device.c_str(), m_Device.size(), "utf8"));

    return true;
}

bool JSAudioInput::JSGetter_name(v8::Isolate *cx, JSRval vp)
{
    vp.setString(JSUtils::NewStringWithEncoding(cx, m_Name.c_str(), m_Name.size(), "utf8"));

    return true;
}

bool JSAudioInput::JSGetter_channels(v8::Isolate *cx, JSRval vp)
{
    vp.setInt32(m_Channels);

    return true;
}

bool JSAudioInput::JSGetter_sampleRate(v8::Isolate *cx, JSRval vp)
{
    vp.setInt32(m_SampleRate);

    return true;
}

bool JSAudioInput::JSGetter_frames(v8::Isolate *cx, JSRval vp)
{
    vp.setInt32(m_Frames);

    return true;
}

bool JSAudioInput::JSGetter_latency(v8::Isolate *cx, JSRval vp)
{
    vp.setDouble(m_Capture ? m_Capture->latency() : 0);

    return true;
}

bool JSAudioInput::JSGetter_dropped(v8::Isolate *cx, JSRval vp)
{
    vp.setDouble(static_cast<double>(m_Capture ? m_Capture->dropped() : m_Dropped));

    return true;
}

bool JSAudioInput::JSGetter_closed(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(!m_Capture);

    return true;
}

bool JSAudioInput::JSGetter_echoCancellation(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_Processing.echoCancellation);

    return true;
}

bool JSAudioInput::JSGetter_noiseSuppression(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_Processing.noiseSuppression);

    return true;
}

bool JSAudioInput::JSGetter_autoGainControl(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_Processing.autoGainControl);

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
            CLASSMAPPER_PROP_G(JSAudioInput, echoCancellation),
            CLASSMAPPER_PROP_G(JSAudioInput, noiseSuppression),
            CLASSMAPPER_PROP_G(JSAudioInput, autoGainControl),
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

void JSAudioInput::RegisterObject(v8::Isolate *cx)
{
    JSAudioInput::ExposeClass<0>(cx, "AudioInput");
}
// }}}

} // namespace Binding
} // namespace Nidium
