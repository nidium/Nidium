/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Frontend/Context.h"
#include "Binding/JSAudio.h"
#include "Binding/JSAudioInput.h"
#include "Binding/JSAudioNode.h"

using namespace Nidium::AV;

namespace Nidium {
namespace Binding {

// {{{ Devices
struct JSAudio::DeviceList
{
    DeviceList(JSContext *cx, JS::HandleObject promise, bool input)
        : promise(cx, promise), input(input)
    {
    }

    JS::PersistentRootedObject promise;
    const bool input;
    std::vector<AV::AudioDevice> found;
};

JSAudio::~JSAudio()
{
    this->cancelTasks();
    this->cleanupMessages();
}

/* The system is asked by a worker : it can take a while, with a server of sound that starts */
bool JSAudio::listDevices(JSContext *cx, JS::CallArgs &args, bool input)
{
    JS::RootedObject promise(cx, JS::NewPromiseObject(cx, nullptr));

    if (!promise) {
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

    args.rval().setObject(*promise);

    return true;
}

void JSAudio::onMessage(const Core::SharedMessages::Message &msg)
{
    JSContext *cx = m_Cx;
    JSAutoEntry entry(cx);
    std::unique_ptr<DeviceList> list(static_cast<DeviceList *>(msg.dataPtr()));
    JS::RootedObject array(cx, JS::NewArrayObject(cx, 0));

    for (size_t i = 0; array && i < list->found.size(); i++) {
        const AV::AudioDevice &found = list->found[i];
        JSObjectBuilder device(cx);
        JS::RootedString id(cx, JSUtils::NewString(cx, found.id.c_str(), found.id.size()));
        JS::RootedString name(cx, JSUtils::NewString(cx, found.name.c_str(), found.name.size()));

        JS::RootedValue isDefault(cx, JS::BooleanValue(found.isDefault));

        if (!id || !name) {
            break;
        }

        device.set("id", JS::HandleString(id));
        device.set("name", JS::HandleString(name));
        device.set("default", JS::HandleValue(isDefault));
        device.set("channels", static_cast<int32_t>(found.channels));
        device.set("sampleRate", static_cast<int32_t>(found.sampleRate));

        JS::RootedValue value(cx, device.jsval());

        if (!JS_SetElement(cx, array, i, value)) {
            break;
        }
    }

    JS::RootedValue value(cx, JS::ObjectOrNullValue(array));

    JS::ResolvePromise(cx, list->promise, value);
}

void JSAudio::onMessageLost(const Core::SharedMessages::Message &msg)
{
    delete static_cast<DeviceList *>(msg.dataPtr());
}

bool JSAudio::JS_getInputs(JSContext *cx, JS::CallArgs &args)
{
    return this->listDevices(cx, args, true);
}

bool JSAudio::JS_getOutputs(JSContext *cx, JS::CallArgs &args)
{
    return this->listDevices(cx, args, false);
}

bool JSAudio::JS_openInput(JSContext *cx, JS::CallArgs &args)
{
    return JSAudioInput::Open(cx, args);
}
// }}}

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

void JSAudio::RegisterObject(JSContext *cx)
{
    JSAudio::ExposeClass(cx, "NidiumAudio", NIDIUM_JSCLASS_HAS_SLOTS(1));
    JSAudio::CreateUniqueInstance(cx, new JSAudio(), "Audio");
}

void JSAudio::RegisterAllObjects(JSContext *cx)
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

bool JSAudio::JS_getContext(JSContext *cx, JS::CallArgs &args)
{
    unsigned int bufferSize, channels, sampleRate;

    bufferSize = 0;
    channels   = 0;
    sampleRate = 0;

    if ((args.length() >= 3 && !JS::ToUint32(cx, args[2], &sampleRate))
        || (args.length() >= 2 && !JS::ToUint32(cx, args[1], &channels))
        || (args.length() >= 1 && !JS::ToUint32(cx, args[0], &bufferSize))) {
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
            JS_ReportErrorUTF8(cx,
                           "Unsuported buffer size %d. "
                           "Supported values are : 0, 128, 256, 512, 1024, "
                           "2048, 4096, 8192, 16384\n",
                           bufferSize);
            return false;
            break;
    }

    if (channels != 0 && (channels < 1 || channels > 32)) {
        JS_ReportErrorUTF8(cx,
                       "Unsuported channels number %d. Channels must be "
                       "between 1 and 32\n",
                       channels);
        return false;
    }

    if (sampleRate != 0 && (sampleRate < 22050 || sampleRate > 96000)) {
        JS_ReportErrorUTF8(cx,
                       "Unsuported sample rate %dKHz. Sample rate must be "
                       "between 22050 and 96000\n",
                       sampleRate);
        return false;
    }

    bool paramsChanged     = false;
    JSAudioContext *jaudio = JSAudioContext::GetContext();

    if (jaudio) {
        AudioParameters *params = jaudio->m_Audio->m_OutputParameters;
        if (params->m_AskedBufferSize != bufferSize
            || (channels != 0 && params->m_Channels != channels)
            || (sampleRate != 0 && params->m_SampleRate != sampleRate)) {
            paramsChanged = true;
        }
    }

    if (!paramsChanged && jaudio) {
        JS::RootedObject retObj(cx, jaudio->getJSObject());
        args.rval().setObjectOrNull(retObj);
        return true;
    }

    if (paramsChanged) {
        delete jaudio;
    }

    JSAudioContext *audioCtx
        = JSAudioContext::GetContext(cx, bufferSize, channels, sampleRate);

    if (audioCtx == NULL) {
        JS_ReportErrorUTF8(cx, "Failed to initialize audio context\n");
        return false;
    }

    JS::RootedObject jsAudioContext(cx, audioCtx->getJSObject());

    args.rval().setObjectOrNull(jsAudioContext);

    return true;
}

} // namespace Binding
} // namespace Nidium
