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
#include <vector>

#include <ape_netlib.h>
#include "Core/SharedMessages.h"

#include "AV.h"

namespace Nidium {
namespace AV {

#define SPAM(a) (void)0

#define NIDIUM_AUDIO_CHECK_EXIT_THREAD \
    if (audio->m_ThreadShutdown) {     \
        SPAM(("Exiting\n"));           \
        return NULL;                   \
    }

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
        STEREO_ENHANCER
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
        How many times the device asked for sound and got less than it
        wanted while a source was playing : each one is a gap that was
        heard.
    */
    uint64_t getUnderruns();
    /* The library that plays the sound, see AudioOutput */
    static const char *getBackend();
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
    float m_volume;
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
    /* A source was playing at the last round */
    std::atomic<bool> m_Feeding{ false };
    std::atomic<uint64_t> m_Underruns{ 0 };
    bool m_QueueFreeLock;
    bool m_SharedMsgFlush;
    bool m_ThreadShutdown;
    AudioSources *m_Sources;

    void readMessages();
    void readMessages(bool flush);
    void processQueue();
    bool canWriteFrame();

    inline bool haveSourceActive(bool excludeExternal);
    /* Called by the device, see AudioOutput */
    static void OutputCallback(void *user, float *out, int frames);
};

} // namespace AV
} // namespace Nidium

#endif
