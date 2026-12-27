/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/Files.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdlib.h>
#include <sys/stat.h>

#include <algorithm>
#include <filesystem>

#include "Core/FileSystem.h"
#include "Core/Port.h"
#include "Core/Utils.h"

#ifdef _WIN32
#include <io.h>
#include <winioctl.h>
#else
#include <dirent.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#endif
#ifdef __APPLE__
#include <copyfile.h>
#include <sys/mount.h>
#include <sys/param.h>
#endif
#ifdef __linux__
#include <linux/fs.h>
#include <sys/ioctl.h>
#include <sys/sendfile.h>
#include <sys/statfs.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#endif

namespace Nidium {
namespace Core {
namespace Files {

// {{{ Errors
/* What Node says of each (the texts of libuv), the same on every system */
#define NIDIUM_ERRORS(V)                                                                                               \
    V(E2BIG, "argument list too long")                                                                                 \
    V(EACCES, "permission denied")                                                                                     \
    V(EADDRINUSE, "address already in use")                                                                            \
    V(EADDRNOTAVAIL, "address not available")                                                                          \
    V(EAGAIN, "resource temporarily unavailable")                                                                      \
    V(EBADF, "bad file descriptor")                                                                                    \
    V(EBUSY, "resource busy or locked")                                                                                \
    V(ECANCELED, "operation canceled")                                                                                 \
    V(ECONNREFUSED, "connection refused")                                                                              \
    V(ECONNRESET, "connection reset by peer")                                                                          \
    V(EEXIST, "file already exists")                                                                                   \
    V(EFAULT, "bad address in system call argument")                                                                   \
    V(EFBIG, "file too large")                                                                                         \
    V(EINTR, "interrupted system call")                                                                                \
    V(EINVAL, "invalid argument")                                                                                      \
    V(EIO, "i/o error")                                                                                                \
    V(EISDIR, "illegal operation on a directory")                                                                      \
    V(ELOOP, "too many symbolic links encountered")                                                                    \
    V(EMFILE, "too many open files")                                                                                   \
    V(EMLINK, "too many links")                                                                                        \
    V(ENAMETOOLONG, "name too long")                                                                                   \
    V(ENFILE, "file table overflow")                                                                                   \
    V(ENODEV, "no such device")                                                                                        \
    V(ENOENT, "no such file or directory")                                                                             \
    V(ENOEXEC, "exec format error")                                                                                    \
    V(ENOMEM, "not enough memory")                                                                                     \
    V(ENOSPC, "no space left on device")                                                                               \
    V(ENOSYS, "function not implemented")                                                                              \
    V(ENOTDIR, "not a directory")                                                                                      \
    V(ENOTEMPTY, "directory not empty")                                                                                \
    V(ENOTSUP, "operation not supported on socket")                                                                    \
    V(ENOTTY, "inappropriate ioctl for device")                                                                        \
    V(ENXIO, "no such device or address")                                                                              \
    V(EPERM, "operation not permitted")                                                                                \
    V(EPIPE, "broken pipe")                                                                                            \
    V(ERANGE, "result too large")                                                                                      \
    V(EROFS, "read-only file system")                                                                                  \
    V(ESPIPE, "invalid seek")                                                                                          \
    V(ESRCH, "no such process")                                                                                        \
    V(ETIMEDOUT, "connection timed out")                                                                               \
    V(ETXTBSY, "text file is busy")                                                                                    \
    V(EXDEV, "cross-device link not permitted")

const char *ErrorName(int error)
{
#define NIDIUM_ERROR(name, text)                                                                                       \
    if (error == name) {                                                                                               \
        return #name;                                                                                                  \
    }
    NIDIUM_ERRORS(NIDIUM_ERROR)
#undef NIDIUM_ERROR
    return "UNKNOWN";
}

const char *ErrorMessage(int error)
{
#define NIDIUM_ERROR(name, text)                                                                                       \
    if (error == name) {                                                                                               \
        return text;                                                                                                   \
    }
    NIDIUM_ERRORS(NIDIUM_ERROR)
#undef NIDIUM_ERROR
    return "unknown error";
}
// }}}

int64_t WriteAll(int fd, const void *data, size_t size, int64_t position)
{
    const char *bytes = static_cast<const char *>(data);
    size_t done       = 0;

    while (done < size) {
        int64_t ret = Write(fd, bytes + done, size - done, position < 0 ? -1 : position + static_cast<int64_t>(done));

        if (ret < 0) {
            return ret;
        }

        done += static_cast<size_t>(ret);
    }

    return static_cast<int64_t>(done);
}

int64_t ReadAll(int fd, std::vector<uint8_t> *data, uint64_t max)
{
    Stat stat;
    int64_t ret = GetStat(fd, &stat);

    if (ret < 0) {
        return ret;
    }

    /* 0 for what has no size : a pipe, the files of /proc */
    const uint64_t expected = (stat.values[kStat_Mode] & S_IFMT) == S_IFREG
                                  ? static_cast<uint64_t>(stat.values[kStat_Size]) : 0;
    size_t used = 0;

    if (expected > max) {
        return -EFBIG;
    }

    /* One more byte : the read that finds the end needs no other allocation */
    data->resize(expected ? static_cast<size_t>(expected) + 1 : 65536);

    for (;;) {
        if (used == data->size()) {
            data->resize(data->size() * 2);
        }

        ret = Read(fd, data->data() + used, data->size() - used, -1);

        if (ret < 0) {
            return ret;
        }

        if (ret == 0) {
            break;
        }

        used += static_cast<size_t>(ret);

        if (used > max) {
            return -EFBIG;
        }
    }

    data->resize(used);

    return 0;
}

int64_t MakeDirs(const char *path, int mode, std::string *first)
{
    std::vector<std::string> missing;
    std::string dir(path);

    auto strip = [](std::string &str) {
        while (str.size() > 1 && (str.back() == '/'
#ifdef _WIN32
                                  || str.back() == '\\'
#endif
                                  )) {
            str.pop_back();
        }
    };

    strip(dir);

    for (;;) {
        int64_t ret = MakeDir(dir.c_str(), mode);

        if (ret == 0) {
            *first = dir;

            if (missing.empty()) {
                return 0;
            }

            /* Its children, from here */
            while (!missing.empty()) {
                ret = MakeDir(missing.back().c_str(), mode);

                if (ret < 0 && ret != -EEXIST) {
                    return ret;
                }

                missing.pop_back();
            }

            return 0;
        }

        if (ret == -ENOENT) {
#ifdef _WIN32
            size_t slash = dir.find_last_of("/\\");
#else
            size_t slash = dir.rfind('/');
#endif
            std::string parent = slash == std::string::npos ? "" : dir.substr(0, slash == 0 ? 1 : slash);

            strip(parent);

            if (parent.empty() || parent == dir) {
                return ret;
            }

            missing.push_back(dir);
            dir = parent;
            continue;
        }

        Stat stat;

        if (GetStat(dir.c_str(), true, &stat) == 0) {
            if ((stat.values[kStat_Mode] & S_IFMT) != S_IFDIR) {
                /* A file is there : the directory itself, or a parent */
                return missing.empty() ? -EEXIST : -ENOTDIR;
            }

            if (missing.empty()) {
                /* It was there */
                return 0;
            }

            /* Another process made it since */
            if (ret == -EEXIST) {
                while (!missing.empty()) {
                    ret = MakeDir(missing.back().c_str(), mode);

                    if (ret < 0 && ret != -EEXIST) {
                        return ret;
                    }
                    if (ret == 0 && first->empty()) {
                        *first = missing.back();
                    }

                    missing.pop_back();
                }

                return 0;
            }
        }

        return ret;
    }
}

int64_t RemoveTree(const char *path)
{
    Stat stat;
    int64_t ret = GetStat(path, false, &stat);

    if (ret < 0) {
        return ret;
    }

    if ((stat.values[kStat_Mode] & S_IFMT) != S_IFDIR) {
        return Unlink(path);
    }

    std::vector<Entry> entries;

    ret = List(path, &entries);

    if (ret < 0) {
        return ret;
    }

    const std::string base = std::string(path) + "/";

    for (const Entry &entry : entries) {
        const std::string name = base + entry.name;

        ret = entry.type == kEntry_Dir || entry.type == kEntry_Unknown ? RemoveTree(name.c_str()) : Unlink(name.c_str());

        /* Removed by another : it's what was asked for */
        if (ret < 0 && ret != -ENOENT) {
            return ret;
        }
    }

    return RemoveDir(path);
}

int64_t MakeTempDir(std::string *path)
{
    static const char kLetters[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

    if (path->size() < 6) {
        return -EINVAL;
    }

    for (int attempt = 0; attempt < 100; attempt++) {
        unsigned char random[6];

        Utils::RandomBytes(random, sizeof(random));

        for (size_t i = 0; i < 6; i++) {
            (*path)[path->size() - 6 + i] = kLetters[random[i] % (sizeof(kLetters) - 1)];
        }

        int64_t ret = MakeDir(path->c_str(), 0700);

        if (ret != -EEXIST) {
            return ret;
        }
    }

    return -EEXIST;
}

#ifndef _WIN32
// {{{ POSIX
template <typename F>
static int64_t Retry(F &&call)
{
    for (;;) {
        auto ret = call();

        if (ret >= 0) {
            return static_cast<int64_t>(ret);
        }
        if (errno != EINTR) {
            return -errno;
        }
    }
}

int64_t Open(const char *path, int flags, int mode)
{
    return Retry([&] { return open(path, flags | O_CLOEXEC, mode); });
}

int64_t Close(int fd)
{
    /* Never again after EINTR : the descriptor may be another's already */
    return close(fd) == 0 || errno == EINTR || errno == EINPROGRESS ? 0 : -errno;
}

/* What a call takes at once at most, on macOS (INT_MAX) and Linux */
static constexpr size_t kMaxIO = 0x7ffff000;

int64_t Read(int fd, void *data, size_t size, int64_t position)
{
    size = std::min(size, kMaxIO);

    return Retry([&] { return position < 0 ? read(fd, data, size) : pread(fd, data, size, position); });
}

int64_t Write(int fd, const void *data, size_t size, int64_t position)
{
    size = std::min(size, kMaxIO);

    return Retry([&] { return position < 0 ? write(fd, data, size) : pwrite(fd, data, size, position); });
}

static void Fill(const struct stat &s, Stat *stat)
{
    int64_t *v = stat->values;

    v[kStat_Dev]     = static_cast<int64_t>(s.st_dev);
    v[kStat_Mode]    = s.st_mode;
    v[kStat_Nlink]   = static_cast<int64_t>(s.st_nlink);
    v[kStat_Uid]     = s.st_uid;
    v[kStat_Gid]     = s.st_gid;
    v[kStat_Rdev]    = static_cast<int64_t>(s.st_rdev);
    v[kStat_BlkSize] = s.st_blksize;
    v[kStat_Ino]     = static_cast<int64_t>(s.st_ino);
    v[kStat_Size]    = s.st_size;
    v[kStat_Blocks]  = s.st_blocks;

    auto time = [v](int at, const struct timespec &t) {
        v[at]     = t.tv_sec;
        v[at + 1] = t.tv_nsec;
    };

#ifdef __APPLE__
    time(kStat_Atime, s.st_atimespec);
    time(kStat_Mtime, s.st_mtimespec);
    time(kStat_Ctime, s.st_ctimespec);
    time(kStat_Btime, s.st_birthtimespec);
#else
    time(kStat_Atime, s.st_atim);
    time(kStat_Mtime, s.st_mtim);
    time(kStat_Ctime, s.st_ctim);
    time(kStat_Btime, s.st_ctim);
#endif
}

#if defined(__linux__) && defined(STATX_BTIME)
/* When it was made : only statx() says it */
static void FillBirth(int dir, const char *path, int flags, Stat *stat)
{
    struct statx sx;

    if (statx(dir, path, flags, STATX_BTIME, &sx) == 0 && (sx.stx_mask & STATX_BTIME)) {
        stat->values[kStat_Btime]     = sx.stx_btime.tv_sec;
        stat->values[kStat_Btime + 1] = sx.stx_btime.tv_nsec;
    }
}
#else
static void FillBirth(int, const char *, int, Stat *)
{
}
#endif

int64_t GetStat(const char *path, bool follow, Stat *out)
{
    struct stat s;

    if ((follow ? stat(path, &s) : lstat(path, &s)) != 0) {
        return -errno;
    }

    Fill(s, out);
    FillBirth(AT_FDCWD, path, follow ? 0 : AT_SYMLINK_NOFOLLOW, out);

    return 0;
}

int64_t GetStat(int fd, Stat *out)
{
    struct stat s;

    if (fstat(fd, &s) != 0) {
        return -errno;
    }

    Fill(s, out);
#ifdef __linux__
    FillBirth(fd, "", AT_EMPTY_PATH, out);
#endif

    return 0;
}

int64_t GetStatFs(const char *path, int64_t values[8])
{
    struct statfs s;

    if (statfs(path, &s) != 0) {
        return -errno;
    }

    values[0] = static_cast<int64_t>(s.f_type);
    values[1] = static_cast<int64_t>(s.f_bsize);
    values[2] = static_cast<int64_t>(s.f_blocks);
    values[3] = static_cast<int64_t>(s.f_bfree);
    values[4] = static_cast<int64_t>(s.f_bavail);
    values[5] = static_cast<int64_t>(s.f_files);
    values[6] = static_cast<int64_t>(s.f_ffree);
#ifdef __linux__
    values[7] = static_cast<int64_t>(s.f_frsize);
#else
    values[7] = values[1];
#endif

    return 0;
}

int64_t Truncate(int fd, int64_t size)
{
    return Retry([&] { return ftruncate(fd, size); });
}

int64_t Sync(int fd, bool dataOnly)
{
#ifdef __APPLE__
    (void)dataOnly;

    /* fsync() leaves it in the cache of the disk there. Some file systems don't have F_FULLFSYNC */
    int64_t ret = Retry([&] { return fcntl(fd, F_FULLFSYNC); });

    return ret < 0 ? Retry([&] { return fsync(fd); }) : 0;
#else
    return Retry([&] { return dataOnly ? fdatasync(fd) : fsync(fd); });
#endif
}

int64_t Rename(const char *from, const char *to)
{
    return rename(from, to) == 0 ? 0 : -errno;
}

int64_t Copy(const char *from, const char *to, int flags)
{
#ifdef __APPLE__
    copyfile_flags_t how = COPYFILE_ALL;
    struct stat source, target;

    if (stat(from, &source) != 0) {
        return -errno;
    }
    if (S_ISDIR(source.st_mode)) {
        return -ENOTSUP;
    }

    const bool exists = stat(to, &target) == 0;

    if (exists && source.st_dev == target.st_dev && source.st_ino == target.st_ino) {
        return flags & kCopy_Exclusive ? -EEXIST : 0;
    }
    /* It would be replaced */
    if (exists && access(to, W_OK) != 0) {
        return -errno;
    }

    if (flags & kCopy_Exclusive) {
        how |= COPYFILE_EXCL;
    }
    /* Always tried, as cp does : a copy that takes no place on the disk */
    if (flags & kCopy_ForceClone) {
        how |= COPYFILE_CLONE_FORCE;
    } else if (!exists) {
        how |= COPYFILE_CLONE;
    }

    return copyfile(from, to, nullptr, how) == 0 ? 0 : -errno;
#else
    int64_t in = Open(from, O_RDONLY, 0);

    if (in < 0) {
        return in;
    }

    struct stat source, target;
    int64_t ret = fstat(static_cast<int>(in), &source) == 0 ? 0 : -errno;

    if (ret == 0 && S_ISDIR(source.st_mode)) {
        ret = -EISDIR;
    }

    if (ret < 0) {
        Close(static_cast<int>(in));
        return ret;
    }

    int64_t out = Open(to, O_WRONLY | O_CREAT | (flags & kCopy_Exclusive ? O_EXCL : 0), source.st_mode & 07777);

    if (out < 0) {
        Close(static_cast<int>(in));
        return out;
    }

    const int fdIn = static_cast<int>(in), fdOut = static_cast<int>(out);

    if (fstat(fdOut, &target) == 0 && source.st_dev == target.st_dev && source.st_ino == target.st_ino) {
        /* On itself */
        Close(fdIn);
        Close(fdOut);
        return 0;
    }

    bool cloned = false;

    ret = ftruncate(fdOut, 0) == 0 || errno == EINVAL ? 0 : -errno;

    if (ret == 0 && fchmod(fdOut, source.st_mode & 07777) != 0 && errno != EPERM && errno != ENOTSUP) {
        ret = -errno;
    }

#ifdef FICLONE
    if (ret == 0 && (flags & (kCopy_Clone | kCopy_ForceClone))) {
        cloned = ioctl(fdOut, FICLONE, fdIn) == 0;

        if (!cloned && (flags & kCopy_ForceClone)) {
            ret = errno == ENOTTY || errno == EOPNOTSUPP || errno == EINVAL || errno == EXDEV ? -ENOTSUP : -errno;
        }
    }
#endif

    if (ret == 0 && !cloned) {
        std::vector<char> buffer;

        for (;;) {
            ssize_t sent = buffer.empty() ? sendfile(fdOut, fdIn, nullptr, kMaxIO) : -1;

            if (sent > 0) {
                continue;
            }
            if (sent < 0 && buffer.empty() && errno == EINTR) {
                continue;
            }
            if (sent == 0 && source.st_size != 0) {
                break;
            }

            /* What sendfile() doesn't do : the files of /proc, some file systems */
            buffer.resize(65536);

            int64_t got = Read(fdIn, buffer.data(), buffer.size(), -1);

            if (got <= 0) {
                ret = got;
                break;
            }

            ret = WriteAll(fdOut, buffer.data(), static_cast<size_t>(got), -1);

            if (ret < 0) {
                break;
            }
            ret = 0;
        }
    }

    Close(fdIn);

    const int64_t closed = Close(fdOut);

    if (ret == 0) {
        ret = closed;
    }
    if (ret < 0) {
        unlink(to);
    }

    return ret;
#endif
}

int64_t Link(const char *from, const char *to)
{
    return link(from, to) == 0 ? 0 : -errno;
}

int64_t Symlink(const char *target, const char *path, int)
{
    return symlink(target, path) == 0 ? 0 : -errno;
}

int64_t ReadLink(const char *path, std::string *target)
{
    std::vector<char> buffer(1024);

    for (;;) {
        ssize_t len = readlink(path, buffer.data(), buffer.size());

        if (len < 0) {
            return -errno;
        }
        if (static_cast<size_t>(len) < buffer.size()) {
            target->assign(buffer.data(), static_cast<size_t>(len));
            return 0;
        }

        buffer.resize(buffer.size() * 2);
    }
}

int64_t RealPath(const char *path, std::string *real)
{
    char *found = realpath(path, nullptr);

    if (!found) {
        return -errno;
    }

    real->assign(found);
    free(found);

    return 0;
}

int64_t Unlink(const char *path)
{
    return unlink(path) == 0 ? 0 : -errno;
}

int64_t RemoveDir(const char *path)
{
    return rmdir(path) == 0 ? 0 : -errno;
}

int64_t MakeDir(const char *path, int mode)
{
    return mkdir(path, static_cast<mode_t>(mode)) == 0 ? 0 : -errno;
}

int64_t List(const char *path, std::vector<Entry> *entries)
{
    DIR *dir = opendir(path);

    if (!dir) {
        return -errno;
    }

    errno = 0;

    while (dirent *entry = readdir(dir)) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        int type = kEntry_Unknown;

        switch (entry->d_type) {
            case DT_REG: type = kEntry_File; break;
            case DT_DIR: type = kEntry_Dir; break;
            case DT_LNK: type = kEntry_Link; break;
            case DT_FIFO: type = kEntry_Fifo; break;
            case DT_SOCK: type = kEntry_Socket; break;
            case DT_CHR: type = kEntry_Char; break;
            case DT_BLK: type = kEntry_Block; break;
        }

        entries->push_back({ entry->d_name, type });
        errno = 0;
    }

    const int error = errno;

    closedir(dir);

    std::sort(entries->begin(), entries->end(),
              [](const Entry &a, const Entry &b) { return a.name < b.name; });

    return -error;
}

int64_t Access(const char *path, int mode)
{
    return access(path, mode) == 0 ? 0 : -errno;
}

int64_t Chmod(const char *path, int mode)
{
    return Retry([&] { return chmod(path, static_cast<mode_t>(mode)); });
}

int64_t Chmod(int fd, int mode)
{
    return Retry([&] { return fchmod(fd, static_cast<mode_t>(mode)); });
}

int64_t Chown(const char *path, int64_t uid, int64_t gid, bool follow)
{
    const uid_t u = static_cast<uid_t>(uid);
    const gid_t g = static_cast<gid_t>(gid);

    return Retry([&] { return follow ? chown(path, u, g) : lchown(path, u, g); });
}

int64_t Chown(int fd, int64_t uid, int64_t gid)
{
    return Retry([&] { return fchown(fd, static_cast<uid_t>(uid), static_cast<gid_t>(gid)); });
}

static struct timespec ToTimespec(double time)
{
    struct timespec t;
    const double seconds = floor(time);

