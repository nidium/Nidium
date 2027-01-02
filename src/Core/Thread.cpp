/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/Thread.h"

#ifdef __APPLE__
#include <pthread.h>
#include <pthread/qos.h>
#elif defined(_WIN32)
#include <windows.h>
#else
#include <pthread.h>
#include <stdio.h>
#endif

namespace Nidium {
namespace Core {

void NameThread(const char *name)
{
#ifdef __APPLE__
    pthread_setname_np(name);
#elif defined(_WIN32)
    wchar_t wide[64];

    if (MultiByteToWideChar(CP_UTF8, 0, name, -1, wide, 64) > 0) {
        SetThreadDescription(GetCurrentThread(), wide);
    }
#else
    /* A longer one is refused */
    char shorter[16];

    snprintf(shorter, sizeof(shorter), "%s", name);
    pthread_setname_np(pthread_self(), shorter);
#endif
}

/*
    Nothing on Linux, and not an oversight : a thread cannot raise its own priority there without
    CAP_SYS_NICE. A real-time policy needs that capability (or RLIMIT_RTPRIO, 0 unless somebody
    raised it) and nice only goes up, never back down, so a call would build and then fail with
    EPERM where nobody is looking. The one thread it leaves alone there is the queue of the audio
    (AV/Audio.cpp): the call of the UI is for Windows, and Graphics/GraphiteContext.cpp is built
    only with NIDIUM_GRAPHITE, which is Metal. Lowering is always allowed, so DeprioritizeThread()
    could be done on Linux, but nothing calls it there either.
*/
void PrioritizeThread()
{
#ifdef __APPLE__
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#elif defined(_WIN32)
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
#endif
}

void DeprioritizeThread()
{
#ifdef __APPLE__
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INITIATED, 0);
#elif defined(_WIN32)
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
}

} // namespace Core
} // namespace Nidium
