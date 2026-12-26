/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "AudioInput.h"

#include <string.h>

#include <mutex>

#ifdef _WIN32
#include "Core/Port.h"

#include <combaseapi.h>
#endif

#include "AudioCubeb.h"
#include "Core/Utils.h"

namespace Nidium {
namespace AV {

bool AudioCubeb_Init(cubeb **context)
{
#ifdef _WIN32
    /*
        WASAPI needs COM on the thread that calls it, and cubeb aborts without.
        Only the main thread starts it : with this the other ones have it too,
        until the process ends.
    */
    static const HRESULT started = [] {
        CO_MTA_USAGE_COOKIE cookie;

        return CoIncrementMTAUsage(&cookie);
    }();

    if (FAILED(started)) {
        *context = nullptr;
        return false;
    }
#endif

    if (cubeb_init(context, "nidium", nullptr) != CUBEB_OK) {
        *context = nullptr;
        return false;
    }

    return true;
}

// {{{ Devices
std::vector<AudioDevice> AudioDevice::List(bool input)
{
    std::vector<AudioDevice> list;
    cubeb *context = nullptr;
    cubeb_device_collection found;

    if (!AudioCubeb_Init(&context)) {
        return list;
    }

    if (cubeb_enumerate_devices(context,
                                input ? CUBEB_DEVICE_TYPE_INPUT : CUBEB_DEVICE_TYPE_OUTPUT,
                                &found)
        == CUBEB_OK) {
        for (size_t i = 0; i < found.count; i++) {
            const cubeb_device_info &info = found.device[i];
            AudioDevice device;

            if (info.state != CUBEB_DEVICE_STATE_ENABLED || !info.device_id) {
                continue;
            }

            device.id = info.device_id;

            /*
                With PulseAudio what is played can be heard as if it was a
                microphone. It can be opened by its id, and isn't offered.
            */
            if (input && device.id.size() > 8
                && device.id.compare(device.id.size() - 8, 8, ".monitor") == 0) {
                continue;
            }

            device.name       = info.friendly_name ? info.friendly_name : info.device_id;
            device.isDefault  = info.preferred != CUBEB_DEVICE_PREF_NONE;
            device.channels   = static_cast<int>(info.max_channels);
            device.sampleRate = static_cast<int>(info.default_rate);
            list.push_back(device);
        }

        cubeb_device_collection_destroy(context, &found);
    }

    cubeb_destroy(context);

    return list;
}

cubeb_devid AudioCubeb_Device(cubeb *context,
                              bool input,
                              const std::string &id,
                              bool *found)
{
    cubeb_device_collection devices;
    cubeb_devid device = nullptr;

    /* With ALSA alone there is only this one, which isn't opened by its name */
    *found = id.empty()
             || (id == "default" && strcmp(cubeb_get_backend_id(context), "alsa") == 0);

    if (*found
        || cubeb_enumerate_devices(context,
                                   input ? CUBEB_DEVICE_TYPE_INPUT : CUBEB_DEVICE_TYPE_OUTPUT,
                                   &devices)
               != CUBEB_OK) {
        return nullptr;
    }

    for (size_t i = 0; i < devices.count && !*found; i++) {
        if (devices.device[i].device_id && id == devices.device[i].device_id) {
            device = devices.device[i].devid;
            *found = true;
        }
    }

    /* The id of a device (a number, or a string the context keeps) outlives the list */
    cubeb_device_collection_destroy(context, &devices);

    return device;
}
// }}}

// {{{ CubebInput
class CubebInput : public AudioInput
{
public:
    bool init()
    {
        return AudioCubeb_Init(&m_Context);
    }

    ~CubebInput() override
    {
        this->close();

        if (m_Context) {
            cubeb_destroy(m_Context);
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
        cubeb_stream_params params;
        cubeb_stream *stream = nullptr;
        uint32_t lowest      = 0;
        bool found           = false;
        cubeb_devid wanted   = AudioCubeb_Device(m_Context, true, device, &found);

        if (!found) {
            return AudioError::kNotFound;
        }

        m_Callback   = callback;
        m_Lost       = lost;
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

        if (cubeb_get_min_latency(m_Context, &params, &lowest) == CUBEB_OK
            && static_cast<int>(lowest) > latencyFrames) {
            latencyFrames = static_cast<int>(lowest);
        }

        int error = cubeb_stream_init(m_Context, &stream, "nidium", wanted, &params,
                                      nullptr, nullptr, latencyFrames,
                                      &CubebInput::OnData, &CubebInput::OnState, this);

        if (error == CUBEB_OK) {
            error = cubeb_stream_start(stream);

            if (error != CUBEB_OK) {
                cubeb_stream_destroy(stream);
            }
        }

        if (error != CUBEB_OK) {
            ndm_logf(NDM_LOG_ERROR, "Audio", "cubeb : failed to open the input (%d)", error);

            return error == CUBEB_ERROR_PERMISSION_DENIED ? AudioError::kDenied
                   : error == CUBEB_ERROR_DEVICE_UNAVAILABLE ? AudioError::kNotFound
                                                             : AudioError::kFailed;
        }

        std::lock_guard<std::mutex> lock(m_Lock);

        m_Latency = 0;
        m_Stream  = stream;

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

        if (!m_Stream) {
            return 0;
        }

        /*
            Not every backend can tell, and one that does can't always
            (PulseAudio) : what it said last then, as for the output. A latency
            that falls to 0 for a moment would move the echo that
            InputProcessing removes. 0 until it tells.
        */
        if (cubeb_stream_get_input_latency(m_Stream, &frames) == CUBEB_OK && frames > 0) {
            m_Latency = frames;
        } else {
            frames = m_Latency;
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
        CubebInput *self = static_cast<CubebInput *>(user);

        (void)stream;
        (void)output;

        if (input) {
            self->m_Callback(self->m_User, static_cast<const float *>(input),
                             static_cast<int>(frames));
        }

        return frames;
    }

    static void OnState(cubeb_stream *stream, void *user, cubeb_state state)
    {
        CubebInput *self = static_cast<CubebInput *>(user);

        (void)stream;

        if (state == CUBEB_STATE_ERROR) {
            self->m_Lost(self->m_User);
        }
    }

    cubeb *m_Context       = nullptr;
    cubeb_stream *m_Stream = nullptr;
    /* For m_Stream : latency() can be asked while it's closed */
    std::mutex m_Lock;
    Callback m_Callback = nullptr;
    LostCallback m_Lost = nullptr;
    void *m_User        = nullptr;
    int m_SampleRate    = 0;
    /* The last latency the device told, in frames. With m_Lock */
    uint32_t m_Latency  = 0;
};
// }}}

std::unique_ptr<AudioInput> AudioInput::CreateSystem()
{
    std::unique_ptr<CubebInput> input(new CubebInput());

    if (!input->init()) {
        return nullptr;
    }

    return input;
}

} // namespace AV
} // namespace Nidium
