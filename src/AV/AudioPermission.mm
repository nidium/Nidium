/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#import <AVFoundation/AVFoundation.h>

#include "AudioInput.h"

namespace Nidium {
namespace AV {

/*
    macOS gives silence to an application that wasn't allowed to listen, and
    ends one that doesn't say why it wants to : both are known before the
    microphone is opened. Who is asked for is the application that started
    this one, when it's a terminal.
*/
void AudioInput::RequestPermission(void (*done)(void *user, AudioError error),
                                   void *user)
{
    if (![[NSBundle mainBundle] objectForInfoDictionaryKey:@"NSMicrophoneUsageDescription"]) {
        done(user, AudioError::kNoReason);
        return;
    }

    switch ([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio]) {
        case AVAuthorizationStatusAuthorized:
            done(user, AudioError::kNone);
            break;
        case AVAuthorizationStatusNotDetermined:
            [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio
                                     completionHandler:^(BOOL granted) {
                                       done(user, granted ? AudioError::kNone : AudioError::kDenied);
                                     }];
            break;
        default:
            done(user, AudioError::kDenied);
            break;
    }
}

} // namespace AV
} // namespace Nidium
