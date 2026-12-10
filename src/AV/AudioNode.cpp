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

#include <pa_ringbuffer.h>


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
#define NODE_IO_FOR(i, io)         \
    int I = 0;                     \
    while (I < io->m_Count) {      \
        if (io->wire[i] != NULL) { \
            I++;
#define NODE_IO_FOR_END(i) \
    }                      \
    i++;                   \
    }

// {{{ AudioNode
AudioNode::AudioNode(int inCount, int outCount, Audio *audio)
    : m_NullFrames(true), m_Processed(false), m_IsConnected(false),
      m_InCount(inCount), m_OutCount(outCount), m_Audio(audio),
      m_DoNotProcess(false)
{
    SPAM(("AudioNode init located at %p\n", this));
    int max;

    // Init exports array
    for (int i = 0; i < NIDIUM_AUDIO_NODE_ARGS_SIZE; i++) {
        m_Args[i] = NULL;
    }

    memset(m_Input, 0, sizeof(m_Input));
    memset(m_Output, 0, sizeof(m_Output));

    // Init node IO queue
    for (int i = 0; i < inCount; i++) {
        m_Input[i] = new NodeLink(NodeLink::kNodeLink_Input, i, this);
    }

    for (int i = 0; i < outCount; i++) {
        m_Output[i] = new NodeLink(NodeLink::kNodeLink_Output, i, this);
    }

    // Malloc node I/O frames
    max      = (inCount > outCount ? inCount : outCount);
    m_Frames = static_cast<float **>(calloc(max, sizeof(void *)));

    for (int i = 0; i < max; i++) {
        m_Frames[i] = NULL;
    }

    // More output than input
    // malloc() the frames
    if (outCount > inCount || inCount == 0) {
        int s = inCount == 0 ? 0 : outCount - inCount;
        for (int i = 0; i < outCount; i++) {
            if (i >= s) {
                m_Frames[i] = this->newFrame();
            }
        }
    }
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

void AudioNode::updateFeedback(AudioNode *nOut)
{
    // SPAM(("updateFeedback called\n"));
    for (int i = 0; i < m_InCount; i++) {
        for (int j = 0; j < m_Input[i]->m_Count; j++) {
            // SPAM(("checking input #%d wire %d; node = %p/%p\n", i, j,
            // m_Input[i]->wire[j]->m_Node, nOut));
            if (!m_Input[i]->wire[j]->m_Feedback
                && m_Input[i]->wire[j]->m_Node == nOut) {
                // SPAM(("= = = = = = = = = = Its a feedback\n"));
                // It's a feedback
                m_Input[i]->wire[j]->m_Feedback = true;
                m_Input[i]->m_HaveFeedback      = true;
                return;
            } else if (!m_Input[i]->wire[j]->m_Feedback) {
                // SPAM(("Go back\n"));
                // Go back a node, and check
                m_Input[i]->wire[j]->m_Node->updateFeedback(nOut);
            }
        }
    }

    return;
}

void AudioNode::updateWiresFrame(int channel, float *frame)
{
    this->updateWiresFrame(channel, frame, NULL);
}
void AudioNode::updateWiresFrame(int channel, float *frame, float *discardFrame)
{
    // Stop updating wire when a framed owned by the node is met
    // Note : If the frame owned is the one that need to be updated
    // (dicardFrame) do not stop and update it
    if (m_Frames[channel] != NULL && m_Frames[channel] != discardFrame
        && this->isFrameOwner(m_Frames[channel])) {
        return;
    }

    m_Frames[channel] = frame;

    if (!m_Output[channel]) {
        return;
    }

    int count = m_Output[channel]->m_Count;
    for (int i = 0; i < count; i++) {
        m_Output[channel]->wire[i]->m_Node->updateWiresFrame(channel, frame,
                                                             discardFrame);
    }

    return;
}

bool AudioNode::queue(NodeLink *in, NodeLink *out)
{
    SPAM(("Connect in node %p; out node %p\n", in->m_Node, out->m_Node));
    NodeIO **inLink;
    NodeIO **outLink;

    // First, make sure we have enough space to connect wire
    inLink  = this->getWire(m_Input[out->m_Channel]);
    outLink = this->getWire(in->m_Node->m_Output[in->m_Channel]);

    if (inLink == NULL || outLink == NULL) {
        return false;
    }

    m_Audio->lockQueue();
    // Connect blocks frames
    if (in->m_Node->m_Frames[in->m_Channel] == NULL) {
        SPAM(("Malloc frame\n"));
        in->m_Node->m_Frames[in->m_Channel] = in->m_Node->newFrame();
        // m_Frames[out->m_Channel] = in->m_Node->m_Frames[in->m_Channel];
    }

    if (out->m_Count == 0 && in->m_Count == 0 && in->m_Node != out->m_Node) {
        SPAM(("Frame previously assigned\n"));
        // Frame was previously assigned, update next outputs
        if (m_Frames[out->m_Channel] != NULL) {
            float *discard           = m_Frames[out->m_Channel];
            m_Frames[out->m_Channel] = NULL;

            SPAM(("Update wires\n"));
            this->updateWiresFrame(
                out->m_Channel, in->m_Node->m_Frames[in->m_Channel], discard);

            SPAM(("Freeing frame @ %p\n", discard));
            free(discard);
        }
        m_Frames[out->m_Channel] = in->m_Node->m_Frames[in->m_Channel];
    } else if (out->m_Count == 1 || in->m_Count == 1
               || in->m_Node == out->m_Node) {
        // Multiple input or output on same channel
        // need to use an internal buffer

        m_Frames[out->m_Channel] = this->newFrame();

        SPAM(("Update wires\n"));
        this->updateWiresFrame(out->m_Channel, m_Frames[out->m_Channel]);

        SPAM(("Using custom frames\n"));
    }

    // Then connect wires
    *inLink = new NodeIO(in->m_Node, in->m_Channel);

    // And update input node wires
    *outLink = new NodeIO(out->m_Node, out->m_Channel);

    in->m_Count++;
    out->m_Count++;

    // Check if wire created a feedback somewhere
    this->updateFeedback(out->m_Node);

    // Go trought all the node connected to this one,
    // and update "isConnected" for each one.
    in->m_Node->updateIsConnected();

    m_Audio->unlockQueue();

    return true;
}

bool AudioNode::unqueue(NodeLink *input, NodeLink *output)
{
    m_Audio->lockQueue();
    NodeLink *wiresIn, *wiresOut;
    int count;

    wiresIn  = m_Input[output->m_Channel];
    wiresOut = input->m_Node->m_Output[input->m_Channel];

    // Find connecting wires and delete them
    count = wiresIn->m_Count;
    for (int i = 0; i < count; i++) {
        if (wiresIn->wire[i] != NULL
            && wiresIn->wire[i]->m_Node == input->m_Node) {
            delete wiresIn->wire[i];
            wiresIn->wire[i] = NULL;
            wiresIn->m_Count--;
            break;
        }
    }

    count = wiresOut->m_Count;
    for (int i = 0; i < count; i++) {
        if (wiresOut->wire[i] != NULL
            && wiresOut->wire[i]->m_Node == output->m_Node) {
            delete wiresOut->wire[i];
            wiresOut->wire[i] = NULL;
            wiresOut->m_Count--;
            break;
        }
    }

    // Check if no remaning wire exist on the node channel
    bool empty = true;
    for (int i = 0; i < wiresIn->m_Count; i++) {
        if (wiresIn->wire[i] != NULL) {
            empty = false;
        }
    }

    if (empty) {
        // Output node input channel is orpheline, set his frame to null
        // If the frame is needed later, the fx queue will handle it
        if (m_Frames[output->m_Channel] != NULL
            && this->isFrameOwner(m_Frames[output->m_Channel])) {
            free(m_Frames[output->m_Channel]);
        }
        m_Frames[output->m_Channel] = NULL;
        // Forward update the queue
        this->updateWiresFrame(output->m_Channel, m_Frames[output->m_Channel]);
        wiresIn->m_Count = 0;
    }

    /* The two nodes may not be wired together anymore */
    this->updateIsConnected();
    input->m_Node->updateIsConnected();

    m_Audio->unlockQueue();
    return true;
}

void AudioNode::processQueue()
{
    SPAM(("Process queue on %p\n", this));

    if (!m_IsConnected) {
        SPAM(("    Node is not connected %p\n", this));
        return;
    }

    // Let's go for a new round.
    // First mark all output as unprocessed
    for (int i = 0; i < m_OutCount; i++) {
        int j = 0;
        NODE_IO_FOR(j, m_Output[i])
        SPAM(("    Marking output at %p as unprocessed (%p)\n",
              m_Output[i]->wire[j]->m_Node, this));
        m_Output[i]->wire[j]->m_Node->m_Processed = false;
        NODE_IO_FOR_END(j)
    }

    // Do we have all data we need to process this node?
    for (int i = 0; i < m_InCount; i++) {
        int j = 0;
        NODE_IO_FOR(j, m_Input[i])
        if (!m_Input[i]->wire[j]->m_Node->m_Processed
            && m_Input[i]->wire[j]->m_Node->m_IsConnected) {
            SPAM(("    Input %p havn't been processed, return\n",
                  m_Input[i]->wire[j]->m_Node));
            // Needed data havn't been processed yet. Return.
            return;
        } else {
            if (!m_Input[i]->wire[j]->m_Node->m_IsConnected) {
                SPAM(("    Input %p isn't connected. No need to process\n",
                      m_Input[i]->wire[j]->m_Node));
            } else {
                SPAM(("    Input at %p is already processed\n",
                      m_Input[i]->wire[j]->m_Node));
            }
        }
        NODE_IO_FOR_END(j)
    }

    // Some sanity check and merge input if needed
    for (int i = 0; i < m_InCount; i++) {
        // Something is wrong (ie : node is not connected)
        if (m_Frames[i] == NULL) {
            SPAM(("    => Found a NULL frame. Fixing it\n"));
            m_Frames[i] = this->newFrame();
            this->updateWiresFrame(i, m_Frames[i]);
        }

        /*
            With one input, the frame of the channel is usually the one of
            the node before : nothing to do. Else it's the sum of the
            inputs. That includes a lone input with its own frame, which is
            what is left when the other inputs were disconnected.
        */
        bool mix = m_Input[i]->m_Count > 1;

        if (m_Input[i]->m_Count == 1 && !m_Input[i]->m_HaveFeedback) {
            int j = 0;
            NODE_IO_FOR(j, m_Input[i])
            mix = m_Input[i]->wire[j]->frame() != m_Frames[i];
            NODE_IO_FOR_END(j)
        }

        if (mix) {
            // Reset buffer
            if (!m_Input[i]->m_HaveFeedback) {
                /* m_BufferSize is the size in bytes of one channel */
                memset(m_Frames[i], 0,
                       m_Audio->m_OutputParameters->m_BufferSize);
            }

            // Merge all input
            int j = 0;
            NODE_IO_FOR(j, m_Input[i])
            /* A node that isn't fed anymore has no frame, or an old one */
            float *inFrame = m_Input[i]->wire[j]->frame();
            if (inFrame != NULL && m_Frames[i] != inFrame
                && m_Input[i]->wire[j]->m_Node->m_IsConnected) {
                SPAM(("    Merging input #%d from %p to %p\n",
                      m_Input[i]->m_Channel, m_Input[i]->wire[j]->m_Node,
                      this));
                SPAM(("    frames=%p from %p\n", m_Frames[i], inFrame));
                for (int k = 0;
                     k < m_Audio->m_OutputParameters->m_FramesPerBuffer; k++) {
                    m_Frames[i][k] += inFrame[k];
                }
            }
            NODE_IO_FOR_END(j)
        }
    }

    if (!m_DoNotProcess) {
        if (!this->process()) {
            SPAM(("Failed to process node at %p\n", this));
            m_Processed = true;
            return; // XXX : This need to be double checked
        }
    } else {
        SPAM(("Node marked as doNotProcess\n"));
    }

    for (int i = 0; i < m_OutCount; i++) {
        // Have multiple data on one output.
        // Copy output data to next bloc
        if (m_Output[i]->m_Count > 1) {
            int j = 0;
            NODE_IO_FOR(j, m_Output[i])
            float *outFrame = m_Output[i]->wire[j]->frame();
            if (outFrame != NULL && outFrame != m_Frames[i]) {
                for (int k = 0;
                     k < m_Audio->m_OutputParameters->m_FramesPerBuffer; k++) {
                    outFrame[k] = m_Frames[i][k];
                }
            }
            NODE_IO_FOR_END(j)
        }
    }

    SPAM(("Marking node %p as processed\n", this));
    m_Processed = true;

    // Go process next outputs
    int count = 0;
    for (int i = 0; i < m_OutCount; i++) {
        int j = 0;
        NODE_IO_FOR(j, m_Output[i])
        if (!m_Output[i]->wire[j]->m_Node->m_Processed) {
            m_Output[i]->wire[j]->m_Node->processQueue();
        }
        if (m_Output[i]->wire[j]->m_Node->m_Processed) {
            count++;
        }
        NODE_IO_FOR_END(j)
    }

    SPAM(("----- processQueue on node %p finished\n", this));
}

float *AudioNode::newFrame()
{
/* Number of samples of a frame (one channel) */
#define FRAME_SIZE m_Audio->m_OutputParameters->m_FramesPerBuffer
    float *ret = static_cast<float *>(
        calloc(FRAME_SIZE * sizeof(float) + sizeof(void *), 1));
    if (ret != NULL) {
        // Store at the end of the frame array
        // a pointer to the frame owner
        ptrdiff_t addr = reinterpret_cast<ptrdiff_t>(this);
        void *p        = reinterpret_cast<void *>(addr);
        float *tmp = &ret[FRAME_SIZE];
        memcpy(tmp, &p, sizeof(void *));
    }
    return ret;
#undef FRAME_SIZE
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

    // Disconnect algorithm :
    //  - Start from the node and free internal frames (frame id > input count)
    //  - Go trought all input wire to find connected node
    //      - Itterate over nodes output and delete the wire
    //  - Delete destructing node input wire
    //
    //  - Go trought all output
    //      - Free frame owned by the node, set it to NULL then forward update
    //      the frames for output nodes (the frames will be set to NULL, if
    //      needed the FX queue will alloc a new frame on next run)
    //  - Delete the wires, using the same technique than inputs

    /* The nodes wired to this one : they may not be connected anymore without it */
    std::vector<AudioNode *> neighbours;

    for (int i = 0; i < m_InCount; i++) {
        for (int j = 0; j < NIDIUM_AUDIO_NODE_WIRE_SIZE; j++) {
            if (m_Input[i]->wire[j] && m_Input[i]->wire[j]->m_Node != this) {
                neighbours.push_back(m_Input[i]->wire[j]->m_Node);
            }
        }
    }

    for (int i = 0; i < m_OutCount; i++) {
        for (int j = 0; j < NIDIUM_AUDIO_NODE_WIRE_SIZE; j++) {
            if (m_Output[i]->wire[j] && m_Output[i]->wire[j]->m_Node != this) {
                neighbours.push_back(m_Output[i]->wire[j]->m_Node);
            }
        }
    }

    SPAM(("--- Disconnect inputs\n"));
    for (int i = 0; i < m_InCount; i++) {
        int count = m_Input[i]->m_Count;
        SPAM(("    node have %d input\n", count));
        // Free internal frames
        if (i > m_OutCount) {
            if (m_Frames[i] != NULL && this->isFrameOwner(m_Frames[i])) {
                free(m_Frames[i]);
                m_Frames[i] = NULL;
            }
        }
        // Find all connected inputs
        for (int j = 0; j < count; j++) {
            if (m_Input[i]->wire[j] != NULL) { // Got a wire to a node
                AudioNode *outNode = m_Input[i]->wire[j]->m_Node;
                SPAM(("    found a wire to node %p\n", outNode));
                SPAM(("    output node have %d output\n", m_OutCount));
                for (int k = 0; k < outNode->m_OutCount;
                     k++) { // Go trought each output and wire
                    int wireCount = outNode->m_Output[k]->m_Count;
                    SPAM(("      #%d wire = %d\n", k, wireCount));
                    for (int l = 0; l < wireCount; l++) {
                        if (outNode->m_Output[k]->wire[l] != NULL) {
                            SPAM(("      wire=%d node=%p\n", l,
                                  outNode->m_Output[k]->wire[l]->m_Node));
                            // Found a wire connected to this node, delete it
                            if (outNode->m_Output[k]->wire[l]->m_Node == this) {
                                SPAM(("      DELETE\n"));
                                delete outNode->m_Output[k]->wire[l];
                                outNode->m_Output[k]->wire[l] = NULL;
                                outNode->m_Output[k]->m_Count--;
                            }
                        }
                    }
                }
                SPAM(("    Deleting input wire\n"));
                // Deleting input wire
                delete m_Input[i]->wire[j];
                m_Input[i]->wire[j] = NULL;
                m_Input[i]->m_Count--;
            }
        }
    }


    SPAM(("--- Disconnect ouputs\n"));
    for (int i = 0; i < m_OutCount; i++) {
        int count = m_Output[i]->m_Count;
        SPAM(("    node have %d output on channel %d/%d\n", count,
              m_Output[i]->m_Channel, i));
        // Free remaining frames owned by the node
        // And forward update it
        if (m_Frames[i] != NULL && this->isFrameOwner(m_Frames[i])) {
            float *frame = m_Frames[i];
            m_Frames[i] = NULL;
            this->updateWiresFrame(i, m_Frames[i]);
            free(frame);
        }
        for (int j = 0; j < count; j++) {
            if (m_Output[i]->wire[j] != NULL) {
                AudioNode *inNode = m_Output[i]->wire[j]->m_Node;
                SPAM(("    found a wire to node %p\n", inNode));
                SPAM(("    input node have %d input\n", m_OutCount));
                for (int k = 0; k < inNode->m_InCount; k++) {
                    int wireCount = inNode->m_Input[k]->m_Count;
                    SPAM(("      #%d wire = %d\n", k, wireCount));
                    for (int l = 0; l < wireCount; l++) {
                        if (inNode->m_Input[k]->wire[l] != NULL) {
                            SPAM(("      wire=%d node=%p\n", l,
                                  inNode->m_Input[k]->wire[l]->m_Node));
                            if (inNode->m_Input[k]->wire[l]->m_Node == this) {
                                SPAM(("      DELETE\n"));
                                delete inNode->m_Input[k]->wire[l];
                                inNode->m_Input[k]->wire[l] = NULL;
                                inNode->m_Input[k]->m_Count--;
                            }
                        }
                    }
                }
                SPAM(("    Deleting input wire\n"));
                delete m_Output[i]->wire[j];
                m_Output[i]->wire[j] = NULL;
                m_Output[i]->m_Count--;
            }
        }
    }

    for (AudioNode *node : neighbours) {
        node->updateIsConnected();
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

/* Every node that a wire links to this one, directly or not */
void AudioNode::collectWired(std::vector<AudioNode *> &nodes)
{
    if (std::find(nodes.begin(), nodes.end(), this) != nodes.end()) {
        return;
    }

    nodes.push_back(this);

    for (int i = 0; i < m_InCount; i++) {
        for (int j = 0; j < NIDIUM_AUDIO_NODE_WIRE_SIZE; j++) {
            if (m_Input[i]->wire[j] != NULL) {
                m_Input[i]->wire[j]->m_Node->collectWired(nodes);
            }
        }
    }

    for (int i = 0; i < m_OutCount; i++) {
        for (int j = 0; j < NIDIUM_AUDIO_NODE_WIRE_SIZE; j++) {
            if (m_Output[i]->wire[j] != NULL) {
                m_Output[i]->wire[j]->m_Node->collectWired(nodes);
            }
        }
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
        for (int j = 0; j < NIDIUM_AUDIO_NODE_WIRE_SIZE; j++) {
            if (links[i]->wire[j] != NULL
                && links[i]->wire[j]->m_Node->reaches(source, seen)) {
                return true;
            }
        }
    }

    return false;
}

/*
    A node is processed when samples can come to it from a source and go
    from it to a target. A wire added or removed changes that for all the
    nodes it links : one that isn't fed anymore must not be mixed by the
    next one, its frame would be played again and again.
*/
bool AudioNode::updateIsConnected()
{
    std::vector<AudioNode *> nodes;
    std::vector<AudioNode *> seen;

    this->collectWired(nodes);

    for (AudioNode *node : nodes) {
        seen.clear();
        bool fed = node->reaches(true, seen);

        seen.clear();
        node->m_IsConnected = fed && node->reaches(false, seen);
    }

    return m_IsConnected;
}

void AudioNode::resetProcessed(uint64_t round)
{
    if (m_Round == round) {
        return;
    }

    m_Round     = round;
    m_Processed = false;

    for (int i = 0; i < m_OutCount; i++) {
        int j = 0;
        NODE_IO_FOR(j, m_Output[i])
        m_Output[i]->wire[j]->m_Node->resetProcessed(round);
        NODE_IO_FOR_END(j)
    }
}

/*
    A block of silence. Unlike resetFrames(), every time : the nodes after
    this one work in its frames.
*/
void AudioNode::silence()
{
    for (int i = 0; i < m_OutCount; i++) {
        if (m_Frames[i] != NULL) {
            this->resetFrame(i);
        }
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
    : AudioNode(0, out, audio), m_OutputParameters(NULL),
      m_BufferNotEmpty(NULL), m_rBufferOut(NULL), m_Reader(NULL),
      m_ExternallyManaged(external), m_Playing(false), m_PlayWhenReady(false),
      m_Stopped(false), m_Loop(false), m_NbChannel(0), m_CodecCtx(NULL),
      m_TmpPacket(NULL), m_Clock(0), m_FrameConsumed(true),
      m_PacketConsumed(true), m_SamplesConsumed(0), m_AudioStream(-1),
      m_FailedDecoding(0), m_SwrCtx(NULL),
      m_AvioBuffer(NULL), m_rBufferOutData(NULL)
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

    // Dump information about file onto standard error
    av_dump_format(m_Container, 0, "Memory input", 0);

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

    m_TmpPacket      = new AVPacket();
    m_TmpPacket->pts = AV_NOPTS_VALUE;
    m_TmpPacket->dts = AV_NOPTS_VALUE;
    m_TmpPacket->pos = -1;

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
    m_rBufferOut = new PaUtilRingBuffer();
    if (!(m_rBufferOutData = calloc(bufferSize * NIDIUM_AUDIO_BUFFER_MULTIPLIER,
                                    Audio::FLOAT32 * m_OutCount))) {
        return ERR_OOM;
    }

    if (0 > PaUtil_InitializeRingBuffer(
                static_cast<PaUtilRingBuffer *>(m_rBufferOut),
                (Audio::FLOAT32 * m_OutCount),
                bufferSize * NIDIUM_AUDIO_BUFFER_MULTIPLIER,
                m_rBufferOutData)) {
        fprintf(stderr, "Failed to init output ringbuffer\n");
        return ERR_OOM;
    }

    AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
    int outSampleRate      = m_Audio->m_OutputParameters->m_SampleRate;

    /*
        swresample converts what the decoder gives to what the graph uses :
        interleaved floats, stereo, at the sample rate of the output.
    */
    if (m_CodecCtx->sample_fmt != AV_SAMPLE_FMT_FLT
        || m_CodecCtx->sample_rate != outSampleRate
        || av_channel_layout_compare(&m_CodecCtx->ch_layout, &stereo) != 0) {
        AVChannelLayout in = {}, out = AV_CHANNEL_LAYOUT_STEREO_DOWNMIX;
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
            fprintf(stderr, "Failed to init sample resampling converter\n");
            return ERR_NO_RESAMPLING_CONVERTER;
        }
    }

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
                          PaUtil_GetRingBufferReadAvailable(m_rBufferOut))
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

// This method is used when the source is externally managed
// (To fill a packet to the source)
void AudioSource::buffer(AVPacket *pkt)
{
    m_TmpPacket      = pkt;
    m_PacketConsumed = false;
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

    ring_buffer_size_t avail = PaUtil_GetRingBufferWriteAvailable(m_rBufferOut);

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

    avail     = PaUtil_GetRingBufferWriteAvailable(m_rBufferOut);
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

        // XXX : Right now, source output is always stereo
        m_TmpFrame.data = static_cast<float *>(
            malloc(maxSamples * Audio::FLOAT32 * 2));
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
               inSamples * Audio::FLOAT32 * 2);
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

        PaUtil_WriteRingBuffer(
            m_rBufferOut, m_TmpFrame.data + m_SamplesConsumed * channels,
            write);

        copied += write;
        m_SamplesConsumed += write;

        m_Clock
            += write * (1.0 / m_Audio->m_OutputParameters->m_SampleRate);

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

double AudioSource::getClock()
{
    if (!m_Opened) return 0;

    ring_buffer_size_t decodedSamples
        = PaUtil_GetRingBufferReadAvailable(m_rBufferOut);
    double decodedDuration
        = decodedSamples * (1.0 / m_Audio->m_OutputParameters->m_SampleRate);

    double audioLatency = m_Audio->getLatency();

    double ret = m_Clock - decodedDuration - audioLatency;

    SPAM(("source clock=%f decodingBuffer=%f originalClock=%f\n", ret,
          decodedDuration, m_Clock));

    return ret < 0 ? 0 : ret;
}

double AudioSource::drop(double sec)
{
    ring_buffer_size_t drop
        = ceil(sec / 1.0 * m_Audio->m_OutputParameters->m_SampleRate);
    /* Not the thread that usually reads it, see flushRing() */
    std::unique_lock<std::mutex> lock(m_RingMutex);
    ring_buffer_size_t avail      = PaUtil_GetRingBufferReadAvailable(m_rBufferOut);
    ring_buffer_size_t actualDrop = drop > avail ? avail : drop;

    PaUtil_AdvanceRingBufferReadIndex(m_rBufferOut, actualDrop);
    lock.unlock();

    double actualDropDuration
        = actualDrop * 1.0 / m_Audio->m_OutputParameters->m_SampleRate;

    SPAM(("drop=%f nbSample=%ld actualDrop=%ld/%f\n", sec, drop, actualDrop,
          actualDropDuration));

    return actualDropDuration;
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

    if (m_ExternallyManaged) {
        delete m_TmpPacket;
        m_TmpPacket = NULL;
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

    PaUtil_FlushRingBuffer(m_rBufferOut);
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

    return PaUtil_GetRingBufferReadAvailable(m_rBufferOut)
           > m_Audio->m_OutputParameters->m_FramesPerBuffer;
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

    // Make sure enough data is available
    if (m_Audio->m_OutputParameters->m_FramesPerBuffer
        >= PaUtil_GetRingBufferReadAvailable(m_rBufferOut)) {
        lock.unlock();

        this->silence();
        // SPAM(("Not enough to read\n"));
        // EOF reached, send message to Audio
        if (m_Error == AVERROR_EOF && !m_Eof) {
            SPAM(("    => EOF loop=%d\n", m_Loop));

            m_Eof = true;
            this->stop();

            this->sendEvent(SOURCE_EVENT_EOF, 0, true);
        }
        SPAM(("Not enough data to read %ld\n",
              PaUtil_GetRingBufferReadAvailable(m_rBufferOut)));

        /* The end of the file, or a seek that just emptied the buffer */
        return true;
    }

    // Get the frame
    if (m_OutCount > 1) { // More than 1 channel, need to split
        float *tmp;
        int j;

        j = 0;
        // TODO : malloc each time could be avoided?
        tmp = static_cast<float *>(
            malloc(m_Audio->m_OutputParameters->m_BufferSize * m_OutCount));

        PaUtil_ReadRingBuffer(m_rBufferOut, tmp,
                              m_Audio->m_OutputParameters->m_FramesPerBuffer);

        for (int i = 0; i < m_Audio->m_OutputParameters->m_FramesPerBuffer;
             i++) {
            for (int c = 0; c < m_OutCount; c++) {
                m_Frames[c][i] = tmp[j];
                j++;
            }
        }

        free(tmp);
    } else {
        PaUtil_ReadRingBuffer(m_rBufferOut, m_Frames[0],
                              m_Audio->m_OutputParameters->m_FramesPerBuffer);
    }

    lock.unlock();

    m_NullFrames = false;

    if (m_ThreadCreated) {
        /* There is room for what its thread decodes next */
        this->wakeup();
    }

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

        this->flushRing();
        free(m_rBufferOutData);

        m_CodecCtx       = NULL;
        m_SwrCtx         = NULL;
        m_rBufferOutData = NULL;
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

    if (!m_PacketConsumed) {
        av_packet_unref(m_TmpPacket);
    }
    if (!reset && !m_ExternallyManaged) {
        delete m_TmpPacket;
        m_TmpPacket = NULL;
    }

    if (m_TmpFrame.data != NULL) {
        free(m_TmpFrame.data);
        m_TmpFrame.data = NULL;
    }
    m_TmpFrame.size      = 0;
    m_TmpFrame.nbSamples = 0;

    delete m_rBufferOut;
    m_rBufferOut = NULL;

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
