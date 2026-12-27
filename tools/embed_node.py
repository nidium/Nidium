#!/usr/bin/env python3
# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.
"""The JS of the modules of Node.js, compressed, in a header that src/Binding/JSNode.cpp includes.

usage: embed_node.py src/Binding/node readable-stream/lib output.h
"""

import re
import sys
import zlib
from pathlib import Path

# The files whose module has another name
NAMES = {
    "errors": "internal/errors",
    "fs_promises": "fs/promises",
    "fs_streams": "internal/fs_streams",
    "path_posix": "path/posix",
    "path_win32": "path/win32",
    "pipes": "internal/pipes",
    "stdio": "internal/stdio",
    "stream_promises": "stream/promises",
}
# What of readable-stream nothing asks for : its old entries, and the one for browsers
SKIPPED = re.compile(r"_stream_.*|ours/(index|browser)")


def modules(ours, streams):
    for path in sorted(ours.glob("*.js")):
        yield NAMES.get(path.stem, path.stem), path
    for path in sorted(streams.rglob("*.js")):
        name = path.relative_to(streams).with_suffix("").as_posix()
        if not SKIPPED.fullmatch(name):
            yield "readable-stream/lib/" + name, path


def main():
    ours, streams, output = (Path(arg) for arg in sys.argv[1:])
    arrays, table = [], []

    for i, (name, path) in enumerate(modules(ours, streams)):
        # The lines keep their numbers
        text = re.sub(r"^[ \t]*//.*$", "", path.read_text(encoding="utf-8"), flags=re.M).encode()
        data = zlib.compress(text, 9)
        lines = (", ".join(map(str, data[at:at + 24])) for at in range(0, len(data), 24))
        arrays.append(f"static const unsigned char g_NodeModule{i}[] = {{\n" + ",\n".join(lines) + "\n};")
        table.append(f'    {{ "{name}", g_NodeModule{i}, {len(data)}, {len(text)} }},')

    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("/* Made by tools/embed_node.py */\n#include <stddef.h>\n\nstruct NodeModule\n{\n    const char *name;\n"
                      "    const unsigned char *data;\n    size_t size;\n    size_t length;\n};\n\n" + "\n".join(arrays)
                      + "\n\nstatic const NodeModule g_NodeModules[] = {\n" + "\n".join(table) + "\n};\n")


if __name__ == "__main__":
    main()
