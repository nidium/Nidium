#!/usr/bin/env python3

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""Python 3 replacement for js/src/builtin/embedjs.py

Preprocess and compress the self-hosted JS builtins of SpiderMonkey into
selfhosted.out.h

usage: embedjs.py CXX CONFDEFS JS_MSG OUTPUT SOURCE.js...
"""

import os
import re
import subprocess
import sys
import zlib

TEMPLATE = """\
namespace js {
namespace selfhosted {
    static const unsigned char data[] = { %(data)s };

    static const unsigned char * const compressedSources = reinterpret_cast<const unsigned char *>(data);

    uint32_t GetCompressedSize() {
        return %(compressed)i;
    }

    uint32_t GetRawScriptsSize() {
        return %(raw)i;
    }
} // selfhosted
} // js
"""


def messages(path):
    defines = []
    with open(path) as f:
        for line in f:
            match = re.match(r"MSG_DEF\((JSMSG_(\w+))", line)
            if match:
                defines.append("#define %s %i" % (match.group(1), len(defines)))
    return defines


def main(cxx, confdefs, jsmsg, output, *sources):
    # Only the defines of confdefs.h are wanted, not the headers it includes
    with open(confdefs) as f:
        lines = [l.rstrip("\n") for l in f if re.match(r"#define\s+\w+", l)]

    lines += messages(jsmsg)
    lines += ['#include "%s"' % os.path.abspath(s) for s in sources]

    preprocessed = subprocess.run(
        [cxx, "-E", "-P", "-x", "c++", "-Wno-invalid-pp-token", "-"],
        input="\n".join(lines) + "\n", stdout=subprocess.PIPE,
        check=True, universal_newlines=True).stdout

    js = "\n".join(l for l in preprocessed.splitlines()
                   if l.strip() and not l.startswith("#")).encode("ascii")
    compressed = zlib.compress(js)

    with open(output, "w") as f:
        f.write(TEMPLATE % {
            "data": ", ".join(str(c) for c in compressed),
            "compressed": len(compressed),
            "raw": len(js)
        })


if __name__ == "__main__":
    main(*sys.argv[1:])
