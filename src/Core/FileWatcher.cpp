/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/FileWatcher.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <thread>
#include <vector>

#include "Core/Files.h"
#include "Core/Port.h"
#include "Core/Thread.h"

#ifdef __APPLE__
#include <TargetConditionals.h>
#include <sys/event.h>
#if !TARGET_OS_IPHONE
#include <CoreServices/CoreServices.h>
#endif
#endif
#ifdef __linux__
#include <poll.h>
#include <sys/inotify.h>
#endif

namespace Nidium {
namespace Core {

#ifndef _WIN32
static std::string BaseName(const std::string &path)
{
    const size_t slash = path.rfind('/');

    return slash == std::string::npos ? path : path.substr(slash + 1);
}
#endif

#ifdef __APPLE__
// {{{ macOS, iOS
#if !TARGET_OS_IPHONE
class FSEventsWatcher : public FileWatcher
{
public:
    FSEventsWatcher(std::string path, bool recursive, Callback callback)
        : m_Path(std::move(path)), m_Recursive(recursive), m_Callback(std::move(callback))
    {
    }

    bool start()
    {
        FSEventStreamContext context = { 0, this, nullptr, nullptr, nullptr };
        CFStringRef path             = CFStringCreateWithFileSystemRepresentation(nullptr, m_Path.c_str());

        if (!path) {
            return false;
        }

        CFArrayRef paths = CFArrayCreate(nullptr, reinterpret_cast<const void **>(&path), 1, &kCFTypeArrayCallBacks);

        m_Queue  = dispatch_queue_create("org.nidium.watch", DISPATCH_QUEUE_SERIAL);
        m_Stream = FSEventStreamCreate(nullptr, &FSEventsWatcher::OnEvents, &context, paths,
                                       kFSEventStreamEventIdSinceNow, 0.05,
                                       kFSEventStreamCreateFlagNoDefer | kFSEventStreamCreateFlagFileEvents);
        CFRelease(paths);
        CFRelease(path);

        if (!m_Stream) {
            return false;
        }

        FSEventStreamSetDispatchQueue(m_Stream, m_Queue);

        return FSEventStreamStart(m_Stream);
    }

    ~FSEventsWatcher() override
    {
        if (m_Stream) {
            FSEventStreamStop(m_Stream);
            FSEventStreamInvalidate(m_Stream);
            FSEventStreamRelease(m_Stream);
        }
        if (m_Queue) {
            /* The call that may be running */
            dispatch_sync_f(m_Queue, nullptr, [](void *) {});
            dispatch_release(m_Queue);
        }
    }

private:
    static void OnEvents(ConstFSEventStreamRef, void *arg, size_t count, void *paths,
                         const FSEventStreamEventFlags *flags, const FSEventStreamEventId *)
    {
        FSEventsWatcher *self = static_cast<FSEventsWatcher *>(arg);
        char **names          = static_cast<char **>(paths);

        for (size_t i = 0; i < count; i++) {
            self->event(names[i], flags[i]);
        }
    }

    void event(const char *path, FSEventStreamEventFlags flags)
    {
        static constexpr FSEventStreamEventFlags kRenamed
            = kFSEventStreamEventFlagItemCreated | kFSEventStreamEventFlagItemRemoved
              | kFSEventStreamEventFlagItemRenamed;
        static constexpr FSEventStreamEventFlags kChanged
            = kFSEventStreamEventFlagItemModified | kFSEventStreamEventFlagItemInodeMetaMod
              | kFSEventStreamEventFlagItemFinderInfoMod | kFSEventStreamEventFlagItemChangeOwner
              | kFSEventStreamEventFlagItemXattrMod;
        std::string name;

        if (flags & (kFSEventStreamEventFlagHistoryDone | kFSEventStreamEventFlagMount
                     | kFSEventStreamEventFlagUnmount)) {
            return;
        }

        if (strncmp(path, m_Path.c_str(), m_Path.size()) != 0) {
            return;
        }

        name = path + m_Path.size();
        name.erase(0, name.find_first_not_of('/') == std::string::npos ? name.size()
                                                                      : name.find_first_not_of('/'));

        if (name.empty()) {
            /* The directory itself : only told when it goes */
            if (!(flags & (kFSEventStreamEventFlagItemRemoved | kFSEventStreamEventFlagItemRenamed))) {
                return;
            }
            name = BaseName(m_Path);
        } else if (!m_Recursive && name.find('/') != std::string::npos) {
            return;
        }

        /*
            The flags of a file add up for a while : one that was made then written comes once with both.
            What it was last is a change, unless it isn't there anymore
        */
        const bool renamed = (flags & kRenamed) != 0;

        if (renamed) {
            m_Callback(true, name, 0);
        }
        if ((flags & kChanged) && (!renamed || (flags & kFSEventStreamEventFlagItemModified))) {
            struct stat s;

            if (!renamed || stat(path, &s) == 0) {
                m_Callback(false, name, 0);
            }
        }
    }

