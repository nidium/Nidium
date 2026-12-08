#!/usr/bin/env python3

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""Print one list of a moz.build file, separated by ';' (a CMake list).

Only the *unconditional*, top-level assignments are read, e.g:

    mozbuild_sources.py js/src/moz.build UNIFIED_SOURCES
    mozbuild_sources.py js/src/moz.build EXPORTS.js

Reading the lists from the sources avoids duplicating ~300 file names.
"""

import ast
import sys


def dotted(node):
    if isinstance(node, ast.Name):
        return node.id
    if isinstance(node, ast.Attribute):
        return "%s.%s" % (dotted(node.value), node.attr)
    return None


def main(path, name):
    with open(path) as f:
        tree = ast.parse(f.read())

    out = []
    for node in tree.body:
        if isinstance(node, ast.AugAssign):
            target = node.target
        elif isinstance(node, ast.Assign):
            target = node.targets[0]
        else:
            continue

        if dotted(target) == name and isinstance(node.value, ast.List):
            out += ast.literal_eval(node.value)

    if not out:
        sys.exit("%s: nothing found for %s" % (path, name))

    sys.stdout.write(";".join(out))


if __name__ == "__main__":
    main(*sys.argv[1:])
