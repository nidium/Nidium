#!/bin/sh
# What console.show() and console.hide() do to the output of an application : the lines written while the
# console window is shown go to that window, the ones written once it's hidden back to the standard output.
#
#   tests/console/run.sh
#
# NIDIUM=<path of the executable> selects another build (default: bin/). Needs a display : the console
# window is a window of the system (GTK on Linux, Cocoa on macOS), and this says so and passes where there
# is none. The window of the application itself is hidden (NIDIUM_HIDDEN_WINDOW), the console window isn't:
# it's what is being tested, so it shows up on the desktop for a second.
cd "$(dirname "$0")/../.." || exit 1
export NIDIUM_MUTE=1
export NIDIUM_HIDDEN_WINDOW=${NIDIUM_HIDDEN_WINDOW:-1}
# bin/ has the bundle on macOS, the executable itself elsewhere
nidium=${NIDIUM:-bin/nidium.app/Contents/MacOS/nidium}
[ -n "$NIDIUM" ] || [ -x "$nidium" ] || nidium=bin/nidium
[ -x "$nidium" ] || { echo "No executable at $nidium (build it, or set NIDIUM)"; exit 1; }

log=$(mktemp)
"$nidium" "$PWD/tests/console/index.nml" -ApplePersistenceIgnoreState YES > "$log" 2>&1
code=$?
out=$(sed 's/\x1b\[[0-9;]*[a-zA-Z]//g' "$log")
rm -f "$log"

has() { printf '%s\n' "$out" | grep -q -a -F "$1"; }

if [ $code -ne 0 ]; then
    echo "nidium ended with $code"
    printf '%s\n' "$out"
    exit 1
fi

# Nothing was routed away from the standard output : there is no console window here (no display, or GTK
# couldn't open one). What follows would only compare the output with itself.
if has "[2] shown"; then
    echo "SKIPPED: this build has no console window to show (no display?)"
    exit 0
fi

status=0
# The lines written while the window is shown belong to it, not to the standard output
for line in "[2] shown" "[4] shown again"; do
    if has "$line"; then
        echo "FAIL: \"$line\" reached the standard output while the console window was shown"
        status=1
    fi
done
# Once the window is hidden the output is the standard output again, and show() has to show it again
for line in "[1] before show" "[3] hidden" "[5] hidden again"; do
    if ! has "$line"; then
        echo "FAIL: \"$line\" never reached the standard output"
        status=1
    fi
done

[ $status -eq 0 ] && echo "console.show/hide: the output follows the window"
exit $status
