/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/ChildProcess.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

#include "Core/Files.h"
#include "Core/Port.h"
#include "Core/Thread.h"

#ifdef _WIN32
#include <io.h>
#else
#include <grp.h>
#include <poll.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#endif

/* An application of iOS can't start another process */
#if defined(__APPLE__) && TARGET_OS_IPHONE
#define NIDIUM_NO_SPAWN
#endif

namespace Nidium {
namespace Core {

/* What a pipe has at most (Linux) : a bigger read wouldn't give more */
static constexpr size_t kChunk = 65536;

// {{{ Interrupter
#ifndef _WIN32
void ClosePipe(PipeHandle handle)
{
    if (handle != kNoPipe) {
        close(static_cast<int>(handle));
    }
}

static bool MakePipe(int fds[2])
{
#ifdef __linux__
    return pipe2(fds, O_CLOEXEC) == 0;
#else
    if (pipe(fds) != 0) {
        return false;
    }

    fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    fcntl(fds[1], F_SETFD, FD_CLOEXEC);

    return true;
#endif
}

Interrupter::Interrupter()
{
    if (!MakePipe(m_Fds)) {
        m_Fds[0] = m_Fds[1] = -1;
    }
}

Interrupter::~Interrupter()
{
    if (m_Fds[0] != -1) {
        close(m_Fds[0]);
        close(m_Fds[1]);
    }
}

void Interrupter::interrupt(std::thread &)
{
    m_Interrupted = true;

    if (m_Fds[1] != -1) {
        (void)!::write(m_Fds[1], "", 1);
    }
}

bool Interrupter::wait(PipeHandle handle, bool write)
{
    while (!m_Interrupted) {
        struct pollfd fds[2] = { { static_cast<int>(handle), static_cast<short>(write ? POLLOUT : POLLIN), 0 },
                                 { m_Fds[0], POLLIN, 0 } };
        /* Without a pipe of its own (no descriptor left), it looks from time to time */
        const int ret = poll(fds, 2, m_Fds[0] == -1 ? 100 : -1);

        if (ret < 0 && errno != EINTR && errno != EAGAIN) {
            return !m_Interrupted;
        }
        if (ret > 0 && fds[0].revents) {
            return !m_Interrupted;
        }
    }

    return false;
}
#else
void ClosePipe(PipeHandle handle)
{
    if (handle != kNoPipe) {
        CloseHandle(reinterpret_cast<HANDLE>(handle));
    }
}

Interrupter::Interrupter()  = default;
Interrupter::~Interrupter() = default;

void Interrupter::interrupt(std::thread &thread)
{
    m_Interrupted = true;

    if (!thread.joinable()) {
        return;
    }

    /* It may be just before the call that waits : again until it ends */
    HANDLE handle = reinterpret_cast<HANDLE>(thread.native_handle());

    while (WaitForSingleObject(handle, 1) == WAIT_TIMEOUT) {
        CancelSynchronousIo(handle);
    }
}

bool Interrupter::wait(PipeHandle, bool)
{
    return !m_Interrupted;
}
#endif
// }}}

// {{{ PipeReader
PipeReader::PipeReader(PipeHandle handle, bool owned, Callback callback)
    : m_Handle(handle), m_Owned(owned), m_Callback(std::move(callback))
{
}

PipeReader::~PipeReader()
{
    {
        std::lock_guard<std::mutex> lock(m_Lock);

        m_Stop = true;
        m_Cond.notify_one();
    }

    if (m_Thread.joinable()) {
        m_Interrupter.interrupt(m_Thread);
        m_Thread.join();
    }

    if (m_Owned) {
        ClosePipe(m_Handle);
    }
}

void PipeReader::read()
{
    std::lock_guard<std::mutex> lock(m_Lock);

    m_Asked++;

    if (!m_Thread.joinable()) {
        if (!StartThread(&m_Thread, &PipeReader::run, this)) {
            m_Callback(nullptr, -EAGAIN);
        }
        return;
    }

    m_Cond.notify_one();
}

void PipeReader::run()
{
    std::vector<uint8_t> buffer(kChunk);

    NameThread("PipeReader");

    for (;;) {
        {
            std::unique_lock<std::mutex> lock(m_Lock);

            m_Cond.wait(lock, [this] { return m_Stop || m_Asked > 0; });

            if (m_Stop) {
                return;
            }

            m_Asked--;
        }

        int64_t ret = 0;

#ifdef _WIN32
        DWORD done = 0;

        if (!m_Interrupter.wait(m_Handle, false)) {
            return;
        }
        if (ReadFile(reinterpret_cast<HANDLE>(m_Handle), buffer.data(), static_cast<DWORD>(buffer.size()), &done,
                     nullptr)) {
            ret = done;
        } else {
            const DWORD error = GetLastError();

            ret = error == ERROR_BROKEN_PIPE || error == ERROR_HANDLE_EOF ? 0 : Files::LastError();
        }
#else
        do {
            if (!m_Interrupter.wait(m_Handle, false)) {
                return;
            }

            ret = ::read(static_cast<int>(m_Handle), buffer.data(), buffer.size());

            if (ret < 0) {
                ret = -errno;
            }
        } while (ret == -EINTR || ret == -EAGAIN);

        /* The other end of a socket closed with something it didn't read, the terminal that went away */
        if (ret == -ECONNRESET || ret == -EIO) {
            ret = 0;
        }
#endif

        if (m_Interrupter.interrupted()) {
            return;
        }

        m_Callback(buffer.data(), ret);

        if (ret <= 0) {
            return;
        }
    }
}
// }}}

// {{{ PipeWriter
PipeWriter::PipeWriter(PipeHandle handle, bool owned) : m_Handle(handle), m_Owned(owned)
{
#ifndef _WIN32
    /* It waits with the interrupter, not in write() */
    if (owned) {
        fcntl(static_cast<int>(handle), F_SETFL, fcntl(static_cast<int>(handle), F_GETFL) | O_NONBLOCK);
    }
#endif
}

PipeWriter::~PipeWriter()
{
    {
        std::lock_guard<std::mutex> lock(m_Lock);

        m_Stop = true;
        m_Cond.notify_one();
    }

    if (m_Thread.joinable()) {
        m_Interrupter.interrupt(m_Thread);
        m_Thread.join();
    }

    if (m_Owned) {
        ClosePipe(m_Handle);
    }
}

void PipeWriter::push(Work work)
{
    std::lock_guard<std::mutex> lock(m_Lock);

    m_Work.push_back(std::move(work));

    if (!m_Thread.joinable()) {
        if (!StartThread(&m_Thread, &PipeWriter::run, this)) {
            Callback failed = std::move(m_Work.back().callback);

            m_Work.pop_back();
            failed(-EAGAIN);
        }
        return;
    }

    m_Cond.notify_one();
}

void PipeWriter::write(std::shared_ptr<void> keep, const uint8_t *data, size_t size, Callback callback)
{
    this->push({ std::move(keep), data, size, false, std::move(callback) });
}

void PipeWriter::end(Callback callback)
{
    this->push({ nullptr, nullptr, 0, true, std::move(callback) });
}

int64_t PipeWriter::writeAll(const uint8_t *data, size_t size)
{
    size_t written = 0;

    while (written < size) {
        if (!m_Interrupter.wait(m_Handle, true)) {
            return -ECANCELED;
        }

#ifdef _WIN32
        DWORD done = 0;

        if (!WriteFile(reinterpret_cast<HANDLE>(m_Handle), data + written,
                       static_cast<DWORD>(std::min<size_t>(size - written, kChunk)), &done, nullptr)) {
            return Files::LastError();
        }

        written += done;
#else
        const ssize_t ret = ::write(static_cast<int>(m_Handle), data + written, size - written);

        if (ret >= 0) {
            written += static_cast<size_t>(ret);
        } else if (errno != EINTR && errno != EAGAIN) {
            return -errno;
        }
#endif
    }

    return 0;
}

void PipeWriter::run()
{
    NameThread("PipeWriter");

    for (;;) {
        Work work;

        {
            std::unique_lock<std::mutex> lock(m_Lock);

            m_Cond.wait(lock, [this] { return m_Stop || !m_Work.empty(); });

            if (m_Stop) {
                return;
            }

            work = std::move(m_Work.front());
            m_Work.pop_front();
        }

        int64_t ret = 0;

        if (work.end) {
            if (m_Owned) {
#ifndef _WIN32
                /* The end of a duplex, which is still read by its other descriptor */
                shutdown(static_cast<int>(m_Handle), SHUT_WR);
#endif
                ClosePipe(m_Handle);
                m_Handle = kNoPipe;
            }
        } else if (m_Handle == kNoPipe) {
            ret = -EPIPE;
        } else {
            ret = this->writeAll(work.data, work.size);
        }

        if (m_Interrupter.interrupted()) {
            return;
        }

        work.callback(ret);
    }
}
// }}}

// {{{ ChildProcess
struct ChildProcess::State
{
    std::mutex lock;
    bool ended = false;
    int signal = 0;
#ifdef _WIN32
    HANDLE process = nullptr;

