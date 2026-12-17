/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef av_audiodevice_h__
#define av_audiodevice_h__

#include <string>
#include <vector>

namespace Nidium {
namespace AV {

/* Why a device couldn't be opened */
enum class AudioError
{
    kNone,
    /* There is none, or none that has this id */
    kNotFound,
    /* The user, or the system, doesn't want the application to listen */
    kDenied,
    /* The same, on macOS, because the application doesn't say why it wants to */
    kNoReason,
    /* It's there and doesn't start */
    kFailed
};

/* A microphone, or something to play sound with */
struct AudioDevice
{
    /* The same from a launch to the next, as far as the system keeps it */
    std::string id;
    std::string name;
    bool isDefault = false;
    int channels   = 0;
    /* The one it works at : what costs no conversion */
    int sampleRate = 0;

    /*
        The ones there are, |input| for microphones. It asks the system, which
        takes a while : not for the thread of the loop. One file for each
        library (Audio*Cubeb.cpp, Audio*PortAudio.cpp).
    */
    static std::vector<AudioDevice> List(bool input);
};

} // namespace AV
} // namespace Nidium

#endif
