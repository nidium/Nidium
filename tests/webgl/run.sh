#!/bin/sh
# Runs the WebGL conformance tests of Khronos (setup.sh fetches them) and compares with cts.expected.
#
#   tests/webgl/run.sh [--filter <text>] [--update] [--verbose] [--jobs <n>] [--version 1|2] [--expected <file>]
#
# Each page runs in its own nidium, without a window, several at once. NIDIUM=<path of the executable> selects
# another build (default: bin/), CTS_TIMEOUT the seconds a page gets (20). Fails when a page passes less checks
# than cts.expected says : after making WebGL better, --update and commit the file with the change.
from=$PWD
cd "$(dirname "$0")" || exit 1
filter=
jobs=6
version=1
options=
given=

while [ $# -gt 0 ]; do
    case "$1" in
        --filter) filter=$2; shift ;;
        --jobs) jobs=$2; shift ;;
        --version) version=$2; shift ;;
        --expected) given=$2; shift ;;
        --update|--verbose) options="$options $1" ;;
    esac
    shift
done

[ -d khronos/sdk/tests ] || { echo "run tests/webgl/setup.sh first"; exit 1; }

case "$version" in
    2) list=2.0.1; expected=cts2.expected; export CTS_VERSION=2 ;;
    *) list=1.0.4; expected=cts.expected ;;
esac

# Windows, in the sh of Git : Direct3D 11 has less than Metal, and Python isn't python3
python=python3
case "$(uname)" in
    MINGW*|MSYS*)
        python=python
        expected=${expected%.expected}.windows.expected
        NIDIUM=${NIDIUM:-$PWD/../../bin/nidium.exe}
        export NIDIUM ;;
esac

# Another file to compare with (a build that isn't the default one), from where run.sh was started
case "$given" in
    "") ;;
    /*) expected=$given ;;
    *) expected=$from/$given ;;
esac

case "${NIDIUM:-}" in
    ""|/*) ;;
    *) NIDIUM=$PWD/../../$NIDIUM; export NIDIUM ;;
esac

case "$options" in *--verbose*) export CTS_VERBOSE=1 ;; esac

# gen/ is kept from one run to the next, and each run has its list : two runs at once (two builds) must
# not take the pages of each other away
mkdir -p gen
pages=$(mktemp)
# The pages are files of somebody else : read without the directory of the script nor the environment
"$python" -I cts-pages.py khronos/sdk/tests gen "$list" > "$pages" || exit 1

results=$(mktemp)
start=$(date +%s)
grep -F -- "$filter" "$pages" | xargs -P "$jobs" -n 1 ./cts-one.sh > "$results"
# In the order of the list, whatever ended first
"$python" -I cts-report.py "$results" "$expected" $options
status=$?
echo "CTS seconds=$(( $(date +%s) - start ))"
rm -f "$results" "$pages"
exit $status