    t.tv_sec  = static_cast<time_t>(seconds);
    /* A double has the microseconds of a date, not more */
    t.tv_nsec = static_cast<long>(round((time - seconds) * 1e6)) * 1000;

    if (t.tv_nsec >= 1000000000) {
        t.tv_sec++;
        t.tv_nsec -= 1000000000;
    }

    return t;
}

int64_t SetTimes(const char *path, double atime, double mtime, bool follow)
{
    const struct timespec times[2] = { ToTimespec(atime), ToTimespec(mtime) };

    return Retry([&] { return utimensat(AT_FDCWD, path, times, follow ? 0 : AT_SYMLINK_NOFOLLOW); });
}

int64_t SetTimes(int fd, double atime, double mtime)
{
    const struct timespec times[2] = { ToTimespec(atime), ToTimespec(mtime) };

    return Retry([&] { return futimens(fd, times); });
}
// }}}
#else
// {{{ Windows
int64_t LastError()
{
    switch (GetLastError()) {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
        case ERROR_INVALID_NAME:
        case ERROR_BAD_NETPATH:
        case ERROR_BAD_NET_NAME:
        case ERROR_BAD_PATHNAME:
        case ERROR_INVALID_DRIVE:
        case ERROR_MOD_NOT_FOUND:
        case ERROR_DIRECTORY:
            return -ENOENT;
        case ERROR_NOACCESS:
        case ERROR_ELEVATION_REQUIRED:
        case ERROR_CANT_ACCESS_FILE:
            return -EACCES;
        case ERROR_ACCESS_DENIED:
        case ERROR_PRIVILEGE_NOT_HELD:
            return -EPERM;
        case ERROR_SHARING_VIOLATION:
        case ERROR_LOCK_VIOLATION:
        case ERROR_PIPE_BUSY:
            return -EBUSY;
        case ERROR_WRITE_PROTECT:
            return -EROFS;
        case ERROR_ALREADY_EXISTS:
        case ERROR_FILE_EXISTS:
            return -EEXIST;
        case ERROR_DIR_NOT_EMPTY:
            return -ENOTEMPTY;
        case ERROR_DISK_FULL:
        case ERROR_HANDLE_DISK_FULL:
            return -ENOSPC;
        case ERROR_NOT_ENOUGH_MEMORY:
        case ERROR_OUTOFMEMORY:
            return -ENOMEM;
        case ERROR_TOO_MANY_OPEN_FILES:
            return -EMFILE;
        case ERROR_FILENAME_EXCED_RANGE:
            return -ENAMETOOLONG;
        case ERROR_INVALID_HANDLE:
            return -EBADF;
        case ERROR_NOT_SAME_DEVICE:
            return -EXDEV;
        case ERROR_BROKEN_PIPE:
        case ERROR_NO_DATA:
        case ERROR_BAD_PIPE:
            return -EPIPE;
        case ERROR_CANT_RESOLVE_FILENAME:
            return -ELOOP;
        case ERROR_OPERATION_ABORTED:
            return -ECANCELED;
        case ERROR_INVALID_PARAMETER:
        case ERROR_INVALID_DATA:
        case ERROR_NOT_A_REPARSE_POINT:
        case ERROR_INVALID_REPARSE_DATA:
            return -EINVAL;
        case ERROR_BAD_EXE_FORMAT:
            return -ENOEXEC;
        case ERROR_NOT_SUPPORTED:
        case ERROR_INVALID_FUNCTION:
            return -ENOTSUP;
        default:
            return -EIO;
    }
}

/* The C library ends the process for a descriptor it doesn't know, unless it's told not to */
static HANDLE HandleOf(int fd)
{
    struct Quiet
    {
        Quiet()
        {
            previous = _set_thread_local_invalid_parameter_handler(
                [](const wchar_t *, const wchar_t *, const wchar_t *, unsigned int, uintptr_t) {});
        }
        ~Quiet()
        {
            _set_thread_local_invalid_parameter_handler(previous);
        }
        _invalid_parameter_handler previous;
    } quiet;

    return fd < 0 ? INVALID_HANDLE_VALUE : reinterpret_cast<HANDLE>(_get_osfhandle(fd));
}

class AutoHandle
{
public:
    explicit AutoHandle(HANDLE handle) : m_Handle(handle)
    {
    }
    ~AutoHandle()
    {
        if (this->valid()) {
            CloseHandle(m_Handle);
        }
    }
    bool valid() const
    {
        return m_Handle != INVALID_HANDLE_VALUE;
    }
    HANDLE get() const
    {
        return m_Handle;
    }

private:
    HANDLE m_Handle;
};

static constexpr DWORD kShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

/* A file or a directory. |follow| : what a link leads to */
static HANDLE OpenAny(const char *path, DWORD access, bool follow)
{
    return CreateFileA(path, access, kShareAll, nullptr, OPEN_EXISTING,
                       FILE_FLAG_BACKUP_SEMANTICS | (follow ? 0 : FILE_FLAG_OPEN_REPARSE_POINT), nullptr);
}

int64_t Open(const char *path, int flags, int mode)
{
    DWORD access = 0, creation = 0, attributes = FILE_ATTRIBUTE_NORMAL;

    switch (flags & (_O_RDONLY | _O_WRONLY | _O_RDWR)) {
        case _O_RDONLY: access = GENERIC_READ; break;
        case _O_WRONLY: access = GENERIC_WRITE; break;
        case _O_RDWR: access = GENERIC_READ | GENERIC_WRITE; break;
        default: return -EINVAL;
    }

    if (flags & _O_APPEND) {
        /* Only the end can be written, whoever else writes there */
        access = (access & ~GENERIC_WRITE) | FILE_APPEND_DATA | SYNCHRONIZE | FILE_READ_ATTRIBUTES;
    }

    switch (flags & (_O_CREAT | _O_EXCL | _O_TRUNC)) {
        case 0:
        case _O_EXCL: creation = OPEN_EXISTING; break;
        case _O_CREAT: creation = OPEN_ALWAYS; break;
        case _O_CREAT | _O_EXCL:
        case _O_CREAT | _O_TRUNC | _O_EXCL: creation = CREATE_NEW; break;
        case _O_TRUNC:
        case _O_TRUNC | _O_EXCL: creation = TRUNCATE_EXISTING; break;
        case _O_CREAT | _O_TRUNC: creation = CREATE_ALWAYS; break;
    }

    if ((flags & _O_CREAT) && !(mode & _S_IWRITE)) {
        attributes = FILE_ATTRIBUTE_READONLY;
    }

    HANDLE handle = CreateFileA(path, access, kShareAll, nullptr, creation,
                                attributes | FILE_FLAG_BACKUP_SEMANTICS, nullptr);

    if (handle == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_FILE_EXISTS && (flags & _O_CREAT) && !(flags & _O_EXCL)) {
            /* A directory */
            return -EISDIR;
        }

        const int64_t error    = LastError();
        const DWORD attributes = error == -EPERM ? GetFileAttributesA(path) : INVALID_FILE_ATTRIBUTES;

        /* (a directory can be opened to read, not to write) */
        return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) ? -EISDIR : error;
    }

