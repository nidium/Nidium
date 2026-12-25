#!/usr/bin/env python3

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""Print the C/C++ files of some lists of skia's .gni files, separated by ';'

usage: gni_sources.py SKIA_DIR gn/core.gni:skia_core_sources [FILE:LIST...]
"""

import os
import re
import sys


def main(skia, *lists):
    out = []
    for item in lists:
        # "file:list:objc" : the Objective-C(++) files of the list too
        path, name, objc = (item.split(":") + [""])[:3]
        extensions = (".c", ".cc", ".cpp") + ((".m", ".mm") if objc == "objc" else ())
        with open(os.path.join(skia, path)) as f:
            content = re.sub(r"#.*", "", f.read())

        match = re.search(r"^%s\s*=\s*\[(.*?)\]" % re.escape(name), content, re.S | re.M)
        if not match:
            sys.exit("%s not found in %s" % (name, path))

        for source in re.findall(r'"([^"]+)"', match.group(1)):
            if not source.endswith(extensions):
                continue
            # "$_src/core/..." : every list is relative to a directory of the root
            source = re.sub(r"^\$_(\w+)/", lambda m: os.path.join(skia, m.group(1), ""), source)
            if not os.path.exists(source):
                sys.exit("%s: %s doesn't exist" % (item, source))
            if source not in out:
                out.append(source)

    sys.stdout.write(";".join(out).replace(os.sep, "/"))


if __name__ == "__main__":
    main(*sys.argv[1:])