    ~State()
    {
        if (process) {
            CloseHandle(process);
        }
    }
#endif
};

static void CloseAll(std::vector<ChildProcess::Stdio> &stdio)
{
    for (ChildProcess::Stdio &io : stdio) {
        ClosePipe(io.reads);
        ClosePipe(io.writes);
        io.reads = io.writes = kNoPipe;
    }
}

ChildProcess::~ChildProcess() = default;

#ifndef _WIN32
int64_t ChildProcess::Kill(int64_t pid, int signal)
{
    return ::kill(static_cast<pid_t>(pid), signal) == 0 ? 0 : -errno;
}

int64_t ChildProcess::kill(int signal)
{
    /* Once it was waited for, its number may be another's */
    std::lock_guard<std::mutex> lock(m_State->lock);

    return m_State->ended ? -ESRCH : Kill(m_Pid, signal);
}

#ifdef NIDIUM_NO_SPAWN
std::unique_ptr<ChildProcess> ChildProcess::Spawn(Options &, ExitCallback, int64_t *error)
{
    *error = -ENOTSUP;
    return nullptr;
}
#else
extern "C" char **environ;

/*
    The file to execute. As Node does : looked for in the PATH the process gets, not in ours, and a
    name with a slash is taken from its directory (|cwd|).
*/
static int64_t FindExecutable(const ChildProcess::Options &options, std::string *out)
{
    if (options.file.empty()) {
        return -ENOENT;
    }

    if (options.file.find('/') != std::string::npos) {
        *out = options.file;
        return 0;
    }

    const char *path = nullptr;

    if (options.hasEnv) {
        for (const std::string &var : options.env) {
            if (var.compare(0, 5, "PATH=") == 0) {
                path = var.c_str() + 5;
            }
        }
    } else {
        path = getenv("PATH");
    }

    const std::string list = path ? path : "/usr/bin:/bin";
    int64_t error          = -ENOENT;

    for (size_t start = 0; start <= list.size();) {
        size_t end = list.find(':', start);

        if (end == std::string::npos) {
            end = list.size();
        }

        std::string dir = list.substr(start, end - start);

        start = end + 1;

        if (dir.empty()) {
            dir = ".";
        }

        std::string file = dir + "/" + options.file;
        /* A directory of the PATH that is relative is so to the one of the process */
        std::string look = file[0] != '/' && !options.cwd.empty() ? options.cwd + "/" + file : file;
        struct stat info;

        if (stat(look.c_str(), &info) != 0 || !S_ISREG(info.st_mode)) {
            continue;
        }
        if (access(look.c_str(), X_OK) == 0) {
            *out = file;
            return 0;
        }

        error = -EACCES;
    }

    return error;
}

/* POSIX has it since 2024, macOS 26 calls the old name deprecated */
static int AddChdir(posix_spawn_file_actions_t *actions, const char *dir)
{
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    return posix_spawn_file_actions_addchdir_np(actions, dir);
#pragma clang diagnostic pop
}

/* A descriptor over |min| : what dup2() puts in place can't then overwrite one that is still to give */
static int MoveUp(int fd, int min)
{
    const int moved = fcntl(fd, F_DUPFD_CLOEXEC, min);

    close(fd);

    return moved;
}

/* For another user : posix_spawn() has nothing for it */
static int64_t ForkAs(const ChildProcess::Options &options,
                      const char *file,
                      char *const *args,
                      char *const *env,
                      const std::vector<int> &fds,
                      pid_t *pid)
{
    int report[2];

    if (!MakePipe(report)) {
        return -errno;
    }

    report[1] = MoveUp(report[1], static_cast<int>(fds.size()) + 3);

    const pid_t child = fork();

    if (child < 0) {
        const int error = errno;

        close(report[0]);
        close(report[1]);

        return -error;
    }

    if (child == 0) {
        /* Only what can be called between fork() and exec() */
        bool ok = !options.detached || setsid() != -1;

        for (size_t i = 0; ok && i < fds.size(); i++) {
            ok = dup2(fds[i], static_cast<int>(i)) != -1;
        }

        ok = ok && (options.cwd.empty() || chdir(options.cwd.c_str()) == 0);

        if (ok && (options.uid != -1 || options.gid != -1)) {
            /* (refused to who isn't root, who has no other groups to lose) */
            (void)!setgroups(0, nullptr);
            ok = (options.gid == -1 || setgid(static_cast<gid_t>(options.gid)) == 0)
                 && (options.uid == -1 || setuid(static_cast<uid_t>(options.uid)) == 0);
        }

        if (ok) {
            sigset_t none;

            sigemptyset(&none);
            sigprocmask(SIG_SETMASK, &none, nullptr);
            signal(SIGPIPE, SIG_DFL);
            execve(file, args, env);
        }

        const int error = errno;

        (void)!write(report[1], &error, sizeof(error));
        _exit(127);
    }

    close(report[1]);

    int error = 0;
    ssize_t got;

    do {
        got = read(report[0], &error, sizeof(error));
    } while (got < 0 && errno == EINTR);

    close(report[0]);

    if (got == static_cast<ssize_t>(sizeof(error))) {
        waitpid(child, nullptr, 0);
        return -error;
    }

    *pid = child;

    return 0;
}

std::unique_ptr<ChildProcess> ChildProcess::Spawn(Options &options, ExitCallback callback, int64_t *error)
{
    const int count = static_cast<int>(options.stdio.size());
    std::vector<int> theirs;
    std::string file;

    *error = FindExecutable(options, &file);

    for (int i = 0; i < count && *error == 0; i++) {
        Stdio &io = options.stdio[i];
        int fd    = -1;

        if (io.kind == kStdio_Pipe) {
            int fds[2];

            if (i < 3) {
                if (MakePipe(fds)) {
                    /* What the process reads (0) is written here, the rest is read */
                    fd                              = fds[i == 0 ? 0 : 1];
                    (i == 0 ? io.writes : io.reads) = fds[i == 0 ? 1 : 0];
                }
            } else if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0) {
                fcntl(fds[0], F_SETFD, FD_CLOEXEC);
                fcntl(fds[1], F_SETFD, FD_CLOEXEC);
                fd        = fds[1];
                io.reads  = fds[0];
                io.writes = fcntl(fds[0], F_DUPFD_CLOEXEC, 0);
            }
        } else if (io.kind == kStdio_Inherit) {
            fd = fcntl(io.fd, F_DUPFD_CLOEXEC, count + 3);
        } else {
            fd = open("/dev/null", (i == 0 ? O_RDONLY : O_RDWR) | O_CLOEXEC);
        }

        if (fd != -1 && fd < count) {
            fd = MoveUp(fd, count + 3);
        }

        if (fd == -1) {
            *error = -errno;
            break;
        }

        theirs.push_back(fd);
    }

