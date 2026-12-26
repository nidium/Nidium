#!/usr/bin/env python3
# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""What the cases of main.js cost, with one build or several (macOS : /usr/bin/time -l counts the instructions)

usage: run.py [--times 3] [--only name[,name...]] name=path/to/nidium.app [name=...]

Prints, for each case, the least milliseconds spent in the script and the least millions of instructions of the
process (without the ones of the case "empty"), and how the last build compares with the first. The time of a case that
is short, or of a machine that does something else, says little : the instructions do.
"""

import os
import re
import subprocess
import sys

here = os.path.dirname(os.path.abspath(__file__))
args = sys.argv[1:]


def option(name, value):
    if name in args:
        i = args.index(name)
        value = type(value)(args[i + 1])
        del args[i:i + 2]
    return value


times, only = option("--times", 3), option("--only", "")
builds = [a.split("=", 1) for a in args]
env = dict(os.environ, NIDIUM_MUTE="1", NIDIUM_HIDDEN_WINDOW="1")


def run(app, case):
    out = subprocess.run(["/usr/bin/time", "-l", app + "/Contents/MacOS/nidium", here + "/index.nml",
                          "-ApplePersistenceIgnoreState", "YES", "--case=" + case],
                         env=env, capture_output=True, text=True, errors="replace", timeout=90)
    text = out.stdout + out.stderr
    script = re.search(r"COST \w+ script=([\d.]+)", text)
    count = re.search(r"(\d+)\s+instructions retired", text)
    if case == "list":
        return re.search(r"CASES (.*)", text).group(1).split()
    if not script or not count:
        sys.exit("%s did not end : %s" % (case, text[-600:]))
    return float(script.group(1)), int(count.group(1)) / 1e6


cases = [c for c in run(builds[0][1], "list") if c != "empty"]
if only:
    cases = [c for c in cases if c in only.split(",")]
least = {}
for case in ["empty"] + cases:
    rows = {b: [] for b, _ in builds}
    for _ in range(times):
        for build, app in builds:
            rows[build].append(run(app, case))
    least[case] = {b: (min(r[0] for r in rows[b]), min(r[1] for r in rows[b])) for b in rows}
    if case == "empty":
        print("%-16s" % "" + "".join("%22s" % b for b, _ in builds) + ("%18s" % "last / first" if len(builds) > 1 else ""))
        print("%-16s" % "" + "%22s" % "script ms   M instr." * len(builds))
        continue
    costs = [(least[case][b][0], least[case][b][1] - least["empty"][b][1]) for b, _ in builds]
    line = "%-16s" % case + "".join("%11.1f%11.0f" % c for c in costs)
    if len(builds) > 1:
        line += "%10s%8s" % tuple("%.2f" % (costs[-1][i] / costs[0][i]) if costs[0][i] else "-" for i in (0, 1))
    print(line)
    sys.stdout.flush()
