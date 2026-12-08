#!/usr/bin/env python3

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""Print the .c/.cpp files of some lists of skia/gn/*.gni, separated by ';'

usage: gni_sources.py SKIA_DIR core.gni:skia_core_sources [FILE:LIST...]
"""

import os
import re
import sys


def main(skia, *lists):
    out = []
    for item in lists:
        path, name = item.split(":")
        with open(os.path.join(skia, "gn", path)) as f:
            content = re.sub(r"#.*", "", f.read())

        match = re.search(r"^%s\s*=\s*\[(.*?)\]" % re.escape(name), content, re.S | re.M)
        if not match:
            sys.exit("%s not found in %s" % (name, path))

        for source in re.findall(r'"([^"]+)"', match.group(1)):
            if source.endswith((".c", ".cpp")):
                out.append(source.replace("$_src", os.path.join(skia, "src")))

    sys.stdout.write(";".join(out))


if __name__ == "__main__":
    main(*sys.argv[1:])