    /* Without links, as the events have it */
    const std::string m_Path;
    const bool m_Recursive;
    Callback m_Callback;
    dispatch_queue_t m_Queue  = nullptr;
    FSEventStreamRef m_Stream = nullptr;
};
#endif

/* A file, and the directories of iOS */
class KqueueWatcher : public FileWatcher
{
public:
    KqueueWatcher(int fd, std::string name, bool isDir, Callback callback)
        : m_Fd(fd), m_Kqueue(kqueue()), m_Name(std::move(name)), m_IsDir(isDir), m_Callback(std::move(callback))
    {
    }

    bool start()
    {
        struct kevent changes[2];

        EV_SET(&changes[0], m_Fd, EVFILT_VNODE, EV_ADD | EV_CLEAR,
               NOTE_WRITE | NOTE_EXTEND | NOTE_ATTRIB | NOTE_RENAME | NOTE_DELETE | NOTE_REVOKE, 0, nullptr);
        EV_SET(&changes[1], 1, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, nullptr);

        return m_Kqueue != -1 && kevent(m_Kqueue, changes, 2, nullptr, 0, nullptr) == 0
               && StartThread(&m_Thread, &KqueueWatcher::run, this);
    }

    ~KqueueWatcher() override
    {
        if (m_Thread.joinable()) {
            struct kevent change;

            EV_SET(&change, 1, EVFILT_USER, 0, NOTE_TRIGGER, 0, nullptr);
            kevent(m_Kqueue, &change, 1, nullptr, 0, nullptr);
            m_Thread.join();
        }
        if (m_Kqueue != -1) {
            close(m_Kqueue);
        }
        close(m_Fd);
    }

private:
    void run()
    {
        struct kevent event;

        NameThread("FileWatcher");

        for (;;) {
            const int count = kevent(m_Kqueue, nullptr, 0, &event, 1, nullptr);

            if (count < 0 && errno == EINTR) {
                continue;
            }
            if (count != 1 || event.filter == EVFILT_USER) {
                return;
            }

            /* Which file of a directory isn't said */
            const bool renamed = m_IsDir || (event.fflags & (NOTE_RENAME | NOTE_DELETE | NOTE_REVOKE));

            m_Callback(renamed, m_IsDir ? "" : m_Name, 0);
        }
    }

    const int m_Fd;
    const int m_Kqueue;
    const std::string m_Name;
    const bool m_IsDir;
    Callback m_Callback;
    std::thread m_Thread;
};

std::unique_ptr<FileWatcher> FileWatcher::Create(const char *path, bool recursive, Callback callback, int64_t *error)
{
    struct stat s;
    const int fd = open(path, O_EVTONLY | O_CLOEXEC);

    if (fd == -1 || fstat(fd, &s) != 0) {
        *error = -errno;
        return nullptr;
    }

#if !TARGET_OS_IPHONE
    /* Not a file : the events of FSEvents have what was done to it before too */
    if (S_ISDIR(s.st_mode)) {
        std::string real;

        close(fd);
        *error = Files::RealPath(path, &real);

        if (*error != 0) {
            return nullptr;
        }

        auto watcher = std::make_unique<FSEventsWatcher>(real, recursive, std::move(callback));

        *error = watcher->start() ? 0 : -EMFILE;

        return *error ? nullptr : std::move(watcher);
    }
#else
    if (S_ISDIR(s.st_mode) && recursive) {
        close(fd);
        *error = -ENOSYS;
        return nullptr;
    }
#endif

    auto watcher = std::make_unique<KqueueWatcher>(fd, BaseName(path), S_ISDIR(s.st_mode), std::move(callback));

    *error = watcher->start() ? 0 : -EMFILE;

    return *error ? nullptr : std::move(watcher);
}
// }}}
#elif defined(__linux__)
// {{{ Linux
class InotifyWatcher : public FileWatcher
{
public:
    InotifyWatcher(std::string name, Callback callback) : m_Name(std::move(name)), m_Callback(std::move(callback))
    {
    }