    pid_t pid = 0;

    if (*error == 0) {
        std::vector<char *> args, env;

        for (std::string &arg : options.args) {
            args.push_back(&arg[0]);
        }
        args.push_back(nullptr);

        for (std::string &var : options.env) {
            env.push_back(&var[0]);
        }
        env.push_back(nullptr);

        char *const *environment = options.hasEnv ? env.data() : environ;

        if (options.uid != -1 || options.gid != -1) {
            *error = ForkAs(options, file.c_str(), args.data(), environment, theirs, &pid);
        } else {
            posix_spawn_file_actions_t actions;
            posix_spawnattr_t attributes;
            short flags = POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK;
            sigset_t set;

            posix_spawn_file_actions_init(&actions);
            posix_spawnattr_init(&attributes);

            sigemptyset(&set);
            posix_spawnattr_setsigmask(&attributes, &set);
            /* nidium ignores it, which a process would inherit */
            sigaddset(&set, SIGPIPE);
            posix_spawnattr_setsigdefault(&attributes, &set);

            if (options.detached) {
                flags |= POSIX_SPAWN_SETSID;
            }
#ifdef __APPLE__
            /* Whatever a library opened without O_CLOEXEC */
            flags |= POSIX_SPAWN_CLOEXEC_DEFAULT;
#endif
            posix_spawnattr_setflags(&attributes, flags);

            int ret = 0;

            for (int i = 0; i < count && ret == 0; i++) {
                ret = posix_spawn_file_actions_adddup2(&actions, theirs[i], i);
            }
            if (ret == 0 && !options.cwd.empty()) {
                ret = AddChdir(&actions, options.cwd.c_str());
            }
            if (ret == 0) {
                ret = posix_spawn(&pid, file.c_str(), &actions, &attributes, args.data(), environment);
            }

            *error = -ret;

            posix_spawn_file_actions_destroy(&actions);
            posix_spawnattr_destroy(&attributes);
        }
    }

