#!/usr/bin/env python3

# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""Copy the Web IDL of WebGL from the repository of Khronos into idl/.

    update_idl.py KHRONOS_DIR      (tests/webgl/khronos, which tests/webgl/setup.sh fetches)

The bindings of WebGL are generated from these files (generate.py), which are
kept here : the repository of Khronos isn't something nidium is built with.

    idl/webgl.idl, idl/webgl2.idl    the two specifications, as they are
    idl/extensions.idl               the IDL each extension of the registry has
                                     in its extension.xml, one after the other

To update : change the commit in tests/webgl/setup.sh, run it, run this, build,
and see what the generator says about what came or went.
"""

import html
import os
import re
import subprocess
import sys


def main(root):
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "idl")

    commit = subprocess.run(["git", "-C", root, "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()

    for version, name in (("1.0", "webgl.idl"), ("2.0", "webgl2.idl")):
        with open(os.path.join(root, "specs/latest", version, name), encoding="utf-8") as source:
            text = source.read()

        with open(os.path.join(out, name), "w", encoding="utf-8") as target:
            target.write(text)

    with open(os.path.join(root, "LICENSE.txt"), encoding="utf-8") as source:
        notice = source.read().strip()

    lines = [
        "// The IDL of the extensions of WebGL, from the extension.xml files of the registry of Khronos",
        "// (https://github.com/KhronosGroup/WebGL, extensions/, commit %s)." % commit,
        "// Written by tools/webgl/update_idl.py : not to be edited.",
        "//",
    ]
    lines += [("// " + line).rstrip() for line in notice.split("\n")]

    directory = os.path.join(root, "extensions")

    for name in sorted(os.listdir(directory)):
        path = os.path.join(directory, name, "extension.xml")

        if name == "template" or not os.path.isfile(path):
            continue

        with open(path, encoding="utf-8", errors="replace") as source:
            text = source.read()

        # The root element says where the extension is : ratified, extension (community approved), draft
        status = re.search(r"<(ratified|extension|draft|proposal|rejected)\b", text)
        # The version it needs, and each one after unless it became a part of it (or was removed from it)
        versions = re.findall(r'<api version="([^"]+)"', text)

        if versions == ["1.0"] and not re.search(r'<(core|removed) version="2.0"', text):
            versions.append("2.0")

        blocks = re.findall(r"<idl[^>]*>(.*?)</idl>", text, re.S)

        lines += ["", "// {{{ %s (%s, WebGL %s)" % (name, status.group(1) if status else "?", ", ".join(versions) or "?")]

        for block in blocks:
            lines += [line.rstrip() for line in html.unescape(block).strip("\n").split("\n")]

        lines.append("// }}}")

    with open(os.path.join(out, "extensions.idl"), "w", encoding="utf-8") as target:
        target.write("\n".join(lines) + "\n")


if len(sys.argv) != 2:
    sys.stderr.write(__doc__)
    sys.exit(2)

main(sys.argv[1])
