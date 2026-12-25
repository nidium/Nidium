/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/FileSystem.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <algorithm>
#include <filesystem>

#include "Core/Port.h"

#ifdef _WIN32
#include <io.h>
#else
#include <dirent.h>
#include <sys/mman.h>
#endif

namespace Nidium {
namespace Core {

namespace FileSystem {

bool RemoveAll(const char *path)
{
    std::error_code error;

    std::filesystem::remove_all(path, error);

    return !error;
}

void Touch(const char *path)
{
    std::error_code error;

    std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now(), error);
}

#ifdef _WIN32

/* The last error of Windows, as errno : what the C library of Microsoft does for its own functions */
static void SetErrno()
{
    switch (GetLastError()) {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
        case ERROR_INVALID_NAME:
        case ERROR_BAD_NETPATH:
        case ERROR_BAD_NET_NAME:
        case ERROR_INVALID_DRIVE:
            errno = ENOENT;
            break;
        case ERROR_ACCESS_DENIED:
        case ERROR_SHARING_VIOLATION:
        case ERROR_LOCK_VIOLATION:
        case ERROR_WRITE_PROTECT:
            errno = EACCES;
            break;
        case ERROR_ALREADY_EXISTS:
        case ERROR_FILE_EXISTS:
            errno = EEXIST;
            break;
        case ERROR_DIR_NOT_EMPTY:
            errno = ENOTEMPTY;
            break;
        case ERROR_DIRECTORY:
            errno = ENOTDIR;
            break;
        case ERROR_DISK_FULL:
        case ERROR_HANDLE_DISK_FULL:
            errno = ENOSPC;
            break;
        case ERROR_NOT_ENOUGH_MEMORY:
        case ERROR_COMMITMENT_LIMIT:
            errno = ENOMEM;
            break;
        case ERROR_TOO_MANY_OPEN_FILES:
            errno = EMFILE;
            break;
        case ERROR_FILENAME_EXCED_RANGE:
            errno = ENAMETOOLONG;
            break;
        default:
            errno = EIO;
            break;
    }
}

bool GetInfo(const char *path, Info *info)
{
    struct _stat64 s;

    if (_stat64(path, &s) != 0) {
        return false;
    }

    info->isDir    = (s.st_mode & _S_IFMT) == _S_IFDIR;
    info->isFile   = (s.st_mode & _S_IFMT) == _S_IFREG;
    info->size     = static_cast<uint64_t>(s.st_size);
    info->modified = static_cast<int64_t>(s.st_mtime);

    return true;
}

FILE *Open(const char *path, const char *mode)
{
    /* fopen() doesn't share the right to remove the file (FILE_SHARE_DELETE) */
    const char kind = mode[0];
    const bool both = strchr(mode, '+') != nullptr;
    DWORD access = 0, creation = 0;
    int flags = _O_BINARY | _O_NOINHERIT | (both ? _O_RDWR : kind == 'r' ? _O_RDONLY : _O_WRONLY);

    switch (kind) {
        case 'r':
            access   = GENERIC_READ | (both ? GENERIC_WRITE : 0);
            creation = OPEN_EXISTING;
            break;
        case 'w':
            access   = GENERIC_WRITE | (both ? GENERIC_READ : 0);
            creation = strchr(mode, 'x') ? CREATE_NEW : CREATE_ALWAYS;
            break;
        case 'a':
            /* Only the end can be written, whoever else writes there */
            access   = FILE_APPEND_DATA | SYNCHRONIZE | FILE_READ_ATTRIBUTES | (both ? GENERIC_READ : 0);
            creation = OPEN_ALWAYS;
            flags |= _O_APPEND;
            break;
        default:
            errno = EINVAL;
            return nullptr;
    }

    HANDLE handle = CreateFileA(path, access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                creation, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (handle == INVALID_HANDLE_VALUE) {
        SetErrno();
        return nullptr;
    }

    int fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle), flags);

    if (fd == -1) {
        CloseHandle(handle);
        return nullptr;
    }

    FILE *file = _fdopen(fd, kind == 'r' ? (both ? "r+b" : "rb") : kind == 'w' ? (both ? "w+b" : "wb")
                                                                               : (both ? "a+b" : "ab"));

    if (!file) {
        _close(fd);
    }