    for (int fd : theirs) {
        close(fd);
    }

    if (*error != 0) {
        CloseAll(options.stdio);
        return nullptr;
    }

    std::unique_ptr<ChildProcess> process(new ChildProcess());

    process->m_Pid   = pid;
    process->m_State = std::make_shared<State>();

    std::shared_ptr<State> state = process->m_State;
    std::thread waiter;

    auto wait = [state, pid, callback = std::move(callback)] {
        siginfo_t info;
        int status = 0, ret;

        NameThread("ChildProcess");

        /* Its number is still its own until it's waited for, under the lock */
        do {
            ret = waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WNOWAIT);
        } while (ret == -1 && errno == EINTR);

        {
            std::lock_guard<std::mutex> lock(state->lock);

            do {
                ret = waitpid(pid, &status, 0);
            } while (ret == -1 && errno == EINTR);

            state->ended = true;
        }

        if (ret == -1) {
            callback(-errno, 0);
        } else if (WIFSIGNALED(status)) {
            callback(0, WTERMSIG(status));
        } else {
            callback(WEXITSTATUS(status), 0);
        }
    };

    if (!StartThread(&waiter, std::move(wait))) {
        ::kill(pid, SIGKILL);
        waitpid(pid, nullptr, 0);
        CloseAll(options.stdio);
        *error = -EAGAIN;

        return nullptr;
    }

