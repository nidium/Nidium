#!/bin/sh
# Runs one page of the conformance tests in its own nidium, without a window : cts-one.sh <page>
# Prints its "CTS <page> <passed>/<total> [note]" line (CRASH when it ends without one), and with CTS_VERBOSE=1
# what failed. Used by run.sh.
cd "$(dirname "$0")" || exit 1
page=$1
secs=${CTS_TIMEOUT:-20}
log=$(mktemp)
NIDIUM_MUTE=1 NIDIUM_HIDDEN_WINDOW=1 CTS_PAGE="$page" "${NIDIUM:-../../bin/nidium.app/Contents/MacOS/nidium}" "$PWD/cts.nml" \
    -ApplePersistenceIgnoreState YES > "$log" 2>&1 &
pid=$!
# A page that blocks the loop doesn't reach its own timeout
( n=0; while kill -0 "$pid" 2>/dev/null; do
      sleep 1; n=$((n + 1))
      [ "$n" -ge $((secs + 10)) ] && kill -9 "$pid" 2>/dev/null
  done ) > /dev/null 2>&1 &
wait "$pid" 2>/dev/null
code=$?
out=$(sed 's/\x1b\[[0-9;]*[a-zA-Z]//g' "$log" | grep -a -E '^CTS |^  FAIL ')
rm -f "$log"

case "$out" in
    CTS*) echo "$out" ;;
    *) if [ "$code" -ge 128 ] && [ "$code" -ne 137 ]; then echo "CTS $page 0/0 CRASH"; else echo "CTS $page 0/0 HANG"; fi ;;
esac
