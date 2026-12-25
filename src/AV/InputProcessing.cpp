/*
   Copyright 2026 Malloc SAS. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "AV/InputProcessing.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <string>
#include <cmath>

#include "api/audio/audio_processing.h"
#include "api/scoped_refptr.h"
#include "Core/Port.h"

namespace Nidium {
namespace AV {

// {{{ EchoReference
EchoReference &EchoReference::Get()
{
    static EchoReference reference;

    return reference;
}

int64_t EchoReference::Now()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

void EchoReference::listen(bool listening)
{
    if (listening && !m_Ring.load(std::memory_order_acquire)) {
        float *ring     = new float[kFrames * 2]();
        float *expected = nullptr;

        /* Kept for the process : the output callback may be writing in it */
        if (!m_Ring.compare_exchange_strong(expected, ring)) {
            delete[] ring;
        }
    }

    m_Listeners.fetch_add(listening ? 1 : -1);
}

void EchoReference::write(const float *in,
                          int frames,
                          int channels,
                          int rate,
                          int64_t at,
                          double latency)
{
    float *ring = m_Ring.load(std::memory_order_acquire);

    if (!ring || frames <= 0 || channels <= 0) {
        return;
    }

    int kept       = std::min(channels, 2);
    uint64_t first = m_Written.load(std::memory_order_relaxed);

    for (int i = 0; i < frames; i++) {
        float *to = ring + ((first + i) % kFrames) * 2;

        for (int c = 0; c < kept; c++) {
            to[c] = in[static_cast<size_t>(i) * channels + c];
        }
    }

    uint32_t seq = m_Seq.load(std::memory_order_relaxed);

    m_Seq.store(seq + 1);

    if (m_Channels.load(std::memory_order_relaxed) != kept
        || m_Rate.load(std::memory_order_relaxed) != rate) {
        m_Channels.store(kept);
        m_Rate.store(rate);
        m_Generation.fetch_add(1);
    }

    m_LastFrame.store(first);
    m_LastHeard.store(at + static_cast<int64_t>(latency * 1000000));
    m_Seq.store(seq + 2);

    m_Written.store(first + frames, std::memory_order_release);
}

bool EchoReference::heardAt(int64_t time, double *frame, Format *format)
{
    uint64_t last;
    int64_t heard;

    for (;;) {
        uint32_t seq = m_Seq.load();

        if (seq & 1) {
            continue;
        }

        last               = m_LastFrame.load();
        heard              = m_LastHeard.load();
        format->channels   = m_Channels.load();
        format->rate       = m_Rate.load();
        format->generation = m_Generation.load();

        if (m_Seq.load() == seq) {
            break;
        }
    }

    if (format->rate <= 0) {
        return false;
    }

    *frame = static_cast<double>(last)
             + static_cast<double>(time - heard) / 1000000 * format->rate;

    return true;
}

long EchoReference::read(uint64_t from, float *out, size_t count)
{
    float *ring  = m_Ring.load(std::memory_order_acquire);
    uint64_t end = this->written();
    int channels = std::max(1, m_Channels.load());

    if (!ring || from >= end) {
        return 0;
    }

    if (end - from > kFrames) {
        return -1;
    }

    size_t got = std::min(count, static_cast<size_t>(end - from));

    for (size_t i = 0; i < got; i++) {
        const float *frame = ring + ((from + i) % kFrames) * 2;

        for (int c = 0; c < channels; c++) {
            out[i * channels + c] = frame[c];
        }
    }

    /* Written over while it was copied */
    if (this->written() - from > kFrames) {
        return -1;
    }

    return static_cast<long>(got);
}
// }}}

// {{{ AudioDump
std::string AudioDump::Base()
{
    static std::atomic<int> count{ 0 };
    const char *dir = getenv("NIDIUM_AUDIO_DUMP");

    if (!dir || !*dir) {
        return std::string();
    }

    return std::string(dir) + "/mic-" + std::to_string(getpid()) + "-"
           + std::to_string(count++);
}

AudioDump::~AudioDump()
{
    this->close();
}

bool AudioDump::open(const std::string &path, int rate, int channels)
{
    this->close();

    m_File     = fopen(path.c_str(), "wb");
    m_Channels = channels;
    m_Rate     = rate;
    m_Frames   = 0;

    if (m_File) {
        this->header();
    }

    return m_File != nullptr;
}