    return file;
}

int64_t Tell(FILE *file)
{
    return _ftelli64(file);
}

bool Seek(FILE *file, int64_t position)
{
    return _fseeki64(file, position, SEEK_SET) == 0;
}

bool GetSize(FILE *file, uint64_t *size)
{
    struct _stat64 s;

    if (_fstat64(_fileno(file), &s) != 0) {
        return false;
    }

    *size = static_cast<uint64_t>(s.st_size);

    return true;
}

bool Remove(const char *path)
{
    if (!DeleteFileA(path)) {
        SetErrno();
        return false;
    }

    return true;
}

bool Rename(const char *from, const char *to)
{
    /*
        As on POSIX : a file that is open is replaced, who has it keeps the old one. MoveFileEx()
        refuses, and is for the disks that can't (FAT, some of the network)
    */
    HANDLE file = CreateFileA(from, DELETE | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);

    if (file == INVALID_HANDLE_VALUE) {
        SetErrno();
        return false;
    }

    std::error_code error;
    const std::wstring name = std::filesystem::absolute(to, error).make_preferred().wstring();
    std::vector<uint64_t> buffer((sizeof(FILE_RENAME_INFO) + (name.size() + 1) * sizeof(wchar_t)) / sizeof(uint64_t) + 1);
    FILE_RENAME_INFO *info = reinterpret_cast<FILE_RENAME_INFO *>(buffer.data());

    info->Flags          = FILE_RENAME_FLAG_REPLACE_IF_EXISTS | FILE_RENAME_FLAG_POSIX_SEMANTICS;
    info->FileNameLength = static_cast<DWORD>(name.size() * sizeof(wchar_t));
    memcpy(info->FileName, name.c_str(), (name.size() + 1) * sizeof(wchar_t));

    const bool renamed = !error
                         && SetFileInformationByHandle(file, FileRenameInfoEx, info,
                                                       static_cast<DWORD>(buffer.size() * sizeof(uint64_t)));

    CloseHandle(file);

    if (!renamed && !MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING)) {
        SetErrno();
        return false;
    }

    return true;
}

bool MakeDir(const char *path, int)
{
    if (!CreateDirectoryA(path, nullptr)) {
        SetErrno();
        return false;
    }

    return true;
}

bool List(const char *path, std::vector<Entry> *entries)
{
    WIN32_FIND_DATAA found;
    std::string pattern = std::string(path) + "/*";
    HANDLE handle       = FindFirstFileExA(pattern.c_str(), FindExInfoBasic, &found, FindExSearchNameMatch, nullptr,
                                           FIND_FIRST_EX_LARGE_FETCH);

    if (handle == INVALID_HANDLE_VALUE) {
        SetErrno();
        return false;
    }

    do {
        if (strcmp(found.cFileName, ".") == 0 || strcmp(found.cFileName, "..") == 0) {
            continue;
        }

        const bool link = (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
                          && (found.dwReserved0 == IO_REPARSE_TAG_SYMLINK
                              || found.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT);

        entries->push_back({ found.cFileName, link                                                    ? "link"
                                              : (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? "dir"
                                                                                                      : "file" });
    } while (FindNextFileA(handle, &found));

    FindClose(handle);

    return true;
}

std::string RealPath(const char *path)
{
    std::error_code error;
    std::filesystem::path real = std::filesystem::canonical(path, error);

    if (error) {
        errno = error.default_error_condition().value();
        return "";
    }

    return real.generic_string();
}

bool IsAbsolute(const char *path)
{
    return path[0] == '/'
           || (((path[0] >= 'a' && path[0] <= 'z') || (path[0] >= 'A' && path[0] <= 'Z')) && path[1] == ':'
               && path[2] == '/');
}

#else

bool GetInfo(const char *path, Info *info)
{
    struct stat s;

    if (stat(path, &s) != 0) {
        return false;
    }

    info->isDir    = S_ISDIR(s.st_mode);
    info->isFile   = S_ISREG(s.st_mode);
    info->size     = static_cast<uint64_t>(s.st_size);
    info->modified = static_cast<int64_t>(s.st_mtime);

    return true;
}

FILE *Open(const char *path, const char *mode)
{
    /* "e" : O_CLOEXEC */
    return fopen(path, (std::string(mode) + "e").c_str());
}

int64_t Tell(FILE *file)
{
    return ftello(file);
}

bool Seek(FILE *file, int64_t position)
{
    return fseeko(file, static_cast<off_t>(position), SEEK_SET) == 0;
}

bool GetSize(FILE *file, uint64_t *size)
{
    struct stat s;

    if (fstat(fileno(file), &s) != 0) {
        return false;
    }

    *size = static_cast<uint64_t>(s.st_size);

    return true;
}

bool Remove(const char *path)
{
    return unlink(path) == 0;
}

bool Rename(const char *from, const char *to)
{
    return rename(from, to) == 0;
}

bool MakeDir(const char *path, int mode)
{
    return mkdir(path, static_cast<mode_t>(mode)) == 0;
}

static const char *TypeOf(unsigned char type)
{
    switch (type) {
        case DT_DIR:
            return "dir";
        case DT_REG:
            return "file";
        case DT_LNK:
            return "link";
        case DT_SOCK:
            return "socket";
        default:
            return "unknown";
    }
}

bool List(const char *path, std::vector<Entry> *entries)
{
    DIR *dir = opendir(path);

    if (!dir) {
        return false;
    }

    while (dirent *entry = readdir(dir)) {
        if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) {
            entries->push_back({ entry->d_name, TypeOf(entry->d_type) });
        }
    }

    closedir(dir);

    return true;
}

std::string RealPath(const char *path)
{
    char *real = realpath(path, nullptr);
    std::string ret(real ? real : "");

    free(real);

    return ret;
}

bool IsAbsolute(const char *path)
{
    return path[0] == '/';
}

#endif

std::string WorkingDir()
{
    std::error_code error;
    std::string dir = std::filesystem::current_path(error).generic_string();

    if (error || dir.empty() || dir.back() != '/') {
        dir += '/';
    }

    return dir;
}

} // namespace FileSystem

