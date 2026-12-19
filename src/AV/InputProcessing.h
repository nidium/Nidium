/*
   Copyright 2026 Malloc SAS. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef av_inputprocessing_h__
#define av_inputprocessing_h__

#include <stddef.h>
#include <stdint.h>

#include <stdio.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace Nidium {
namespace AV {

// {{{ EchoReference
/*
    What the speakers play, for the microphones that remove it (InputProcessing) :
    the callback of the output device writes here what it gives to the device,
    with when it will be heard, while a microphone listens. One for the process,
    as there is one graph that plays. Its frames are counted from the first one
    written ; up to two channels are kept (the first two of the output).
*/
class EchoReference
{
public:
    static EchoReference &Get();

    /* A microphone starts or stops listening. Not from a callback of a device */
    void listen(bool listening);
    bool listened() const
    {
        return m_Listeners.load(std::memory_order_relaxed) > 0;
    }

    /*
        The output device : |frames| interleaved frames of |channels| at |rate|,
        the first one heard |latency| seconds after |at| (microseconds of
        Now()). Only while listened(), by one thread at a time.
    */
    void write(const float *in,
               int frames,
               int channels,
               int rate,
               int64_t at,
               double latency);

    struct Format
    {
        int channels;
        int rate;
        /* Another one when the output changed : what was before doesn't go with what comes */
        uint32_t generation;
    };

    /*
        The frame heard at |time| (microseconds of Now()), from the last write :
        it can be one that isn't written yet. False when nothing was written.
    */
    bool heardAt(int64_t time, double *frame, Format *format);

    /* One past the last frame written */
    uint64_t written() const
    {
        return m_Written.load(std::memory_order_acquire);
    }

    /*
        Copies the frames from |from| (|count| of them at most, interleaved) :
        how many were there. -1 when they were overwritten (who reads is too late).
    */
    long read(uint64_t from, float *out, size_t count);

    /* The clock of the times above */
    static int64_t Now();

    /* Frames kept */
    static constexpr size_t kFrames = 1 << 17;

private:
    EchoReference() = default;

    std::atomic<int> m_Listeners{ 0 };
    /* kFrames * 2 floats, made by the first listen() */
    std::atomic<float *> m_Ring{ nullptr };
    std::atomic<uint64_t> m_Written{ 0 };

    /* The last write, read together (m_Seq is odd while it changes) */
    std::atomic<uint32_t> m_Seq{ 0 };
    std::atomic<uint64_t> m_LastFrame{ 0 };
    std::atomic<int64_t> m_LastHeard{ 0 };
    std::atomic<int> m_Channels{ 0 };
    std::atomic<int> m_Rate{ 0 };
    std::atomic<uint32_t> m_Generation{ 0 };
};
// }}}

// {{{ AudioDump
/*
    NIDIUM_AUDIO_DUMP=<directory> : each microphone that is opened writes there
    what the application gets (mic-<pid>-<n>-heard.wav), and with processing
    what the microphone heard before it (-raw.wav), what was given as the echo
    (-echo-<n>.wav) and a line per block of 10 ms (.txt). To listen to and to
    look at afterwards, not for a release : the files are written by the thread
    of the device.
*/
class AudioDump
{
public:
    /* Where the files of a microphone go, without their end. Empty when NIDIUM_AUDIO_DUMP isn't set */
    static std::string Base();

    AudioDump() = default;
    ~AudioDump();
    AudioDump(const AudioDump &)            = delete;
    AudioDump &operator=(const AudioDump &) = delete;

    bool open(const std::string &path, int rate, int channels);
    void write(const float *interleaved, size_t frames);
    void writePlanar(float *const *channels, size_t frames);
    void close();

private:
    void header();
    void wrote(size_t frames);

    FILE *m_File      = nullptr;
    int m_Channels    = 0;
    int m_Rate        = 0;
    uint64_t m_Frames = 0;
};
// }}}

// {{{ InputProcessing
/*
    What a microphone hears, made better for voices with the audio processing of
    WebRTC : the echo of what the speakers play removed (EchoReference), the
    noise, the level. Used by the thread of the device, 10 ms at a time.
*/
class InputProcessing
{
public:
    struct Options
    {
        bool echoCancellation = false;
        bool noiseSuppression = false;
        bool autoGainControl  = false;

        bool any() const
        {
            return echoCancellation || noiseSuppression || autoGainControl;
        }
    };

    /* What is done with a block that is ready : |frames| interleaved frames */
    typedef void (*Output)(void *user, const float *block, int frames);

    /* |rate| must be a multiple of 100 (blocks of 10 ms). |dump| : see AudioDump */
    InputProcessing(int channels,
                    int rate,
                    const Options &options,
                    const std::string &dump = std::string());
    ~InputProcessing();

    InputProcessing(const InputProcessing &)            = delete;
    InputProcessing &operator=(const InputProcessing &) = delete;

    static bool CanProcess(int rate)
    {
        return rate % 100 == 0;
    }

    /*
        The thread of the device : |frames| interleaved frames, the last of them
        heard |latency| seconds ago. Each block of 10 ms that is whole goes to
        |output|.
    */
    void process(const float *in,
                 int frames,
                 double latency,
                 Output output,
                 void *user);

private:
    struct Impl;

    void feedEcho(int64_t heard);

    std::unique_ptr<Impl> m_Impl;
    const int m_Channels;
    const int m_Rate;
    const int m_BlockFrames;
    const bool m_Echo;

    /* What came and isn't a whole block yet */
    std::vector<float> m_Pending;
    size_t m_PendingFrames = 0;

    /*
        What the speakers play, for the echo : the frame of the output the next
        block starts at, of which generation, and the rate WebRTC is told (made
        faster when 10 ms of the output aren't a number of frames)
    */
    bool m_Following      = false;
    double m_Position     = 0;
    uint32_t m_Generation = 0;
    int m_RefChannels     = 0;
    int m_RefRate         = 0;
    std::vector<float> m_RefBlock;
};
// }}}

} // namespace AV
} // namespace Nidium

#endif