/* A WAV of 32 bit floats : its sizes are written again each second, it can be played while it grows */
void AudioDump::header()
{
    uint32_t data = static_cast<uint32_t>(m_Frames * m_Channels * 4);
    uint32_t value;
    uint16_t half;
    long at = ftell(m_File);

    fseek(m_File, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, m_File);
    value = 36 + data;
    fwrite(&value, 4, 1, m_File);
    fwrite("WAVEfmt ", 1, 8, m_File);
    value = 16;
    fwrite(&value, 4, 1, m_File);
    half = 3; /* IEEE float */
    fwrite(&half, 2, 1, m_File);
    half = static_cast<uint16_t>(m_Channels);
    fwrite(&half, 2, 1, m_File);
    value = static_cast<uint32_t>(m_Rate);
    fwrite(&value, 4, 1, m_File);
    value = static_cast<uint32_t>(m_Rate * m_Channels * 4);
    fwrite(&value, 4, 1, m_File);
    half = static_cast<uint16_t>(m_Channels * 4);
    fwrite(&half, 2, 1, m_File);
    half = 32;
    fwrite(&half, 2, 1, m_File);
    fwrite("data", 1, 4, m_File);
    fwrite(&data, 4, 1, m_File);

    if (at > 44) {
        fseek(m_File, at, SEEK_SET);
    }
    fflush(m_File);
}

void AudioDump::write(const float *interleaved, size_t frames)
{
    if (!m_File) {
        return;
    }

    fwrite(interleaved, sizeof(float), frames * m_Channels, m_File);
    this->wrote(frames);
}

void AudioDump::writePlanar(float *const *channels, size_t frames)
{
    if (!m_File) {
        return;
    }

    for (size_t i = 0; i < frames; i++) {
        for (int c = 0; c < m_Channels; c++) {
            fwrite(&channels[c][i], sizeof(float), 1, m_File);
        }
    }
    this->wrote(frames);
}

void AudioDump::wrote(size_t frames)
{
    uint64_t before = m_Frames;

    m_Frames += frames;

    if (before / m_Rate != m_Frames / m_Rate) {
        this->header();
    }
}

void AudioDump::close()
{
    if (m_File) {
        this->header();
        fclose(m_File);
        m_File = nullptr;
    }
}
// }}}

// {{{ InputProcessing
/*
    What is played until a little after what is heard at the end of a block is
    given before the block : the echo always comes after what makes it, by
    this margin and by what the latencies the devices tell are wrong by.
*/
static constexpr double kEchoMargin = 0.03;

struct InputProcessing::Impl
{
    rtc::scoped_refptr<webrtc::AudioProcessing> m_Apm;
    /* One channel each, and pointers to them */
    std::vector<std::vector<float>> m_Capture;
    std::vector<float *> m_CapturePtrs;
    std::vector<std::vector<float>> m_Render;
    std::vector<float *> m_RenderPtrs;
    std::vector<float> m_Out;

    /*
        NIDIUM_AUDIO_DUMP (see AudioDump) : what the microphone heard before the
        processing, what was given as the echo, and a line per block, to look at
        the processing afterwards (what came out is the -heard.wav of AudioCapture)
    */
    std::string m_DumpBase;
    AudioDump m_DumpRaw;
    AudioDump m_DumpEcho;
    FILE *m_DumpLog      = nullptr;
    uint64_t m_Blocks    = 0;
    uint64_t m_RefBlocks = 0;
    /* What feedEcho() found for the last block : the frame heard, and what was written */
    double m_Heard     = 0;
    uint64_t m_Written = 0;

    ~Impl()
    {
        if (m_DumpLog) {
            fclose(m_DumpLog);
        }
    }
};

