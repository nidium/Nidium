/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "AudioNode.h"

#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>

#include "RingBuffer.h"


extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libswresample/swresample.h>
}

using Nidium::Core::PthreadAutoLock;

namespace Nidium {
namespace AV {

#define MAX_FAILED_DECODING 50
// {{{ AudioNode
AudioNode::AudioNode(int inCount, int outCount, Audio *audio)
    : m_NullFrames(true), m_Processed(false), m_IsConnected(false),
      m_InCount(inCount), m_OutCount(outCount), m_Audio(audio),
      m_DoNotProcess(false)
{
    int max   = (inCount > outCount ? inCount : outCount);
    int bytes = m_Audio->m_OutputParameters->m_BufferSize;

    // Init exports array
    for (int i = 0; i < NIDIUM_AUDIO_NODE_ARGS_SIZE; i++) {
        m_Args[i] = NULL;
    }

    memset(m_Input, 0, sizeof(m_Input));
    memset(m_Output, 0, sizeof(m_Output));

    for (int i = 0; i < inCount; i++) {
        m_Input[i] = new NodeLink(NodeLink::kNodeLink_Input, i, this);
    }

    for (int i = 0; i < outCount; i++) {
        m_Output[i] = new NodeLink(NodeLink::kNodeLink_Output, i, this);
    }

    /* Silence, see m_Frames */
    m_Frames = static_cast<float **>(calloc(max > 0 ? max : 1, sizeof(float *)));

    for (int i = 0; i < max; i++) {
        m_Frames[i] = static_cast<float *>(calloc(1, bytes));
    }

    m_Audio->addNode(this);
}

AudioNode::Message::Message(AudioNode *node,
                            ExportsArgs *arg,
                            void *val,
                            unsigned long size)
    : m_Node(node), m_Arg(arg), m_Size(size)
{
    m_Val = malloc(size);
    memcpy(m_Val, val, size);
}

AudioNode::Message::~Message()
{
    free(m_Val);
}

void AudioNode::callback(NodeMessageCallback cbk, void *custom)
{
    this->callback(cbk, custom, false);
}
void AudioNode::callback(NodeMessageCallback cbk, void *custom, bool block)
{
    m_Audio->m_SharedMsg->postMessage(
        static_cast<void *>(new CallbackMessage(cbk, this, custom)),
        NIDIUM_AUDIO_NODE_CALLBACK);

    m_Audio->wakeup(block);
}

bool AudioNode::set(const char *name,
                    ArgType type,
                    void *value,
                    unsigned long size)
{
    for (int i = 0; i < NIDIUM_AUDIO_NODE_ARGS_SIZE; i++) {
        ExportsArgs *arg = m_Args[i];
        if (arg != NULL && strcmp(name, arg->m_Name) == 0) {
            void *val = value;

            // If posted type and expected type are different
            // try to typecast the value (only few are supported)
            int intVal       = 0;
            double doubleVal = 0;
            if (arg->m_Type != type) {
                switch (type) {
                    case DOUBLE: {
                        if (arg->m_Type == INT) {
                            size   = sizeof(int);
                            intVal = static_cast<int>(
                                *(static_cast<double *>(value)));
                            val = &intVal;
                        } else {
                            return false;
                        }
                    } break;
                    case INT: {
                        if (arg->m_Type == DOUBLE) {
                            size      = sizeof(double);
                            doubleVal = static_cast<double>(
                                *(static_cast<int *>(value)));
                            val = &doubleVal;
                        } else {
                            return false;
                        }
                    } break;
                    default:
                        return false;
                        break;
                }
            }
            this->post(NIDIUM_AUDIO_NODE_SET, arg, val, size);
            return true;
        }
    }

    return false;
}

bool AudioNode::queue(NodeLink *out, NodeLink *in)
{
    if (out->find(in->m_Node, in->m_Channel) != -1) {
        /* Already wired : twice would be twice as loud */
        return true;
    }

    if (in->m_Wires.size() >= NIDIUM_AUDIO_NODE_WIRE_SIZE
        || out->m_Wires.size() >= NIDIUM_AUDIO_NODE_WIRE_SIZE) {
        return false;
    }

    m_Audio->lockQueue();

    in->m_Wires.push_back({ out->m_Node, out->m_Channel });
    out->m_Wires.push_back({ in->m_Node, in->m_Channel });

    m_Audio->updateGraph();
    m_Audio->unlockQueue();

    return true;
}

bool AudioNode::unqueue(NodeLink *out, NodeLink *in)
{
    m_Audio->lockQueue();

    int at = in->find(out->m_Node, out->m_Channel);

    if (at != -1) {
        in->m_Wires.erase(in->m_Wires.begin() + at);
    }

    at = out->find(in->m_Node, in->m_Channel);

    if (at != -1) {
        out->m_Wires.erase(out->m_Wires.begin() + at);
    }

    m_Audio->updateGraph();
    m_Audio->unlockQueue();

    return true;
}

bool AudioNode::run(float *scratch)
{
    int frames   = m_Audio->m_OutputParameters->m_FramesPerBuffer;
    size_t bytes = static_cast<size_t>(frames) * sizeof(float);

    for (int i = 0; i < m_InCount; i++) {
        float *mix = nullptr;
        int count  = 0;

        for (const NodeLink::Wire &wire : m_Input[i]->m_Wires) {
            /* A node that isn't fed anymore has an old block */
            if (!wire.m_Node->m_IsConnected) {
                continue;
            }

            float *from = wire.m_Node->m_Frames[wire.m_Channel];

            if (++count == 1) {
                mix = from;
                continue;
            }

            /*
                The sum is made apart : one of the wires can come from
                this node (a feedback), whose block of the last round is
                where the sum goes.
            */
            if (count == 2) {
                memcpy(scratch, mix, bytes);
                mix = scratch;
            }

            for (int k = 0; k < frames; k++) {
                scratch[k] += from[k];
            }
        }

        if (mix == nullptr) {
            memset(m_Frames[i], 0, bytes);
        } else if (mix != m_Frames[i]) {
            memcpy(m_Frames[i], mix, bytes);
        }
    }

    m_Processed = true;

    return m_DoNotProcess || this->process();
}

void AudioNode::post(int msg, ExportsArgs *arg, void *val, unsigned long size)
{
    m_Audio->m_SharedMsg->postMessage(
        static_cast<void *>(new Message(this, arg, val, size)), msg);
}

AudioNode::~AudioNode()
{
    // NOTE : The caller is responsible for calling Audio::lockQueue();
    // before deleting a node

    int max = m_InCount > m_OutCount ? m_InCount : m_OutCount;

    /* The other end of each wire forgets it */
    for (int i = 0; i < m_InCount; i++) {
        for (const NodeLink::Wire &wire : m_Input[i]->m_Wires) {
            if (wire.m_Node != this) {
                NodeLink *out = wire.m_Node->m_Output[wire.m_Channel];
                int at        = out->find(this, i);

                if (at != -1) {
                    out->m_Wires.erase(out->m_Wires.begin() + at);
                }
            }
        }
    }

    for (int i = 0; i < m_OutCount; i++) {
        for (const NodeLink::Wire &wire : m_Output[i]->m_Wires) {
            if (wire.m_Node != this) {
                NodeLink *in = wire.m_Node->m_Input[wire.m_Channel];
                int at       = in->find(this, i);

                if (at != -1) {
                    in->m_Wires.erase(in->m_Wires.begin() + at);
                }
            }
        }
    }

    /* The nodes it was wired to may not be connected anymore */
    m_Audio->removeNode(this);

    for (int i = 0; i < max; i++) {
        free(m_Frames[i]);
    }

    free(m_Frames);

    for (int i = 0; i < m_InCount; i++) {
        delete m_Input[i];
    }

    for (int i = 0; i < m_OutCount; i++) {
        delete m_Output[i];
    }

    for (int i = 0; i < NIDIUM_AUDIO_NODE_ARGS_SIZE; i++) {
        if (m_Args[i] != NULL) {
            delete m_Args[i];
        }
    }

    if (this == m_Audio->m_Output) {
        m_Audio->m_Output = NULL;
    }
}

/*
    Is there a way from this node up to a source (a node without input), or
    down to a target (a node without output) ? |seen| stops the loops of the
    feedbacks.
*/
bool AudioNode::reaches(bool source, std::vector<AudioNode *> &seen)
{
    int count        = source ? m_InCount : m_OutCount;
    NodeLink **links = source ? m_Input : m_Output;

    if (count == 0) {
        return true;
    }

    if (std::find(seen.begin(), seen.end(), this) != seen.end()) {
        return false;
    }

    seen.push_back(this);

    for (int i = 0; i < count; i++) {
        for (const NodeLink::Wire &wire : links[i]->m_Wires) {
            if (wire.m_Node->reaches(source, seen)) {
                return true;
            }
        }
    }

    return false;
}

/*
    A node has its turn after the ones its inputs are wired to. In a loop
    (a feedback) one of them has to go first : the one the walk meets
    again, which then reads the block the other made at the last round.
*/
void AudioNode::order(std::vector<AudioNode *> &nodes,
                      std::vector<AudioNode *> &seen)
{
    if (std::find(seen.begin(), seen.end(), this) != seen.end()) {
        return;
    }

    seen.push_back(this);

    for (int i = 0; i < m_InCount; i++) {
        for (const NodeLink::Wire &wire : m_Input[i]->m_Wires) {
            if (wire.m_Node->m_IsConnected) {
                wire.m_Node->order(nodes, seen);
            }
        }
    }

    nodes.push_back(this);
}

/*
    A block of silence. Unlike resetFrames(), every time : the nodes after
    this one work in its frames.
*/
void AudioNode::silence()
{
    for (int i = 0; i < m_OutCount; i++) {
        this->resetFrame(i);
    }

    m_NullFrames = true;
}

void AudioNode::resetFrames()
{
    if (!m_NullFrames) {
        for (int i = 0; i < m_OutCount; i++) {
            this->resetFrame(i);
        }
        m_NullFrames = true;
    }
}

void AudioNode::resetFrame(int channel)
{
    memset(m_Frames[channel], 0, m_Audio->m_OutputParameters->m_BufferSize);
}


// }}}

// {{{ AudioNodeTarget
AudioNodeTarget::AudioNodeTarget(int inCount, int outCount, Audio *audio)
    : AudioNode(inCount, outCount, audio)
{
    if (audio->openOutput() != 0) {
        throw new AudioNodeException("Failed to open audio output");
    }
}

bool AudioNodeTarget::process()
{
    return true;
}
/// }}}

// {{{ AudioNodeReverb
AudioNodeReverb::AudioNodeReverb(int inCount, int outCount, Audio *audio)
    : AudioNode(inCount, outCount, audio), m_Delay(500)
{
    m_Args[0] = new ExportsArgs("delay", DOUBLE, &m_Delay);
}

bool AudioNodeReverb::process()
{
    return true;
}
// }}}

// {{{ AudoNodeStereoEnhancer
AudioNodeStereoEnhancer::AudioNodeStereoEnhancer(int inCount,
                                                 int outCount,
                                                 Audio *audio)
    : AudioNode(inCount, outCount, audio), m_Width(0)
{
    m_Args[0] = new ExportsArgs("width", DOUBLE, &m_Width);
    if (inCount != 2 || outCount != 2) {
        throw new AudioNodeException(
            "Stereo enhancer must have 2 input and 2 output");
    }
}

bool AudioNodeStereoEnhancer::process()
{
    double scale = m_Width * 0.5;

    for (int i = 0; i < m_Audio->m_OutputParameters->m_FramesPerBuffer; i++) {
        float l = m_Frames[0][i];
        float r = m_Frames[1][i];

        double m = (l + r) * 0.5;
        double s = (r - l) * scale;

        m_Frames[0][i] = m - s;
        m_Frames[1][i] = m + s;
    }

    return true;
}
// }}}

// {{{ AudioNodeCustom
AudioNodeCustom::AudioNodeCustom(int inCount, int outCount, Audio *audio)
    : AudioNode(inCount, outCount, audio)
{
}

void AudioNodeCustom::setProcessor(NodeCallback cbk, void *custom)
{
    /* process() never sees a callback without its argument */
    if (cbk) {
        m_Custom = custom;
        m_Cbk    = cbk;
    } else {
        m_Cbk    = nullptr;
        m_Custom = custom;
    }
}

bool AudioNodeCustom::process()
{
    NodeCallback cbk = m_Cbk;
    void *custom     = m_Custom;

    if (cbk != NULL && custom != NULL) {
        NodeEvent ev;

        ev.data   = m_Frames;
        ev.size   = m_Audio->m_OutputParameters->m_FramesPerBuffer;
        ev.custom = custom;

        cbk(&ev);
    }

    return true;
}
// }}}

// {{{ AudioSource
AudioSource::AudioSource(int out, Audio *audio, bool external)
    : AudioNode(0, out, audio), m_rBufferOut(NULL), m_Reader(NULL),
      m_ExternallyManaged(external), m_Playing(false), m_PlayWhenReady(false),
      m_Stopped(false), m_Loop(false), m_NbChannel(0), m_CodecCtx(NULL),
      m_TmpPacket(NULL), m_Clock(0), m_FrameConsumed(true),
      m_PacketConsumed(true), m_SamplesConsumed(0), m_AudioStream(-1),
      m_FailedDecoding(0), m_SwrCtx(NULL),
      m_AvioBuffer(NULL)
{
    m_DoSemek = false;
    m_Seeking = false;

    m_TmpFrame.size      = 0;
    m_TmpFrame.data      = NULL;
    m_TmpFrame.nbSamples = 0;
}

int AudioSource::open(const char *src)
{
#define RETURN_WITH_ERROR(err)                       \
    this->sendEvent(SOURCE_EVENT_ERROR, err, false); \
    this->closeInternal(true);                       \
    return err;
    // If a previous file has been opened, close it
    if (m_Container != NULL) {
        this->closeInternal(true);
    }

    m_Reader = new AVStreamReader(src, this);

    m_AvioBuffer = static_cast<unsigned char *>(
        av_malloc(NIDIUM_AVIO_BUFFER_SIZE + AV_INPUT_BUFFER_PADDING_SIZE));
    if (!m_AvioBuffer) {
        RETURN_WITH_ERROR(ERR_OOM);
    }

    m_Container = avformat_alloc_context();
    if (!m_Container) {
        RETURN_WITH_ERROR(ERR_OOM);
    }

    m_Container->pb
        = avio_alloc_context(m_AvioBuffer, NIDIUM_AVIO_BUFFER_SIZE, 0, m_Reader,
                             AVStreamReader::read, NULL, AVStreamReader::seek);
    if (!m_Container->pb) {
        av_freep(&m_AvioBuffer);
        RETURN_WITH_ERROR(ERR_OOM);
    }

    m_IOContext = m_Container->pb;

    /* It opens the file once the stream has data, see openInit() */
    this->startThread();

    return 0;
#undef RETURN_WITH_ERROR
}

/* Main thread : the stream got its first data */
int AudioSource::openInit()
{
    m_SourceDoOpen = true;
    this->wakeup();
    return 0;
}

/* Thread of the source : reads the stream, as much as FFmpeg needs */
void AudioSource::openInitInternal()
{
    m_SourceDoOpen = false;

    int ret = this->initStream();
    if (ret == 0) {
        ret = this->initInternal();
    }

    if (ret != 0 && !m_Reader->isFinished()) {
        this->sendEvent(SOURCE_EVENT_ERROR, ret, false);
        /* Closed by the main thread, which stops this one */
        this->postMessage(this, AVSource::MSG_CLOSE);
    }
}

// {{{ Thread
void AudioSource::startThread()
{
    if (m_ThreadCreated) {
        return;
    }

    m_ThreadExit = false;

    if (pthread_create(&m_DecodeThread, NULL, AudioSource::decodeThread, this) == 0) {
        m_ThreadCreated = true;
    }
}

/*
    Whoever closes the source finishes its reader first : the thread can't
    stay in a read.
*/
void AudioSource::stopThread()
{
    if (!m_ThreadCreated) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_WorkMutex);
        m_ThreadExit = true;
    }
    m_WorkCond.notify_all();

