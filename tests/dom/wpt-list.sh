#!/bin/sh
# Prints the files of the checkout that wpt.expected may list, with "0/0" (or "skip" for the ones that need
# what the runner can't give : testdriver, the IDL harness, workers, other documents, and the ones of wpt.skip).
# Usage : sh wpt-list.sh > wpt.expected
cd "$(dirname "$0")/wpt" || exit 1

{
    echo ../selftest/harness.any.js
    find dom/abort dom/events dom/nodes dom/collections dom/lists dom/traversal \
        \( -name '*.html' -o -name '*.any.js' -o -name '*.window.js' \)
    find url encoding hr-time html/webappapis/timers html/webappapis/microtask-queuing \
        html/webappapis/atob html/webappapis/structured-clone \( -name '*.any.js' -o -name '*.window.js' \)
    # Without the ones of the storage event (another document's), of a quota (there is none), and of other windows
    find webstorage -name '*.window.js' | grep -v -E '/event_|quota|origin|window_'
    # The directories of CSS are mostly pages to compare with a picture : only the ones with tests
    find css/cssom css/css-cascade css/css-variables css/css-nesting css/css-conditional css/mediaqueries \
        css/selectors -name '*.html' -not -path '*/container-queries/*' | xargs grep -l 'testharness\.js'
} | grep -v -E '/(resources|support|crashtests|scrolling)/|-ref\.html$|\.tentative\.|-manual\.|/moveBefore/' | sort | while read -r file; do
    if grep -q -E 'testdriver|idlharness\.js|new Worker\(|importScripts|<iframe|createHTMLDocument\(\)\.open|window\.open\(|global=[a-z,]*worker[a-z,]*$' "$file" \
        && ! grep -q -E 'global=.*window' "$file"; then
        echo "skip $file"
    elif grep -q -x -F "$file" ../wpt.skip; then
        echo "skip $file"
    else
        echo "0/0 $file"
    fi
done
