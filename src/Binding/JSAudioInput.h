/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsaudioinput_h__
#define binding_jsaudioinput_h__

#include <memory>
#include <string>
#include <vector>

#include "AV/AudioDevice.h"
#include "AV/AudioInput.h"
#include "Binding/ClassMapperWithEvents.h"
#include "Core/TaskManager.h"

namespace Nidium {
namespace Binding {

/* A promise rejected with the exception that is pending, as what a method gives */
bool JSAudio_ReturnRejected(v8::Isolate *cx, JSCallArgs &args, class JSAutoCatch &thrown);
/* Throws why a device wasn't opened, with the names of getUserMedia() and setSinkId() */
void JSAudio_Throw(v8::Isolate *cx, AV::AudioError error, bool input);

// {{{ JSAudioInput
/*
    A microphone that is open : what Audio.openInput() gives a promise of. It's
    looked for and opened by a worker, the user is asked in between (macOS).
    It's a root from openInput() until it's closed.
*/
class JSAudioInput : public ClassMapperWithEvents<JSAudioInput>,
                     public Core::Managed
{
public:
    virtual ~JSAudioInput();

    static bool Open(v8::Isolate *cx, JSCallArgs &args);

    static void RegisterObject(v8::Isolate *cx);
    static JSPropertySpec *ListProperties();
    static JSFunctionSpec *ListMethods();

    void onMessage(const Core::SharedMessages::Message &msg) override;

protected:
    NIDIUM_DECL_JSCALL(close);

    NIDIUM_DECL_JSGETTER(device);
    NIDIUM_DECL_JSGETTER(name);
    NIDIUM_DECL_JSGETTER(channels);
    NIDIUM_DECL_JSGETTER(sampleRate);
    NIDIUM_DECL_JSGETTER(frames);
    NIDIUM_DECL_JSGETTER(latency);
    NIDIUM_DECL_JSGETTER(dropped);
    NIDIUM_DECL_JSGETTER(closed);
    NIDIUM_DECL_JSGETTER(echoCancellation);
    NIDIUM_DECL_JSGETTER(noiseSuppression);
    NIDIUM_DECL_JSGETTER(autoGainControl);

private:
    /* After the ones of AudioCapture. They all have an AudioError, as a number */
    enum Message
    {
        kMessage_Found = 100,
        kMessage_Allowed,
        kMessage_Opened
    };

    /* The tasks */
    static void Find(Core::Task *task);
    static void Start(Core::Task *task);

    void run(Core::Task::task_func function);
    void settle(AV::AudioError error);
    void fireData();
    void stop();

    std::string m_Device;
    std::string m_Name;
    int m_Channels   = 1;
    int m_SampleRate = 0;
    /* Of a block */
    int m_Frames = 0;
    AV::InputProcessing::Options m_Processing;

    std::unique_ptr<AV::AudioCapture> m_Capture;
    uint64_t m_Dropped = 0;
    bool m_Opened      = false;
    std::vector<float> m_Block;
    /* Until it's opened */
    JSPersistent<v8::Object> m_Promise;
};
// }}}

} // namespace Binding
} // namespace Nidium

#endif