    pthread_join(m_DecodeThread, NULL);

    m_ThreadCreated = false;
    m_ThreadExit    = false;
    m_WorkRequested = false;
}

/* There may be something to do : any thread */
void AudioSource::wakeup()
{
    if (!m_ThreadCreated) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_WorkMutex);
        m_WorkRequested = true;
    }
    m_WorkCond.notify_one();
}

void *AudioSource::decodeThread(void *arg)
{
    AudioSource *source = static_cast<AudioSource *>(arg);
    Audio *audio        = source->m_Audio;

#ifdef __APPLE__
    pthread_setname_np("nidium-audio-decode");
#endif

    for (;;) {
        {
            std::unique_lock<std::mutex> lock(source->m_WorkMutex);

            while (!source->m_WorkRequested && !source->m_ThreadExit) {
                source->m_WorkCond.wait(lock);
            }

            if (source->m_ThreadExit) {
                break;
            }

            source->m_WorkRequested = false;
        }

        // Loop as long as there is data to read and write
        while (!source->m_ThreadExit && source->work()) {
            if (audio->canWriteFrame()) {
                /* Without waiting for the next read, which can block */
                NIDIUM_PTHREAD_SIGNAL(&audio->m_QueueHaveData);
            }
        }

        /* Also when nothing was decoded : the end of the file is seen by the queue */
        if (audio->canWriteFrame()) {
            NIDIUM_PTHREAD_SIGNAL(&audio->m_QueueHaveData);
        }
    }

    return NULL;
}
// }}}

