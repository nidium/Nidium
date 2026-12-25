/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_filesystem_h__
#define core_filesystem_h__

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <string>
#include <vector>

namespace Nidium {
namespace Core {

/*
    The files of the system. Paths are UTF-8 with slashes, on Windows too ("C:/directory/file") :
    its functions take them, the executables say so in their manifest (activeCodePage). What fails
    sets errno.
*/
namespace FileSystem {

struct Info
{
    bool isDir;
    bool isFile;
    uint64_t size;
    /* When it was modified, in seconds since 1970 */
    int64_t modified;
};

struct Entry
{
    std::string name;
    /* "file", "dir", "link", "socket", "unknown" */
    const char *type;
};

/* Of what a link leads to */
bool GetInfo(const char *path, Info *info);

/*
    fopen(), always binary, and not given to the processes that are started. As on POSIX, the file
    can be removed or replaced while it's open.
*/
FILE *Open(const char *path, const char *mode);
int64_t Tell(FILE *file);
bool Seek(FILE *file, int64_t position);
/* What the file has now (what wasn't flushed isn't there) */
bool GetSize(FILE *file, uint64_t *size);

/* A file or a link. Not a directory */
bool Remove(const char *path);
/* A directory with what is in it. What a link leads to isn't touched */
bool RemoveAll(const char *path);
/* Replaces what is there */
bool Rename(const char *from, const char *to);
/* |mode| : the permissions of POSIX */
bool MakeDir(const char *path, int mode);
/* It was used now : the time it was modified */
void Touch(const char *path);

/* Without "." and "..", in the order of the system. False when it can't be read */
bool List(const char *path, std::vector<Entry> *entries);

/* The absolute path of what exists, without links. Empty if it doesn't */
std::string RealPath(const char *path);
/* With a slash at the end */
std::string WorkingDir();
/* "/file", and "C:/file" on Windows */
bool IsAbsolute(const char *path);

} // namespace FileSystem

/*
    Memory of the system : a mapped file, or pages that are only taken once used.
*/
namespace Pages {

/* |size| bytes that can't be used before Commit() */
void *Reserve(size_t size);
/* They can be written, and are zeros. Again is fine */
bool Commit(void *addr, size_t offset, size_t size);
/* The first |size| bytes of a file, which can be written : the file doesn't change */
void *Load(FILE *file, size_t size);
/* What Reserve() and Load() gave */
void Free(void *addr, size_t size);

/* A file, only read */
void *Map(FILE *file, size_t size);
void Unmap(void *addr, size_t size);

} // namespace Pages

} // namespace Core
} // namespace Nidium

#endif
