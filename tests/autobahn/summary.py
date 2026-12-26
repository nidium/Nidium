"""summary.py <directory of the reports> <server|client>... : what each case gave. Fails if one does."""
import glob
import json
import sys

CASES = 301
status = 0

for side in sys.argv[2:]:
    cases = {}
    for path in glob.glob(f"{sys.argv[1]}/{side}*/index.json"):
        for agent in json.load(open(path)).values():
            cases.update(agent)

    failed = sorted((c for c, r in cases.items() if r["behavior"] not in ("OK", "INFORMATIONAL", "NON-STRICT")),
                    key=lambda c: [int(n) for n in c.split(".")])
    late = [c for c, r in cases.items() if r["behavior"] == "NON-STRICT"]
    print(f"AUTOBAHN {side} {len(cases) - len(failed)}/{CASES}" + (f" (not strict : {' '.join(late)})" if late else ""))
    for case in failed:
        print(f"  {case} {cases[case]['behavior']}")
    if failed or len(cases) != CASES:
        status = 1

sys.exit(status)