int AudioSource::open(void *buffer, int size)
{
#define RETURN_WITH_ERROR(err)                       \
    this->sendEvent(SOURCE_EVENT_ERROR, err, false); \
    this->closeInternal(true);                       \
    return err;

    // If a previous file has been opened, close it
    if (m_Container != NULL) {
        this->closeInternal(true);
    }

    m_Reader = new AVBufferReader((uint8_t *)buffer, size);

    m_AvioBuffer = static_cast<unsigned char *>(
        av_malloc(NIDIUM_AVIO_BUFFER_SIZE + AV_INPUT_BUFFER_PADDING_SIZE));
    if (!m_AvioBuffer) {
        RETURN_WITH_ERROR(ERR_OOM);
    }

    m_Container = avformat_alloc_context();
    if (!m_Container) {
        RETURN_WITH_ERROR(ERR_OOM);
    }

    m_Container->pb
        = avio_alloc_context(m_AvioBuffer, NIDIUM_AVIO_BUFFER_SIZE, 0, m_Reader,
                             AVBufferReader::read, NULL, AVBufferReader::seek);
    if (!m_Container->pb) {
        av_freep(&m_AvioBuffer);
        RETURN_WITH_ERROR(ERR_OOM);
    }

    m_IOContext = m_Container->pb;

    int ret;
    if ((ret = this->initStream()) != 0) {
        RETURN_WITH_ERROR(ret);
    }

    if ((ret = this->initInternal()) != 0) {
        RETURN_WITH_ERROR(ret);
    }

    this->startThread();

    return 0;

#undef RETURN_WITH_ERROR
}

