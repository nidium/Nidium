/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef av_audionodeanalyser_h__
#define av_audionodeanalyser_h__

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

#include "AudioNode.h"

namespace Nidium {
namespace AV {

/*
    What is heard, for what draws it : the node lets its inputs through and
    keeps their last samples (the queue thread writes each block in a ring,
    with the frame of the graph it is), and gives from any of them the
    samples that are heard now (Audio::getHeardFrame() : the latency of the
    output is already counted) and their spectrum, made here. What the
    graph made in advance isn't given yet.
*/
class AudioNodeAnalyser : public AudioNode
{
public:
    /* Frames kept per channel : the latency of the output and the longest window */
    static constexpr int kRing = 1 << 16;
    /* The longest window that is given */
    static constexpr int kMaxFrames = 1 << 14;

    AudioNodeAnalyser(int inCount, int outCount, Audio *audio);
    ~AudioNodeAnalyser();

    bool process() override;

    /*
        The |count| frames that end with the one heard now, of input
        |channel| (-1 : the mean of the inputs). False when they are all
        silence. Any thread but the queue's.
    */
    bool samples(float *out, int count, int channel);

    /*
        The magnitudes of the |count| first bins of the transform of the
        2 x |count| frames that end with the one heard now (a power of two),
        not scaled (a full sine of the frequency of a bin gives count / 2,
        and half with the window of Hann). False when they are silence.
    */
    bool spectrum(float *out, int count, int channel, bool hann);

private:
    /* Kept per input : kRing frames, the frame of the graph at i is at i % kRing */
    std::vector<std::unique_ptr<float[]>> m_Ring;
    /* The frames written are the ones before this one (frames of the graph) */
    std::atomic<uint64_t> m_Written{ 0 };
    bool m_Started = false;

    /* For spectrum(), on the thread that asks */
    std::vector<float> m_Window;
    std::vector<float> m_Real;
    std::vector<float> m_Imaginary;
};

} // namespace AV
} // namespace Nidium

#endif