    int64_t start(const char *path)
    {
        m_Fd = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);

        if (m_Fd == -1 || pipe2(m_Wake, O_CLOEXEC) != 0
            || inotify_add_watch(m_Fd, path, IN_ATTRIB | IN_CREATE | IN_MODIFY | IN_DELETE | IN_DELETE_SELF
                                                 | IN_MOVE_SELF | IN_MOVED_FROM | IN_MOVED_TO) == -1) {
            return -errno;
        }

        return StartThread(&m_Thread, &InotifyWatcher::run, this) ? 0 : -EAGAIN;
    }

    ~InotifyWatcher() override
    {
        if (m_Thread.joinable()) {
            (void)!write(m_Wake[1], "", 1);
            m_Thread.join();
        }
        for (int fd : { m_Fd, m_Wake[0], m_Wake[1] }) {
            if (fd != -1) {
                close(fd);
            }
        }
    }

private:
    void run()
    {
        alignas(struct inotify_event) char buffer[16384];

        NameThread("FileWatcher");

        for (;;) {
            struct pollfd fds[2] = { { m_Fd, POLLIN, 0 }, { m_Wake[0], POLLIN, 0 } };

            if (poll(fds, 2, -1) < 0 && errno != EINTR) {
                return;
            }
            if (fds[1].revents) {
                return;
            }

            const ssize_t size = read(m_Fd, buffer, sizeof(buffer));

            for (ssize_t at = 0; at < size;) {
                const struct inotify_event *event = reinterpret_cast<struct inotify_event *>(buffer + at);

                at += static_cast<ssize_t>(sizeof(struct inotify_event) + event->len);

                if (event->mask & IN_IGNORED) {
                    continue;
                }

                const uint32_t changed = IN_ATTRIB | IN_MODIFY;
                const std::string name = event->len ? event->name : m_Name;

                if (event->mask & changed) {
                    m_Callback(false, name, 0);
                }
                if (event->mask & ~(changed | IN_ISDIR)) {
                    m_Callback(true, name, 0);
                }
            }
        }
    }

    const std::string m_Name;
    Callback m_Callback;
    int m_Fd      = -1;
    int m_Wake[2] = { -1, -1 };
    std::thread m_Thread;
};

std::unique_ptr<FileWatcher> FileWatcher::Create(const char *path, bool recursive, Callback callback, int64_t *error)
{
    if (recursive) {
        *error = -ENOSYS;
        return nullptr;
    }

    auto watcher = std::make_unique<InotifyWatcher>(BaseName(path), std::move(callback));

    *error = watcher->start(path);

    if (*error) {
        return nullptr;
    }

    return watcher;
}
// }}}
#else
// {{{ Windows
class DirectoryWatcher : public FileWatcher
{
public:
    /* |file| : the only name of the directory that matters, or empty */
    DirectoryWatcher(HANDLE directory, std::wstring file, bool recursive, Callback callback)
        : m_Directory(directory), m_File(std::move(file)), m_Recursive(recursive), m_Callback(std::move(callback)),
          m_Stop(CreateEventW(nullptr, TRUE, FALSE, nullptr)), m_Ready(CreateEventW(nullptr, TRUE, FALSE, nullptr))
    {
    }

    bool start()
    {
        /* What happens once this returns has to be seen : the first read is asked for here */
        return this->ask() && StartThread(&m_Thread, &DirectoryWatcher::run, this);
    }