    waiter.detach();

    return process;
}
#endif
#else
// {{{ Windows
static int64_t KillHandle(HANDLE process, int signal)
{
    DWORD status;

    if (signal == 0) {
        if (!GetExitCodeProcess(process, &status)) {
            return Files::LastError();
        }

        return status == STILL_ACTIVE ? 0 : -ESRCH;
    }

    if (signal != SIGTERM && signal != SIGINT && signal != 9 && signal != 3) {
        return -ENOSYS;
    }

    if (TerminateProcess(process, 1)) {
        return 0;
    }

    const int64_t error = Files::LastError();

    /* It ended since */
    return GetExitCodeProcess(process, &status) && status != STILL_ACTIVE ? -ESRCH : error;
}

int64_t ChildProcess::Kill(int64_t pid, int signal)
{
    HANDLE process = pid == 0 ? GetCurrentProcess()
                              : OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_INFORMATION | SYNCHRONIZE, FALSE,
                                            static_cast<DWORD>(pid));

    if (!process) {
        return GetLastError() == ERROR_INVALID_PARAMETER ? -ESRCH : Files::LastError();
    }

    const int64_t ret = KillHandle(process, signal);

    CloseHandle(process);

    return ret;
}

int64_t ChildProcess::kill(int signal)
{
    std::lock_guard<std::mutex> lock(m_State->lock);

    if (m_State->ended) {
        return -ESRCH;
    }

    const int64_t ret = KillHandle(m_State->process, signal);

    if (ret == 0 && signal != 0) {
        m_State->signal = signal;
    }

    return ret;
}

