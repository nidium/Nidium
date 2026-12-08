#!/usr/bin/env python3

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""Print the sources of some variables of angle/src/*.gypi, separated by ';'

usage: gypi_sources.py ANGLE_DIR compiler.gypi:angle_translator_sources [FILE:VAR...]
"""

import ast
import os
import sys


def main(angle, *variables):
    src = os.path.join(angle, "src")
    out = []
    for item in variables:
        path, name = item.split(":")
        with open(os.path.join(src, path)) as f:
            content = ast.literal_eval(f.read())
        out += [os.path.join(src, s) for s in content["variables"][name]
                if s.endswith((".c", ".cc", ".cpp"))]

    sys.stdout.write(";".join(out))


if __name__ == "__main__":
    main(*sys.argv[1:])
