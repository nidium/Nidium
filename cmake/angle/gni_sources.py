#!/usr/bin/env python3

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""Print the C/C++ files of some lists of angle's .gni files, separated by ';'

Only the unconditional definition of a list is read ("name = [...]" or
"name = other_list + [...]"), what the .gni adds for a platform is listed
in CMakeLists.txt.

A third field is the directory the files of the list are relative to, when
it isn't the root of angle.

usage: gni_sources.py ANGLE_DIR src/compiler.gni:angle_translator_sources [FILE:LIST[:DIR]...]
"""

import os
import re
import sys


def main(angle, *lists):
    out = []
    for item in lists:
        path, name, base = (item.split(":") + [""])[:3]
        with open(os.path.join(angle, path)) as f:
            content = re.sub(r"#.*", "", f.read())

        match = re.search(r"^\s*%s\s*=\s*(?:\w+\s*\+\s*)?\[(.*?)\]" % re.escape(name),
                          content, re.S | re.M)
        if not match:
            sys.exit("%s not found in %s" % (name, path))

        for source in re.findall(r'"([^"]+)"', match.group(1)):
            if not source.endswith((".c", ".cc", ".cpp", ".m", ".mm")):
                continue
            source = os.path.join(angle, base, source)
            if not os.path.exists(source):
                sys.exit("%s: %s doesn't exist" % (item, source))
            if source not in out:
                out.append(source)

    sys.stdout.write(";".join(out).replace(os.sep, "/"))


if __name__ == "__main__":
    main(*sys.argv[1:])