int AudioSource::initStream()
{
    // Open input
    int ret = avformat_open_input(&m_Container, "dummyFile", NULL, NULL);

    if (ret != 0) {
        char error[1024];
        av_strerror(ret, error, 1024);
        fprintf(stderr, "Couldn't open file : %s\n", error);
        return ERR_INTERNAL;
    }

    PthreadAutoLock lock(&AVSource::m_FfmpegLock);
    // Retrieve stream information
    if (avformat_find_stream_info(m_Container, NULL) < 0) {
        fprintf(stderr, "Couldn't find stream information\n");
        return ERR_NO_INFORMATION;
    }

    // Find first audio stream
    for (unsigned int i = 0; i < m_Container->nb_streams; i++) {
        if (m_Container->streams[i]->codecpar->codec_type
            == AVMEDIA_TYPE_AUDIO) {
            m_AudioStream = i;
            break;
        }
    }

    if (m_AudioStream == -1) {
        return ERR_NO_AUDIO;
    }

    return 0;
}

int AudioSource::initInternal()
{
    const AVCodec *codec;
    AVStream *stream = m_Container->streams[m_AudioStream];

    m_NbChannel = m_OutCount;

    /*
        The packet being decoded : the source's, whoever fills it (the file,
        or the video this is the sound of). Kept when another file is opened
        (closeInternal(true)).
    */
    if (m_TmpPacket == nullptr && !(m_TmpPacket = av_packet_alloc())) {
        return ERR_OOM;
    }

    // Find the apropriate codec and open it
    codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec) {
        return ERR_NO_CODEC;
    }

    PthreadAutoLock lock(&AVSource::m_FfmpegLock);

    /*
        The context of the decoder belongs to the source,
        it's released by AudioSource::closeInternal()
    */
    m_CodecCtx = avcodec_alloc_context3(codec);
    if (!m_CodecCtx
        || avcodec_parameters_to_context(m_CodecCtx, stream->codecpar) < 0) {
        avcodec_free_context(&m_CodecCtx);
        return ERR_NO_CODEC;
    }

    m_CodecCtx->pkt_timebase = stream->time_base;

    if (avcodec_open2(m_CodecCtx, codec, NULL) < 0) {
        fprintf(stderr, "Could not find or open the needed codec\n");
        avcodec_free_context(&m_CodecCtx);
        return ERR_NO_CODEC;
    }

    // Init output buffer
    int bufferSize = m_Audio->m_OutputParameters->m_BufferSize;
    m_rBufferOut   = new RingBuffer(Audio::FLOAT32 * m_OutCount,
                                  bufferSize * NIDIUM_AUDIO_BUFFER_MULTIPLIER);
    if (!m_rBufferOut->valid()) {
        return ERR_OOM;
    }

    /* A block of the node as the ring buffer has it, see process() */
    m_Interleaved = static_cast<float *>(
        calloc(static_cast<size_t>(m_Audio->m_OutputParameters->m_FramesPerBuffer)
                   * m_OutCount,
               sizeof(float)));
    if (m_Interleaved == nullptr) {
        return ERR_OOM;
    }

    AVChannelLayout out = {};
    int outSampleRate   = m_Audio->m_OutputParameters->m_SampleRate;

    /* One channel per output of the node : mono, stereo, 5.1... */
    av_channel_layout_default(&out, m_OutCount);

    /*
        swresample converts what the decoder gives to what the graph uses :
        interleaved floats, the channels of the node, at the sample rate of
        the output.
    */
    if (m_CodecCtx->sample_fmt != AV_SAMPLE_FMT_FLT
        || m_CodecCtx->sample_rate != outSampleRate
        || av_channel_layout_compare(&m_CodecCtx->ch_layout, &out) != 0) {
        AVChannelLayout in = {};
        int ret;

        // Channel layout is not set, use default one
        if (m_CodecCtx->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC) {
            av_channel_layout_default(&in, m_CodecCtx->ch_layout.nb_channels);
        } else {
            av_channel_layout_copy(&in, &m_CodecCtx->ch_layout);
        }

        ret = swr_alloc_set_opts2(&m_SwrCtx, &out, AV_SAMPLE_FMT_FLT,
                                  outSampleRate, &in,
                                  m_CodecCtx->sample_fmt,
                                  m_CodecCtx->sample_rate, 0, NULL);

        av_channel_layout_uninit(&in);

        if (ret < 0 || !m_SwrCtx || swr_init(m_SwrCtx) < 0) {
            av_channel_layout_uninit(&out);
            fprintf(stderr, "Failed to init sample resampling converter\n");
            return ERR_NO_RESAMPLING_CONVERTER;
        }
    }

    av_channel_layout_uninit(&out);

    m_Opened    = true;
    m_Processed = false;

    if (m_PlayWhenReady) {
        this->play();
    }

    this->sendEvent(SOURCE_EVENT_READY, 0, false);

    return 0;
}

