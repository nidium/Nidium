/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef av_audioinput_h__
#define av_audioinput_h__

#include <stdint.h>

#include <atomic>
#include <memory>
#include <string>

#include "AV/AudioDevice.h"
#include "AV/InputProcessing.h"
#include "Core/Messages.h"

namespace Nidium {
namespace AV {

class RingBuffer;

// {{{ AudioInput
/*
    Where sound comes from : a microphone, through the library that also plays
    the sound (AudioOutput.h), one file each. It has nothing to do with the
    graph : it works when nothing plays.
*/
class AudioInput
{
public:
    /*
        |frames| frames at |in|, interleaved floats between -1 and 1. Called by
        a thread of the system, which can't wait.
    */
    typedef void (*Callback)(void *user, const float *in, int frames);
    /* The device stopped by itself (unplugged...). Any thread */
    typedef void (*LostCallback)(void *user);

    /* The library behind |device| : the one of the system, or a test (see AudioInput.cpp) */
    static std::unique_ptr<AudioInput> Create(const std::string &device);
    /* The one of the system. Null when it can't be used */
    static std::unique_ptr<AudioInput> CreateSystem();
    /* The ones for the tests, which need neither a microphone nor a permission */
    static bool IsTest(const std::string &device);

    virtual ~AudioInput()
    {
    }

    /*
        Opens |device| (an id of AudioDevice, or nothing for the default one)
        and starts it. Once per object. It can take a second.
    */
    virtual AudioError open(const std::string &device,
                            int channels,
                            int sampleRate,
                            int latencyFrames,
                            Callback callback,
                            LostCallback lost,
                            void *user) = 0;

    /* The callback isn't called anymore once it returned */
    virtual void close() = 0;

    /* Seconds between a sound and the callback that has it. Not from the callback */
    virtual double latency() = 0;

    /*
        Asks the user if the application can listen, when the system wants it
        (macOS, the first time) : |done| is called once, by any thread, maybe
        before this returns.
    */
    static void RequestPermission(void (*done)(void *user, AudioError error),
                                  void *user);
};
// }}}

// {{{ AudioCapture
/*
    What a microphone hears, by blocks of the same size, for the thread of the
    loop : what the device gives waits here, and one message tells that there
    is something to read. A loop that is busy finds it all later, up to some
    seconds ; what doesn't fit is dropped, and counted.
*/
class AudioCapture
{
public:
    enum Event
    {
        kEvent_Data = 1,
        kEvent_Lost
    };

    /* |processing| : what is done to what is heard (the sample rate is a multiple of 100 then) */
    AudioCapture(int channels,
                 int sampleRate,
                 int blockFrames,
                 const Core::Messages::Handle &target,
                 const InputProcessing::Options &processing
                 = InputProcessing::Options());
    ~AudioCapture();

    AudioCapture(const AudioCapture &) = delete;
    AudioCapture &operator=(const AudioCapture &) = delete;

    /* Any thread, once */
    AudioError open(const std::string &device);
    void close();

    /* To call for each kEvent_Data, before read() */
    void told()
    {
        m_Told = false;
    }

    /* The next block, if it's whole : |block| has room for blockFrames * channels */
    bool read(float *block);

    /* Seconds between a sound and when it can be read (the processing included) */
    double latency();

    /* Frames that were lost because nobody read them in time */
    uint64_t dropped() const
    {
        return m_Dropped;
    }

private:
    static void OnData(void *user, const float *in, int frames);
    static void OnLost(void *user);
    /* What is heard, processed or not, for the thread of the loop */
    static void Store(void *user, const float *in, int frames);
    /* Asks the device again, not more than a few times a second (not from its callback) */
    void updateLatency();

    const int m_Channels;
    const int m_SampleRate;
    const int m_BlockFrames;
    const Core::Messages::Handle m_Target;
    std::unique_ptr<RingBuffer> m_Ring;
    std::unique_ptr<InputProcessing> m_Processing;
    /* What the application gets, with NIDIUM_AUDIO_DUMP */
    AudioDump m_Dump;
    std::unique_ptr<AudioInput> m_Input;
    /* What the device says it takes, for its callback, and when it was asked */
    std::atomic<double> m_Latency{ 0 };
    int64_t m_LatencyAt = 0;
    /* A message is on its way */
    std::atomic<bool> m_Told{ false };
    std::atomic<uint64_t> m_Dropped{ 0 };
};
// }}}

} // namespace AV
} // namespace Nidium

#endif
