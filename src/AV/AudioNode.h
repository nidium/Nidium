/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef av_audionode_h__
#define av_audionode_h__

#include <vector>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

#include <exception>
#include <atomic>
#include <condition_variable>
#include <mutex>

#include "AV.h"
#include "Audio.h"

#define NIDIUM_AUDIO_NODE_ARGS_SIZE 32
#define NIDIUM_AUDIO_NODE_WIRE_SIZE 256
#define NIDIUM_AUDIO_NODE_CHANNEL_SIZE 32

struct AVFormatContext;
struct AVCodecContext;
struct AVDictionary;
struct AVPacket;
struct AVFrame;
struct SwrContext;

namespace Nidium {
namespace AV {

class AudioNode;

enum ArgType
{
    INT,
    DOUBLE
};

// {{{ NodeIO
/*
    One end of a wire : the node at the other end and its channel. The frame
    of that channel is read from the node each time (frame()) : it changes
    when the graph does.
*/
struct NodeIO
{
    AudioNode *m_Node;
    bool m_Feedback;
    int m_Channel;
    NodeIO(AudioNode *node, int channel)
        : m_Node(node), m_Feedback(false), m_Channel(channel){};

    inline float *frame() const;
};
// }}}

// {{{ Event
struct NodeEvent
{
    float **data;
    unsigned long size;
    void *custom;
};
// }}}

// {{{ NodeLink
class NodeLink
{
public:
    enum Type
    {
        kNodeLink_Input,
        kNodeLink_Output
    };

    int m_Count;
    int m_Channel;
    bool m_HaveFeedback;
    AudioNode *m_Node;
    NodeIO *wire[NIDIUM_AUDIO_NODE_WIRE_SIZE];

    NodeLink(Type type, int channel, AudioNode *node)
        : m_Count(0), m_Channel(channel), m_HaveFeedback(false), m_Node(node),
          m_Type(type)
    {
        for (int i = 0; i < NIDIUM_AUDIO_NODE_WIRE_SIZE; i++) {
            wire[i] = NULL;
        }
    };

    bool isInput()
    {
        return m_Type == kNodeLink_Input;
    }

    bool isOutput()
    {
        return m_Type == kNodeLink_Output;
    }

private:
    Type m_Type;
};
// }}}

// TODO : Cleanup callbacks
typedef void (*NodeCallback)(
    const struct NodeEvent *ev); // Simple on thread callback
typedef void (*ArgCallback)(AudioNode *m_Node,
                            int m_Id,
                            void *m_Val,
                            int m_Size); // Callback for node arguments
typedef void (*NodeMessageCallback)(
    AudioNode *m_Node,
    void *m_Custom); // Message posting to thread TODO : Normalize m_Args

// {{{ AudioNode
class AudioNode
{
public:
    struct ExportsArgs
    {
        const char *m_Name;
        ArgType m_Type;
        void *m_Ptr;
        ArgCallback m_Cbk;
        int m_Id;

        ExportsArgs(const char *name, ArgType type, void *ptr)
            : m_Name(name), m_Type(type), m_Ptr(ptr), m_Cbk(NULL), m_Id(0){};
        ExportsArgs(const char *name, ArgType type, int id, ArgCallback cbk)
            : m_Name(name), m_Type(type), m_Ptr(NULL), m_Cbk(cbk), m_Id(id){};
    };

    ExportsArgs *m_Args[NIDIUM_AUDIO_NODE_ARGS_SIZE];

    // XXX : Normalize callbacks ?
    struct Message
    {
        AudioNode *m_Node;
        ExportsArgs *m_Arg;
        unsigned long m_Size;
        void *m_Val;
        Message(AudioNode *node,
                ExportsArgs *arg,
                void *val,
                unsigned long size);
        ~Message();
    };

    struct CallbackMessage
    {
        NodeMessageCallback m_Cbk;
        AudioNode *m_Node;
        void *m_Custom;
        CallbackMessage(NodeMessageCallback cbk, AudioNode *node, void *custom)
            : m_Cbk(cbk), m_Node(node), m_Custom(custom)
        {
        }
    };
    float **m_Frames;
    // true if all the m_Frames are zeroed
    bool m_NullFrames;
    bool m_Processed;
    // true if the node is connected to a source and a target
    bool m_IsConnected;
    NodeLink *m_Input[32];
    NodeLink *m_Output[32];
    int m_InCount;
    int m_OutCount;
    // XXX : Should be private
    // (but for now JS need access to it)
    Audio *m_Audio;