/* An argument as the C library of the process reads it back (CommandLineToArgvW()) */
static void Quote(const std::string &arg, std::string *out)
{
    if (!arg.empty() && arg.find_first_of(" \t\"") == std::string::npos) {
        *out += arg;
        return;
    }

    size_t slashes = 0;

    *out += '"';

    for (char c : arg) {
        if (c == '\\') {
            slashes++;
        } else {
            if (c == '"') {
                /* Doubled before a quote, and one for the quote */
                out->append(slashes + 1, '\\');
            }
            slashes = 0;
        }
        *out += c;
    }

    out->append(slashes, '\\');
    *out += '"';
}

static const char *FindVariable(const ChildProcess::Options &options, const char *name)
{
    if (!options.hasEnv) {
        return getenv(name);
    }

    const size_t len = strlen(name);

    for (const std::string &var : options.env) {
        if (var.size() > len && var[len] == '=' && _strnicmp(var.c_str(), name, len) == 0) {
            return var.c_str() + len + 1;
        }
    }

    return nullptr;
}

static bool IsExecutable(const std::string &file)
{
    const DWORD attributes = GetFileAttributesA(file.c_str());

    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

/* A name without extension is looked for with ".com" and ".exe" */
static bool TryExecutable(const std::string &base, std::string *out)
{
    const size_t slash = base.find_last_of("/\\:"), dot = base.rfind('.');
    const bool extension = dot != std::string::npos && (slash == std::string::npos || dot > slash);

    if (extension && IsExecutable(base)) {
        *out = base;
        return true;
    }

    for (const char *end : { ".com", ".exe" }) {
        if (IsExecutable(base + end)) {
            *out = base + end;
            return true;
        }
    }

    return false;
}

static int64_t FindExecutable(const ChildProcess::Options &options, std::string *out)
{
    const std::string &file = options.file;
    const std::string cwd   = options.cwd.empty() ? "" : options.cwd + "\\";

    if (file.empty() || file == ".") {
        return -ENOENT;
    }

    if (file.find_first_of("/\\:") != std::string::npos) {
        const bool absolute = file[0] == '/' || file[0] == '\\' || (file.size() > 1 && file[1] == ':');

        return TryExecutable(absolute ? file : cwd + file, out) ? 0 : -ENOENT;
    }

    if (TryExecutable(cwd + file, out)) {
        return 0;
    }

    const char *path = FindVariable(options, "PATH");

    if (!path) {
        path = getenv("PATH");
    }

    const std::string list = path ? path : "";

    for (size_t start = 0; start < list.size();) {
        size_t end = list.find(';', start);

        if (end == std::string::npos) {
            end = list.size();
        }

        std::string dir = list.substr(start, end - start);

        start = end + 1;

        if (dir.size() > 1 && dir.front() == '"' && dir.back() == '"') {
            dir = dir.substr(1, dir.size() - 2);
        }

        if (!dir.empty() && TryExecutable(dir + "\\" + file, out)) {
            return 0;
        }
    }

    return -ENOENT;
}

/* The processes that aren't detached end with this one */
static HANDLE Job()
{
    static HANDLE job = [] {
        HANDLE made = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info = {};

        info.BasicLimitInformation.LimitFlags
            = JOB_OBJECT_LIMIT_BREAKAWAY_OK | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK
              | JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION | JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;

        if (made) {
            SetInformationJobObject(made, JobObjectExtendedLimitInformation, &info, sizeof(info));
        }

        return made;
    }();

    return job;
}

static HANDLE Inheritable(HANDLE handle)
{
    HANDLE copy = nullptr;

    return handle && handle != INVALID_HANDLE_VALUE
                   && DuplicateHandle(GetCurrentProcess(), handle, GetCurrentProcess(), &copy, 0, TRUE,
                                      DUPLICATE_SAME_ACCESS)
               ? copy : nullptr;
}

std::unique_ptr<ChildProcess> ChildProcess::Spawn(Options &options, ExitCallback callback, int64_t *error)
{
    std::vector<HANDLE> theirs;
    std::string file;

    if (options.uid != -1 || options.gid != -1) {
        *error = -ENOTSUP;
        return nullptr;
    }

    *error = FindExecutable(options, &file);

    for (size_t i = 0; i < options.stdio.size() && *error == 0; i++) {
        Stdio &io     = options.stdio[i];
        HANDLE handle = nullptr;

        if (io.kind == kStdio_Pipe) {
            HANDLE reads, writes;

            /* One way : the ones over 2 are read by the application */
            if (CreatePipe(&reads, &writes, nullptr, static_cast<DWORD>(kChunk))) {
                HANDLE theirEnd = i == 0 ? reads : writes;

                handle = Inheritable(theirEnd);
                CloseHandle(theirEnd);
                (i == 0 ? io.writes : io.reads) = reinterpret_cast<PipeHandle>(i == 0 ? writes : reads);
            }
        } else if (io.kind == kStdio_Inherit) {
            handle = Inheritable(io.fd < 3 ? GetStdHandle(io.fd == 0 ? STD_INPUT_HANDLE
                                                          : io.fd == 1 ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE)
                                           : reinterpret_cast<HANDLE>(_get_osfhandle(io.fd)));
        }

        if (!handle && (io.kind == kStdio_Ignore || (io.kind == kStdio_Inherit && io.fd < 3))) {
            /* An application with a window has no output to give */
            SECURITY_ATTRIBUTES inherit = { sizeof(inherit), nullptr, TRUE };

            handle = CreateFileA("NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
                                 OPEN_EXISTING, 0, nullptr);
        }

        if (!handle || handle == INVALID_HANDLE_VALUE) {
            *error = io.kind == kStdio_Inherit ? -EBADF : Files::LastError();
            break;
        }

        theirs.push_back(handle);
    }

    PROCESS_INFORMATION info = {};

    if (*error == 0) {
        std::string command;

        for (const std::string &arg : options.args) {
            if (!command.empty()) {
                command += ' ';
            }
            if (options.verbatim) {
                command += arg;
            } else {
                Quote(arg, &command);
            }
        }

        std::string environment;

        if (options.hasEnv) {
            /* What a program of Windows doesn't start without, as Node gives */
            for (const char *name : { "SYSTEMROOT", "SYSTEMDRIVE", "TEMP", "WINDIR", "USERPROFILE", "PATH" }) {
                const char *value = getenv(name);

                if (value && !FindVariable(options, name)) {
                    options.env.push_back(std::string(name) + "=" + value);
                }
            }

            std::sort(options.env.begin(), options.env.end(), [](const std::string &a, const std::string &b) {
                return _stricmp(a.c_str(), b.c_str()) < 0;
            });

            for (const std::string &var : options.env) {
                environment += var;
                environment += '\0';
            }
            environment += '\0';
            environment += '\0';
        }

        /* The descriptors over 2 : what the C library of Microsoft gives to its processes this way */
        std::vector<uint8_t> descriptors;

        if (theirs.size() > 3) {
            const int count = static_cast<int>(theirs.size());

            descriptors.resize(sizeof(int) + theirs.size() * (1 + sizeof(HANDLE)));
            memcpy(descriptors.data(), &count, sizeof(int));

            for (int i = 0; i < count; i++) {
                /* FOPEN, and FPIPE or FDEV */
                descriptors[sizeof(int) + i] = 0x01 | (GetFileType(theirs[i]) == FILE_TYPE_PIPE ? 0x08 : 0);
                memcpy(&descriptors[sizeof(int) + count + i * sizeof(HANDLE)], &theirs[i], sizeof(HANDLE));
            }
        }

        STARTUPINFOEXA startup = {};
        SIZE_T size            = 0;

        startup.StartupInfo.cb         = sizeof(startup);
        startup.StartupInfo.dwFlags    = STARTF_USESTDHANDLES | (options.hideWindow ? STARTF_USESHOWWINDOW : 0);
        startup.StartupInfo.wShowWindow = SW_HIDE;
        startup.StartupInfo.hStdInput  = theirs.size() > 0 ? theirs[0] : nullptr;
        startup.StartupInfo.hStdOutput = theirs.size() > 1 ? theirs[1] : nullptr;
        startup.StartupInfo.hStdError  = theirs.size() > 2 ? theirs[2] : nullptr;
        startup.StartupInfo.lpReserved2 = descriptors.empty() ? nullptr : descriptors.data();
        startup.StartupInfo.cbReserved2 = static_cast<WORD>(descriptors.size());

        /* Only these are given, not what another thread is giving to another process */
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);

        std::vector<uint8_t> list(size);

        startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(list.data());
        InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size);

        if (!theirs.empty()) {
            UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, theirs.data(),
                                      theirs.size() * sizeof(HANDLE), nullptr, nullptr);
        }

        const DWORD flags = EXTENDED_STARTUPINFO_PRESENT | CREATE_SUSPENDED
                            | (options.detached ? DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP
                                                : options.hideWindow ? CREATE_NO_WINDOW : 0);

        if (!CreateProcessA(file.c_str(), &command[0], nullptr, nullptr, TRUE, flags,
                            options.hasEnv ? &environment[0] : nullptr,
                            options.cwd.empty() ? nullptr : options.cwd.c_str(), &startup.StartupInfo, &info)) {
            *error = Files::LastError();
        }

        DeleteProcThreadAttributeList(startup.lpAttributeList);
    }

    for (HANDLE handle : theirs) {
        CloseHandle(handle);
    }

    if (*error != 0) {
        CloseAll(options.stdio);
        return nullptr;
    }

    if (!options.detached && Job()) {
        AssignProcessToJobObject(Job(), info.hProcess);
    }

    ResumeThread(info.hThread);
    CloseHandle(info.hThread);

    std::unique_ptr<ChildProcess> process(new ChildProcess());

    process->m_Pid            = info.dwProcessId;
    process->m_State          = std::make_shared<State>();
    process->m_State->process = info.hProcess;

    std::shared_ptr<State> state = process->m_State;
    std::thread waiter;

    auto wait = [state, callback = std::move(callback)] {
        DWORD status = 0;
        int signal;

        NameThread("ChildProcess");
        WaitForSingleObject(state->process, INFINITE);
        GetExitCodeProcess(state->process, &status);

        {
            std::lock_guard<std::mutex> lock(state->lock);

            state->ended = true;
            signal       = state->signal;
        }

        callback(signal ? 0 : static_cast<int64_t>(status), signal);
    };

    if (!StartThread(&waiter, std::move(wait))) {
        TerminateProcess(info.hProcess, 1);
        CloseAll(options.stdio);
        *error = -EAGAIN;

        return nullptr;
    }

    waiter.detach();

    return process;
}
// }}}
#endif
// }}}

} // namespace Core
} // namespace Nidium
