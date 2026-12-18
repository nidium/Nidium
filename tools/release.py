#!/usr/bin/env python3

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""
A release of nidium is a tag, v1.2.3, on a commit whose CMakeLists.txt has that version
(what the executables and the bundle say they are). The CI builds a tag as it builds any
commit, signs and notarizes the packages of macOS, and makes a draft release of them on
GitHub, to publish from there (.github/workflows/build.yml).

    tools/release.py 1.2.3              set the version, commit it, tag the commit
    tools/release.py 1.2.3-rc.1         the same with the tag v1.2.3-rc.1 : a prerelease of 1.2.3
    tools/release.py --check v1.2.3     fail unless the tag is the version of the sources (the CI)
    tools/release.py --version          print the version of the sources

Nothing is pushed : "git push origin master v1.2.3" starts the build of the release.
"""

import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CMAKELISTS = os.path.join(ROOT, "CMakeLists.txt")
PROJECT = re.compile(r"^(project\(nidium VERSION )([0-9.]+)", re.MULTILINE)
# Three numbers, as npm wants them, and what a prerelease adds
VERSION = re.compile(r"^([0-9]+\.[0-9]+\.[0-9]+)(-[0-9A-Za-z.]+)?$")


def git(*args, **kwargs):
    return subprocess.run(("git",) + args, cwd=ROOT, universal_newlines=True, **kwargs)


def source_version():
    with open(CMAKELISTS) as f:
        return PROJECT.search(f.read()).group(2)


def check(tag):
    match = VERSION.match(tag[1:]) if tag.startswith("v") else None
    if not match:
        sys.exit("%s isn't the tag of a release (v1.2.3, v1.2.3-rc.1)" % tag)
    if match.group(1) != source_version():
        sys.exit("The tag %s isn't the version of CMakeLists.txt (%s)" % (tag, source_version()))


def release(version):
    match = VERSION.match(version)
    if not match:
        sys.exit("%s isn't a version (1.2.3, 1.2.3-rc.1)" % version)
    number, tag = match.group(1), "v" + version

    if git("rev-parse", "--quiet", "--verify", "refs/tags/" + tag, stdout=subprocess.DEVNULL).returncode == 0:
        sys.exit("The tag %s exists" % tag)
    if git("diff", "--quiet", "HEAD", "--", "CMakeLists.txt").returncode != 0 or \
            git("diff", "--cached", "--quiet").returncode != 0:
        sys.exit("CMakeLists.txt has changes, or something is staged : commit first")

    if number != source_version():
        with open(CMAKELISTS) as f:
            content = f.read()
        with open(CMAKELISTS, "w") as f:
            f.write(PROJECT.sub(lambda m: m.group(1) + number, content))
        git("commit", "--quiet", "-m", "Release: nidium %s" % number, "CMakeLists.txt", check=True)

    git("tag", "--annotate", "-m", "nidium %s" % version, tag, check=True)

    branch = git("rev-parse", "--abbrev-ref", "HEAD", stdout=subprocess.PIPE).stdout.strip()
    print("Tagged %s. To build and draft the release :\n\n    git push origin %s %s" % (tag, branch, tag))


def main():
    args = sys.argv[1:]
    if args == ["--version"]:
        print(source_version())
    elif len(args) == 2 and args[0] == "--check":
        check(args[1])
    elif len(args) == 1 and not args[0].startswith("-"):
        release(args[0])
    else:
        sys.exit(__doc__.strip())


if __name__ == "__main__":
    main()