int AudioSource::avail()
{
    return m_Opened ? static_cast<int>(
                          static_cast<long>(m_rBufferOut->readAvailable()))
                    : 0;
}

/* Read the next packet. Blocks until the stream has it (network) */
bool AudioSource::buffer()
{
    return this->bufferInternal();
}

bool AudioSource::bufferInternal()
{
    for (;;) {
        int ret = av_read_frame(m_Container, m_TmpPacket);

        /*
            Checked first : the packet is blank after an error, its stream
            index (0) says nothing.
        */
        if (ret < 0) {
            av_packet_unref(m_TmpPacket);

            bool eof = ret == AVERROR_EOF
                       || (m_Container->pb && m_Container->pb->eof_reached);

            /*
                The decoder can still hold frames : ask for them. decode()
                reports the end of the file once it gave them all.
            */
            if (eof && !m_Draining
                && avcodec_send_packet(m_CodecCtx, nullptr) == 0) {
                m_Draining = true;

                return true;
            }

            if (m_Reader && m_Reader->isFinished()) {
                /* The source is being closed, that's not an error */
                m_Error = AVERROR_EXIT;
            } else {
                this->readError(ret);
            }

            return false;
        }

        if (m_TmpPacket->stream_index == m_AudioStream) {
            m_PacketConsumed = false;

            return true;
        }

        av_packet_unref(m_TmpPacket);
    }

    return true;
}

bool AudioSource::work()
{
    if (!m_ExternallyManaged) {
        if (!m_Reader) {
            return false;
        }

        if (m_SourceDoOpen) {
            this->openInitInternal();
            return true;
        }
    }

    if (m_DoSemek) {
        if (m_Opened) {
            this->seekInternal(m_DoSeekTime);
        } else {
            /* Asked for the file that was opened before this one */
            m_DoSemek = false;
        }
    }

    if (m_DoNotProcess || !m_Opened || m_Stopped) {
        SPAM(
            ("Source will not be decoded. doNotProcess = %d opened = %d "
             "stopped = %d\n",
             m_DoNotProcess, m_Opened, m_Stopped));
        return false;
    }

    long avail = static_cast<long>(m_rBufferOut->writeAvailable());

    if (avail < m_Audio->m_OutputParameters->m_FramesPerBuffer) {
        SPAM(
            ("Work failed because not enough space is available to write "
             "decoded packet %lu\n",
             avail));
        return false;
    }

    if (!this->decode()) {
        SPAM(("Work failed because source is stoped or decoding failed %d\n",
              m_Stopped));
        return false;
    }

    // Decode might return true but no frame have been decoded
    // So we return true here, to get a new frame right away
    if (m_FrameConsumed) {
        return true;
    }

    avail     = static_cast<long>(m_rBufferOut->writeAvailable());
    int write = avail > m_Audio->m_OutputParameters->m_FramesPerBuffer
                    ? m_Audio->m_OutputParameters->m_FramesPerBuffer
                    : avail;

    if (write <= 0) {
        return false;
    }

    this->resample(write);

    return true;
}
bool AudioSource::decode()
{
#define RETURN_WITH_ERROR(err)                      \
    av_frame_free(&tmpFrame);                       \
    this->sendEvent(SOURCE_EVENT_ERROR, err, true); \
    return false;
    if (m_Error) {
        SPAM(("decode() return false cause of error %d\n", m_Error));
        return false;
    }
    // No last packet, get a new one (there is none left when draining)
    if (m_PacketConsumed && !m_Draining) {
        if (!this->buffer()) {
            SPAM(("decode() buffer call failed\n"));
            return false;
        }
    }

    // No last frame, get a new one
    if (m_FrameConsumed) {
        int ret;
        AVFrame *tmpFrame;

        if (!(tmpFrame = av_frame_alloc())) {
            SPAM(("Failed to alloc frame\n"));
            RETURN_WITH_ERROR(ERR_OOM);
        }

        // The packet is reset by av_packet_unref(), keep its timestamp
        int64_t pts = m_TmpPacket->pts;

        /*
            Give the packet to the decoder. EAGAIN : it has frames
            to give first, the packet is kept for the next call.
        */
        if (!m_PacketConsumed) {
            ret = avcodec_send_packet(m_CodecCtx, m_TmpPacket);

            if (ret != AVERROR(EAGAIN)) {
                m_PacketConsumed = true;
                av_packet_unref(m_TmpPacket);
            }
        } else {
            ret = 0;
        }

        if (ret == 0 || ret == AVERROR(EAGAIN)) {
            ret = avcodec_receive_frame(m_CodecCtx, tmpFrame);
        }

        // Didn't got a frame let's try next time
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
            av_frame_free(&tmpFrame);

            if (m_Draining) {
                /* That was the last frame of the file. The converter can still hold a few samples */
                if (this->convertFrame(nullptr)) {
                    return true;
                }

                m_Error = AVERROR_EOF;

                return false;
            }

            return true;
        }

        if (ret < 0) {
            if (m_FailedDecoding > MAX_FAILED_DECODING) {
                this->stop();
                RETURN_WITH_ERROR(ERR_DECODING);
            }

            // Got an error, the packet is skipped
            m_FailedDecoding++;
            av_frame_free(&tmpFrame);

            return true;
        }

        m_FailedDecoding = 0;

        if (tmpFrame->best_effort_timestamp != AV_NOPTS_VALUE) {
            pts = tmpFrame->best_effort_timestamp;
        }

        if (pts != AV_NOPTS_VALUE) {
            m_Clock = av_q2d(m_Container->streams[m_AudioStream]->time_base)
                      * pts;
        }

        if (!this->convertFrame(tmpFrame)) {
            if (!m_TmpFrame.data) {
                RETURN_WITH_ERROR(ERR_OOM);
            }

            /* The converter kept it all (it starts with a delay) : next frame */
            av_frame_free(&tmpFrame);

            return true;
        }

        av_frame_free(&tmpFrame);
    }

    return true;
