/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Audio.h"

#include <atomic>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>
#include <pthread.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#include <AudioToolbox/AudioWorkInterval.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#endif
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/socket.h>

#include <algorithm>
#include <chrono>

#include "AudioOutput.h"
#include "RingBuffer.h"

extern "C" {
#include "libavformat/avformat.h"
}

#include "AudioNodeAnalyser.h"
#include "InputProcessing.h"
#include "AudioNodeGain.h"
#include "AudioNodeDelay.h"

using Nidium::Core::SharedMessages;

namespace Nidium {
namespace AV {

// {{{ The session of the application
static std::atomic<int> g_SessionType{ AudioOutput::kSession_Auto };

void AudioOutput::SetSessionType(SessionType type)
{
    g_SessionType = type;
    AudioOutput::ApplySession();
}

AudioOutput::SessionType AudioOutput::GetSessionType()
{
    return static_cast<SessionType>(g_SessionType.load());
}
// }}}

#ifdef __APPLE__
// {{{ DeadlineThread
/*
    The thread that makes what the device plays, for macOS and iOS : it has
    to be done before the next callback of the device. A priority says it goes
    first, not when it has to be done : a thread that works a millisecond
    from time to time is then given a slow core at a low frequency. With a
    time constraint it's scheduled for its deadline, and a work interval tells
    when each round starts and ends, which is what the frequency of the core
    follows.
*/
class DeadlineThread
{
public:
    DeadlineThread()
    {
        mach_timebase_info_data_t base;

        mach_timebase_info(&base);
        m_TicksPerSecond = 1e9 * base.denom / base.numer;

        m_Interval = AudioWorkIntervalCreate("nidium-audio", OS_CLOCK_MACH_ABSOLUTE_TIME, nullptr);
        if (m_Interval && os_workgroup_join(m_Interval, &m_Token) != 0) {
            os_release(m_Interval);
            m_Interval = nullptr;
        }
    }

    ~DeadlineThread()
    {
        this->finish();

        if (m_Interval) {
            os_workgroup_leave(m_Interval, &m_Token);
            os_release(m_Interval);
        }
    }

    /* A round, that has |seconds| to be done. Nothing when it's started already */
    void start(double seconds)
    {
        if (m_Started) {
            return;
        }

        uint64_t ticks = seconds * m_TicksPerSecond;

        if (ticks != m_Period) {
            this->setPeriod(ticks);
        }

        if (m_Interval) {
            uint64_t now = mach_absolute_time();

            m_Started = os_workgroup_interval_start(m_Interval, now, now + ticks, nullptr) == 0;
        }
    }

    void finish()
    {
        if (m_Started) {
            /* It only fails when it isn't started */
            int error = os_workgroup_interval_finish(m_Interval, nullptr);

            static_cast<void>(error);
            m_Started = false;
        }
    }

private:
    void setPeriod(uint64_t ticks)
    {
        thread_time_constraint_policy_data_t policy;
        /* The kernel takes 50 ms at most */
        uint64_t most = 0.05 * m_TicksPerSecond;

        policy.period      = ticks;
        policy.computation = std::min(ticks / 2, most);
        policy.constraint  = ticks;
        policy.preemptible = TRUE;

        /* (refused : the thread keeps the priority it has) */
        thread_policy_set(pthread_mach_thread_np(pthread_self()), THREAD_TIME_CONSTRAINT_POLICY,
                          reinterpret_cast<thread_policy_t>(&policy), THREAD_TIME_CONSTRAINT_POLICY_COUNT);

        m_Period = ticks;
    }

