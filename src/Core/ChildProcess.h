/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_childprocess_h__
#define core_childprocess_h__

#include <stddef.h>
#include <stdint.h>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace Nidium {
namespace Core {

/*
    Processes started by the application, and what is read from and written to them, for the
    "child_process" module (Binding/JSNode.cpp).

    Each end of a pipe has a thread while it's used, as the one that waits for the end of the
    process : it's what the three systems have in common (the pipes of Windows can't be watched with
    its sockets), and an application has a few of them. The functions given are called by these
    threads. Errors are -errno.
*/

/* A descriptor, or a HANDLE */
typedef intptr_t PipeHandle;
static constexpr PipeHandle kNoPipe = -1;

void ClosePipe(PipeHandle handle);

// {{{ Interrupter
/* What lets another thread end a read or a write that waits */
class Interrupter
{
public:
    Interrupter();
    ~Interrupter();

    void interrupt(std::thread &thread);
    bool interrupted() const
    {
        return m_Interrupted;
    }
    /* Until |handle| can be read (or written). false when it was interrupted */
    bool wait(PipeHandle handle, bool write);

private:
    std::atomic<bool> m_Interrupted{ false };
#ifndef _WIN32
    int m_Fds[2];
#endif
};
// }}}

// {{{ PipeReader
class PipeReader
{
public:
    /* |size| : the bytes that came, 0 at the end, or -errno. Nothing comes after the last two */
    typedef std::function<void(const uint8_t *data, int64_t size)> Callback;

    /* |owned| : closed with the reader */
    PipeReader(PipeHandle handle, bool owned, Callback callback);
    ~PipeReader();

    /* Reads once more : the callback is called once for each */
    void read();

private:
    void run();

    PipeHandle m_Handle;
    bool m_Owned;
    Callback m_Callback;
    Interrupter m_Interrupter;
    std::mutex m_Lock;
    std::condition_variable m_Cond;
    int m_Asked = 0;
    bool m_Stop = false;
    std::thread m_Thread;
};
// }}}

// {{{ PipeWriter
class PipeWriter
{
public:
    /* 0, or -errno */
    typedef std::function<void(int64_t error)> Callback;

    PipeWriter(PipeHandle handle, bool owned);
    /* What wasn't written is dropped */
    ~PipeWriter();

    /* |keep| owns |data| until the callback is called */
    void write(std::shared_ptr<void> keep, const uint8_t *data, size_t size, Callback callback);
    /* Closes it, after what waits */
    void end(Callback callback);

private:
    struct Work
    {
        std::shared_ptr<void> keep;
        const uint8_t *data;
        size_t size;
        bool end;
        Callback callback;
    };

    void push(Work work);
    void run();
    int64_t writeAll(const uint8_t *data, size_t size);

    PipeHandle m_Handle;
    bool m_Owned;
    Interrupter m_Interrupter;
    std::mutex m_Lock;
    std::condition_variable m_Cond;
    std::deque<Work> m_Work;
    bool m_Stop = false;
    std::thread m_Thread;
};
// }}}

// {{{ ChildProcess
class ChildProcess
{
public:
    enum StdioKind
    {
        /* /dev/null */
        kStdio_Ignore,
        /* The other end is given to the application */
        kStdio_Pipe,
        /* A descriptor of this process */
        kStdio_Inherit
    };

    struct Stdio
    {
        StdioKind kind = kStdio_Ignore;
        int fd         = -1;
        /* Written by Spawn() : what the application reads or writes. The same for a duplex */
        PipeHandle reads  = kNoPipe;
        PipeHandle writes = kNoPipe;
    };

    struct Options
    {
        std::string file;
        /* The first one is the name the process sees */
        std::vector<std::string> args;
        bool hasEnv = false;
        /* "NAME=value" */
        std::vector<std::string> env;
        std::string cwd;
        std::vector<Stdio> stdio;
        bool detached   = false;
        int64_t uid     = -1;
        int64_t gid     = -1;
        bool hideWindow = false;
        /* Windows : the arguments are given as they are */
        bool verbatim = false;
    };

    /* |signal| : 0 when it ended by itself */
    typedef std::function<void(int64_t code, int signal)> ExitCallback;

    /* The process, or null with |error|. |callback| is called once, by a thread */
    static std::unique_ptr<ChildProcess> Spawn(Options &options, ExitCallback callback, int64_t *error);
    /* The process goes on : nobody waits for it anymore */
    ~ChildProcess();

    int64_t pid() const
    {
        return m_Pid;
    }

    /* -ESRCH once it ended */
    int64_t kill(int signal);

    /* Any process. |signal| 0 : whether it's there */
    static int64_t Kill(int64_t pid, int signal);

private:
    struct State;

    ChildProcess() = default;

    int64_t m_Pid = 0;
    /* Shared with the thread that waits */
    std::shared_ptr<State> m_State;
};
// }}}

} // namespace Core
} // namespace Nidium

#endif
