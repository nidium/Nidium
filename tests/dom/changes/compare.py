#!/usr/bin/env python3
"""compare.py <pictures> <pictures> : how many of the steps two runs of changes.js saved (--save=) show something else.

What is drawn from a texture for a while (a shadow, what moves) has a few levels of difference with the same drawn directly, and when it is
depends on the time. Something that wasn't drawn again has more, and stays : two steps in a row.
"""
import gzip
import os
import sys

FAR = 48  # of 255
LEAST = 4  # values that far

wrong, last, steps = [], False, len(os.listdir(sys.argv[1]))

for step in range(steps):
    a, b = (gzip.open(os.path.join(where, f"{step}.gz")).read() for where in sys.argv[1:3])
    far = 0 if a == b else sum(1 for x, y in zip(a, b) if x != y and abs(x - y) > FAR)
    bad = len(a) != len(b) or far >= LEAST

    if bad and last:
        wrong.append(str(step))

    last = bad

print(len(wrong), "wrong pictures", ("(" + " ".join(wrong[:10]) + ")") if wrong else "")
sys.exit(1 if wrong or steps == 0 else 0)
