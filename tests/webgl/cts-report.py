#!/usr/bin/env python3

# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""Compare a run of the WebGL conformance tests with what is expected.

RESULTS has the "CTS <page> <passed>/<total> [note]" lines of a run, EXPECTED
one line per page : "<passed>/<total> <page> [note]". A page that passes less
checks than expected, or that isn't expected, fails the run. --update writes
what the run gave in EXPECTED (the pages that weren't run keep their line).

usage: cts-report.py RESULTS EXPECTED [--update] [--verbose]
"""

import sys


def main():
    results_path, expected_path = sys.argv[1], sys.argv[2]
    update = "--update" in sys.argv
    verbose = "--verbose" in sys.argv
    results = {}
    order = []
    failures = {}
    last = None

    with open(results_path, encoding="utf-8", errors="replace") as lines:
        for line in lines:
            if line.startswith("CTS "):
                parts = line.split()
                passed, total = parts[2].split("/")
                last = parts[1]
                results[last] = (int(passed), int(total), " ".join(parts[3:4]))
                order.append(last)
            elif line.startswith("  FAIL ") and last:
                failures.setdefault(last, []).append(line.rstrip())

    expected = {}
    expected_order = []

    try:
        with open(expected_path, encoding="utf-8") as lines:
            for line in lines:
                parts = line.split()

                if not parts or parts[0].startswith("#"):
                    continue

                passed, total = parts[0].split("/")
                expected[parts[1]] = (int(passed), int(total), " ".join(parts[2:3]))
                expected_order.append(parts[1])
    except FileNotFoundError:
        pass

    better = worse = 0
    clean = 0
    notes = {}

    for page in order:
        passed, total, note = results[page]

        if note:
            notes[note] = notes.get(note, 0) + 1
        elif total > 0 and passed == total:
            clean += 1

        if page not in expected:
            if expected and not update:
                print("? %s : not in the expected file (%d/%d %s)" % (page, passed, total, note))
                worse += 1
            continue

        was = expected[page]

        if passed < was[0] or (note and not was[2]):
            worse += 1
            print("- %s : %d/%d %s (expected %d/%d %s)" % (page, passed, total, note, was[0], was[1], was[2]))

            if verbose:
                for failure in failures.get(page, [])[:8]:
                    print(failure)
        elif passed > was[0] or (was[2] and not note):
            better += 1

            if verbose:
                print("+ %s : %d/%d %s (expected %d/%d %s)" % (page, passed, total, note, was[0], was[1], was[2]))

    if verbose and not expected:
        for page in order:
            for failure in failures.get(page, [])[:8]:
                print(page, failure)

    print("CTS pages=%d clean=%d checks=%d/%d better=%d worse=%d %s" % (
        len(order), clean, sum(r[0] for r in results.values()), sum(r[1] for r in results.values()), better, worse,
        " ".join("%s=%d" % item for item in sorted(notes.items()))))

    if update:
        merged = dict(expected)
        merged.update(results)
        pages = expected_order + [page for page in order if page not in expected]

        with open(expected_path, "w", encoding="utf-8", newline="\n") as out:
            out.write("# The WebGL conformance tests of Khronos : what each page passes (run.sh --update writes it)\n")

            for page in pages:
                passed, total, note = merged[page]
                out.write(("%d/%d %s %s" % (passed, total, page, note)).rstrip() + "\n")

    sys.exit(1 if worse else 0)


main()
