/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_thread_h__
#define core_thread_h__

#include <condition_variable>
#include <mutex>
#include <thread>
#include <utility>

namespace Nidium {
namespace Core {

/*
    Threads are the ones of the C++ library (std::thread, std::mutex, thread_local). Here is what
    it doesn't have.
*/

// {{{ Event
/*
    Something a thread waits for : wait() returns once signal() was called, and takes the signal.
    One that is sent before the wait isn't lost, several are one.
*/
class Event
{
public:
    void signal()
    {
        std::lock_guard<std::mutex> lock(m_Lock);

        m_Signaled = true;
        /* With the lock held : who waits may destroy the event as soon as it has it */
        m_Cond.notify_one();
    }

    void wait()
    {
        std::unique_lock<std::mutex> lock(m_Lock);

        m_Cond.wait(lock, [this] { return m_Signaled; });
        m_Signaled = false;
    }

private:
    std::mutex m_Lock;
    std::condition_variable m_Cond;
    bool m_Signaled = false;
};
// }}}

/* Starts a thread. Returns false if the system refuses to make one (std::thread throws) */
template <typename... Args>
bool StartThread(std::thread *thread, Args &&... args)
{
    try {
        *thread = std::thread(std::forward<Args>(args)...);
    } catch (...) {
        /* A std::system_error, that can't be told by its type : without RTTI, macOS doesn't match the one of libc++ */
        return false;
    }

    return true;
}

/* The name of the thread that calls it, for the debuggers and the profilers */
void NameThread(const char *name);

/* The thread that calls it feeds a device, or one waits for it to draw : before what can wait */
void PrioritizeThread();

/*
    After the others, for work nobody waits for : on Windows a thread with a higher priority always goes first, a few
    of them that work take every core of a small machine
*/
void DeprioritizeThread();

} // namespace Core
} // namespace Nidium

#endif