    AudioNode(int inCount, int outCount, Audio *audio);
    void resetFrames();
    void resetFrame(int channel);
    void callback(NodeMessageCallback cbk, void *custom);
    void callback(NodeMessageCallback cbk, void *custom, bool block);
    bool set(const char *name, ArgType type, void *value, unsigned long size);
    void get(const char *name);
    void updateFeedback(AudioNode *nOut);
    void updateWiresFrame(int channel, float *frame);
    void updateWiresFrame(int channel, float *frame, float *discardFrame);
    bool queue(NodeLink *in, NodeLink *out);
    bool unqueue(NodeLink *in, NodeLink *out);
    bool recurseGetData(int *sourceFailed);
    void processQueue();
    /*
        Compute m_IsConnected again for this node and every node wired to
        it, directly or not. Call it, with the queue locked, each time a
        wire is added or removed.
    */
    bool updateIsConnected();
    virtual bool process() = 0;
    virtual bool isActive()
    {
        return true;
    }

    /*
        For the sources, see Audio::processQueue() : does it give samples
        (else silence), and can it give a block right now ?
    */
    virtual bool isPlaying()
    {
        return true;
    }
    virtual bool isReady()
    {
        return true;
    }

    /* Mark this node and the ones after it as not processed, once per round */
    void resetProcessed(uint64_t round);

    virtual ~AudioNode() = 0;

protected:
    bool m_DoNotProcess;
    float *newFrame();
    void silence();

private:
    void post(int msg, ExportsArgs *arg, void *val, unsigned long size);
    bool isFrameOwner(float *frame)
    {
        /* Stored after the samples by newFrame() */
        void *owner;
        memcpy(&owner, &frame[m_Audio->m_OutputParameters->m_FramesPerBuffer],
               sizeof(void *));
        return owner == static_cast<void *>(this);
    }
    uint64_t m_Round = 0;
    void collectWired(std::vector<AudioNode *> &nodes);
    bool reaches(bool source, std::vector<AudioNode *> &seen);
    NodeIO **getWire(NodeLink *link)
    {
        for (int i = 0; i < NIDIUM_AUDIO_NODE_WIRE_SIZE; i++) {
            if (link->wire[i] == NULL) {
                return &link->wire[i];
            }
        }
        return NULL;
    }
};
// }}}

inline float *NodeIO::frame() const
{
    return m_Node->m_Frames[m_Channel];
}

// {{{ AudioNodeTarget
class AudioNodeTarget : public AudioNode
{
public:
    AudioNodeTarget(int inCount, int outCount, Audio *audio);

    virtual bool process();
};
// }}}

// {{{ AudioNodeCustom
class AudioNodeCustom : public AudioNode
{
public:
    AudioNodeCustom(int inCount, int outCount, Audio *audio);

    void setProcessor(NodeCallback cbk, void *custom);

    virtual bool process() override;
private:
    /* Set by the main thread, read by the audio thread */
    std::atomic<NodeCallback> m_Cbk{nullptr};
    std::atomic<void *> m_Custom{nullptr};
};
// }}}

// {{{ AudioNodeStereoEnhance
class AudioNodeStereoEnhancer : public AudioNode
{
public:
    AudioNodeStereoEnhancer(int inCount, int outCount, Audio *audio);

    double m_Width;

    virtual bool process();
};
// }}}

// {{{ AudioNodeReverb
class AudioNodeReverb : public AudioNode
{
public:
    AudioNodeReverb(int inCount, int outCount, Audio *audio);

    double m_Delay;

    virtual bool process();
};
// }}}


// {{{ AudioSource
class AudioSource : public AudioNode, public AVSource
{
public:
    AudioSource(int out, Audio *audio, bool external);

    friend class Video;
    friend class VideoAudioSource;

    AudioParameters *m_OutputParameters;
    pthread_cond_t *m_BufferNotEmpty;
    PaUtilRingBuffer *m_rBufferOut;
    AVReader *m_Reader;
    bool m_ExternallyManaged;
    bool m_Playing;
    bool m_PlayWhenReady;
    bool m_Stopped;
    bool m_Loop;
    int m_NbChannel;

    void play() override;
    void pause() override;
    void stop() override;
    void close() override;
    int open(const char *src) override;
    int open(void *buffer, int size) override;
    int openInit() override;
    int initStream();
    int initInternal();
    void seek(double time) override;

    int avail();
    virtual bool buffer();
    void buffer(AVPacket *pkt);
    bool bufferInternal();

    virtual bool process() override;
    bool isActive() override;
    bool isPlaying() override;
    bool isReady() override;
    bool work();
    bool decode();
    bool convertFrame(AVFrame *frame);
    void resetConverter();
    void flushRing();
    int resample(int destSamples);
    double getClock() override;
    double drop(double ms);
    void closeInternal(bool reset);

    virtual ~AudioSource();
private:
    AVCodecContext *m_CodecCtx;

    /* The decoded samples that aren't in the ring buffer yet */
    struct TmpFrame
    {
        /* Samples that |data| can hold, and that it holds */
        int size;
        int nbSamples;
        float *data;
    } m_TmpFrame;
    AVPacket *m_TmpPacket;