#undef RETURN_WITH_ERROR
}

/*
    Fill m_TmpFrame with the samples of |frame|, as the graph wants them (see
    initInternal()). With nullptr : with what the converter still holds, at
    the end of the file. Returns false when there is no sample to give.
*/
bool AudioSource::convertFrame(AVFrame *frame)
{
    int inSamples  = frame ? frame->nb_samples : 0;
    int maxSamples = inSamples;

    if (m_SwrCtx) {
        /* Also counts the samples it kept from the previous frames */
        maxSamples = swr_get_out_samples(m_SwrCtx, inSamples);
    } else if (!frame) {
        return false;
    }

    if (maxSamples <= 0) {
        return false;
    }

    // this->tmpFrame is too small to hold the new data
    if (m_TmpFrame.size < maxSamples) {
        free(m_TmpFrame.data);

        m_TmpFrame.data = static_cast<float *>(
            malloc(maxSamples * Audio::FLOAT32 * m_OutCount));
        m_TmpFrame.size      = m_TmpFrame.data ? maxSamples : 0;
        m_TmpFrame.nbSamples = 0;

        if (m_TmpFrame.data == NULL) {
            return false;
        }
    }

    int samples;

    if (m_SwrCtx) {
        uint8_t *out[1];
        out[0] = (uint8_t *)m_TmpFrame.data;

        samples = swr_convert(m_SwrCtx, out, maxSamples,
                              frame ? (const uint8_t **)frame->data : nullptr,
                              inSamples);
    } else {
        memcpy(m_TmpFrame.data, frame->data[0],
               inSamples * Audio::FLOAT32 * m_OutCount);
        samples = inSamples;
    }

    if (samples <= 0) {
        return false;
    }

    m_TmpFrame.nbSamples = samples;
    m_SamplesConsumed    = 0;
    m_FrameConsumed      = false;

    return true;
}

int AudioSource::resample(int destSamples)
{
    int channels = m_NbChannel;

    int copied;

    copied = 0;
    for (;;) {
        int write, avail;

        avail = m_TmpFrame.nbSamples - m_SamplesConsumed;
        write = destSamples > avail ? avail : destSamples;
        write -= copied;

        {
            /* The clock is the end of what the buffer holds, see process() */
            std::lock_guard<std::mutex> lock(m_RingMutex);

            m_rBufferOut->write(m_TmpFrame.data + m_SamplesConsumed * channels,
                write);
            m_Clock = m_Clock
                      + write * (1.0 / m_Audio->m_OutputParameters->m_SampleRate);
        }

        copied += write;
        m_SamplesConsumed += write;

        if (m_SamplesConsumed == m_TmpFrame.nbSamples) {
            m_FrameConsumed = true;
            return copied;
        }

        if (copied == destSamples) {
            return copied;
        }
    }

    return 0;
}

/*
    The time, in the file, of what is heard now.

    While it plays : the last block the graph took is known in the file and
    in what goes to the device (process()), and the device tells which of
    its frames is heard now, at any time (Audio::getHeardFrame()). Counting
    what waits in the buffers instead moves by steps, of a block or of what
    the device takes at once.

    A source that doesn't play is where it will go on from : nothing of it
    is on its way to the device (but for the instant after it's paused).
*/
double AudioSource::getClock()
{
    if (!m_Opened) return 0;

    double rate    = m_Audio->m_OutputParameters->m_SampleRate;
    bool playing   = m_Playing;
    double heard   = playing ? m_Audio->getHeardFrame() : 0;
    double latency = playing ? m_Audio->getLatency() : 0;
    double ret;

    {
        std::lock_guard<std::mutex> lock(m_RingMutex);

        if (playing && m_AnchorValid) {
            ret = m_AnchorPts + (heard - static_cast<double>(m_AnchorFrame)) / rate;
        } else {
            /* No block was taken yet : the next one is heard a latency after it's taken */
            ret = m_Clock - static_cast<double>(m_rBufferOut->readAvailable()) / rate
                  - latency;
        }
    }

    return ret < 0 ? 0 : ret;
}

bool AudioSource::getHeardClock(double *clock)
{
    if (!m_Opened || !m_Playing || m_Error != 0) {
        return false;
    }

    double heard = m_Audio->getHeardFrame();

    std::lock_guard<std::mutex> lock(m_RingMutex);

    if (!m_AnchorValid) {
        return false;
    }

    *clock = m_AnchorPts + (heard - static_cast<double>(m_AnchorFrame))
                               / m_Audio->m_OutputParameters->m_SampleRate;

    return true;
}

