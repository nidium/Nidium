/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "AudioInput.h"

#include <portaudio.h>

#include "Core/Utils.h"

namespace Nidium {
namespace AV {

// {{{ Devices
/* PortAudio numbers its devices, again at each launch : the id is the name */
std::vector<AudioDevice> AudioDevice::List(bool input)
{
    std::vector<AudioDevice> list;

    if (Pa_Initialize() != paNoError) {
        return list;
    }

    PaDeviceIndex first = input ? Pa_GetDefaultInputDevice() : Pa_GetDefaultOutputDevice();

    for (PaDeviceIndex i = 0; i < Pa_GetDeviceCount(); i++) {
        const PaDeviceInfo *info = Pa_GetDeviceInfo(i);
        int channels = input ? info->maxInputChannels : info->maxOutputChannels;

        if (channels > 0) {
            AudioDevice device;

            device.id = device.name = info->name;
            device.isDefault        = i == first;
            device.channels         = channels;
            device.sampleRate       = static_cast<int>(info->defaultSampleRate);
            list.push_back(device);
        }
    }

    /* PortAudio counts who uses it */
    Pa_Terminate();

    return list;
}
// }}}

// {{{ PortAudioInput
class PortAudioInput : public AudioInput
{
public:
    bool init()
    {
        m_Initialized = Pa_Initialize() == paNoError;

        return m_Initialized;
    }

    ~PortAudioInput() override
    {
        this->close();

        if (m_Initialized) {
            Pa_Terminate();
        }
    }

    AudioError open(const std::string &device,
                    int channels,
                    int sampleRate,
                    int latencyFrames,
                    Callback callback,
                    LostCallback lost,
                    void *user) override
    {
        PaStreamParameters params;
        PaDeviceIndex index = device.empty() ? Pa_GetDefaultInputDevice() : paNoDevice;

        /* PortAudio doesn't tell that a device went */
        (void)lost;

        for (PaDeviceIndex i = 0; index == paNoDevice && i < Pa_GetDeviceCount(); i++) {
            const PaDeviceInfo *info = Pa_GetDeviceInfo(i);

            if (info->maxInputChannels > 0 && device == info->name) {
                index = i;
            }
        }

        if (index == paNoDevice) {
            return AudioError::kNotFound;
        }

        m_Callback = callback;
        m_User     = user;

        params.device           = index;
        params.channelCount     = channels;
        params.sampleFormat     = paFloat32;
        params.suggestedLatency = static_cast<double>(latencyFrames) / sampleRate;
        params.hostApiSpecificStreamInfo = nullptr;

        PaError error = Pa_OpenStream(&m_Stream, &params, nullptr, sampleRate,
                                      paFramesPerBufferUnspecified, paNoFlag,
                                      &PortAudioInput::OnData, this);

        if (error == paNoError) {
            error = Pa_StartStream(m_Stream);
        }

        if (error != paNoError) {
            ndm_logf(NDM_LOG_ERROR, "Audio", "PortAudio : %s", Pa_GetErrorText(error));
            this->close();

            return AudioError::kFailed;
        }

        return AudioError::kNone;
    }

    void close() override
    {
        if (m_Stream) {
            Pa_StopStream(m_Stream);
            Pa_CloseStream(m_Stream);
            m_Stream = nullptr;
        }
    }

    double latency() override
    {
        const PaStreamInfo *info = m_Stream ? Pa_GetStreamInfo(m_Stream) : nullptr;

        return info ? info->inputLatency : 0;
    }

private:
    static int OnData(const void *input,
                      void *output,
                      unsigned long frames,
                      const PaStreamCallbackTimeInfo *time,
                      PaStreamCallbackFlags flags,
                      void *user)
    {
        PortAudioInput *self = static_cast<PortAudioInput *>(user);

        (void)output;
        (void)time;
        (void)flags;

        if (input) {
            self->m_Callback(self->m_User, static_cast<const float *>(input),
                             static_cast<int>(frames));
        }

        return paContinue;
    }

    PaStream *m_Stream  = nullptr;
    Callback m_Callback = nullptr;
    void *m_User        = nullptr;
    bool m_Initialized  = false;
};
// }}}

std::unique_ptr<AudioInput> AudioInput::CreateSystem()
{
    std::unique_ptr<PortAudioInput> input(new PortAudioInput());

    if (!input->init()) {
        return nullptr;
    }

    return input;
}

} // namespace AV
} // namespace Nidium
