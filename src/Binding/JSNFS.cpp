/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSNFS.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "Binding/JSApi.h"

#include "Core/Path.h"

using Nidium::Core::PtrAutoDelete;
using Nidium::Core::Path;
using Nidium::IO::NFSTree;

namespace Nidium {
namespace Binding {

JSNFS::JSNFS(v8::Isolate *cx) : IO::NFS()
{
    m_JS.cx = cx;
}

bool JSNFS::writeFile(const char *name_utf8,
                      size_t name_len,
                      char *content,
                      size_t len,
                      int flags)
{
    PtrAutoDelete<char *> path(Path::Sanitize(name_utf8, NULL), free);
    int path_len;

    if (!path.ptr()) {
        return false;
    }

    path_len = strlen(path.ptr());

    if (m_Hash.get(path.ptr())) {
        /* File already exists */
        return false;
    }

    PtrAutoDelete<char *> dir(Path::GetDir(name_utf8), free);

    if (strlen(dir.ptr())) {
        dir.ptr()[strlen(dir.ptr()) - 1] = '\0';
    }

    NFSTree *parent;

    if (strlen(dir.ptr()) == 0) {
        parent = &m_Root;
    } else {
        parent = m_Hash.get(dir.ptr());
        if (!parent || !(parent->header.flags & kNFSFileType_Dir)) {
            return false;
        }
    }

    NFSTree *newfile = new NFSTree;

    newfile->meta.content = reinterpret_cast<uint8_t *>(content);
    newfile->header.size  = len;

    newfile->filename_utf8 = static_cast<char *>(malloc(path_len + 1));
    memcpy(newfile->filename_utf8, path.ptr(), path_len);
    newfile->filename_utf8[path_len] = '\0';
    newfile->header.flags            = flags;

    newfile->next                   = parent->meta.children;
    newfile->header.filename_length = path_len;

    parent->header.size++;
    parent->meta.children = newfile;

    m_Hash.set(newfile->filename_utf8, newfile);
    m_Header.numfiles++;

    return true;
}

void JSNFS::initRoot()
{
    m_JS.cx = NULL;
    NFS::initRoot();
}

} // namespace Binding
} // namespace Nidium
