/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "AudioInput.h"

#include <math.h>

#include <algorithm>
#include <chrono>
#include <thread>
#include <vector>

#include "RingBuffer.h"

namespace Nidium {
namespace AV {

/* How long what is heard waits for a loop that is busy */
#define KEPT_SECONDS 4

// {{{ TestInput
/*
    Microphones that aren't there, for the tests : "test:tone" hears a sine of
    440 Hz at half of what a sample holds, at the pace of a real one,
    "test:lost" too, and is unplugged after a fifth of a second, and
    "test:denied" is one the user doesn't want to give.
*/
class TestInput : public AudioInput
{
public:
    ~TestInput() override
    {
        this->close();
    }

    AudioError open(const std::string &device,
                    int channels,
                    int sampleRate,
                    int latencyFrames,
                    Callback callback,
                    LostCallback lost,
                    void *user) override
    {
        bool breaks = device == "test:lost";

        (void)latencyFrames;

        if (device == "test:denied") {
            return AudioError::kDenied;
        } else if (!breaks && device != "test:tone") {
            return AudioError::kNotFound;
        }

        m_Thread = std::thread([=, this] {
            /* 10 ms at once */
            int count = sampleRate / 100;
            std::vector<float> block(static_cast<size_t>(count) * channels);
            auto next = std::chrono::steady_clock::now();

            for (int64_t at = 0; !m_Stop; at += count) {
                if (breaks && at >= sampleRate / 5) {
                    lost(user);
                    return;
                }

                for (int i = 0; i < count; i++) {
                    float value = static_cast<float>(
                        0.5 * sin(2 * M_PI * 440 * static_cast<double>(at + i) / sampleRate));

                    std::fill_n(&block[static_cast<size_t>(i) * channels], channels, value);
                }

                next += std::chrono::milliseconds(10);
                std::this_thread::sleep_until(next);
                callback(user, block.data(), count);
            }
        });

        return AudioError::kNone;
    }

    void close() override
    {
        m_Stop = true;

        if (m_Thread.joinable()) {
            m_Thread.join();
        }
    }

    double latency() override
    {
        return 0.01;
    }

private:
    std::thread m_Thread;
    std::atomic<bool> m_Stop{ false };
};
// }}}

// {{{ AudioInput
bool AudioInput::IsTest(const std::string &device)
{
    return device.compare(0, 5, "test:") == 0;
}

std::unique_ptr<AudioInput> AudioInput::Create(const std::string &device)
{
    if (AudioInput::IsTest(device)) {
        return std::unique_ptr<AudioInput>(new TestInput());
    }

    return AudioInput::CreateSystem();
}

#ifndef __APPLE__
/* Nobody to ask (AudioPermission.mm is the one of macOS) */
void AudioInput::RequestPermission(void (*done)(void *user, AudioError error),
                                   void *user)
{
    done(user, AudioError::kNone);
}
#endif
// }}}

// {{{ AudioCapture
AudioCapture::AudioCapture(int channels,
                           int sampleRate,
                           int blockFrames,
                           const Core::Messages::Handle &target)
    : m_Channels(channels), m_SampleRate(sampleRate),
      m_BlockFrames(blockFrames), m_Target(target),
      m_Ring(new RingBuffer(sizeof(float),
                            (static_cast<size_t>(sampleRate) * KEPT_SECONDS + blockFrames)
                                * channels))
{
}

AudioCapture::~AudioCapture()
{
    this->close();
}

AudioError AudioCapture::open(const std::string &device)
{
    std::unique_ptr<AudioInput> input = AudioInput::Create(device);

    if (!input || !m_Ring->valid()) {
        return AudioError::kFailed;
    }

    /* A block is never heard later than needed : the device is asked for half of it, and at least 5 ms */
    int latency      = std::max(m_BlockFrames / 2, m_SampleRate / 200);
    AudioError error = input->open(device, m_Channels, m_SampleRate, latency,
                                   &AudioCapture::OnData, &AudioCapture::OnLost, this);

    if (error == AudioError::kNone) {
        m_Input = std::move(input);
    }

    return error;
}

void AudioCapture::close()
{
    m_Input.reset();
}

bool AudioCapture::read(float *block)
{
    size_t wanted = static_cast<size_t>(m_BlockFrames) * m_Channels;

    return m_Ring->readAvailable() >= wanted && m_Ring->read(block, wanted) == wanted;
}

double AudioCapture::latency()
{
    return m_Input ? m_Input->latency() : 0;
}

void AudioCapture::OnData(void *user, const float *in, int frames)
{
    AudioCapture *self = static_cast<AudioCapture *>(user);
    size_t channels    = self->m_Channels;
    /* Whole frames : half of one would swap the channels from then on */
    size_t fits = std::min(static_cast<size_t>(frames),
                           self->m_Ring->writeAvailable() / channels);

    self->m_Ring->write(in, fits * channels);

    if (fits < static_cast<size_t>(frames)) {
        self->m_Dropped += frames - fits;
    }

    /*
        One message at a time, however late the loop is. It's the only thing
        here that allocates : a few bytes, for a block.
    */
    if (self->m_Ring->readAvailable() >= self->m_BlockFrames * channels
        && !self->m_Told.exchange(true)) {
        self->m_Target.postMessage(static_cast<uint64_t>(0), kEvent_Data);
    }
}

void AudioCapture::OnLost(void *user)
{
    static_cast<AudioCapture *>(user)->m_Target.postMessage(static_cast<uint64_t>(0),
                                                            kEvent_Lost);
}
// }}}

} // namespace AV
} // namespace Nidium
