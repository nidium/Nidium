/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef av_audiooutput_h__
#define av_audiooutput_h__

#include <string>

#include "AV/AudioDevice.h"

namespace Nidium {
namespace AV {

/*
    Where the sound goes : an output device of the system, through
    the library nidium was built with (NIDIUM_AUDIO_BACKEND : cubeb or
    PortAudio, one file each, AudioOutput*.cpp). It's the only code that
    knows about it.

    The device asks for its samples : once open() returned true the callback
    is called by a thread of the system, which can't wait (no lock that
    something slow holds, no allocation), until close() returns.
*/
class AudioOutput
{
public:
    /* Writes |frames| frames at |out| : interleaved floats, between -1 and 1 */
    typedef void (*Callback)(void *user, float *out, int frames);

    /* Null when the system has nothing to play sound with */
    static AudioOutput *Create();
    /* The library behind : "cubeb", "portaudio" */
    static const char *Backend();

    /*
        What the sound of the application is among the sound of the others (Audio.sessionType,
        navigator.audioSession.type) : on iOS the category of its session, applied at once if something
        plays. Auto and Playback stop the music of the others, Mixed plays with it, Ambient too and is
        silenced by the switch of the phone, Transient lowers the others while it plays, TransientSolo
        stops them, PlayAndRecord also listens. Kept, and nothing else, where there is no such thing.
    */
    enum SessionType {
        kSession_Auto,
        kSession_Playback,
        kSession_Mixed,
        kSession_Ambient,
        kSession_Transient,
        kSession_TransientSolo,
        kSession_PlayAndRecord
    };
    static void SetSessionType(SessionType type);
    static SessionType GetSessionType();
    /* Applies the type to the system, where it has a session (the backend) */
    static void ApplySession();

    /* The same, with what the library itself plays with : "cubeb/audiounit-rust" */
    virtual const char *name()
    {
        return AudioOutput::Backend();
    }

    virtual ~AudioOutput()
    {
    }

    /* The sample rate of the device : what costs it no conversion. 0 when it can't be told */
    virtual int deviceSampleRate() = 0;

    /*
        Opens the device and starts it. |latencyFrames| is what is wished
        between a sample given and a sample heard : the device does what
        it can, latency() tells. |device| is an id of AudioDevice, or nothing
        for the default one, which is followed when it changes. It can be
        opened again once it was closed.
    */
    virtual AudioError open(const std::string &device,
                            int channels,
                            int sampleRate,
                            int latencyFrames,
                            Callback callback,
                            void *user) = 0;

    /* Stops : the callback isn't called anymore once it returned */
    virtual void close() = 0;

    /*
        Seconds between the time a sample is given to the callback and the
        time it's heard. Any thread but the one of the callback.
    */
    virtual double latency() = 0;
};

} // namespace AV
} // namespace Nidium

#endif
