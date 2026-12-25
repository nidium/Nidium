#!/usr/bin/env python3
# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""Compares builds of nidium on the same applications (macOS, Metal), with probe.m

usage: run.py [--secs 4] [--warm 3] [--times 2] [--only text] name=path/to/nidium.app [name=...] -- case [case...]

A build can have variables of the environment : name=path,VARIABLE=value. A case is "a name|an NML file|its options". Each one runs with each build in turn, --times times, without a window
nor sound ; the first --warm seconds aren't counted. The numbers are the median of the seconds of every run.
"""

import os
import re
import statistics
import subprocess
import sys
import tempfile
import time

here = os.path.dirname(os.path.abspath(__file__))


def option(args, name, value):
    if name in args:
        i = args.index(name)
        value = type(value)(args[i + 1])
        del args[i:i + 2]
    return value


def run(app, nml, options, warm, secs):
    app, *variables = app.split(",")
    env = dict(os.environ, NIDIUM_MUTE="1", NIDIUM_HIDDEN_WINDOW="1", DYLD_INSERT_LIBRARIES=probe)
    env.update(v.split("=", 1) for v in variables)
    with tempfile.TemporaryFile("w+", errors="replace") as log:
        p = subprocess.Popen([app + "/Contents/MacOS/nidium", nml, "-ApplePersistenceIgnoreState", "YES"] + options,
                             env=env, stdout=log, stderr=log)
        time.sleep(warm + secs + 0.6)
        ended = p.poll()
        p.kill()
        p.wait()
        log.seek(0)
        text = log.read()
    if ended is not None:
        print("  ended by itself (%s): %s" % (ended, text[-300:]))
    rows = [dict((k, float(v)) for k, v in re.findall(r"(\w+)=([\d.]+)", l)) for l in text.splitlines() if l.startswith("PROBE")]
    return [r for r in rows if r["t"] > warm + 0.5][:secs]


args = sys.argv[1:]
cases = args[args.index("--") + 1:]
args = args[:args.index("--")]
secs, warm, times = option(args, "--secs", 4), option(args, "--warm", 3), option(args, "--times", 2)
only = option(args, "--only", "")
builds = [a.split("=", 1) for a in args]

probe = os.path.join(tempfile.gettempdir(), "nidium-probe.dylib")
subprocess.check_call(["clang", "-dynamiclib", "-O2", "-fobjc-arc", "-o", probe, here + "/probe.m", "-framework", "Metal",
                       "-framework", "Foundation", "-framework", "QuartzCore", "-framework", "IOSurface"])
print("%-34s %-9s %6s %5s %7s %9s %9s %6s %8s" % ("", "", "fps", "late", "max ms", "CPU ms/f", "GPU ms/f", "MB", "textures"))
for case in cases:
    name, nml, options = (case + "||").split("|")[:3]
    if only not in name:
        continue
    seconds = {b[0]: [] for b in builds}
    for _ in range(times):
        for build, app in builds:
            seconds[build] += run(app, os.path.abspath(nml), options.split(), warm, secs)
    for build, _ in builds:
        rows = seconds[build]
        if not rows:
            print("%-34s %-9s nothing measured" % (name, build))
            continue
        m = lambda k: statistics.median(r[k] for r in rows)
        frames = max(m("frames"), 1)
        print("%-34s %-9s %6.0f %5.0f %7.1f %9.2f %9.2f %6.0f %8.0f" % (
            name, build, m("frames"), sum(r["late"] for r in rows), max(r["max"] for r in rows), m("cpu") / frames,
            m("gpu") / frames, m("mem"), m("textures")))
    sys.stdout.flush()
