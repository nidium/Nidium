/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef av_audio_h__
#define av_audio_h__

#include <stdint.h>
#include <pthread.h>

#include <atomic>
#include <string>
#include <vector>

#include <ape_netlib.h>
#include "Core/SharedMessages.h"

#include "AV.h"
#include "AudioDevice.h"

namespace Nidium {
namespace AV {

#define SPAM(a) (void)0

class AudioSource;
class AudioOutput;
class RingBuffer;
class AudioNode;
class AudioNodeTarget;
class NodeLink;
typedef void (*AudioMessageCallback)(void *custom);

class Audio
{
public:
    Audio(ape_global *net,
          unsigned int bufferSize = 0,
          unsigned int channels = 2,
          unsigned int sampleRate = 44100);

    friend class Video;
    friend class AudioSource;
    friend class AudioSourceCustom;

    enum SampleFormat
    {
        FLOAT32 = sizeof(float),
        DOUBLE  = sizeof(double),
        INT32   = sizeof(int32_t),
        INT24   = sizeof(int),
        INT16   = sizeof(int16_t),
        UINT8   = sizeof(uint8_t)
    };

    enum Node
    {
        SOURCE,
        GAIN,
        TARGET,
        CUSTOM,
        CUSTOM_SOURCE,
        REVERB,
        DELAY,
        STEREO_ENHANCER,
        ANALYSER
    };

    struct CallbackMessage
    {
        AudioMessageCallback m_Cbk;
        void *m_Custom;
        CallbackMessage(AudioMessageCallback cbk, void *custom)
            : m_Cbk(cbk), m_Custom(custom)
        {
        }
    };

    ape_global *m_Net;

    AudioParameters *m_OutputParameters;
    Core::SharedMessages *m_SharedMsg;
    AudioNodeTarget *m_Output;

    static void *queueThread(void *args);
    void bufferData();
    /* Starts the output device. 0 when it plays */
    int openOutput();
    /*
        Plays on this device (an id of AudioDevice, nothing for the default
        one), now or once the output is opened. The graph goes on ; the one
        there was is kept when this one can't be opened.
    */
    AudioError setOutputDevice(const std::string &device);
    const std::string &getOutputDevice() const
    {
        return m_DeviceId;
    }
    AudioNode *addSource(AudioNode *source, bool externallyManaged);
    void removeSource(AudioSource *source);
    AudioNode *createNode(Audio::Node node, int input, int ouput);
    bool connect(NodeLink *output, NodeLink *input);
    bool disconnect(NodeLink *output, NodeLink *input);
    /* For the nodes : they tell when they come, go, and when their wires change */
    void addNode(AudioNode *node);
    void removeNode(AudioNode *node);
    void updateGraph();
    void setVolume(float volume);
    float getVolume();
    /*
        Seconds between a block of the graph and its sound : what waits
        for the device, and what the device says it takes.
    */
    double getLatency();
    /*
        Which frame is heard now, counted from the first one the graph gave
        to the output (m_FramesQueued counts them) : what the device took,
        where it is in what it took last, minus what it says it needs to
        play it. It moves with the time, not with the callbacks of the
        device : a source tells from it what is heard of its file, see
        AudioSource::getClock(). Any thread.
    */
    double getHeardFrame();
    /* The frames the graph gave to the output (queue thread) */
    std::atomic<uint64_t> m_FramesQueued{ 0 };
    /*
        How many times the device asked for sound and got less than it
        wanted while a source was playing : each one is a gap that was
        heard.
    */
    uint64_t getUnderruns();
    /* The library that plays the sound, see AudioOutput::name() */
    const char *getBackend();
    void wakeup(bool block = true);
    void shutdown();
    void lockSources();
    void unlockSources();
    void lockQueue();
    void unlockQueue();
    void postMessage(AudioMessageCallback cbk, void *custom);
    void postMessage(AudioMessageCallback cbk, void *custom, bool block);

    ~Audio();

private:
    struct AudioSources
    {
        AudioNode *curr;
        bool externallyManaged;

        AudioSources *next;
        AudioSources *prev;
    };

    /* The device. Null when the system has none */
    AudioOutput *m_Device;
    bool m_DeviceOpened = false;
    std::string m_DeviceId;
    AudioError openDevice(const std::string &device);
    /* What the device says it takes, kept for a moment (see deviceLatency()) */
    double deviceLatency();
    std::atomic<double> m_DeviceLatency{ 0 };
    std::atomic<int64_t> m_DeviceLatencyAt{ 0 };
    /* The members below that are atomic are set by one thread and read by others */
    std::atomic<float> m_volume;
    /* NIDIUM_MUTE is set : the graph runs as usual, what goes out is silence */
    bool m_Muted = false;
    pthread_t m_ThreadQueue;
    NIDIUM_PTHREAD_VAR_DECL(m_QueueHaveData)
    NIDIUM_PTHREAD_VAR_DECL(m_QueueHaveSpace)
    NIDIUM_PTHREAD_VAR_DECL(m_QueueMessagesFlushed)
    pthread_mutex_t m_ShutdownLock, m_RecurseLock, m_SourcesLock;
    /* What goes to the device : interleaved samples, written by the queue thread */
    RingBuffer *m_rBufferOut;
    /* One block, interleaved, on its way there */
    float *m_Block = nullptr;
    /* One channel of a block, to sum what comes to an input */
    float *m_Scratch = nullptr;
    /* Every node, and the ones a round goes through, in order : see updateGraph() */
    std::vector<AudioNode *> m_Nodes;
    std::vector<AudioNode *> m_Order;
    /* The most frames the device asked for at once */
    std::atomic<int> m_PeriodFrames{ 0 };
    /* A source was playing at the last round. Only for the queue thread */
    bool m_Playing = false;
    /*
        The device has what it needs since a source plays : it's an underrun
        when it runs out. Not before, the first blocks are still being made.
    */
    std::atomic<bool> m_Feeding{ false };
    std::atomic<uint64_t> m_Underruns{ 0 };
    /*
        What the device took : the frames before its last callback, the ones
        of that callback and its time (microseconds). Written by the
        callback only ; m_PlayedSeq is odd while it does, and has another
        value afterwards, so that who reads them knows they go together.
    */
    std::atomic<uint32_t> m_PlayedSeq{ 0 };
    std::atomic<uint64_t> m_PlayedBefore{ 0 };
    std::atomic<int> m_PlayedCount{ 0 };
    std::atomic<int64_t> m_PlayedAt{ 0 };
    std::atomic<bool> m_QueueFreeLock;
    std::atomic<bool> m_SharedMsgFlush;
    std::atomic<bool> m_ThreadShutdown;
    AudioSources *m_Sources;

    void readMessages();
    void readMessages(bool flush);
    void processQueue();
    bool canWriteFrame();
    /* The time between two callbacks of the device, or the one of a block when it's longer */
    double getPeriod() const;

    inline bool haveSourceActive(bool excludeExternal);
    /* Called by the device, see AudioOutput */
    static void OutputCallback(void *user, float *out, int frames);
};

} // namespace AV
} // namespace Nidium

#endif
