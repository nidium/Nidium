/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Frontend/Context.h"
#include "Binding/JSAudio.h"
#include "Binding/JSAudioInput.h"
#include "Binding/JSAudioNode.h"
#include "AV/AudioOutput.h"

using namespace Nidium::AV;

namespace Nidium {
namespace Binding {

// {{{ Devices
struct JSAudio::DeviceList
{
    DeviceList(v8::Isolate *cx, v8::Local<v8::Object> promise, bool input)
        : promise(cx, promise), input(input)
    {
    }

    JSPersistent<v8::Object> promise;
    const bool input;
    std::vector<AV::AudioDevice> found;
};

JSAudio::~JSAudio()
{
    this->cancelTasks();
    this->cleanupMessages();
}

/* The system is asked by a worker : it can take a while, with a server of sound that starts */
bool JSAudio::listDevices(v8::Isolate *cx, JSCallArgs &args, bool input)
{
    v8::Local<v8::Object> promise = JSUtils::NewPromise(cx);

    if (promise.IsEmpty()) {
        return false;
    }

    Core::Task *task = new Core::Task();

    task->m_Args[0].set(new DeviceList(cx, promise, input));
    task->setFunction([](Core::Task *task) {
        DeviceList *list = static_cast<DeviceList *>(task->m_Args[0].toPtr());

        list->found = AV::AudioDevice::List(list->input);

        /* The list has a root : if nobody reads the message anymore, the engine is being stopped and releases it */
        task->getObject()->postMessage(list, 0);
    });
    task->setDisposer([](Core::Task *task) {
        delete static_cast<DeviceList *>(task->m_Args[0].toPtr());
    });
    this->addTask(task);

    args.rval().setObject(promise);

    return true;
}

void JSAudio::onMessage(const Core::SharedMessages::Message &msg)
{
    v8::Isolate *cx = m_Cx;
    JSAutoEntry entry(cx);
    std::unique_ptr<DeviceList> list(static_cast<DeviceList *>(msg.dataPtr()));
    v8::Local<v8::Object> array = JSUtils::NewArray(cx, 0);

    for (size_t i = 0; !array.IsEmpty() && i < list->found.size(); i++) {
        const AV::AudioDevice &found = list->found[i];
        JSObjectBuilder device(cx);
        v8::Local<v8::String> id = JSUtils::NewString(cx, found.id.c_str(), found.id.size());
        v8::Local<v8::String> name = JSUtils::NewString(cx, found.name.c_str(), found.name.size());

        v8::Local<v8::Value> isDefault = v8::Boolean::New(cx, found.isDefault);

        if (id.IsEmpty() || name.IsEmpty()) {
            break;
        }

        device.set("id", v8::Local<v8::String>(id));
        device.set("name", v8::Local<v8::String>(name));
        device.set("default", v8::Local<v8::Value>(isDefault));
        device.set("channels", static_cast<int32_t>(found.channels));
        device.set("sampleRate", static_cast<int32_t>(found.sampleRate));

        v8::Local<v8::Value> value = device.jsval();

        if (!JSUtils::SetElement(cx, array, i, value)) {
            break;
        }
    }

    v8::Local<v8::Value> value = JSUtils::ObjectOrNullValue(cx, array);

    JSUtils::ResolvePromise(cx, list->promise, value);
}

void JSAudio::onMessageLost(const Core::SharedMessages::Message &msg)
{
    delete static_cast<DeviceList *>(msg.dataPtr());
}

bool JSAudio::JS_getInputs(v8::Isolate *cx, JSCallArgs &args)
{
    return this->listDevices(cx, args, true);
}

bool JSAudio::JS_getOutputs(v8::Isolate *cx, JSCallArgs &args)
{
    return this->listDevices(cx, args, false);
}

bool JSAudio::JS_openInput(v8::Isolate *cx, JSCallArgs &args)
{
    return JSAudioInput::Open(cx, args);
}
// }}}

// {{{ The session
/* The names of AudioOutput::SessionType, as the Audio Session API of the web has them ("mixed" is nidium's) */
static const char *const kSessionTypes[]
    = { "auto",      "playback",       "mixed",          "ambient",
        "transient", "transient-solo", "play-and-record" };

/* sessionType : what the sound of the application is among the sound of the others (iOS) */
bool JSAudio::JSGetter_sessionType(v8::Isolate *cx, JSRval vp)
{
    v8::Local<v8::String> str = JSUtils::NewString(
        cx, kSessionTypes[AV::AudioOutput::GetSessionType()]);

    if (str.IsEmpty()) {
        return false;
    }

    vp.setString(str);

    return true;
}

bool JSAudio::JSSetter_sessionType(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    v8::Local<v8::String> str = JSUtils::ToString(cx, vp);

    if (str.IsEmpty()) {
        return false;
    }

    JSAutoByteString type(cx, str);

    for (size_t i = 0;
         type.ptr() && i < sizeof(kSessionTypes) / sizeof(kSessionTypes[0]);
         i++) {
        if (strcmp(type.ptr(), kSessionTypes[i]) == 0) {
            AV::AudioOutput::SetSessionType(
                static_cast<AV::AudioOutput::SessionType>(i));
            return true;
        }
    }

    /* Another value is ignored, as the web does */
    return true;
}
// }}}

JSPropertySpec *JSAudio::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_GS(JSAudio, sessionType),
        JS_PS_END
    };

