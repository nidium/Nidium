#!/bin/sh
# Runs the DOM tests : the files of web-platform-tests listed in wpt.expected, the target applications, then
# what is displayed.
#
#   tests/dom/run.sh [wpt|targets|display|interact|styles|changes|reload|dev|bench] [options of wpt-run.js : --filter <text> --verbose --update]
#
# NIDIUM=<path of the executable> selects another build (default: bin/). Fails when a file of
# web-platform-tests passes less tests than wpt.expected says, or when a target passes less stages than below.
cd "$(dirname "$0")/../.." || exit 1
# The tests play files that have sound : nothing of it goes out
export NIDIUM_MUTE=1
# The mouse of whoever is at the desk is over the window otherwise, and the suites drive their own
# (NIDIUM_HIDDEN_WINDOW=0 to watch them: the window is read back either way)
export NIDIUM_HIDDEN_WINDOW=${NIDIUM_HIDDEN_WINDOW:-1}
# bin/ has the bundle on macOS, the executable itself elsewhere
nidium=${NIDIUM:-bin/nidium.app/Contents/MacOS/nidium}
[ -n "$NIDIUM" ] || [ -x "$nidium" ] || nidium=bin/nidium
# A missing executable ends an application the way a crash does : say which it is
[ -x "$nidium" ] || { echo "No executable at $nidium (build it, or set NIDIUM)"; exit 1; }
what=all
status=0

case "$1" in
    wpt|targets|display|interact|styles|changes|reload|dev|bench) what=$1; shift ;;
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
# A target with a vite.config.ts is built by Vite first (@nidium/vite-plugin, in tools/), after its types are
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

# Random changes of a page : the frames that keep what didn't change show what the ones that go through all of it do
if [ "$what" = all ] || [ "$what" = changes ]; then
    out=$(mktemp -d)
    for seed in 1 2; do
        rm -rf "$out/a" "$out/b"; mkdir "$out/a" "$out/b"
        run 150 changes/index.nml --seed=$seed --save="$out/a" > "$out/kept" &
        NIDIUM_NO_SECTIONS=1 run 150 changes/index.nml --seed=$seed --save="$out/b" > "$out/all" &
        NIDIUM_VERIFY_REDRAW=1 run 150 changes/index.nml --seed=$seed > "$out/verified" &
        wait
        told=$(grep -a -c 'nothing told' "$out/verified")
        wrong=$(python3 "$PWD/tests/dom/changes/compare.py" "$out/a" "$out/b"); same=$?
        if grep -a -q '^CHANGES done' "$out/kept" && grep -a -q '^CHANGES done' "$out/all" && grep -a -q '^CHANGES done' "$out/verified" \
            && [ "$told" = 0 ] && [ "$same" = 0 ]; then
            echo "CHANGES 1/1 seed $seed"
        else
            echo "CHANGES 0/1 seed $seed: $wrong, $told changes nothing told"; status=1
        fi
    done
    rm -rf "$out"
fi

# The application is loaded again (Cmd+R) : 5 times once it's displayed, 30 times while it loads, then it has to
# draw what it drew the first time. SIGHUP does what the key does.
if [ "$what" = all ] || [ "$what" = reload ]; then
    log=$(mktemp)
    "$nidium" "$PWD/tests/dom/reload/index.nml" -ApplePersistenceIgnoreState YES > "$log" 2>&1 &
    pid=$!
    # pictures <count> : waits for that many
    pictures() {
        n=0
        while [ "$(grep -a -c '^PICTURE' "$log")" -lt "$1" ] && [ "$n" -lt 100 ] && kill -0 "$pid" 2>/dev/null; do
            sleep 0.1; n=$((n + 1))
        done
    }
    pictures 1
    for i in 2 3 4 5 6; do
        kill -HUP "$pid" 2>/dev/null; pictures $i
    done
    for i in 1 2 3 4 5 6 7 8 9 10; do
        for pause in 0.02 0.09 0.25; do kill -HUP "$pid" 2>/dev/null; sleep $pause; done
    done
    before=$(grep -a -c '^PICTURE' "$log")
    pictures $((before + 1))
    count=$(grep -a -c '^PICTURE' "$log")
    kinds=$(grep -a '^PICTURE' "$log" | sort -u | wc -l | tr -d ' ')
    # Each one adds one to what the one before kept
    stored=$(grep -a '^STORED' "$log" | awk 'NR > 1 && $2 != last + 1 { bad = 1 } { last = $2 } END { print bad ? "wrong" : NR }')
    if ! kill "$pid" 2>/dev/null; then
        echo "RELOAD 0/1 the application ended"; status=1
    elif [ "$count" -lt 7 ] || [ "$kinds" != 1 ]; then
        echo "RELOAD 0/1 $count pictures, $kinds different"; grep -a '^PICTURE' "$log" | sort | uniq -c; status=1
    elif [ "$stored" = wrong ] || [ "$stored" -lt 7 ] || grep -a -q 'nothing will be kept' "$log"; then
        echo "RELOAD 0/1 localStorage didn't keep what it had"; grep -a '^STORED\|will be kept' "$log" | uniq -c; status=1
    else
        echo "RELOAD 1/1"
    fi
    wait "$pid" 2>/dev/null
    rm -f "$log"
fi

# The dev server of Vite : an application is changed while it runs
if [ "$what" = all ] || [ "$what" = dev ]; then
    NIDIUM="$nidium" node "$PWD/tests/dom/dev/run.mjs" || status=1
fi

if [ "$what" = bench ]; then
    run 300 apps/rows/index.nml | grep -a 'BENCH'
fi

exit $status