namespace Pages {

#ifdef _WIN32

void *Reserve(size_t size)
{
    void *addr = VirtualAlloc(nullptr, size, MEM_RESERVE, PAGE_READWRITE);

    if (!addr) {
        errno = ENOMEM;
    }

    return addr;
}

bool Commit(void *addr, size_t offset, size_t size)
{
    return size == 0
           || VirtualAlloc(static_cast<char *>(addr) + offset, size, MEM_COMMIT, PAGE_READWRITE) != nullptr;
}

/* Read : a file that is mapped can't be replaced nor removed on Windows */
void *Load(FILE *file, size_t size)
{
    void *addr = Reserve(size);

    if (!addr) {
        return nullptr;
    }

    if (!Commit(addr, 0, size) || !FileSystem::Seek(file, 0) || fread(addr, 1, size, file) != size) {
        Free(addr, size);
        return nullptr;
    }

    return addr;
}

void Free(void *addr, size_t)
{
    VirtualFree(addr, 0, MEM_RELEASE);
}

void *Map(FILE *file, size_t size)
{
    HANDLE handle  = reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(file)));
    HANDLE mapping = CreateFileMappingW(handle, nullptr, PAGE_READONLY, 0, 0, nullptr);

    if (!mapping) {
        FileSystem::SetErrno();
        return nullptr;
    }

    void *addr = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, size);

    if (!addr) {
        FileSystem::SetErrno();
    }

    /* The view keeps it */
    CloseHandle(mapping);

    return addr;
}

void Unmap(void *addr, size_t)
{
    UnmapViewOfFile(addr);
}

#else

#ifndef MAP_NORESERVE
#define MAP_NORESERVE 0
#endif

static void *Mapped(void *addr)
{
    return addr == MAP_FAILED ? nullptr : addr;
}

void *Reserve(size_t size)
{
    return Mapped(mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0));
}

bool Commit(void *, size_t, size_t)
{
    return true;
}

void *Load(FILE *file, size_t size)
{
    return Mapped(mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE, fileno(file), 0));
}

void Free(void *addr, size_t size)
{
    munmap(addr, size);
}

void *Map(FILE *file, size_t size)
{
    return Mapped(mmap(nullptr, size, PROT_READ, MAP_SHARED, fileno(file), 0));
}

void Unmap(void *addr, size_t size)
{
    munmap(addr, size);
}

#endif

} // namespace Pages

} // namespace Core
} // namespace Nidium