    int fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle),
                             _O_BINARY | _O_NOINHERIT | (flags & (_O_APPEND | _O_RDWR | _O_WRONLY)));

    if (fd == -1) {
        CloseHandle(handle);
        return -EMFILE;
    }

    return fd;
}

int64_t Close(int fd)
{
    if (HandleOf(fd) == INVALID_HANDLE_VALUE) {
        return -EBADF;
    }

    return _close(fd) == 0 ? 0 : -errno;
}

static int64_t Transfer(int fd, void *data, size_t size, int64_t position, bool writes)
{
    HANDLE handle = HandleOf(fd);

    if (handle == INVALID_HANDLE_VALUE) {
        return -EBADF;
    }

    const DWORD count = static_cast<DWORD>(std::min<size_t>(size, 0x7ffff000));
    DWORD done        = 0;
    OVERLAPPED at     = {};
    LARGE_INTEGER zero = {}, before = {};
    bool restore      = false;

    if (position >= 0) {
        at.Offset     = static_cast<DWORD>(position & 0xffffffff);
        at.OffsetHigh = static_cast<DWORD>(position >> 32);
        /* It moves the position of the file there, which pread() doesn't */
        restore = SetFilePointerEx(handle, zero, &before, FILE_CURRENT);
    }

    OVERLAPPED *where = position >= 0 ? &at : nullptr;
    const BOOL ok     = writes ? WriteFile(handle, data, count, &done, where)
                               : ReadFile(handle, data, count, &done, where);
    const DWORD error = ok ? 0 : GetLastError();

    if (restore) {
        SetFilePointerEx(handle, before, nullptr, FILE_BEGIN);
    }

    if (!ok) {
        if (!writes && (error == ERROR_HANDLE_EOF || error == ERROR_BROKEN_PIPE)) {
            return 0;
        }

        SetLastError(error);
        /* A file that wasn't opened for this, or a directory */
        if (error == ERROR_ACCESS_DENIED) {
            return -EBADF;
        }
        if (error == ERROR_INVALID_FUNCTION) {
            return -EISDIR;
        }

        return LastError();
    }

    return done;
}

