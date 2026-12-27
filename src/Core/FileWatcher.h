/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_filewatcher_h__
#define core_filewatcher_h__

#include <stdint.h>

#include <functional>
#include <memory>
#include <string>

namespace Nidium {
namespace Core {

/*
    Tells when a file, or what is in a directory, changes (fs.watch()) : FSEvents on macOS, inotify
    on Linux, ReadDirectoryChangesW() on Windows, kqueue on iOS.
*/
class FileWatcher
{
public:
    /*
        Called by another thread. |renamed| : it was made, removed or renamed, not only written.
        |name| is relative to the directory that is watched (the name of the file for a file), empty
        when it isn't known. |error| : -errno, nothing comes after it.
    */
    typedef std::function<void(bool renamed, const std::string &name, int64_t error)> Callback;

    /* |recursive| : -ENOSYS on Linux, where each directory is watched by itself */
    static std::unique_ptr<FileWatcher> Create(const char *path, bool recursive, Callback callback, int64_t *error);

    /* The callback isn't called once this returns */
    virtual ~FileWatcher() = default;
};

} // namespace Core
} // namespace Nidium

#endif
