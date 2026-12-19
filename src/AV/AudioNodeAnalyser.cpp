/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "AudioNodeAnalyser.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "Audio.h"

namespace Nidium {
namespace AV {

AudioNodeAnalyser::AudioNodeAnalyser(int inCount, int outCount, Audio *audio)
    : AudioNode(inCount, outCount, audio)
{
    if (inCount < 1 || outCount != inCount) {
        throw new AudioNodeException(
            "An analyser has as many outputs as inputs, one at least");
    }

    for (int i = 0; i < inCount; i++) {
        m_Ring.emplace_back(new float[kRing]());
    }
}

AudioNodeAnalyser::~AudioNodeAnalyser()
{
}

bool AudioNodeAnalyser::process()
{
    /* The frame of the graph this block will be : the output counts them once it has it */
    uint64_t at      = m_Audio->m_FramesQueued.load();
    uint64_t written = m_Written.load(std::memory_order_relaxed);
    int frames       = m_Audio->m_OutputParameters->m_FramesPerBuffer;

    /* Rounds it wasn't in (not connected) : silence */
    if (m_Started && at > written) {
        uint64_t gap = std::min<uint64_t>(at - written, kRing);

        for (auto &ring : m_Ring) {
            for (uint64_t i = 0; i < gap; i++) {
                ring[(written + i) % kRing] = 0;
            }
        }
    }

    for (int c = 0; c < m_InCount; c++) {
        float *ring       = m_Ring[c].get();
        const float *from = m_Frames[c];

        for (int i = 0; i < frames; i++) {
            ring[(at + i) % kRing] = from[i];
        }
    }

    m_Started = true;
    /* A round that didn't reach the output is made again on the same frames */
    m_Written.store(at + frames, std::memory_order_release);

    /* The inputs go through as they are */
    return true;
}

bool AudioNodeAnalyser::samples(float *out, int count, int channel)
{
    count = std::min(count, kMaxFrames);

    if (count <= 0) {
        return false;
    }

    int64_t written
        = static_cast<int64_t>(m_Written.load(std::memory_order_acquire));
    double heard = m_Audio->getHeardFrame();
    /* What is heard was written; before the output played, the last written */
    int64_t end
        = heard > 0 ? std::min(written, static_cast<int64_t>(heard)) : written;
    /*
        Never where the queue thread writes next (the frames a ring before
        the next block) : with a margin of kMaxFrames for that block
    */
    int64_t oldest = written - (kRing - kMaxFrames);
    bool sound     = false;

    end = std::max(end, oldest + count);

    for (int i = 0; i < count; i++) {
        int64_t frame = end - count + i;
        float value   = 0;

        if (frame >= 0 && frame < written) {
            size_t at = static_cast<size_t>(frame % kRing);

            if (channel >= 0) {
                value = m_Ring[channel][at];
            } else {
                for (int c = 0; c < m_InCount; c++) {
                    value += m_Ring[c][at];
                }
                value /= m_InCount;
            }
        }

        out[i] = value;
        sound  = sound || value != 0;
    }

    return sound;
}

bool AudioNodeAnalyser::spectrum(float *out, int count, int channel, bool hann)
{
    int size = 2;

    while (size < count * 2 && size < kMaxFrames) {
        size <<= 1;
    }

    if (count <= 0 || size != count * 2) {
        return false;
    }

    m_Real.resize(size);
    m_Imaginary.assign(size, 0);

    bool sound = this->samples(m_Real.data(), size, channel);

    if (hann) {
        if (static_cast<int>(m_Window.size()) != size) {
            m_Window.resize(size);
            for (int i = 0; i < size; i++) {
                m_Window[i] = static_cast<float>(
                    0.5 - 0.5 * std::cos(2 * M_PI * i / (size - 1)));
            }
        }

        for (int i = 0; i < size; i++) {
            m_Real[i] *= m_Window[i];
        }
    }

    /* In place, radix 2 : the samples in the order of their reversed bits, then the butterflies */
    for (int i = 1, j = 0; i < size; i++) {
        int bit = size >> 1;

        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;

        if (i < j) {
            std::swap(m_Real[i], m_Real[j]);
        }
    }

    float *re = m_Real.data();
    float *im = m_Imaginary.data();

    for (int length = 2; length <= size; length <<= 1) {
        double angle   = -2 * M_PI / length;
        double stepCos = std::cos(angle), stepSin = std::sin(angle);
        int half = length >> 1;

        for (int start = 0; start < size; start += length) {
            double c = 1, s = 0;

            for (int k = 0; k < half; k++) {
                int a = start + k, b = a + half;
                float x = static_cast<float>(re[b] * c - im[b] * s);
                float y = static_cast<float>(re[b] * s + im[b] * c);

                re[b] = re[a] - x;
                im[b] = im[a] - y;
                re[a] += x;
                im[a] += y;

                double next = c * stepCos - s * stepSin;
                s           = c * stepSin + s * stepCos;
                c           = next;
            }
        }
    }

    for (int i = 0; i < count; i++) {
        out[i] = std::sqrt(re[i] * re[i] + im[i] * im[i]);
    }

    return sound;
}

} // namespace AV
} // namespace Nidium