    return props;
}

JSFunctionSpec *JSAudio::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSAudio, getContext, 0),
        CLASSMAPPER_FN(JSAudio, getInputs, 0),
        CLASSMAPPER_FN(JSAudio, getOutputs, 0),
        CLASSMAPPER_FN(JSAudio, openInput, 0),
        JS_FS_END
    };

    return funcs;
}

void JSAudio::RegisterObject(v8::Isolate *cx)
{
    JSAudio::ExposeClass(cx, "NidiumAudio", NIDIUM_JSCLASS_HAS_SLOTS(1));
    JSAudio::CreateUniqueInstance(cx, new JSAudio(), "Audio");
}

void JSAudio::RegisterAllObjects(v8::Isolate *cx)
{
    JSAudio::RegisterObject(cx);
    JSAudioContext::RegisterObject(cx);
    JSAudioInput::RegisterObject(cx);
    JSAudioNodeGain::RegisterObject(cx);
    JSAudioNodeBuffers::RegisterObject(cx);
    JSAudioNodeStereoEnhancer::RegisterObject(cx);
    JSAudioNodeAnalyser::RegisterObject(cx);
    JSAudioNodeLink::RegisterObject(cx);
    JSAudioNodeDelay::RegisterObject(cx);
    JSAudioNodeReverb::RegisterObject(cx);
    JSAudioNodeCustom::RegisterObject(cx);
    JSAudioNodeCustomSource::RegisterObject(cx);
    JSAudioNodeSource::RegisterObject(cx);
    JSAudioNodeTarget::RegisterObject(cx);
}

bool JSAudio::JS_getContext(v8::Isolate *cx, JSCallArgs &args)
{
    unsigned int bufferSize, channels, sampleRate;

    bufferSize = 0;
    channels   = 0;
    sampleRate = 0;

    if ((args.length() >= 3 && !JSUtils::ToUint32(cx, args[2], &sampleRate))
        || (args.length() >= 2 && !JSUtils::ToUint32(cx, args[1], &channels))
        || (args.length() >= 1 && !JSUtils::ToUint32(cx, args[0], &bufferSize))) {
        return false;
    }

    switch (bufferSize) {
        case 0:
        case 32:
        case 64:
        case 128:
        case 256:
        case 512:
        case 1024:
        case 2048:
        case 4096:
        case 8192:
        case 16384:
            // Supported buffer size
            // Multiply by 8 to get the bufferSize in bytes
            // rather than in samples per buffer
            bufferSize *= AV::Audio::FLOAT32;
            break;
        default:
            JSUtils::ReportError(cx,
                           "Unsupported buffer size %d. "
                           "Supported values are : 0, 128, 256, 512, 1024, "
                           "2048, 4096, 8192, 16384\n",
                           bufferSize);
            return false;
            break;
    }

    if (channels != 0 && (channels < 1 || channels > 32)) {
        JSUtils::ReportError(cx,
                       "Unsupported channels number %d. Channels must be "
                       "between 1 and 32\n",
                       channels);
        return false;
    }

    if (sampleRate != 0 && (sampleRate < 22050 || sampleRate > 96000)) {
        JSUtils::ReportError(cx,
                       "Unsupported sample rate %dKHz. Sample rate must be "
                       "between 22050 and 96000\n",
                       sampleRate);
        return false;
    }

    bool paramsChanged     = false;
    JSAudioContext *jaudio = JSAudioContext::GetContext();

    if (jaudio) {
        AudioParameters *params = jaudio->m_Audio->m_OutputParameters;
        /* 0 (not given) : the one it has, as for the channels and the rate */
        if ((bufferSize != 0 && params->m_AskedBufferSize != bufferSize)
            || (channels != 0 && params->m_Channels != channels)
            || (sampleRate != 0 && params->m_SampleRate != sampleRate)) {
            paramsChanged = true;
        }
    }

    if (!paramsChanged && jaudio) {
        v8::Local<v8::Object> retObj = jaudio->getJSObject();
        args.rval().setObjectOrNull(retObj);
        return true;
    }

    if (paramsChanged) {
        delete jaudio;
    }

    JSAudioContext *audioCtx
        = JSAudioContext::GetContext(cx, bufferSize, channels, sampleRate);

    if (audioCtx == NULL) {
        JSUtils::ReportError(cx, "Failed to initialize audio context\n");
        return false;
    }

    v8::Local<v8::Object> jsAudioContext = audioCtx->getJSObject();

    args.rval().setObjectOrNull(jsAudioContext);

    return true;
}

} // namespace Binding
} // namespace Nidium