    double m_TicksPerSecond;
    uint64_t m_Period = 0;
    os_workgroup_interval_t m_Interval;
    os_workgroup_join_token_s m_Token;
    bool m_Started = false;
};
// }}}
#endif

// {{{ Audio
/* The most frames a device is expected to ask for at once */
#define MAX_PERIOD 16384

Audio::Audio(ape_global *n,
             unsigned int bufferSize,
             unsigned int channels,
             unsigned int sampleRate)
    : m_Net(n), m_Output(NULL), m_Device(NULL), m_volume(1),
      m_QueueFreeLock(false), m_SharedMsgFlush(false),
      m_ThreadShutdown(false), m_Sources(NULL)
{
    const char *mute = getenv("NIDIUM_MUTE");

    m_Muted = mute != nullptr && mute[0] != '\0' && mute[0] != '0';

    NIDIUM_PTHREAD_VAR_INIT(&m_QueueHaveData);
    NIDIUM_PTHREAD_VAR_INIT(&m_QueueHaveSpace);
    NIDIUM_PTHREAD_VAR_INIT(&m_QueueMessagesFlushed);

    pthread_mutexattr_t mta;
    pthread_mutexattr_init(&mta);
    pthread_mutexattr_settype(&mta, PTHREAD_MUTEX_RECURSIVE);

    pthread_mutex_init(&m_SourcesLock, &mta);
    pthread_mutex_init(&m_RecurseLock, &mta);


    m_Device    = AudioOutput::Create();
    m_SharedMsg = new SharedMessages();

    if (channels == 0) channels = 2;

    if (sampleRate == 0) {
        /* The rate of the device : what is played isn't converted a second time */
        int rate = m_Device ? m_Device->deviceSampleRate() : 0;

        sampleRate = rate >= 22050 && rate <= 96000 ? rate : 44100;
    }

    /*
        In bytes, for one channel. By default a block is 1024 frames : about
        20 ms, which leaves time to the nodes written in JS. It has nothing
        to do with the device, which is asked for the latency of one block
        and does what it can.
    */
    int actualBufferSize = bufferSize ? bufferSize : 1024 * Audio::FLOAT32;

    m_OutputParameters = new AudioParameters(
        bufferSize, actualBufferSize, channels, Audio::FLOAT32, sampleRate);

    /* Room for what canWriteFrame() lets in, whatever the device asks for at once */
    int block = m_OutputParameters->m_FramesPerBuffer;

    m_rBufferOut = new RingBuffer(
        Audio::FLOAT32, static_cast<size_t>(MAX_PERIOD + 2 * block) * channels);
    m_Block = static_cast<float *>(
        calloc(static_cast<size_t>(block) * channels, Audio::FLOAT32));
    m_Scratch = static_cast<float *>(calloc(block, Audio::FLOAT32));

    pthread_create(&m_ThreadQueue, NULL, Audio::queueThread, this);
}

void *Audio::queueThread(void *args)
{
    Audio *audio = static_cast<Audio *>(args);

#ifdef __APPLE__
    /* It feeds the device : before what can wait */
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
    pthread_setname_np("nidium-audio");

    DeadlineThread deadline;
#endif

    while (true) {
        bool msgFlush = audio->m_SharedMsgFlush;
        /* The round stopped because the device has all it can take (else : the sources have nothing) */
        bool needSpace = false;

        audio->readMessages(msgFlush);

        if (msgFlush && audio->m_SharedMsgFlush) {
            audio->m_SharedMsgFlush = false;
            NIDIUM_PTHREAD_SIGNAL(&audio->m_QueueMessagesFlushed);
        }

        // Using a trylock because we don't want to wait for another thread to
        // finish working with the recurseLock for being able to read shared
        // messages.
        //
        // Example : For shutdown, we need to suspend the queue thread (using
        // Audio::lockQueue()) but we also need the ability to read
        // shared messages for shuting down various nodes.
        int lockErr = pthread_mutex_trylock(&audio->m_RecurseLock);

        if (lockErr == 0 && audio->m_Output != NULL && msgFlush != true) {
            if (audio->m_ThreadShutdown) {
                pthread_mutex_unlock(&audio->m_RecurseLock);
                break;
            }

            for (;;) {
                if (!audio->canWriteFrame()) {
                    needSpace = true;
                    break;
                } else if (audio->m_QueueFreeLock) {
                    usleep(500);
                    break;
                }

#ifdef __APPLE__
                deadline.start(audio->getPeriod());
#endif

                audio->processQueue();

                /* For the microphones that remove what is played : when it's heard */
                if (EchoReference::Get().listened()) {
                    audio->deviceLatency();
                }

                if (!audio->m_Output->m_Processed) {
                    break;
                }

                audio->m_Output->m_Processed = false;

                /* The block of the target node, interleaved, goes to the device */
                int frames   = audio->m_OutputParameters->m_FramesPerBuffer;
                int channels = audio->m_OutputParameters->m_Channels;
                /* NIDIUM_MUTE is applied by OutputCallback : what would be played is the echo to remove */
                float volume = audio->m_volume.load();
                float *out   = audio->m_Block;

                for (int i = 0; i < frames; i++) {
                    for (int j = 0; j < channels; j++) {
                        *out++ = audio->m_Output->m_Frames[j][i] * volume;
                    }
                }

                audio->m_rBufferOut->write(
                    audio->m_Block, static_cast<size_t>(frames) * channels);
                audio->m_FramesQueued.fetch_add(frames);
            }

            /* The device has all it can take : if it runs out from now on, it's an underrun */
            if (needSpace && audio->m_Playing) {
                audio->m_Feeding.store(true, std::memory_order_relaxed);
            }

#ifdef __APPLE__
            deadline.finish();
#endif
        }

        if (lockErr == 0) {
            pthread_mutex_unlock(&audio->m_RecurseLock);
        }

        if (audio->m_ThreadShutdown) break;

        if (needSpace) {
            SPAM(("Waiting for more space\n"));
            NIDIUM_PTHREAD_WAIT(&audio->m_QueueHaveSpace)
        } else {
            SPAM(("Waiting for more data\n"));
            NIDIUM_PTHREAD_WAIT(&audio->m_QueueHaveData)
        }

        if (audio->m_ThreadShutdown) break;

        SPAM(("Queue thead is now working shutdown=%d\n",
              audio->m_ThreadShutdown));
    }

    audio->readMessages(true);

    SPAM(("Exiting queueThread\n"));

    return NULL;
}
// }}}

// {{{ Messages
void Audio::readMessages()
{
    this->readMessages(false);
}

void Audio::readMessages(bool flush)
{
#define MAX_MSG_IN_ROW 1024
    SharedMessages::Message *msg;
    int nread = 0;
    while (((!flush && ++nread < MAX_MSG_IN_ROW) || flush)
           && (msg = m_SharedMsg->readMessage())) {
        switch (msg->event()) {
            case NIDIUM_AUDIO_NODE_CALLBACK: {
                AudioNode::CallbackMessage *cbkMsg
                    = static_cast<AudioNode::CallbackMessage *>(msg->dataPtr());
                cbkMsg->m_Cbk(cbkMsg->m_Node, cbkMsg->m_Custom);
                delete cbkMsg;
            } break;
            case NIDIUM_AUDIO_NODE_SET: {
                AudioNode::Message *nodeMsg
                    = static_cast<AudioNode::Message *>(msg->dataPtr());
                if (nodeMsg->m_Arg->m_Ptr == NULL) {
                    nodeMsg->m_Arg->m_Cbk(nodeMsg->m_Node, nodeMsg->m_Arg->m_Id,
                                          nodeMsg->m_Val, nodeMsg->m_Size);
                } else {
                    memcpy(nodeMsg->m_Arg->m_Ptr, nodeMsg->m_Val,
                           nodeMsg->m_Size);
                }

                delete nodeMsg;
            } break;
            case NIDIUM_AUDIO_CALLBACK:
                Audio::CallbackMessage *cbkMsg
                    = static_cast<Audio::CallbackMessage *>(msg->dataPtr());
                cbkMsg->m_Cbk(cbkMsg->m_Custom);
                delete cbkMsg;
                break;
        }
        delete msg;
    }
#undef MAX_MSG_IN_ROW
}
// }}}

/*
    One round : a block goes from every source to the target.

    Nothing is read before every source that plays has a block : the round
    would stop at the first node mixing a source that has none, and the
    blocks already read would be lost. The sources that don't play give
    silence, so a paused sound doesn't stop the ones it's mixed with.
*/
void Audio::processQueue()
{
    SPAM(("Process queue\n"));
    AudioSources *sources;
    bool playing = false;

    for (sources = m_Sources; sources != NULL; sources = sources->next) {
        AudioNode *source = sources->curr;

        if (source == NULL || !source->m_IsConnected) {
            continue;
        }

        if (!source->isReady()) {
            /* Its thread signals m_QueueHaveData once it has decoded more */
            return;
        }

        if (source->isPlaying()) {
            playing = true;
        }
    }

    m_Playing = playing;

    if (!playing) {
        m_Feeding.store(false, std::memory_order_relaxed);
        return;
    }

    for (AudioNode *node : m_Order) {
        if (!node->run(m_Scratch)) {
            return;
        }
    }
}

/*
    The wires changed, or a node went (with the queue locked) : which nodes
    are processed, and in which order. A node is, when samples can come to
    it from a source and go from it to a target : one that isn't fed
    anymore must not be mixed by the next one, its last block would be
    played again and again.
*/
void Audio::updateGraph()
{
    std::vector<AudioNode *> seen;

    for (AudioNode *node : m_Nodes) {
        seen.clear();
        bool fed = node->reaches(true, seen);

        seen.clear();
        node->m_IsConnected = fed && node->reaches(false, seen);
        node->m_Processed   = false;
    }

    m_Order.clear();
    seen.clear();

    for (AudioNode *node : m_Nodes) {
        if (node->m_IsConnected) {
            node->order(m_Order, seen);
        }
    }
}

void Audio::addNode(AudioNode *node)
{
    this->lockQueue();
    m_Nodes.push_back(node);
    this->unlockQueue();
}

void Audio::removeNode(AudioNode *node)
{
    this->lockQueue();

    auto at = std::find(m_Nodes.begin(), m_Nodes.end(), node);

    if (at != m_Nodes.end()) {
        m_Nodes.erase(at);
    }

    this->updateGraph();
    this->unlockQueue();
}

int Audio::openOutput()
{
    if (m_Device == nullptr) {
        ndm_log(NDM_LOG_ERROR, "Audio", "No audio output");
        return 1;
    }

    if (m_DeviceOpened) {
        return 0;
    }

    /* One that was chosen and isn't there anymore : better the default one than silence */
    if (this->openDevice(m_DeviceId) != AudioError::kNone
        && (m_DeviceId.empty() || this->openDevice("") != AudioError::kNone)) {
        return 2;
    }

    m_DeviceOpened = true;
    m_DeviceLatencyAt.store(0);

    return 0;
}

AudioError Audio::openDevice(const std::string &device)
{
    return m_Device->open(device, m_OutputParameters->m_Channels,
                          m_OutputParameters->m_SampleRate,
                          m_OutputParameters->m_FramesPerBuffer,
                          &Audio::OutputCallback, this);
}

AudioError Audio::setOutputDevice(const std::string &device)
{
    AudioError error = AudioError::kNone;

    if (device == m_DeviceId) {
        return error;
    }

    /* Before anything stops. ALSA has an empty list while the device plays : opening it tells, then */
    if (!device.empty()) {
        std::vector<AudioDevice> list = AudioDevice::List(false);

        if (!list.empty()
            && std::none_of(list.begin(), list.end(),
                            [&](const AudioDevice &known) { return known.id == device; })) {
            return AudioError::kNotFound;
        }
    }

    /* What waits in the ring buffer is played by the next one */
    if (error == AudioError::kNone && m_DeviceOpened) {
        m_Device->close();
        error = this->openDevice(device);

        if (error != AudioError::kNone && this->openDevice(m_DeviceId) != AudioError::kNone) {
            m_DeviceOpened = this->openDevice("") == AudioError::kNone;
        }
    }

    if (error == AudioError::kNone) {
        m_DeviceId = device;
    }

    /* Another device : its latency is asked again */
    m_DeviceLatencyAt.store(0);

    return error;
}

/*
    The device asks for |frames| frames : what the graph has ready, then
    silence. The queue thread is told there is room for more.
*/
/* Microseconds, on a clock that never goes back */
static int64_t Audio_Now()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

/*
    What the device says it takes, asked again a few times a second : the
    system may answer slowly (iOS, two properties of AVAudioSession : 0.3 ms
    on an iPhone), and the clocks of the sources and the analysers ask at
    each frame. It changes with the route (headphones), seldom.
*/
double Audio::deviceLatency()
{
    static constexpr int64_t kAge = 250000;

    if (!m_DeviceOpened) {
        return 0;
    }

    int64_t now = Audio_Now();
    int64_t at  = m_DeviceLatencyAt.load(std::memory_order_acquire);

    if (at != 0 && now - at < kAge) {
        return m_DeviceLatency.load(std::memory_order_relaxed);
    }

    double latency = m_Device->latency();

    m_DeviceLatency.store(latency, std::memory_order_relaxed);
    m_DeviceLatencyAt.store(now, std::memory_order_release);

    return latency;
}

void Audio::OutputCallback(void *user, float *out, int frames)
{
    Audio *audio = static_cast<Audio *>(user);
    size_t wanted
        = static_cast<size_t>(frames) * audio->m_OutputParameters->m_Channels;
    size_t got = audio->m_rBufferOut->read(out, wanted);

    /* See getHeardFrame() */
    uint32_t seq = audio->m_PlayedSeq.load(std::memory_order_relaxed);

    audio->m_PlayedSeq.store(seq + 1);
    audio->m_PlayedBefore.store(audio->m_PlayedBefore.load(std::memory_order_relaxed)
                                + audio->m_PlayedCount.load(std::memory_order_relaxed));
    audio->m_PlayedCount.store(
        static_cast<int>(got / audio->m_OutputParameters->m_Channels));
    audio->m_PlayedAt.store(Audio_Now());
    audio->m_PlayedSeq.store(seq + 2);

    if (frames > audio->m_PeriodFrames.load(std::memory_order_relaxed)) {
        audio->m_PeriodFrames.store(frames, std::memory_order_relaxed);
    }

    if (got < wanted) {
        memset(out + got, 0, (wanted - got) * sizeof(float));

        if (audio->m_Feeding.load(std::memory_order_relaxed)) {
            audio->m_Underruns.fetch_add(1, std::memory_order_relaxed);
        }
    }

    EchoReference &reference = EchoReference::Get();

    if (reference.listened()) {
        reference.write(out, frames, audio->m_OutputParameters->m_Channels,
                        audio->m_OutputParameters->m_SampleRate,
                        audio->m_PlayedAt.load(std::memory_order_relaxed),
                        audio->m_DeviceLatency.load(std::memory_order_relaxed));
    }

    if (audio->m_Muted) {
        memset(out, 0, wanted * sizeof(float));
    }

    NIDIUM_PTHREAD_SIGNAL(&audio->m_QueueHaveSpace);
}

bool Audio::haveSourceActive(bool excludeExternal)
{
    pthread_mutex_lock(&m_SourcesLock);
    AudioSources *sources = m_Sources;
    while (sources != NULL) {
        AudioNode *node = sources->curr;
        if (node != NULL
            && (!excludeExternal
                || (excludeExternal && !sources->externallyManaged))) {
            if (node->isActive()) {
                pthread_mutex_unlock(&m_SourcesLock);
                return true;
            }
        }
        sources = sources->next;
    }
    pthread_mutex_unlock(&m_SourcesLock);
    return false;
}

double Audio::getLatency()
{
    double queued = static_cast<double>(m_rBufferOut->readAvailable())
                    / m_OutputParameters->m_Channels
                    / m_OutputParameters->m_SampleRate;

    return queued + this->deviceLatency();
}

double Audio::getHeardFrame()
{
    uint64_t before;
    int64_t at;
    int count;

    for (;;) {
        uint32_t seq = m_PlayedSeq.load();

        if (seq & 1) {
            continue;
        }

        before = m_PlayedBefore.load();
        count  = m_PlayedCount.load();
        at     = m_PlayedAt.load();

        if (m_PlayedSeq.load() == seq) {
            break;
        }
    }

    if (at == 0) {
        /* The device never asked for anything */
        return 0;
    }

    /*
        The first frame of its last callback is heard a latency after it.
        Until then it's what it took before that is, and nothing after the
        last frame it took.
    */
    double since  = (Audio_Now() - at) / 1000000.0 - this->deviceLatency();
    double frames = since * m_OutputParameters->m_SampleRate;

    return static_cast<double>(before) + (frames > count ? count : frames);
}

AudioNode *Audio::addSource(AudioNode *source, bool externallyManaged)
{
    AudioSources *sources = new AudioSources();

    this->lockSources();
    this->lockQueue();

    sources->curr              = source;
    sources->externallyManaged = externallyManaged;
    sources->prev              = NULL;
    sources->next              = m_Sources;

    if (m_Sources != NULL) {
        m_Sources->prev = sources;
    }

    m_Sources = sources;

    this->unlockSources();
    this->unlockQueue();

    return sources->curr;
}

void Audio::removeSource(AudioSource *source)
{
    this->lockSources();
    this->lockQueue();

    AudioSources *sources = m_Sources;

    while (sources != NULL) {
        if (sources->curr != NULL && sources->curr == source) {

            if (sources->prev != NULL) {
                sources->prev->next = sources->next;
            } else {
                m_Sources = sources->next;
            }
            if (sources->next != NULL) {
                sources->next->prev = sources->prev;
            }

            delete sources;

            this->unlockSources();
            this->unlockQueue();

            return;
        }
        sources = sources->next;
    }

    this->unlockSources();
    this->unlockQueue();
}

AudioNode *Audio::createNode(Audio::Node node, int input, int output)
{
    try {
        switch (node) {
            case SOURCE: {
                AudioSource *source = new AudioSource(output, this, false);
                this->addSource(source, false);
                return source;
            } break;
            case CUSTOM_SOURCE: {
                AudioSourceCustom *source = new AudioSourceCustom(output, this);
                this->addSource(source, true);
                return source;
            } break;
            case GAIN:
                return new AudioNodeGain(input, output, this);
                break;
            case CUSTOM:
                return new AudioNodeCustom(input, output, this);
                break;
            case REVERB:
                return new AudioNodeReverb(input, output, this);
                break;
            case DELAY:
                return new AudioNodeDelay(input, output, this);
                break;
            case STEREO_ENHANCER:
                return new AudioNodeStereoEnhancer(input, output, this);
                break;
            case ANALYSER:
                return new AudioNodeAnalyser(input, output, this);
                break;
            case TARGET:
                if (m_Output == NULL) {
                    m_Output = new AudioNodeTarget(input, output, this);
                    return m_Output;
                }
                return NULL;
                break;
            default:
                break;
        }
    } catch (AudioNodeException *e) {
        throw;
    }

    return NULL;
}

uint64_t Audio::getUnderruns()
{
    return m_Underruns.load(std::memory_order_relaxed);
}

const char *Audio::getBackend()
{
    return m_Device ? m_Device->name() : AudioOutput::Backend();
}

/* |output| is an output of a node, |input| an input of another (or of the same) */
bool Audio::connect(NodeLink *output, NodeLink *input)
{
    return input->m_Node->queue(output, input);
}

bool Audio::disconnect(NodeLink *output, NodeLink *input)
{
    return input->m_Node->unqueue(output, input);
}

void Audio::setVolume(float volume)
{
    m_volume = volume;
}

float Audio::getVolume()
{
    return m_volume;
}

void Audio::wakeup(bool block)
{
    if (block) {
        m_SharedMsgFlush = true;
    }

    m_QueueFreeLock  = true;

    NIDIUM_PTHREAD_SIGNAL(&m_QueueHaveData);
    NIDIUM_PTHREAD_SIGNAL(&m_QueueHaveSpace);

    if (block) {
        NIDIUM_PTHREAD_WAIT(&m_QueueMessagesFlushed);
    }

    m_QueueFreeLock = false;
}

void Audio::shutdown()
{
    m_ThreadShutdown = true;

    NIDIUM_PTHREAD_SIGNAL(&m_QueueHaveData)
    NIDIUM_PTHREAD_SIGNAL(&m_QueueHaveSpace)

    pthread_join(m_ThreadQueue, NULL);
}

void Audio::lockQueue()
{
    m_QueueFreeLock = true;
    pthread_mutex_lock(&m_RecurseLock);
    m_QueueFreeLock = false;
}

void Audio::unlockQueue()
{
    pthread_mutex_unlock(&m_RecurseLock);

    /*
        The queue thread gives up its turn when it sees someone waiting for
        the lock, and then waits for data : nobody else would tell it to
        try again.
    */
    NIDIUM_PTHREAD_SIGNAL(&m_QueueHaveData);
}

void Audio::lockSources()
{
    pthread_mutex_lock(&m_SourcesLock);
}

void Audio::unlockSources()
{
    pthread_mutex_unlock(&m_SourcesLock);
}

void Audio::postMessage(AudioMessageCallback cbk, void *custom, bool block)
{
    m_SharedMsg->postMessage(
        static_cast<void *>(new CallbackMessage(cbk, custom)),
        NIDIUM_AUDIO_CALLBACK);

    if (block) {
        this->wakeup();
    }
}
void Audio::postMessage(AudioMessageCallback cbk, void *custom)
{
    this->postMessage(cbk, custom, false);
}

/*
    A block is written while what waits for the device is less than what it
    asks for at once (or a block, if that's more) and one block : a round
    that comes a period late is then not a gap. It's about two blocks of
    latency, which getLatency() counts.
*/
double Audio::getPeriod() const
{
    int frames = std::max(m_PeriodFrames.load(std::memory_order_relaxed), m_OutputParameters->m_FramesPerBuffer);

    return static_cast<double>(frames) / m_OutputParameters->m_SampleRate;
}

bool Audio::canWriteFrame()
{
    int channels  = m_OutputParameters->m_Channels;
    int block     = m_OutputParameters->m_FramesPerBuffer;
    int period    = m_PeriodFrames.load(std::memory_order_relaxed);
    size_t queued = m_rBufferOut->readAvailable() / channels;

    return queued < static_cast<size_t>((period > block ? period : block) + block)
           && m_rBufferOut->writeAvailable()
                  >= static_cast<size_t>(block) * channels;
}

Audio::~Audio()
{
    if (m_ThreadShutdown == false) {
        this->shutdown();
    }

    /* Its callback reads the ring buffer : it goes first */
    delete m_Device;

    free(m_Block);
    free(m_Scratch);
    delete m_OutputParameters;
    delete m_rBufferOut;
    delete m_SharedMsg;
}

} // namespace AV
} // namespace Nidium