int64_t Read(int fd, void *data, size_t size, int64_t position)
{
    return Transfer(fd, data, size, position, false);
}

int64_t Write(int fd, const void *data, size_t size, int64_t position)
{
    return Transfer(fd, const_cast<void *>(data), size, position, true);
}

/* 100 ns since 1601 */
static constexpr int64_t kEpoch = 116444736000000000;

static void FillTime(int64_t *out, LARGE_INTEGER time)
{
    int64_t ticks   = time.QuadPart - kEpoch;
    int64_t seconds = ticks / 10000000, rest = ticks % 10000000;

    if (rest < 0) {
        rest += 10000000;
        seconds--;
    }

    out[0] = seconds;
    out[1] = rest * 100;
}

static int64_t StatOf(HANDLE handle, bool follow, Stat *stat)
{
    int64_t *v = stat->values;

    std::fill(v, v + kStat_Count, 0);

    const DWORD type = GetFileType(handle);

    if (type == FILE_TYPE_CHAR || type == FILE_TYPE_PIPE) {
        v[kStat_Mode]  = type == FILE_TYPE_CHAR ? _S_IFCHR | 0666 : _S_IFIFO | 0666;
        v[kStat_Nlink] = 1;
        return 0;
    }

    BY_HANDLE_FILE_INFORMATION info;
    FILE_BASIC_INFO basic;
    FILE_STANDARD_INFO standard;

    if (!GetFileInformationByHandle(handle, &info)
        || !GetFileInformationByHandleEx(handle, FileBasicInfo, &basic, sizeof(basic))
        || !GetFileInformationByHandleEx(handle, FileStandardInfo, &standard, sizeof(standard))) {
        return LastError();
    }

    int64_t mode = info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? _S_IFDIR : _S_IFREG;
    int64_t size = standard.EndOfFile.QuadPart;

    if (!follow && (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        FILE_ATTRIBUTE_TAG_INFO tag;

        if (GetFileInformationByHandleEx(handle, FileAttributeTagInfo, &tag, sizeof(tag))
            && (tag.ReparseTag == IO_REPARSE_TAG_SYMLINK || tag.ReparseTag == IO_REPARSE_TAG_MOUNT_POINT)) {
            /* S_IFLNK, which the C library of Microsoft doesn't have */
            mode = 0120000;
            size = 0;
        }
    }

    if (mode == _S_IFDIR) {
        size = 0;
    }

    v[kStat_Dev]     = info.dwVolumeSerialNumber;
    v[kStat_Mode]    = mode | (info.dwFileAttributes & FILE_ATTRIBUTE_READONLY ? 0444 : 0666);
    v[kStat_Nlink]   = info.nNumberOfLinks;
    v[kStat_BlkSize] = 4096;
    v[kStat_Ino]     = static_cast<int64_t>((static_cast<uint64_t>(info.nFileIndexHigh) << 32) | info.nFileIndexLow);
    v[kStat_Size]    = size;
    v[kStat_Blocks]  = standard.AllocationSize.QuadPart >> 9;

    FillTime(&v[kStat_Atime], basic.LastAccessTime);
    FillTime(&v[kStat_Mtime], basic.LastWriteTime);
    FillTime(&v[kStat_Ctime], basic.ChangeTime);
    FillTime(&v[kStat_Btime], basic.CreationTime);

    return 0;
}

int64_t GetStat(const char *path, bool follow, Stat *stat)
{
    AutoHandle handle(OpenAny(path, FILE_READ_ATTRIBUTES, follow));

    return handle.valid() ? StatOf(handle.get(), follow, stat) : LastError();
}

int64_t GetStat(int fd, Stat *stat)
{
    HANDLE handle = HandleOf(fd);

    return handle == INVALID_HANDLE_VALUE ? -EBADF : StatOf(handle, true, stat);
}

int64_t GetStatFs(const char *path, int64_t values[8])
{
    ULARGE_INTEGER available, total, unused;
    char root[MAX_PATH + 1];
    DWORD sectors, bytes, freeClusters, clusters;

    if (!GetDiskFreeSpaceExA(path, &available, &total, &unused)) {
        return LastError();
    }

    if (!GetVolumePathNameA(path, root, sizeof(root))
        || !GetDiskFreeSpaceA(root, &sectors, &bytes, &freeClusters, &clusters)) {
        return LastError();
    }

    const uint64_t block = static_cast<uint64_t>(sectors) * bytes;

    values[0] = 0;
    values[1] = static_cast<int64_t>(block);
    values[2] = static_cast<int64_t>(total.QuadPart / block);
    values[3] = static_cast<int64_t>(unused.QuadPart / block);
    values[4] = static_cast<int64_t>(available.QuadPart / block);
    values[5] = 0;
    values[6] = 0;
    values[7] = values[1];

    return 0;
}

int64_t Truncate(int fd, int64_t size)
{
    HANDLE handle = HandleOf(fd);

    if (handle == INVALID_HANDLE_VALUE) {
        return -EBADF;
    }

    FILE_END_OF_FILE_INFO info;

    info.EndOfFile.QuadPart = size;

    return SetFileInformationByHandle(handle, FileEndOfFileInfo, &info, sizeof(info)) ? 0 : LastError();
}

int64_t Sync(int fd, bool)
{
    HANDLE handle = HandleOf(fd);

    if (handle == INVALID_HANDLE_VALUE) {
        return -EBADF;
    }

    return FlushFileBuffers(handle) ? 0 : LastError();
}

int64_t Rename(const char *from, const char *to)
{
    return FileSystem::Rename(from, to) ? 0 : LastError();
}

int64_t Copy(const char *from, const char *to, int flags)
{
    if (flags & kCopy_ForceClone) {
        return -ENOSYS;
    }

    if (CopyFileA(from, to, flags & kCopy_Exclusive ? TRUE : FALSE)) {
        return 0;
    }

    const int64_t error = LastError();
    Stat source, target;

    /* On itself */
    if (error == -EBUSY && GetStat(from, true, &source) == 0 && GetStat(to, true, &target) == 0
        && source.values[kStat_Ino] == target.values[kStat_Ino]
        && source.values[kStat_Dev] == target.values[kStat_Dev]) {
        return 0;
    }

    return error;
}

int64_t Link(const char *from, const char *to)
{
    return CreateHardLinkA(to, from, nullptr) ? 0 : LastError();
}

/* A junction : a link to a directory that needs no right */
static int64_t MakeJunction(const char *target, const char *path)
{
    std::error_code error;
    const std::wstring full = std::filesystem::absolute(target, error).make_preferred().wstring();
    const std::wstring name = L"\\??\\" + full;

    if (error) {
        return -ENOENT;
    }

    struct Header
    {
        DWORD tag;
        WORD length;
        WORD reserved;
        WORD nameOffset, nameLength, printOffset, printLength;
    };

    const size_t nameBytes = name.size() * sizeof(wchar_t), printBytes = full.size() * sizeof(wchar_t);
    const size_t total     = sizeof(Header) + nameBytes + printBytes + 2 * sizeof(wchar_t);

    if (total > MAXIMUM_REPARSE_DATA_BUFFER_SIZE) {
        return -ENAMETOOLONG;
    }

    if (!CreateDirectoryA(path, nullptr)) {
        return LastError();
    }

    std::vector<uint8_t> buffer(total, 0);
    Header *header = reinterpret_cast<Header *>(buffer.data());
    uint8_t *names = buffer.data() + sizeof(Header);

    header->tag         = IO_REPARSE_TAG_MOUNT_POINT;
    header->length      = static_cast<WORD>(total - 8);
    header->nameOffset  = 0;
    header->nameLength  = static_cast<WORD>(nameBytes);
    header->printOffset = static_cast<WORD>(nameBytes + sizeof(wchar_t));
    header->printLength = static_cast<WORD>(printBytes);
    memcpy(names, name.data(), nameBytes);
    memcpy(names + header->printOffset, full.data(), printBytes);

    int64_t ret = 0;

    {
        AutoHandle handle(OpenAny(path, GENERIC_WRITE, false));
        DWORD done;

        if (!handle.valid()
            || !DeviceIoControl(handle.get(), FSCTL_SET_REPARSE_POINT, buffer.data(), static_cast<DWORD>(total),
                                nullptr, 0, &done, nullptr)) {
            ret = LastError();
        }
    }

    if (ret < 0) {
        RemoveDirectoryA(path);
    }

    return ret;
}

int64_t Symlink(const char *target, const char *path, int type)
{
    if (type == kSymlink_Junction) {
        return MakeJunction(target, path);
    }

    std::string native(target);

    std::replace(native.begin(), native.end(), '/', '\\');

    const DWORD flags = (type == kSymlink_Dir ? SYMBOLIC_LINK_FLAG_DIRECTORY : 0)
                        | SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE;

    return CreateSymbolicLinkA(path, native.c_str(), flags) ? 0 : LastError();
}

int64_t ReadLink(const char *path, std::string *target)
{
    std::error_code error;
    std::filesystem::path found = std::filesystem::read_symlink(path, error);

    if (error) {
        SetLastError(static_cast<DWORD>(error.value()));
        return LastError();
    }

    *target = found.string();

    if (target->compare(0, 4, "\\??\\") == 0) {
        target->erase(0, 4);
    }

    return 0;
}

int64_t RealPath(const char *path, std::string *real)
{
    std::error_code error;
    std::filesystem::path found = std::filesystem::canonical(path, error);

    if (error) {
        SetLastError(static_cast<DWORD>(error.value()));
        return LastError();
    }

    *real = found.string();

    return 0;
}

int64_t Unlink(const char *path)
{
    const DWORD attributes = GetFileAttributesA(path);

    if (attributes == INVALID_FILE_ATTRIBUTES) {
        return LastError();
    }

    if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
        /* A link to a directory is removed as one, a directory isn't */
        if (!(attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
            return -EPERM;
        }

        return RemoveDirectoryA(path) ? 0 : LastError();
    }

    /* On POSIX, a file that can't be written can be removed */
    if (attributes & FILE_ATTRIBUTE_READONLY) {
        SetFileAttributesA(path, attributes & ~FILE_ATTRIBUTE_READONLY);
    }

    if (!DeleteFileA(path)) {
        const int64_t error = LastError();

        if (attributes & FILE_ATTRIBUTE_READONLY) {
            SetFileAttributesA(path, attributes);
        }

        return error;
    }

    return 0;
}

int64_t RemoveDir(const char *path)
{
    if (RemoveDirectoryA(path)) {
        return 0;
    }

    return GetLastError() == ERROR_DIRECTORY ? -ENOENT : LastError();
}

int64_t MakeDir(const char *path, int)
{
    return CreateDirectoryA(path, nullptr) ? 0 : LastError();
}

int64_t List(const char *path, std::vector<Entry> *entries)
{
    WIN32_FIND_DATAA found;
    const std::string pattern = std::string(path) + "/*";
    HANDLE handle = FindFirstFileExA(pattern.c_str(), FindExInfoBasic, &found, FindExSearchNameMatch, nullptr,
                                     FIND_FIRST_EX_LARGE_FETCH);

    if (handle == INVALID_HANDLE_VALUE) {
        const int64_t error    = LastError();
        const DWORD attributes = GetFileAttributesA(path);

        return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY) ? -ENOTDIR : error;
    }

    do {
        if (strcmp(found.cFileName, ".") == 0 || strcmp(found.cFileName, "..") == 0) {
            continue;
        }

        const bool link = (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
                          && (found.dwReserved0 == IO_REPARSE_TAG_SYMLINK
                              || found.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT);

        entries->push_back({ found.cFileName,
                             link ? kEntry_Link
                                  : found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? kEntry_Dir : kEntry_File });
    } while (FindNextFileA(handle, &found));

    FindClose(handle);

    return 0;
}

int64_t Access(const char *path, int mode)
{
    const DWORD attributes = GetFileAttributesA(path);

    if (attributes == INVALID_FILE_ATTRIBUTES) {
        return LastError();
    }

    return (mode & 2) && (attributes & FILE_ATTRIBUTE_READONLY) && !(attributes & FILE_ATTRIBUTE_DIRECTORY)
               ? -EPERM : 0;
}

static int64_t SetMode(HANDLE handle, int mode)
{
    FILE_BASIC_INFO info;

    if (!GetFileInformationByHandleEx(handle, FileBasicInfo, &info, sizeof(info))) {
        return LastError();
    }

    if (mode & _S_IWRITE) {
        info.FileAttributes &= ~static_cast<DWORD>(FILE_ATTRIBUTE_READONLY);
    } else {
        info.FileAttributes |= FILE_ATTRIBUTE_READONLY;
    }

    if (info.FileAttributes == 0) {
        info.FileAttributes = FILE_ATTRIBUTE_NORMAL;
    }

    return SetFileInformationByHandle(handle, FileBasicInfo, &info, sizeof(info)) ? 0 : LastError();
}

int64_t Chmod(const char *path, int mode)
{
    AutoHandle handle(OpenAny(path, FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES, true));

    return handle.valid() ? SetMode(handle.get(), mode) : LastError();
}

/* A descriptor may not have the right to change the attributes : the file is opened again */
static HANDLE Reopened(int fd)
{
    HANDLE handle = HandleOf(fd);

    return handle == INVALID_HANDLE_VALUE
               ? handle
               : ReOpenFile(handle, FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES, kShareAll,
                            FILE_FLAG_BACKUP_SEMANTICS);
}

int64_t Chmod(int fd, int mode)
{
    AutoHandle handle(Reopened(fd));

    return handle.valid() ? SetMode(handle.get(), mode) : LastError();
}

/* Files have no such owner there : nothing happens, as in Node */
int64_t Chown(const char *, int64_t, int64_t, bool)
{
    return 0;
}

int64_t Chown(int, int64_t, int64_t)
{
    return 0;
}

static int64_t SetFileTimes(HANDLE handle, double atime, double mtime)
{
    auto convert = [](double time) {
        const int64_t ticks = static_cast<int64_t>(round(time * 1e6)) * 10 + kEpoch;
        FILETIME ft;

        ft.dwLowDateTime  = static_cast<DWORD>(ticks & 0xffffffff);
        ft.dwHighDateTime = static_cast<DWORD>(ticks >> 32);

        return ft;
    };
    const FILETIME a = convert(atime), m = convert(mtime);

    return SetFileTime(handle, nullptr, &a, &m) ? 0 : LastError();
}

int64_t SetTimes(const char *path, double atime, double mtime, bool follow)
{
    AutoHandle handle(OpenAny(path, FILE_WRITE_ATTRIBUTES, follow));

    return handle.valid() ? SetFileTimes(handle.get(), atime, mtime) : LastError();
}

int64_t SetTimes(int fd, double atime, double mtime)
{
    AutoHandle handle(Reopened(fd));

    return handle.valid() ? SetFileTimes(handle.get(), atime, mtime) : LastError();
}
// }}}
#endif

} // namespace Files
} // namespace Core
} // namespace Nidium