InputProcessing::InputProcessing(int channels,
                                 int rate,
                                 const Options &options,
                                 const std::string &dump)
    : m_Impl(new Impl()), m_Channels(channels), m_Rate(rate),
      m_BlockFrames(rate / 100), m_Echo(options.echoCancellation),
      m_Pending(static_cast<size_t>(rate / 100) * channels)
{
    webrtc::AudioProcessing::Config config;

    config.echo_canceller.enabled     = options.echoCancellation;
    config.echo_canceller.mobile_mode = false;
    config.noise_suppression.enabled  = options.noiseSuppression;
    /* Not more : speech recognition loses more to a voice that is worn than to some noise */
    config.noise_suppression.level
        = webrtc::AudioProcessing::Config::NoiseSuppression::kModerate;
    config.gain_controller2.enabled                  = options.autoGainControl;
    config.gain_controller2.adaptive_digital.enabled = options.autoGainControl;
    config.high_pass_filter.enabled                  = options.any();

    m_Impl->m_Apm = webrtc::AudioProcessingBuilder().SetConfig(config).Create();

    m_Impl->m_Capture.assign(channels, std::vector<float>(m_BlockFrames));
    for (auto &channel : m_Impl->m_Capture) {
        m_Impl->m_CapturePtrs.push_back(channel.data());
    }
    m_Impl->m_Out.resize(static_cast<size_t>(m_BlockFrames) * channels);

    if (!dump.empty()) {
        m_Impl->m_DumpBase = dump;
        m_Impl->m_DumpRaw.open(dump + "-raw.wav", rate, channels);
        m_Impl->m_DumpLog = fopen((dump + ".txt").c_str(), "w");

        if (m_Impl->m_DumpLog) {
            fprintf(m_Impl->m_DumpLog,
                    "capture %d Hz, %d channels, echo %d, noise %d, gain %d\n",
                    rate, channels, options.echoCancellation,
                    options.noiseSuppression, options.autoGainControl);
        }
    }

    if (m_Echo) {
        EchoReference::Get().listen(true);
    }
}

InputProcessing::~InputProcessing()
{
    if (m_Echo) {
        EchoReference::Get().listen(false);
    }
}

void InputProcessing::process(const float *in,
                              int frames,
                              double latency,
                              Output output,
                              void *user)
{
    int64_t now = EchoReference::Now();
    int done    = 0;

    while (done < frames) {
        size_t take
            = std::min(static_cast<size_t>(frames - done),
                       static_cast<size_t>(m_BlockFrames) - m_PendingFrames);

        memcpy(&m_Pending[m_PendingFrames * m_Channels],
               in + static_cast<size_t>(done) * m_Channels,
               take * m_Channels * sizeof(float));
        m_PendingFrames += take;
        done += static_cast<int>(take);

        if (m_PendingFrames < static_cast<size_t>(m_BlockFrames)) {
            break;
        }

        m_PendingFrames = 0;

        if (m_Echo) {
            /* When the last frame of the block was heard by the microphone */
            this->feedEcho(
                now
                - static_cast<int64_t>(
                    (latency + static_cast<double>(frames - done) / m_Rate)
                    * 1000000));
        }

        if (m_Impl->m_DumpLog) {
            m_Impl->m_DumpRaw.write(m_Pending.data(), m_BlockFrames);
            /* The block, how many blocks of the echo were given before it, the latency told */
            fprintf(m_Impl->m_DumpLog,
                    "block %llu ref %llu latency %.4f at %lld heard %.1f "
                    "written %llu\n",
                    static_cast<unsigned long long>(m_Impl->m_Blocks++),
                    static_cast<unsigned long long>(m_Impl->m_RefBlocks),
                    latency, static_cast<long long>(now), m_Impl->m_Heard,
                    static_cast<unsigned long long>(m_Impl->m_Written));
        }

        for (int i = 0; i < m_BlockFrames; i++) {
            for (int c = 0; c < m_Channels; c++) {
                m_Impl->m_Capture[c][i]
                    = m_Pending[static_cast<size_t>(i) * m_Channels + c];
            }
        }

        webrtc::StreamConfig config(m_Rate, m_Channels);

        m_Impl->m_Apm->ProcessStream(m_Impl->m_CapturePtrs.data(), config,
                                     config, m_Impl->m_CapturePtrs.data());

        float *out = m_Impl->m_Out.data();

        for (int i = 0; i < m_BlockFrames; i++) {
            for (int c = 0; c < m_Channels; c++) {
                *out++ = m_Impl->m_Capture[c][i];
            }
        }

        output(user, m_Impl->m_Out.data(), m_BlockFrames);
    }
}

