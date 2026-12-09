#!/bin/sh
# Runs the bench application for 10 seconds and prints the time between frames it measured
# and the CPU used by the process during the last 5 seconds.
#
#   tests/bench/run.sh [--n=1000] [--mode=static|move|paint|idle] [--size=40]
#
# NIDIUM=<path of the executable> selects another build (default: bin/).
cd "$(dirname "$0")/../.." || exit 1
nidium=${NIDIUM:-bin/nidium.app/Contents/MacOS/nidium}
log=$(mktemp)

"$nidium" "$PWD/tests/bench/index.nml" -ApplePersistenceIgnoreState YES --secs=10 "$@" > "$log" 2>&1 &
pid=$!

cpu() {
    # utime + stime, in seconds
    ps -o utime=,stime= -p "$pid" | awk '{ n = 0; for (i = 1; i <= NF; i++) { split($i, t, ":"); s = 0; for (j = 1; j in t; j++) s = s * 60 + t[j]; n += s } print n }'
}

sleep 4
start=$(cpu)
sleep 5
end=$(cpu)
wait "$pid"

grep -a "BENCH" "$log" | tail -5
awk -v a="$start" -v b="$end" 'BEGIN { printf "CPU: %.0f%% of a core\n", (b - a) / 5 * 100 }'
rm -f "$log"
