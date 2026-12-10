/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "AudioNodeDelay.h"

namespace Nidium {
namespace AV {

AudioNodeDelay::AudioNodeDelay(int inCount, int outCount, Audio *audio)
    : AudioNodeProcessor(inCount, outCount, audio)
{
    m_Args[0]
        = new ExportsArgs("wet", DOUBLE, WET, AudioNodeDelay::argCallback);
    m_Args[1]
        = new ExportsArgs("delay", INT, DELAY, AudioNodeDelay::argCallback);
    m_Args[2] = new ExportsArgs("feedback", DOUBLE, FEEDBACK,
                                AudioNodeDelay::argCallback);

    /* A delay line per channel : one for all would have their samples in turn */
    for (int i = 0; i < inCount; i++) {
        m_DelayProcessors.push_back(new AudioProcessorDelay(
            m_Audio->m_OutputParameters->m_SampleRate, 2000));

        this->setProcessor(i, m_DelayProcessors.back());
    }
}

AudioNodeDelay::~AudioNodeDelay()
{
    for (AudioProcessorDelay *processor : m_DelayProcessors) {
        delete processor;
    }
}

void AudioNodeDelay::argCallback(AudioNode *node, int id, void *tmp, int size)
{
    AudioNodeDelay *thiz = static_cast<AudioNodeDelay *>(node);
    for (AudioProcessorDelay *processor : thiz->m_DelayProcessors) {
        switch (id) {
            case DELAY:
                processor->setDelay(*static_cast<int *>(tmp));
                break;
            case WET:
                processor->setWet(*static_cast<double *>(tmp));
                break;
            case FEEDBACK:
                processor->setFeedback(*static_cast<double *>(tmp));
                break;
        }
    }
}

} // namespace AV
} // namespace Nidium