    ~DirectoryWatcher() override
    {
        SetEvent(m_Stop);

        if (m_Thread.joinable()) {
            m_Thread.join();
        }

        CloseHandle(m_Directory);
        CloseHandle(m_Stop);
        CloseHandle(m_Ready);
    }

private:
    bool ask()
    {
        m_Overlapped        = {};
        m_Overlapped.hEvent = m_Ready;
        ResetEvent(m_Ready);

        return ReadDirectoryChangesW(m_Directory, m_Buffer, sizeof(m_Buffer), m_Recursive,
                                     FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME
                                         | FILE_NOTIFY_CHANGE_ATTRIBUTES | FILE_NOTIFY_CHANGE_SIZE
                                         | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_CREATION
                                         | FILE_NOTIFY_CHANGE_SECURITY,
                                     nullptr, &m_Overlapped, nullptr) != 0;
    }

    void run()
    {
        NameThread("FileWatcher");

        for (;;) {
            HANDLE handles[2] = { m_Stop, m_Ready };
            DWORD size        = 0;

            if (WaitForMultipleObjects(2, handles, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) {
                CancelIoEx(m_Directory, &m_Overlapped);
                GetOverlappedResult(m_Directory, &m_Overlapped, &size, TRUE);
                return;
            }

            if (!GetOverlappedResult(m_Directory, &m_Overlapped, &size, FALSE)) {
                /* The directory isn't there anymore */
                m_Callback(false, "", GetLastError() == ERROR_ACCESS_DENIED ? -EPERM : Files::LastError());
                return;
            }

            if (size == 0) {
                /* Too many for the buffer : something changed */
                m_Callback(false, "", 0);
            }

            for (size_t at = 0; at < size;) {
                const FILE_NOTIFY_INFORMATION *info
                    = reinterpret_cast<const FILE_NOTIFY_INFORMATION *>(reinterpret_cast<uint8_t *>(m_Buffer) + at);
                const std::wstring name(info->FileName, info->FileNameLength / sizeof(wchar_t));

                if (m_File.empty() || _wcsicmp(name.c_str(), m_File.c_str()) == 0) {
                    m_Callback(info->Action != FILE_ACTION_MODIFIED, ToUTF8(name), 0);
                }

                if (!info->NextEntryOffset) {
                    break;
                }
                at += info->NextEntryOffset;
            }

            if (!this->ask()) {
                m_Callback(false, "", Files::LastError());
                return;
            }
        }
    }

    static std::string ToUTF8(const std::wstring &str)
    {
        const int size = WideCharToMultiByte(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), nullptr, 0,
                                             nullptr, nullptr);
        std::string out(static_cast<size_t>(size), '\0');

        WideCharToMultiByte(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), &out[0], size, nullptr, nullptr);

        return out;
    }

    HANDLE m_Directory;
    const std::wstring m_File;
    const bool m_Recursive;
    Callback m_Callback;
    HANDLE m_Stop, m_Ready;
    OVERLAPPED m_Overlapped = {};
    DWORD m_Buffer[16384];
    std::thread m_Thread;
};

std::unique_ptr<FileWatcher> FileWatcher::Create(const char *path, bool recursive, Callback callback, int64_t *error)
{
    const DWORD attributes = GetFileAttributesA(path);
    std::string directory(path);
    std::wstring file;

    *error = 0;

    if (attributes == INVALID_FILE_ATTRIBUTES) {
        *error = Files::LastError();
        return nullptr;
    }

    if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        const size_t slash     = directory.find_last_of("/\\");
        const std::string name = slash == std::string::npos ? directory : directory.substr(slash + 1);
        const int size         = MultiByteToWideChar(CP_UTF8, 0, name.data(), static_cast<int>(name.size()), nullptr, 0);

        file.resize(static_cast<size_t>(size));
        MultiByteToWideChar(CP_UTF8, 0, name.data(), static_cast<int>(name.size()), &file[0], size);
        directory = slash == std::string::npos ? "." : directory.substr(0, slash + 1);
        recursive = false;
    }

    HANDLE handle = CreateFileA(directory.c_str(), FILE_LIST_DIRECTORY,
                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);

    if (handle == INVALID_HANDLE_VALUE) {
        *error = Files::LastError();
        return nullptr;
    }

    auto watcher = std::make_unique<DirectoryWatcher>(handle, file, recursive, std::move(callback));

    if (!watcher->start()) {
        *error = Files::LastError();
        return nullptr;
    }

    return watcher;
}
// }}}
#endif

} // namespace Core
} // namespace Nidium