/*
    By how much the output is made faster for WebRTC, which takes blocks of 10 ms :
    1 at 44100 or 48000 Hz, 2 at 22050 Hz (10 ms aren't a number of its frames).
    0 when it can't be.
*/
static int InputProcessing_Factor(int rate)
{
    for (int factor = 1; factor <= 8; factor++) {
        if ((rate * factor) % 100 == 0) {
            return factor;
        }
    }

    return 0;
}

void InputProcessing::feedEcho(int64_t heard)
{
    EchoReference &reference = EchoReference::Get();
    EchoReference::Format format;
    double frame;

    if (!reference.heardAt(heard, &frame, &format)) {
        return;
    }

    int factor = InputProcessing_Factor(format.rate);

    m_Impl->m_Heard   = frame;
    m_Impl->m_Written = reference.written();

    if (factor == 0) {
        m_Following = false;
        return;
    }

    /* A block for WebRTC, and how many frames of the output it is (220.5 at 22050 Hz) */
    int blockFrames = format.rate * factor / 100;
    double step     = 1.0 / factor;
    double span     = blockFrames * step;
    double target   = frame + kEchoMargin * format.rate;
    /* What isn't written yet can't be given */
    double until = std::min(std::max(target, 0.0),
                            static_cast<double>(reference.written()));

    if (until < span + 2) {
        return;
    }

    if (!m_Following || format.generation != m_Generation) {
        m_Following   = true;
        m_Generation  = format.generation;
        m_RefChannels = format.channels;
        m_RefRate     = format.rate * factor;

        if (m_Impl->m_DumpLog) {
            /* A file for each output the echo comes from */
            m_Impl->m_DumpEcho.open(m_Impl->m_DumpBase + "-echo-"
                                        + std::to_string(m_Generation) + ".wav",
                                    m_RefRate, m_RefChannels);
            fprintf(m_Impl->m_DumpLog,
                    "echo %d Hz, %d channels, from frame %.1f\n", m_RefRate,
                    m_RefChannels, std::floor(until - span - 1));
        }
        m_Position    = std::floor(until - span - 1);
        m_RefBlock.resize((static_cast<size_t>(span) + 3) * m_RefChannels);
        m_Impl->m_Render.assign(m_RefChannels, std::vector<float>(blockFrames));
        m_Impl->m_RenderPtrs.clear();
        for (auto &channel : m_Impl->m_Render) {
            m_Impl->m_RenderPtrs.push_back(channel.data());
        }
    }

    /* More than a second apart (the output stopped for a while) : from what is heard now */
    if (std::abs(until - m_Position) > format.rate) {
        m_Position = std::floor(until - span - 1);
    }

    webrtc::StreamConfig config(m_RefRate, m_RefChannels);
    bool again = true;

    for (;;) {
        /* The frames of the output this block is made of, the one after the last included */
        uint64_t from = static_cast<uint64_t>(m_Position);
        size_t count
            = static_cast<size_t>(m_Position + (blockFrames - 1) * step) - from
              + 2;

        if (from + count > until) {
            break;
        }

        long got = reference.read(from, m_RefBlock.data(), count);

        /* Written over : too late for these, from what is heard now */
        if (got < 0 && again) {
            again      = false;
            m_Position = std::floor(until - span - 1);
            continue;
        }

        /* Not played yet */
        if (got < static_cast<long>(count)) {
            break;
        }

        /* Between two frames when the output is made faster */
        for (int i = 0; i < blockFrames; i++) {
            double at      = m_Position + i * step - static_cast<double>(from);
            size_t j       = static_cast<size_t>(at);
            float frac     = static_cast<float>(at - j);
            const float *a = &m_RefBlock[j * m_RefChannels];
            const float *b = a + m_RefChannels;

            for (int c = 0; c < m_RefChannels; c++) {
                m_Impl->m_Render[c][i] = a[c] + (b[c] - a[c]) * frac;
            }
        }

        if (m_Impl->m_DumpLog) {
            m_Impl->m_DumpEcho.writePlanar(m_Impl->m_RenderPtrs.data(),
                                           blockFrames);
            m_Impl->m_RefBlocks++;
        }

        m_Impl->m_Apm->ProcessReverseStream(m_Impl->m_RenderPtrs.data(), config,
                                            config,
                                            m_Impl->m_RenderPtrs.data());
        m_Position += span;
    }
}
// }}}

} // namespace AV
} // namespace Nidium