    void seekInternal(double time);
    void openInitInternal();

    /*
        The thread of a source that reads a file or a stream. It opens it,
        seeks, and decodes into the ring buffer of the source whenever asked
        (wakeup()), until the buffer is full or the file ends. Reading can
        block for a long time (network) : it holds no lock meanwhile.
        A source fed by something else (the audio of a video) has none.
    */
    static void *decodeThread(void *arg);
    void startThread();
    void stopThread();
    void wakeup();

    pthread_t m_DecodeThread;
    bool m_ThreadCreated = false;
    std::atomic<bool> m_ThreadExit{ false };
    /* Reads and resets of m_rBufferOut, see flushRing() */
    std::mutex m_RingMutex;
    std::mutex m_WorkMutex;
    std::condition_variable m_WorkCond;
    bool m_WorkRequested = false;

    double m_Clock;
    bool m_FrameConsumed;
    bool m_PacketConsumed;
    int m_SamplesConsumed;
    int m_AudioStream;
    int m_FailedDecoding;

    SwrContext *m_SwrCtx;

    unsigned char *m_AvioBuffer;
    void *m_rBufferOutData;
};
// }}}

// {{{ AudioSourceCustom
class AudioSourceCustom : public AudioNodeCustom,
                          public AVSourceEventInterface
{
public:
    AudioSourceCustom(int out, Audio *audio)
        : AudioNodeCustom(0, out, audio), m_Playing(false),
          m_SeekCallback(NULL), m_Custom(NULL), m_SeekTime(0.0f)
    {
    }

    typedef void (*SeekCallback)(AudioSourceCustom *m_Node,
                                 double ms,
                                 void *m_Custom);

    bool m_Playing;
    SeekCallback m_SeekCallback;
    void *m_Custom;
    double m_SeekTime;

    void setSeek(SeekCallback cbk, void *custom);

    void play();
    void pause();
    void stop();
    void seek(double pos);
    static void seekMethod(AudioNode *node, void *custom);

    bool process() override;
    bool isActive() override;
    bool isPlaying() override;
};
// }}}

// {{{ AudioProcessor
class AudioProcessor
{
public:
    virtual void process(float *in, int *i) = 0;
    virtual ~AudioProcessor() = 0;
};
// }}}

// {{{ AudioNodeProcessor
class AudioNodeProcessor : public AudioNode
{
public:
    AudioNodeProcessor(int inCount, int outCount, Audio *audio)
        : AudioNode(inCount, outCount, audio)
    {
        for (int i = 0; i < NIDIUM_AUDIO_NODE_CHANNEL_SIZE; i++) {
            for (int j = 0; j < NIDIUM_AUDIO_NODE_CHANNEL_SIZE; j++) {
                m_Processor[i][j] = NULL;
            }
        }
    };

    void setProcessor(int channel, ...)
    {
        va_list args;
        va_start(args, channel);
        AudioProcessor *p = va_arg(args, AudioProcessor *);

        while (p != NULL) {
            this->setProcessor(channel, p);
            p = va_arg(args, AudioProcessor *);
        }

        va_end(args);
    }

    void setProcessor(int channel, AudioProcessor *processor)
    {
        for (int i = 0; i < NIDIUM_AUDIO_NODE_CHANNEL_SIZE; i++) {
            if (m_Processor[channel][i] == NULL) {
                m_Processor[channel][i] = processor;
                break;
            }
        }
    }

    bool process()
    {
        for (int i = 0; i < m_Audio->m_OutputParameters->m_FramesPerBuffer;
             i++) {
            for (int j = 0; j < m_InCount; j++) {
                for (int k = 0; k < NIDIUM_AUDIO_NODE_CHANNEL_SIZE; k++) {
                    AudioProcessor *p = m_Processor[m_Input[j]->m_Channel][k];
                    if (p != NULL) {
                        p->process(&m_Frames[m_Input[j]->m_Channel][i], &i);
                    } else {
                        break;
                    }
                }
            }
        }
        return true;
    };

    ~AudioNodeProcessor()
    {
    }

private:
    AudioProcessor *m_Processor[NIDIUM_AUDIO_NODE_CHANNEL_SIZE]
                               [NIDIUM_AUDIO_NODE_CHANNEL_SIZE];
};
// }}}

// {{{ AudioNodeException
class AudioNodeException : public std::exception
{
public:
    AudioNodeException(const char *err) : m_Err(err)
    {
    }

    virtual const char *what() const throw()
    {
        return m_Err;
    }

    virtual ~AudioNodeException() throw()
    {
    }

private:
    const char *m_Err;
};
// }}}

} // namespace AV
} // namespace Nidium

#endif
