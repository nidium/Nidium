#!/usr/bin/env python3

# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""Packs a directory in an NFS image (IO/NFS.h), what NIDIUM_EMBED compiles in the frontend.

usage: dir2nvfs.py [--c-array <name>] <directory> <output>

--c-array writes the image as a C array of that name (unsigned char <name>[]), to be included.

Written by a script rather than by nidium (JSNFS) : nothing has to be built for the machine that
builds, and a build for iOS can't run what it makes. Each entry is its header (struct nfs_file_header_s), its
path from the root of the image ("/dom/index.js") and its content, or the entries of the
directory it is. The reader finds an entry by its path : their order doesn't matter.
"""

import os
import struct
import sys

MAGIC = 0x27121986
VERSION = 100
TYPE_DIR = 1 << 3


def entries(root, virtual):
    """The entries of a directory, then of each of its directories (as NFS::writeTree())"""
    out = []
    count = 0

    for name in sorted(os.listdir(root)):
        path = os.path.join(root, name)
        vpath = virtual + "/" + name

        if os.path.isdir(path) and not os.path.islink(path):
            children, size = entries(path, vpath)
            # The size of a directory is the number of what it has
            out.append((vpath, TYPE_DIR, size, None))
            out.extend(children)
            count += 1
        elif os.path.isfile(path):
            with open(path, "rb") as f:
                content = f.read()
            out.append((vpath, 0, len(content), content))
            count += 1

    return out, count


def image(source):
    items, _ = entries(source.rstrip("/"), "")
    # struct nfs_header_s : magic, version, flags, number of entries, crc32 (not used)
    parts = [struct.pack("<IHHII", MAGIC, VERSION, 0, len(items), 0)]

    for vpath, flags, size, content in items:
        name = vpath.encode("utf-8")
        # struct nfs_file_header_s : size, crc32 (not used), flags, length of the name
        parts.append(struct.pack("<QIHH", size, 0, flags, len(name)))
        parts.append(name)
        if content is not None:
            parts.append(content)

    return b"".join(parts)


def main():
    args = sys.argv[1:]
    array = None

    if len(args) == 4 and args[0] == "--c-array":
        array = args[1]
        args = args[2:]

    if len(args) != 2:
        sys.exit(__doc__)

    data = image(args[0])

    if array is None:
        with open(args[1], "wb") as out:
            out.write(data)
        return

    with open(args[1], "w") as out:
        out.write("unsigned char %s[] = {\n" % array)
        for i in range(0, len(data), 16):
            out.write("  " + ", ".join("0x%02x" % b for b in data[i:i + 16]) + ",\n")
        out.write("};\n")


if __name__ == "__main__":
    main()
