/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_files_h__
#define core_files_h__

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

namespace Nidium {
namespace Core {

/*
    The calls of the system on files, by descriptor, for the "fs" module (Binding/JSNode.cpp). What
    nidium itself needs of files is in Core/FileSystem.h.

    Each returns what the call gives (a descriptor, a number of bytes, 0), or -errno : nothing is
    kept in errno, they are called by the threads of the tasks. Paths are UTF-8.
*/
namespace Files {

enum
{
    kStat_Dev,
    kStat_Mode,
    kStat_Nlink,
    kStat_Uid,
    kStat_Gid,
    kStat_Rdev,
    kStat_BlkSize,
    kStat_Ino,
    kStat_Size,
    kStat_Blocks,
    /* Seconds, then nanoseconds */
    kStat_Atime,
    kStat_Mtime = kStat_Atime + 2,
    kStat_Ctime = kStat_Mtime + 2,
    kStat_Btime = kStat_Ctime + 2,
    kStat_Count = kStat_Btime + 2
};

struct Stat
{
    int64_t values[kStat_Count];
};

/* As UV_DIRENT_* : the numbers of fs.constants */
enum EntryType
{
    kEntry_Unknown,
    kEntry_File,
    kEntry_Dir,
    kEntry_Link,
    kEntry_Fifo,
    kEntry_Socket,
    kEntry_Char,
    kEntry_Block
};

struct Entry
{
    std::string name;
    int type;
};

enum
{
    kCopy_Exclusive  = 1,
    kCopy_Clone      = 2,
    kCopy_ForceClone = 4
};

enum
{
    kSymlink_File     = 0,
    kSymlink_Dir      = 1,
    kSymlink_Junction = 2
};

int64_t Open(const char *path, int flags, int mode);
int64_t Close(int fd);
/* |position| : -1 for where the descriptor is */
int64_t Read(int fd, void *data, size_t size, int64_t position);
int64_t Write(int fd, const void *data, size_t size, int64_t position);
/* All of it, whatever each call takes */
int64_t WriteAll(int fd, const void *data, size_t size, int64_t position);

int64_t GetStat(const char *path, bool follow, Stat *stat);
int64_t GetStat(int fd, Stat *stat);
/* type, bsize, blocks, bfree, bavail, files, ffree, frsize */
int64_t GetStatFs(const char *path, int64_t values[8]);

int64_t Truncate(int fd, int64_t size);
int64_t Sync(int fd, bool dataOnly);
int64_t Rename(const char *from, const char *to);
int64_t Copy(const char *from, const char *to, int flags);
int64_t Link(const char *from, const char *to);
int64_t Symlink(const char *target, const char *path, int type);
int64_t ReadLink(const char *path, std::string *target);
int64_t RealPath(const char *path, std::string *real);
int64_t Unlink(const char *path);
int64_t RemoveDir(const char *path);
int64_t MakeDir(const char *path, int mode);
/* With its parents. |first| : the first one that was made */
int64_t MakeDirs(const char *path, int mode, std::string *first);
/* The six X at the end of |path| are replaced */
int64_t MakeTempDir(std::string *path);
int64_t List(const char *path, std::vector<Entry> *entries);
/* A file, or a directory with what is in it */
int64_t RemoveTree(const char *path);
int64_t Access(const char *path, int mode);
int64_t Chmod(const char *path, int mode);
int64_t Chmod(int fd, int mode);
int64_t Chown(const char *path, int64_t uid, int64_t gid, bool follow);
int64_t Chown(int fd, int64_t uid, int64_t gid);
/* In seconds since 1970 */
int64_t SetTimes(const char *path, double atime, double mtime, bool follow);
int64_t SetTimes(int fd, double atime, double mtime);

/* A whole file. |size| stops there with -EFBIG */
int64_t ReadAll(int fd, std::vector<uint8_t> *data, uint64_t max);

/* "ENOENT" and "no such file or directory" */
const char *ErrorName(int error);
const char *ErrorMessage(int error);

#ifdef _WIN32
/* GetLastError(), as -errno */
int64_t LastError();
#endif

} // namespace Files

} // namespace Core
} // namespace Nidium

#endif
