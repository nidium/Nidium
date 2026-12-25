#!/usr/bin/env python3

# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""Prepare the pages of the WebGL conformance tests of Khronos for cts-run.js.

The tests are HTML pages and nidium has no HTML parser : each page is read
here and written as what the runner needs, in OUT_DIR :

    <page>.page.js   the steps that make the document (elements, text,
                     scripts), in the order of the page
    <page>.<n>.js    its inline scripts, one file each, loaded as scripts

Prints the list of the pages of a version of WebGL, from the 00_test_list.txt
files (with their --min-version and --max-version), one per line.

usage: cts-pages.py SDK_TESTS_DIR OUT_DIR VERSION      (VERSION : 1.0.4, 2.0.1)
"""

import json
import os
import posixpath
import sys

from html.parser import HTMLParser

VOID = {"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "source", "track", "wbr"}
# What the scripts of a page never ask for
IGNORED = {"html", "head", "body", "meta", "link"}
SCRIPT_TYPES = {"", "text/javascript", "application/javascript", "module"}


def version_tuple(text):
    return tuple(int(part) for part in text.split("."))


def expand(root, listfile, version, out, lo=None, hi=None):
    """ The pages a list names, the lists it includes followed """
    base = os.path.dirname(listfile)

    with open(os.path.join(root, listfile), encoding="utf-8") as lines:
        for line in lines:
            parts = line.split()

            if not parts or parts[0].startswith("//") or parts[0].startswith("#"):
                continue

            low, high = lo, hi

            while parts[0].startswith("--"):
                if parts[0] == "--min-version":
                    low = version_tuple(parts[1])
                    parts = parts[2:]
                elif parts[0] == "--max-version":
                    high = version_tuple(parts[1])
                    parts = parts[2:]
                else:
                    # --slow
                    parts = parts[1:]

            if (low and version < low) or (high and version > high):
                continue

            # (a slash on Windows too)
            path = posixpath.normpath(posixpath.join(base, parts[0]))

            if path.endswith(".txt"):
                if os.path.exists(os.path.join(root, path)):
                    expand(root, path, version, out, low, high)
            elif os.path.exists(os.path.join(root, path)):
                out.append(path)


class Page(HTMLParser):
    """ A page as a list of steps """

    def __init__(self, write_script):
        super().__init__(convert_charrefs=True)
        self.steps = []
        self.script = None
        self.write_script = write_script
        self.onload = None

    def handle_starttag(self, tag, attrs):
        attrs = {name: (value if value is not None else "") for name, value in attrs}

        if tag == "body" and "onload" in attrs:
            self.onload = attrs["onload"]

        if tag == "script":
            self.script = [attrs, ""]
        elif tag not in IGNORED:
            self.steps.append(["open", tag, attrs])

            if tag in VOID:
                self.steps.append(["close"])

    def handle_startendtag(self, tag, attrs):
        self.handle_starttag(tag, attrs)

        if tag not in VOID and tag not in IGNORED and tag != "script":
            self.steps.append(["close"])
        elif tag == "script":
            self.handle_endtag(tag)

    def handle_endtag(self, tag):
        if tag == "script" and self.script is not None:
            attrs, text = self.script
            self.script = None

            # A script that says another language isn't run either (language="x-shader/x-vertex")
            language = attrs.get("language", "").strip().lower()
            runs = attrs.get("type", "").strip().lower() in SCRIPT_TYPES and (
                "type" in attrs or language == "" or language.startswith("javascript"))

            if runs:
                step = ["script", attrs, None]

                if "src" not in attrs:
                    step[2] = self.write_script(text)

                self.steps.append(step)
            else:
                # Data : a shader, read by its id
                self.steps.append(["data", attrs, text])
        elif tag not in IGNORED and tag not in VOID and tag != "script":
            self.steps.append(["close"])

    def handle_data(self, data):
        if self.script is not None:
            self.script[1] += data
        elif data.strip():
            self.steps.append(["text", data])


def write(name, text):
    """A file that has this text already is left alone, and another one is replaced at once : a run
    that reads the pages while this one makes them again (two run.sh) always finds a whole file."""
    try:
        with open(name, encoding="utf-8") as current:
            if current.read() == text:
                return
    except (OSError, UnicodeDecodeError):
        pass

    temporary = "%s.%d.tmp" % (name, os.getpid())

    with open(temporary, "w", encoding="utf-8") as script:
        script.write(text)

    os.replace(temporary, name)


def main():
    root, out, version = sys.argv[1], sys.argv[2], version_tuple(sys.argv[3])
    pages = []

    expand(root, "00_test_list.txt", version, pages)

    for page in pages:
        target = os.path.join(out, page)
        count = [0]

        os.makedirs(os.path.dirname(target), exist_ok=True)

        def write_script(text):
            count[0] += 1
            name = "%s.%d.js" % (target, count[0])

            write(name, text)

            return "%s.%d.js" % (page, count[0])

        parser = Page(write_script)

        with open(os.path.join(root, page), encoding="utf-8", errors="replace") as source:
            parser.feed(source.read())

        parser.close()

        write(target + ".page.js",
              "globalThis.__ctsPage = %s;\n" % json.dumps({"steps": parser.steps, "onload": parser.onload}))

        sys.stdout.buffer.write((page + "\n").encode())


main()