void AudioSource::seek(double time)
{
    if (!m_Opened || m_DoSemek) {
        return;
    }

    m_DoSeekTime = time < 0 ? 0 : time;
    m_DoSemek    = true;

    this->wakeup();
}

void AudioSource::seekInternal(double time)
{
    if (m_ExternallyManaged) {
        avcodec_flush_buffers(m_CodecCtx);
        this->resetConverter();
        this->flushRing();
        this->resetFrames();
        m_Eof          = false;
        m_Error        = 0;
        m_Draining     = false;
        m_DoNotProcess = false;
    } else {
        int64_t target = 0;
        int flags      = 0;
        double clock   = this->getClock();

        SPAM(("Seeking source to=%f / position=%f\n", time, m_Clock));

        flags = time > clock ? 0 : AVSEEK_FLAG_BACKWARD;

        target = time * AV_TIME_BASE;

        target = av_rescale_q(target, AV_TIME_BASE_Q,
                              m_Container->streams[m_AudioStream]->time_base);
        int ret = av_seek_frame(m_Container, m_AudioStream, target, flags);
        if (ret >= 0) {
            SPAM(("Seeking success\n"));
            avcodec_flush_buffers(m_CodecCtx);
            this->resetConverter();
            this->flushRing();
            this->resetFrames();
            m_Error    = 0;
            m_Draining = false;
            if (m_Eof && flags == AVSEEK_FLAG_BACKWARD) {
                m_Eof          = false;
                m_DoNotProcess = false;
                if (m_Loop) {
                    this->play();
                }
            }
        } else {
            char errorStr[2048];
            av_strerror(ret, errorStr, 2048);
            SPAM(("Seeking error %d : %s\n", ret, errorStr));
            if (!m_Reader || !m_Reader->isFinished()) {
                this->sendEvent(SOURCE_EVENT_ERROR, ERR_SEEKING, true);
            }
        }
    }

    if (!m_PacketConsumed) {
        av_packet_unref(m_TmpPacket);
    }

    m_PacketConsumed = true;
    m_FrameConsumed  = true;

    m_DoSemek = false;

    if (!m_ExternallyManaged) {
        /* Another one can be asked from now on (the video tells for its sound) */
        this->sendEvent(SOURCE_EVENT_SEEK, 0, true);
    }
}

/*
    Empty the ring buffer of decoded samples. Called by the thread that
    fills it (a seek) : the lock keeps the ones reading it away, a reset
    during a read leaves the buffer with more to read than it holds.
*/
void AudioSource::flushRing()
{
    std::lock_guard<std::mutex> lock(m_RingMutex);

    m_rBufferOut->flush();
    m_AnchorValid = false;
}

/* Drop the samples the converter holds, and let it start again after the end of a file */
void AudioSource::resetConverter()
{
    if (m_SwrCtx) {
        swr_close(m_SwrCtx);
        if (swr_init(m_SwrCtx) < 0) {
            this->sendEvent(SOURCE_EVENT_ERROR, ERR_NO_RESAMPLING_CONVERTER, true);
        }
    }
}

/*
    Can a round start ? A source that plays needs a block ; one that doesn't
    play, or has nothing more to decode (end of the file, error), gives
    silence.
*/
bool AudioSource::isReady()
{
    if (!this->isPlaying() || m_Error != 0) {
        return true;
    }

    std::lock_guard<std::mutex> lock(m_RingMutex);

    return static_cast<long>(m_rBufferOut->readAvailable())
           >= m_Audio->m_OutputParameters->m_FramesPerBuffer;
}

bool AudioSource::isPlaying()
{
    return m_Opened && m_Playing;
}

bool AudioSource::process()
{
    /*
        A source that doesn't play is silent : the nodes it shares with
        other sources go on.
    */
    if (!m_Opened || !m_Playing) {
        SPAM(("Not playing\n"));
        this->silence();
        return true;
    }

    /* Until the samples are read, see flushRing() */
    std::unique_lock<std::mutex> lock(m_RingMutex);

    int frames = m_Audio->m_OutputParameters->m_FramesPerBuffer;
    long avail = static_cast<long>(m_rBufferOut->readAvailable());

    /*
        A whole block, or what is left once nothing more will be decoded
        (the end of the file, an error) : the last samples of a file are
        rarely a block.
    */
    if (avail < frames && (avail == 0 || m_Error == 0)) {
        lock.unlock();

        this->silence();

        // EOF reached, send message to Audio
        if (m_Error == AVERROR_EOF && !m_Eof) {
            SPAM(("    => EOF loop=%d\n", m_Loop));

            m_Eof = true;
            this->stop();

            this->sendEvent(SOURCE_EVENT_EOF, 0, true);
        } else if (m_Error == 0) {
            /*
                Nothing decoded yet (a seek that just emptied the buffer, or
                the sound of a video, which the graph doesn't wait for) :
                what decodes may be asleep.
            */
            this->wakeup();
        }

        return true;
    }

    /* Where this block is in the file, and in what goes to the output */
    m_AnchorPts   = m_Clock - static_cast<double>(avail)
                                  / m_Audio->m_OutputParameters->m_SampleRate;
    m_AnchorFrame = m_Audio->m_FramesQueued.load();
    m_AnchorValid = true;

    int got = static_cast<int>(
        m_rBufferOut->read(m_Interleaved, avail < frames ? avail : frames));

    for (int c = 0; c < m_OutCount; c++) {
        float *out      = m_Frames[c];
        const float *in = m_Interleaved + c;

        for (int i = 0; i < got; i++) {
            out[i] = in[static_cast<size_t>(i) * m_OutCount];
        }

        for (int i = got; i < frames; i++) {
            out[i] = 0;
        }
    }

    lock.unlock();

    m_NullFrames = false;

    /* There is room for what is decoded next */
    this->wakeup();

    return true;
}

