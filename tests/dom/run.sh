#!/bin/sh
# Runs the DOM tests : the files of web-platform-tests listed in wpt.expected, the target applications, then
# what is displayed.
#
#   tests/dom/run.sh [wpt|targets|display|interact|styles|bench] [options of wpt-run.js : --filter <text> --verbose --update]
#
# NIDIUM=<path of the executable> selects another build (default: bin/). Fails when a file of
# web-platform-tests passes less tests than wpt.expected says, or when a target passes less stages than below.
cd "$(dirname "$0")/../.." || exit 1
# The tests play files that have sound : nothing of it goes out
export NIDIUM_MUTE=1
nidium=${NIDIUM:-bin/nidium.app/Contents/MacOS/nidium}
what=all
status=0

case "$1" in
    wpt|targets|display|interact|styles|bench) what=$1; shift ;;
esac

# run <seconds> <nml> [args] : output of the application, without what macOS logs
run() {
    secs=$1; nml=$2; shift 2
    log=$(mktemp)
    "$nidium" "$PWD/tests/dom/$nml" -ApplePersistenceIgnoreState YES "$@" > "$log" 2>&1 &
    pid=$!
    # Stops an application that doesn't end by itself
    ( n=0; while kill -0 "$pid" 2>/dev/null; do
          sleep 1; n=$((n + 1))
          [ "$n" -ge "$secs" ] && kill "$pid" 2>/dev/null && echo "(killed after ${secs}s)" >> "$log"
      done ) > /dev/null 2>&1 &
    wait "$pid" 2>/dev/null
    code=$?
    wait 2>/dev/null
    sed 's/\x1b\[[0-9;]*[a-zA-Z]//g' "$log" | grep -a -v -E '^[[:space:]]*$|\[Cocoa\]|ApplePersistence|Canvas Ratio'
    rm -f "$log"
    return $code
}

if [ "$what" = all ] || [ "$what" = wpt ]; then
    run 900 wpt.nml "$@" || status=1
fi

# The stages each target is expected to pass (all of them) : raise them when the DOM gets better.
# One that says SKIPPED needs what this build doesn't have (three-scene : WebGPU, or the WebGL 2 its renderer falls back to).
# A target with a vite.config.ts is built by Vite first (vite-plugin-nidium, in tools/), after its types are
# checked : it runs from its dist/ directory.
if [ "$what" = all ] || [ "$what" = targets ]; then
    for target in react-todo:8 vue-todo:8 vue-sfc:8 three-scene:9; do
        name=${target%:*}
        expected=${target#*:}
        nml="apps/$name/index.nml"
        if [ -f "tests/dom/apps/$name/vite.config.ts" ]; then
            nml="apps/$name/dist/index.nml"
            check=tsc
            [ -n "$(ls tests/dom/apps/$name/src/*.vue 2>/dev/null)" ] && check=vue-tsc
            if ! (cd "tests/dom/apps/$name" && npx --no-install $check --noEmit -p . && npx --no-install vite build --logLevel error); then
                echo "TARGET $name 0/$expected FAILED build"
                status=1
                continue
            fi
        fi
        line=$(run 60 "$nml" | grep -a '^TARGET' | head -1)
        echo "${line:-TARGET $name did not report}"
        case "$line" in *SKIPPED*) continue ;; esac
        passed=$(echo "$line" | sed -n 's|^TARGET [^ ]* \([0-9]*\)/.*|\1|p')
        [ "${passed:--1}" -ge "$expected" ] || { echo "  expected $expected stages"; status=1; }
    done
fi

# What is displayed : every check has to pass (about a minute with the debug V8 that collects all the time)
if [ "$what" = all ] || [ "$what" = display ]; then
    out=$(run 150 display/index.nml | grep -a -E '^DISPLAY|FAIL')
    echo "${out:-DISPLAY did not report}"
    echo "$out" | grep -a '^DISPLAY' | awk '{ split($2, n, "/"); exit !(n[1] > 0 && n[1] == n[2]) }' || status=1
fi

# What somebody who uses the document does : every check has to pass, with any display
if [ "$what" = all ] || [ "$what" = interact ]; then
    out=$(run 60 interact/index.nml | grep -a -E '^INTERACT|FAIL')
    echo "${out:-INTERACT did not report}"
    echo "$out" | grep -a '^INTERACT' | awk '{ split($2, n, "/"); exit !(n[1] > 0 && n[1] == n[2]) }' || status=1
fi

# The styles follow the document : random documents, selectors and changes
if [ "$what" = all ] || [ "$what" = styles ]; then
    out=$(run 120 styles/index.nml | grep -a -E '^STYLES|FAIL')
    echo "${out:-STYLES did not report}"
    echo "$out" | grep -a '^STYLES' | awk '{ split($2, n, "/"); exit !(n[1] > 0 && n[1] == n[2]) }' || status=1
fi

if [ "$what" = bench ]; then
    run 300 apps/rows/index.nml | grep -a 'BENCH'
fi

exit $status
