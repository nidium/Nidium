/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "AudioOutput.h"

#include <atomic>

#include <portaudio.h>

#include "Core/Utils.h"

namespace Nidium {
namespace AV {

// {{{ PortAudioOutput
class PortAudioOutput : public AudioOutput
{
public:
    PortAudioOutput()
    {
    }

    bool init()
    {
        PaError error = Pa_Initialize();

        if (error != paNoError) {
            ndm_logf(NDM_LOG_ERROR, "Audio", "PortAudio : %s",
                     Pa_GetErrorText(error));
            return false;
        }

        m_Initialized = true;

        return true;
    }

    ~PortAudioOutput() override
    {
        this->close();

        if (m_Initialized) {
            Pa_Terminate();
        }
    }

    int deviceSampleRate() override
    {
        const PaDeviceInfo *info = this->device(nullptr);

        return info ? static_cast<int>(info->defaultSampleRate) : 0;
    }

    AudioError open(const std::string &device,
                    int channels,
                    int sampleRate,
                    int latencyFrames,
                    Callback callback,
                    void *user) override
    {
        PaDeviceIndex index = paNoDevice;
        PaStreamParameters params;

        if (m_Stream) {
            return AudioError::kFailed;
        }

        if (device.empty()) {
            this->device(&index);
        }

        /* Its id is its name, see AudioDevice::List() */
        for (PaDeviceIndex i = 0; !device.empty() && index == paNoDevice && i < Pa_GetDeviceCount(); i++) {
            const PaDeviceInfo *info = Pa_GetDeviceInfo(i);

            if (info->maxOutputChannels > 0 && device == info->name) {
                index = i;
            }
        }

        if (index == paNoDevice) {
            return AudioError::kNotFound;
        }

        m_Callback = callback;
        m_User     = user;
        m_Channels = channels;

        params.device           = index;
        params.channelCount     = channels;
        params.sampleFormat     = paFloat32;
        params.suggestedLatency = static_cast<double>(latencyFrames) / sampleRate;
        params.hostApiSpecificStreamInfo = nullptr;

        /* PortAudio picks the size of the blocks it asks for, from the latency */
        PaError error
            = Pa_OpenStream(&m_Stream, nullptr, &params, sampleRate,
                            paFramesPerBufferUnspecified, paNoFlag,
                            &PortAudioOutput::OnData, this);

        if (error == paNoError) {
            error = Pa_StartStream(m_Stream);
        }

        if (error != paNoError) {
            ndm_logf(NDM_LOG_ERROR, "Audio", "PortAudio : %s",
                     Pa_GetErrorText(error));
            this->close();

            return AudioError::kFailed;
        }

        const PaStreamInfo *info = Pa_GetStreamInfo(m_Stream);

        m_Latency = info ? info->outputLatency : 0;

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
        /* What PortAudio worked out when the stream was opened */
        return m_Latency;
    }

private:
    /* The default output device, and its index. Null without any */
    const PaDeviceInfo *device(PaDeviceIndex *index)
    {
        PaDeviceIndex device = Pa_GetDefaultOutputDevice();

        if (device == paNoDevice) {
            return nullptr;
        }

        if (index) {
            *index = device;
        }

        return Pa_GetDeviceInfo(device);
    }

    static int OnData(const void *input,
                      void *output,
                      unsigned long frames,
                      const PaStreamCallbackTimeInfo *time,
                      PaStreamCallbackFlags flags,
                      void *user)
    {
        PortAudioOutput *self = static_cast<PortAudioOutput *>(user);

        (void)input;
        (void)time;
        (void)flags;

        self->m_Callback(self->m_User, static_cast<float *>(output),
                         static_cast<int>(frames));

        return paContinue;
    }

    PaStream *m_Stream  = nullptr;
    Callback m_Callback = nullptr;
    void *m_User        = nullptr;
    int m_Channels      = 0;
    /* Read by the threads of the sources */
    std::atomic<double> m_Latency{ 0 };
    bool m_Initialized  = false;
};
// }}}

AudioOutput *AudioOutput::Create()
{
    PortAudioOutput *output = new PortAudioOutput();

    if (!output->init()) {
        delete output;
        return nullptr;
    }

    return output;
}

/* No session : the type is kept, and nothing else */
void AudioOutput::ApplySession()
{
}

const char *AudioOutput::Backend()
{
    return "portaudio";
}

} // namespace AV
} // namespace Nidium
