/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "IO/File.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <errno.h>

#include <ape_buffer.h>

#include "Core/Utils.h"

using Nidium::Core::Task;
using Nidium::Core::SharedMessages;

namespace FileSystem = Nidium::Core::FileSystem;
namespace Pages      = Nidium::Core::Pages;

namespace Nidium {
namespace IO {

// {{{ Preamble

#define NIDIUM_FILE_NOTIFY(param, event, arg)                                \
    do {                                                                     \
        SharedMessages::Message *__msg = new SharedMessages::Message(event); \
        __msg->m_Args[0].set(param);                                         \
        __msg->m_Args[7].set(arg);                                           \
        this->postMessage(__msg);                                            \
    } while (0);

enum FileTask
{
    kFileTask_Open,
    kFileTask_Close,
    kFileTask_Read,
    kFileTask_Write,
    kFileTask_Seek,
    kFileTask_Listfiles
};

// }}}

// {{{ Implementation
File::File(const char *name)
    : m_Fd(NULL), m_Delegate(NULL), m_Filesize(0),
      m_AutoClose(true), m_Eof(false), m_OpenSync(false), m_isDir(false)
{
    m_Mmap.addr = NULL;
    m_Mmap.size = 0;
    m_Path      = strdup(name);
}

bool File::checkEOF()
{
    if (m_Fd && ((m_Eof = static_cast<bool>(feof(m_Fd))) == true
                 || (m_Eof = (FileSystem::Tell(m_Fd) == static_cast<int64_t>(this->m_Filesize))))) {

        if (m_AutoClose) {
            this->closeTask();
        }
    }

    return m_Eof;
}

void File::checkRead(bool async, void *arg)
{
    int err = -1;

    if (ferror(m_Fd)) {
        err = errno;
    } else if (this->checkEOF()) {
        err = 0;
    }

    if (async && err != -1) {
        NIDIUM_FILE_NOTIFY(err, File::kEvents_ReadError, arg);
    }
}

int File::rm()
{
    int ret = FileSystem::Remove(m_Path) ? 0 : -1;

    closeFd();

    return ret;
}

void File::rmrf()
{
    if (!FileSystem::RemoveAll(m_Path)) {
        ndm_logf(NDM_LOG_ERROR, "File", "Failed to remove %s", m_Path);
    }

    closeFd();
}

File::~File()
{
    /* No task can use this object after that */
    this->cancelTasks();
    /* Calls onMessageLost(), which ~Messages() can't do anymore */
    this->cleanupMessages();

    if (m_Mmap.addr) {
        Pages::Unmap(m_Mmap.addr, m_Mmap.size);
    }

    if (this->isOpen()) {
        this->closeFd();
    }

    free(m_Path);

}

// }}}

// {{{ Tasks implementation

/*
    A task that will never be executed : release what File_dispatchTask()
    would have
*/
static void File_disposeTask(Task *task)
{
    switch (task->m_Args[0].toInt64()) {
        case kFileTask_Open:
            free(task->m_Args[1].toPtr());
            break;
        case kFileTask_Write:
            free(task->m_Args[2].toPtr());
            break;
        default:
            break;
    }
}

/*
    /!\ Exec in a worker thread
*/
void File_dispatchTask(Task *task)
{
    File *file    = static_cast<File *>(task->getObject());
    uint64_t type = task->m_Args[0].toInt64();
    void *arg     = task->m_Args[7].toPtr();

    switch (type) {
        case kFileTask_Open: {
            char *modes = static_cast<char *>(task->m_Args[1].toPtr());
            file->openTask(modes, arg);
            free(modes);
            break;
        }
        case kFileTask_Close: {
            file->closeTask();
            break;
        }
        case kFileTask_Read: {
            uint64_t size = task->m_Args[1].toInt64();
            file->readTask(size, arg);
            break;
        }
        case kFileTask_Write: {
            uint64_t buflen = task->m_Args[1].toInt64();
            char *buf       = static_cast<char *>(task->m_Args[2].toPtr());

            file->writeTask(buf, buflen, arg);

            free(buf);
            break;
        }
        case kFileTask_Seek: {
            uint64_t pos = task->m_Args[1].toInt64();
            file->seekTask(pos, arg);
            break;
        }
        case kFileTask_Listfiles: {
            file->listFilesTask(arg);
            break;
        }
        default:
            break;
    }
}

/*
    /!\ Exec in a worker thread
*/
void File::openTask(const char *mode, void *arg)
{
    if (this->isOpen()) {
        // seek(0)?
        NIDIUM_FILE_NOTIFY(m_Fd, File::kEvents_OpenSuccess, arg);
        return;
    }

    bool readOnly = !mode || (mode && strlen(mode) == 1 && mode[0] == 'r');
    FileSystem::Info info;
    bool found = FileSystem::GetInfo(m_Path, &info);

    if (!found && readOnly) {
        // Opened in read-only, but file does not exists
        NIDIUM_FILE_NOTIFY(errno, File::kEvents_OpenError, arg);
        return;
    }

    /* A file opened for writing may not exist yet : |info| is only set if it does */
    if (found && info.isDir) {
        if (!readOnly) {
            ndm_logf(NDM_LOG_ERROR, "File", "Can't open directory %s for writing", m_Path);
            NIDIUM_FILE_NOTIFY(EISDIR, File::kEvents_OpenError, arg);
            return;
        }

        /* Listed when it's asked : whether it can be is known now */
        DirEntries entries;

        if (!FileSystem::List(m_Path, &entries)) {
            ndm_logf(NDM_LOG_ERROR, "File", "Failed to open dir %s : %s", m_Path, strerror(errno));
            NIDIUM_FILE_NOTIFY(errno, File::kEvents_OpenError, arg);
            return;
        }
        m_isDir    = true;
        m_Filesize = 0;
    } else {
        m_Fd = FileSystem::Open(m_Path, mode);
        if (m_Fd == NULL) {
            NIDIUM_FILE_NOTIFY(errno, File::kEvents_OpenError, arg);
            return;
        }

        /* The size once opened : the mode may have created or truncated it */
        uint64_t size = 0;

        FileSystem::GetSize(m_Fd, &size);
        m_Filesize = size;
        m_isDir    = false;
    }

    NIDIUM_FILE_NOTIFY(m_Fd, File::kEvents_OpenSuccess, arg);
}

/*
    /!\ Exec in a worker thread
*/
void File::closeTask(void *arg)
{
    closeFd();

    if (!m_OpenSync) {
        NIDIUM_FILE_NOTIFY(static_cast<void *>(NULL),
                           File::kEvents_CloseSuccess, arg);
    }
}

/*
    /!\ Exec in a worker thread
*/
void File::readTask(size_t size, void *arg)
{
    if (!this->isOpen() || this->isDir()) {
        NIDIUM_FILE_NOTIFY(static_cast<void *>(NULL), File::kEvents_ReadError,
                           arg);
        return;
    }

    uint64_t clamped_len;
    clamped_len = nidium_min(m_Filesize, size);

    buffer *buf = buffer_new(clamped_len + 1);

    /*
        Read an empty file
    */
    if (clamped_len == 0) {
        /* The buffer belongs to the main thread once posted */
        buf->data[0] = '\0';
        NIDIUM_FILE_NOTIFY(static_cast<void *>(buf), File::kEvents_ReadSuccess,
                           arg);
        return;
    }

    if ((buf->used = fread(buf->data, 1, clamped_len, m_Fd)) == 0) {
        this->checkRead(true, arg);
        buffer_destroy(buf);
        return;
    }

    this->checkEOF();

    buf->data[buf->used] = '\0';

    NIDIUM_FILE_NOTIFY(static_cast<void *>(buf), File::kEvents_ReadSuccess,
                       arg);
}

/*
    /!\ Exec in a worker thread
*/
void File::writeTask(char *buf, size_t buflen, void *arg)
{
    if (!this->isOpen() || this->isDir()) {
        NIDIUM_FILE_NOTIFY(static_cast<void *>(NULL), File::kEvents_WriteError,
                           arg);
        return;
    }

    size_t writelen = fwrite(buf, 1, buflen, m_Fd);
    /*
        TODO:
        save curosor pisition,
        position cursor at the end,
        restore position
    */
    m_Filesize = FileSystem::Tell(m_Fd);

    NIDIUM_FILE_NOTIFY(writelen, File::kEvents_WriteSuccess, arg);
}

/*
    /!\ Exec in a worker thread
*/
void File::seekTask(size_t pos, void *arg)
{
    if (!this->isOpen() || this->isDir()) {
        int err = 0;
        NIDIUM_FILE_NOTIFY(err, File::kEvents_SeekError, arg);
        return;
    }

    if (!FileSystem::Seek(m_Fd, pos)) {
        NIDIUM_FILE_NOTIFY(errno, File::kEvents_SeekError, arg);
        return;
    }

    this->checkEOF();

    NIDIUM_FILE_NOTIFY(static_cast<void *>(NULL), File::kEvents_SeekSuccess,
                       arg);
}

/*
    /!\ Exec in a worker thread
*/
void File::listFilesTask(void *arg)
{
    if (!this->isOpen() || !this->isDir()) {
        /* Nothing is there, or it isn't a directory : who asked waits for an answer */
        NIDIUM_FILE_NOTIFY(static_cast<void *>(NULL), File::kEvents_ReadError,
                           arg);
        return;
    }

    DirEntries *entries = new DirEntries();

    FileSystem::List(m_Path, entries);

    NIDIUM_FILE_NOTIFY(entries, File::kEvents_ListFiles, arg);
}

// }}}

// {{{ Async operations
void File::open(const char *mode, void *arg)
{
    Task *task = new Task();
    task->m_Args[0].set(kFileTask_Open);
    task->m_Args[1].set(strdup(mode));
    task->m_Args[7].set(arg);

    task->setFunction(File_dispatchTask);
    task->setDisposer(File_disposeTask);

    this->addTask(task);
}

void File::close(void *arg)
{
    Task *task = new Task();
    task->m_Args[0].set(kFileTask_Close);
    task->m_Args[7].set(arg);

    task->setFunction(File_dispatchTask);
    task->setDisposer(File_disposeTask);

    this->addTask(task);
}

void File::read(size_t size, void *arg)
{
    Task *task = new Task();
    task->m_Args[0].set(kFileTask_Read);
    task->m_Args[1].set(size);
    task->m_Args[7].set(arg);

    task->setFunction(File_dispatchTask);
    task->setDisposer(File_disposeTask);

    this->addTask(task);
}

void File::write(char *buf, size_t size, void *arg)
{
    unsigned char *newbuf = static_cast<unsigned char *>(malloc(size));
    memcpy(newbuf, buf, size);

    Task *task = new Task();
    task->m_Args[0].set(kFileTask_Write);
    task->m_Args[1].set(size);
    task->m_Args[2].set(newbuf);
    task->m_Args[7].set(arg);

    task->setFunction(File_dispatchTask);
    task->setDisposer(File_disposeTask);

    this->addTask(task);
}

void File::seek(size_t pos, void *arg)
{
    Task *task = new Task();
    task->m_Args[0].set(kFileTask_Seek);
    task->m_Args[1].set(pos);
    task->m_Args[7].set(arg);

    task->setFunction(File_dispatchTask);
    task->setDisposer(File_disposeTask);

    this->addTask(task);
}

void File::listFiles(void *arg)
{
    Task *task = new Task();
    task->m_Args[0].set(kFileTask_Listfiles);
    task->m_Args[7].set(arg);

    task->setFunction(File_dispatchTask);
    task->setDisposer(File_disposeTask);

    this->addTask(task);
}

// }}}

// {{{ Sync operations

int File::exists()
{
    std::lock_guard<std::mutex> tasksLock(getManagedLock());
    FileSystem::Info info;

    if (!FileSystem::GetInfo(m_Path, &info)) {
        return 0;
    }

    return info.isDir ? 2 : 1;
}

int File::openSync(const char *modes, int *err)
{
    std::lock_guard<std::mutex> tasksLock(getManagedLock());

    *err = 0;

    if (this->isOpen()) {
        return 1;
    }

    FileSystem::Info info;
    bool readOnly = !modes || (modes && strlen(modes) == 1 && modes[0] == 'r');

    bool found = FileSystem::GetInfo(m_Path, &info);

    if (!found && readOnly) {
        // Opened in read-only, but file does not exists
        ndm_logf(NDM_LOG_ERROR, "File", "Failed to open : %s errno=%d", m_Path, errno);
        *err = errno;
        return 0;
    }

    // Without a file (opened to write one) there is nothing in |info|
    if (found && info.isDir) {
        if (!readOnly) {
            *err = EISDIR;
            ndm_logf(NDM_LOG_ERROR, "File", "Can't open directory %s for writing", m_Path);
            return 0;
        }

        /* Listed when it's asked : whether it can be is known now */
        DirEntries entries;

        if (!FileSystem::List(m_Path, &entries)) {
            ndm_logf(NDM_LOG_ERROR, "File", "Failed to open : %s errno=%d", m_Path, errno);

            *err = errno;
            return 0;
        }

        m_isDir    = true;
        m_Filesize = 0;
    } else {
        if ((m_Fd = FileSystem::Open(m_Path, modes)) == NULL) {
            ndm_logf(NDM_LOG_ERROR, "File", "Failed to open : %s errno=%d", m_Path, errno);
            *err = errno;
            return 0;
        }

        uint64_t size = 0;

        FileSystem::GetSize(m_Fd, &size);
        m_Filesize = size;
    }

    m_OpenSync = true;

    return 1;
}

ssize_t File::writeSync(char *data, uint64_t len, int *err)
{
    std::lock_guard<std::mutex> tasksLock(getManagedLock());

    *err = 0;

    if (!this->isOpen() || this->isDir()) {
        return -1;
    }
    int ret;

    ret = fwrite(data, sizeof(char), len, m_Fd);

    if (ret < len) {
        *err = errno;
    } else {
        m_Filesize = FileSystem::Tell(m_Fd);
    }

    return ret;
}

ssize_t File::mmapSync(char **buffer, int *err)
{
    std::lock_guard<std::mutex> tasksLock(getManagedLock());

    *err = 0;

    if (!this->isOpen() || this->isDir()) {
        return -1;
    }
    size_t size = this->getFileSize();

    m_Mmap.addr = Pages::Map(m_Fd, size);

    if (m_Mmap.addr == NULL) {
        *err = errno;
        return -1;
    }

    m_Mmap.size = size;

    *buffer = static_cast<char *>(m_Mmap.addr);

    return this->getFileSize();
}

ssize_t File::readSync(uint64_t len, char **buffer, int *err)
{
    std::lock_guard<std::mutex> tasksLock(getManagedLock());

    *err = 0;

    *buffer = NULL;

    if (!this->isOpen() || this->isDir()) {
        return -1;
    }

    uint64_t clamped_len;
    clamped_len = nidium_min(m_Filesize, len);

    /*
        Read an empty file
    */
    if (clamped_len == 0) {
        return 0;
    }

    char *data      = static_cast<char *>(malloc(clamped_len + 1));
    size_t readsize = 0;

    if ((readsize = fread(data, sizeof(char), clamped_len, m_Fd)) == 0) {

        this->checkRead(false);

        free(data);
        *err = errno;
        return -1;
    }

    data[readsize] = '\0';

    *buffer = data;

    this->checkEOF();

    return readsize;
}

void File::closeSync()
{
    std::lock_guard<std::mutex> tasksLock(getManagedLock());

    if (!this->isOpen()) {
        return;
    }

    closeFd();
}

int File::seekSync(size_t pos, int *err)
{
    std::lock_guard<std::mutex> tasksLock(getManagedLock());

    *err = 0;
    if (!this->isOpen() || this->isDir()) {
        return -1;
    }

    if (!FileSystem::Seek(m_Fd, pos)) {
        *err = errno;

        return -1;
    }

    return 0;
}

// }}}

// {{{ Events

void File::onMessage(const SharedMessages::Message &msg)
{
    if (m_Delegate) {
        m_Delegate->onMessage(msg);
    }

    switch (msg.event()) {
        case File::kEvents_ReadSuccess: {
            buffer *buf = static_cast<buffer *>(msg.m_Args[0].toPtr());
            /* buffer_new() made it : its data and the struct (buffer_delete() only freed the data) */
            buffer_destroy(buf);
            break;
        }
        case File::kEvents_ListFiles: {
            delete static_cast<DirEntries *>(msg.m_Args[0].toPtr());
            break;
        }
    }
}

void File::onMessageLost(const SharedMessages::Message &msg)
{
    switch (msg.event()) {
        case File::kEvents_ReadSuccess: {
            buffer *buf = static_cast<buffer *>(msg.m_Args[0].toPtr());
            /* buffer_new() made it : its data and the struct (buffer_delete() only freed the data) */
            buffer_destroy(buf);
            break;
        }
        case File::kEvents_ListFiles: {
            delete static_cast<DirEntries *>(msg.m_Args[0].toPtr());
            break;
        }
    }
}
// }}}

} // namespace IO
} // namespace Nidium
