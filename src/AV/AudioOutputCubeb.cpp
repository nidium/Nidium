/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "AudioOutput.h"

#include <string.h>

#include <atomic>
#include <mutex>
#include <string>

#include <cubeb/cubeb.h>

#include "AudioCubeb.h"
#include "Core/Utils.h"

namespace Nidium {
namespace AV {

// {{{ CubebOutput
/*
    cubeb : the audio output of Firefox. It follows the default device of
    the system when it changes (headphones plugged in), and converts when
    the device doesn't have the rate of the stream.
*/
class CubebOutput : public AudioOutput
{
public:
    CubebOutput()
    {
    }

    bool init()
    {
        int error = cubeb_init(&m_Context, "nidium", nullptr);

        if (error != CUBEB_OK) {
            ndm_logf(NDM_LOG_ERROR, "Audio", "cubeb : no audio output (%d)",
                     error);
            m_Context = nullptr;

            return false;
        }

        /* The backend it picked, among the ones it was built with */
        m_Name = std::string("cubeb/") + cubeb_get_backend_id(m_Context);

        return true;
    }

    const char *name() override
    {
        return m_Name.c_str();
    }

    ~CubebOutput() override
    {
        this->close();

        if (m_Context) {
            cubeb_destroy(m_Context);
        }
    }

    int deviceSampleRate() override
    {
        uint32_t rate = 0;

        if (cubeb_get_preferred_sample_rate(m_Context, &rate) != CUBEB_OK) {
            return 0;
        }

        return static_cast<int>(rate);
    }

    AudioError open(const std::string &device,
                    int channels,
                    int sampleRate,
                    int latencyFrames,
                    Callback callback,
                    void *user) override
    {
        cubeb_stream_params params;
        cubeb_stream *stream = nullptr;
        uint32_t lowest      = 0;
        bool found           = false;

        if (m_Stream) {
            return AudioError::kFailed;
        }

        cubeb_devid wanted = AudioCubeb_Device(m_Context, false, device, &found);

        if (!found) {
            return AudioError::kNotFound;
        }

        m_Callback   = callback;
        m_User       = user;
        m_SampleRate = sampleRate;

        memset(&params, 0, sizeof(params));

        params.format   = CUBEB_SAMPLE_FLOAT32NE;
        params.rate     = sampleRate;
        params.channels = channels;
        params.layout   = channels == 1 ? CUBEB_LAYOUT_MONO
                          : channels == 2 ? CUBEB_LAYOUT_STEREO
                                          : CUBEB_LAYOUT_UNDEFINED;
        params.prefs    = CUBEB_STREAM_PREF_NONE;

        /* Asking for less than the device can do is an error for some backends */
        if (cubeb_get_min_latency(m_Context, &params, &lowest) == CUBEB_OK
            && static_cast<int>(lowest) > latencyFrames) {
            latencyFrames = static_cast<int>(lowest);
        }

        int error = cubeb_stream_init(m_Context, &stream, "nidium", nullptr,
                                      nullptr, wanted, &params, latencyFrames,
                                      &CubebOutput::OnData,
                                      &CubebOutput::OnState, this);

        if (error != CUBEB_OK) {
            ndm_logf(NDM_LOG_ERROR, "Audio",
                     "cubeb : failed to open the output (%d)", error);

            return AudioError::kFailed;
        }

        error = cubeb_stream_start(stream);

        if (error != CUBEB_OK) {
            ndm_logf(NDM_LOG_ERROR, "Audio",
                     "cubeb : failed to start the output (%d)", error);
            cubeb_stream_destroy(stream);

            return AudioError::kFailed;
        }

        std::lock_guard<std::mutex> lock(m_Lock);

        /* What was asked for, until the device tells */
        m_Latency.store(latencyFrames, std::memory_order_relaxed);
        m_Stream = stream;

        return AudioError::kNone;
    }

    void close() override
    {
        cubeb_stream *stream;

        {
            std::lock_guard<std::mutex> lock(m_Lock);

            stream   = m_Stream;
            m_Stream = nullptr;
        }

        if (stream) {
            cubeb_stream_stop(stream);
            cubeb_stream_destroy(stream);
        }
    }

    double latency() override
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        uint32_t frames = 0;

        if (m_Stream == nullptr) {
            return 0;
        }

        /*
            A device can't always tell (PulseAudio when the stream has run
            dry, and CoreAudio says 0 until its first callback) : what it said last then, so that a clock made from it
            doesn't jump for the time of one answer. Asked from the audio
            thread and from the main one.
        */
        if (cubeb_stream_get_latency(m_Stream, &frames) == CUBEB_OK && frames > 0) {
            m_Latency.store(frames, std::memory_order_relaxed);
        } else {
            frames = m_Latency.load(std::memory_order_relaxed);
        }

        return static_cast<double>(frames) / m_SampleRate;
    }

private:
    static long OnData(cubeb_stream *stream,
                       void *user,
                       const void *input,
                       void *output,
                       long frames)
    {
        CubebOutput *self = static_cast<CubebOutput *>(user);

        (void)stream;
        (void)input;

        self->m_Callback(self->m_User, static_cast<float *>(output),
                         static_cast<int>(frames));

        /* Fewer frames than asked would end the stream */
        return frames;
    }

    static void OnState(cubeb_stream *stream, void *user, cubeb_state state)
    {
        (void)stream;
        (void)user;

        if (state == CUBEB_STATE_ERROR) {
            ndm_log(NDM_LOG_ERROR, "Audio",
                    "cubeb : the output device stopped with an error");
        }
    }

    cubeb *m_Context       = nullptr;
    cubeb_stream *m_Stream = nullptr;
    /* For m_Stream : the threads of the sources ask the latency while the device is changed */
    std::mutex m_Lock;
    Callback m_Callback    = nullptr;
    void *m_User           = nullptr;
    int m_SampleRate       = 0;
    /* The last latency the device told, in frames */
    std::atomic<uint32_t> m_Latency{0};
    std::string m_Name;
};
// }}}

AudioOutput *AudioOutput::Create()
{
    CubebOutput *output = new CubebOutput();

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
    return "cubeb";
}

} // namespace AV
} // namespace Nidium