void AudioSource::closeInternal(bool reset)
{
    // Finish the reader first, any pending call
    // will be finished (seek, read) so we can lock the thread
    if (m_Reader != nullptr) {
        m_Reader->finish();
    }

    /* Nothing below can be freed while it decodes */
    this->stopThread();

    m_Audio->lockQueue();
    m_Audio->lockSources();

    {
        PthreadAutoLock lock(&AVSource::m_FfmpegLock);

        /*
            Both are allocated by initInternal(), whoever owns the container.
            These calls set the pointers to NULL.
        */
        avcodec_free_context(&m_CodecCtx);
        swr_free(&m_SwrCtx);
    }

    if (m_Opened) {
        if (!m_ExternallyManaged) {
            PthreadAutoLock lock(&AVSource::m_FfmpegLock);

            avformat_close_input(&m_Container);
            this->freeIOContext();
        }

        m_CodecCtx = NULL;
        m_SwrCtx   = NULL;
    } else {
        if (!m_ExternallyManaged && m_Reader != NULL) {
            /* Null when FFmpeg failed to open it : it frees it then */
            if (m_Container) {
                avformat_free_context(m_Container);
            }
            this->freeIOContext();

            m_Container = NULL;
        }
    }

    delete m_Reader;
    m_Reader = NULL;

    if (m_TmpPacket && !m_PacketConsumed) {
        av_packet_unref(m_TmpPacket);
    }
    if (!reset) {
        av_packet_free(&m_TmpPacket);
    }

    if (m_TmpFrame.data != NULL) {
        free(m_TmpFrame.data);
        m_TmpFrame.data = NULL;
    }
    m_TmpFrame.size      = 0;
    m_TmpFrame.nbSamples = 0;

    delete m_rBufferOut;
    m_rBufferOut = NULL;

    free(m_Interleaved);
    m_Interleaved = nullptr;

    m_Playing        = false;
    m_PlayWhenReady  = false;
    m_FrameConsumed  = true;
    m_PacketConsumed = true;
    m_Opened         = false;
    m_AudioStream    = -1;
    m_Container      = NULL;
    m_AvioBuffer     = NULL;
    m_Draining       = false;

    m_Audio->unlockQueue();
    m_Audio->unlockSources();
}

void AudioSource::play()
{
    if (m_Playing) {
        return;
    }

    if (!m_Opened) {
        m_PlayWhenReady = true;
        return;
    }

    {
        /* What the graph read before it was paused tells nothing about now */
        std::lock_guard<std::mutex> lock(m_RingMutex);
        m_AnchorValid = false;
    }

    m_Playing       = true;
    m_Stopped       = false;
    m_PlayWhenReady = false;

    SPAM(("Play source @ %p\n", this));

    this->wakeup();

    /* The graph may have been at rest, nothing was playing */
    NIDIUM_PTHREAD_SIGNAL(&m_Audio->m_QueueHaveData);

    this->sendEvent(SOURCE_EVENT_PLAY, 0, false);
}

void AudioSource::pause()
{
    if (!m_Opened) {
        return;
    }

    m_Playing = false;
    this->sendEvent(SOURCE_EVENT_PAUSE, 0, false);
}

void AudioSource::stop()
{
    if (!m_ExternallyManaged) {
        this->seek(0);
    }

    m_Stopped       = true;
    m_Playing       = false;
    m_PlayWhenReady = false;

    this->resetFrames();

    this->sendEvent(SOURCE_EVENT_STOP, 0, false);
}

void AudioSource::close()
{
    this->closeInternal(false);
}

bool AudioSource::isActive()
{
    return m_Playing && m_Error != AVERROR_EOF;
}


AudioSource::~AudioSource()
{
    m_Audio->removeSource(this);
    this->closeInternal(false);
}
// }}}

// {{{ AudioSourceCustom
void AudioSourceCustom::play()
{
    m_Playing = true;

    NIDIUM_PTHREAD_SIGNAL(&m_Audio->m_QueueHaveData);

    this->sendEvent(SOURCE_EVENT_PLAY, 0, false);
}


void AudioSourceCustom::pause()
{
    m_Playing = false;

    this->sendEvent(SOURCE_EVENT_PAUSE, 0, false);
}

void AudioSourceCustom::stop()
{
    m_Playing = false;
    this->seek(0);

    this->sendEvent(SOURCE_EVENT_STOP, 0, false);
}

void AudioSourceCustom::setSeek(SeekCallback cbk, void *custom)
{
    m_SeekCallback = cbk;
    m_Custom       = custom;
}

void AudioSourceCustom::seek(double ms)
{
    m_SeekTime = ms;
    if (m_SeekCallback != NULL) {
        this->callback(AudioSourceCustom::seekMethod, NULL);
    }
}

// Called from Audio thread
void AudioSourceCustom::seekMethod(AudioNode *node, void *custom)
{
    AudioSourceCustom *thiz = static_cast<AudioSourceCustom *>(node);
    thiz->m_SeekCallback(static_cast<AudioSourceCustom *>(node),
                         thiz->m_SeekTime, thiz->m_Custom);
}

bool AudioSourceCustom::isPlaying()
{
    return m_Playing;
}

bool AudioSourceCustom::process()
{
    if (!m_Playing) {
        this->silence();
        return true;
    }

    AudioNodeCustom::process();

    NIDIUM_PTHREAD_SIGNAL(&m_Audio->m_QueueHaveData);

    return true;
}

bool AudioSourceCustom::isActive()
{
    return m_Playing;
}
// }}}

// {{{ AudioProcessor
AudioProcessor::~AudioProcessor(){};
// }}}

} // namespace AV
} // namespace Nidium
