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
    "test:lost" too, and is unplugged after a fifth of a second, "test:echo"
    hears what the graph plays (EchoReference), 40 ms later and at 0.3, as in
    a room, and "test:denied" is one the user doesn't want to give.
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
        bool echo   = device == "test:echo";

        (void)latencyFrames;

        if (device == "test:denied") {
            return AudioError::kDenied;
        } else if (!breaks && !echo && device != "test:tone") {
            return AudioError::kNotFound;
        }

        if (echo) {
            EchoReference::Get().listen(true);
            m_Listens = true;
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

                next += std::chrono::milliseconds(10);
                std::this_thread::sleep_until(next);

                for (int i = 0; i < count; i++) {
                    float value = echo ? 0
                                       : static_cast<float>(
                                             0.5
                                             * sin(2 * M_PI * 440
                                                   * static_cast<double>(at + i)
                                                   / sampleRate));

                    std::fill_n(&block[static_cast<size_t>(i) * channels], channels, value);
                }

                if (echo) {
                    /* The last frame is heard now, minus the latency of this microphone and the room */
                    this->hear(EchoReference::Now() - 50000, block.data(),
                               count, channels, sampleRate);
                }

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

        if (m_Listens) {
            EchoReference::Get().listen(false);
            m_Listens = false;
        }
    }

    double latency() override
    {
        return 0.01;
    }

private:
    /*
        |count| frames of what was played, the last one heard at |heard| : their
        mean, at 0.3. As a microphone in a room, it hears without a gap : the
        clock only places the first block, and the next ones if it's more than
        20 ms away.
    */
    void hear(int64_t heard, float *block, int count, int channels, int rate)
    {
        EchoReference &reference = EchoReference::Get();
        EchoReference::Format format;
        double last;

        if (!reference.heardAt(heard, &last, &format)) {
            return;
        }

        double step = static_cast<double>(format.rate) / rate;

        if (format.generation != m_Generation
            || std::abs(m_Position + step * count - last)
                   > format.rate / 50.0) {
            m_Generation = format.generation;
            m_Position   = last - step * count;
        }

        /* The frames of the output that this block spans, and one more on each side */
        double first = m_Position;
        size_t span  = static_cast<size_t>(step * count) + 3;

        m_Position += step * count;

        if (first < 1) {
            return;
        }

        uint64_t from = static_cast<uint64_t>(first) - 1;

        m_Played.resize(span * format.channels);

        if (reference.read(from, m_Played.data(), span)
            != static_cast<long>(span)) {
            return;
        }

        for (int i = 0; i < count; i++) {
            double at   = first + step * (i + 1) - static_cast<double>(from);
            size_t j    = static_cast<size_t>(at);
            double frac = at - j;
            double sum  = 0;

            for (int c = 0; c < format.channels; c++) {
                sum += m_Played[j * format.channels + c] * (1 - frac)
                       + m_Played[std::min(j + 1, span - 1) * format.channels
                                  + c]
                             * frac;
            }

            float value = static_cast<float>(0.3 * sum / format.channels);

            std::fill_n(&block[static_cast<size_t>(i) * channels], channels,
                        value);
        }
    }

    std::thread m_Thread;
    std::atomic<bool> m_Stop{ false };
    bool m_Listens = false;
    std::vector<float> m_Played;
    /* The frame of the output the next block starts at */
    double m_Position     = 0;
    uint32_t m_Generation = 0;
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
                           const Core::Messages::Handle &target,
                           const InputProcessing::Options &processing)
    : m_Channels(channels), m_SampleRate(sampleRate),
      m_BlockFrames(blockFrames), m_Target(target),
      m_Ring(new RingBuffer(
          sizeof(float),
          (static_cast<size_t>(sampleRate) * KEPT_SECONDS + blockFrames)
              * channels))
{
    std::string dump = AudioDump::Base();

    if (!dump.empty()) {
        m_Dump.open(dump + "-heard.wav", sampleRate, channels);
    }

    if (processing.any() && InputProcessing::CanProcess(sampleRate)) {
        m_Processing.reset(
            new InputProcessing(channels, sampleRate, processing, dump));
    }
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
        this->updateLatency();
    }

    return error;
}

void AudioCapture::close()
{
    /* Its callback, which uses the processing, has returned once it's gone */
    m_Input.reset();
}

void AudioCapture::updateLatency()
{
    int64_t now = EchoReference::Now();

    if (m_Input && (m_LatencyAt == 0 || now - m_LatencyAt > 250000)) {
        m_Latency.store(m_Input->latency());
        m_LatencyAt = now;
    }
}

bool AudioCapture::read(float *block)
{
    size_t wanted = static_cast<size_t>(m_BlockFrames) * m_Channels;

    this->updateLatency();

    return m_Ring->readAvailable() >= wanted && m_Ring->read(block, wanted) == wanted;
}

double AudioCapture::latency()
{
    if (!m_Input) {
        return 0;
    }

    /* A block of 10 ms waits to be whole */
    return m_Input->latency() + (m_Processing ? 0.01 : 0);
}

void AudioCapture::OnData(void *user, const float *in, int frames)
{
    AudioCapture *self = static_cast<AudioCapture *>(user);

    if (self->m_Processing) {
        self->m_Processing->process(
            in, frames, self->m_Latency.load(std::memory_order_relaxed),
            &AudioCapture::Store, self);
    } else {
        AudioCapture::Store(self, in, frames);
    }
}

void AudioCapture::Store(void *user, const float *in, int frames)
{
    AudioCapture *self = static_cast<AudioCapture *>(user);

    self->m_Dump.write(in, frames);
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
