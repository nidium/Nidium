#!/bin/sh
# Prints the files of the checkout that wpt.expected may list, with "0/0" (or "skip" for the ones that need
# what the runner can't give : testdriver, the IDL harness, workers, other documents, and the ones of wpt.skip).
# Usage : sh wpt-list.sh > wpt.expected
cd "$(dirname "$0")/wpt" || exit 1

{
    echo ../selftest/harness.any.js
    echo ../selftest/html5lib.window.js
    find dom/abort dom/events dom/nodes dom/collections dom/lists dom/traversal domparsing html/syntax/parsing \
        \( -name '*.html' -o -name '*.any.js' -o -name '*.window.js' \)
    find url encoding hr-time html/webappapis/timers html/webappapis/microtask-queuing \
        html/webappapis/atob html/webappapis/structured-clone \( -name '*.any.js' -o -name '*.window.js' \)
    # The directories of CSS are mostly pages to compare with a picture : only the ones with tests
    find css/cssom css/css-cascade css/css-variables css/css-nesting css/css-conditional css/mediaqueries \
        css/selectors -name '*.html' -not -path '*/container-queries/*' | xargs grep -l 'testharness\.js'
} | grep -v -E '/(resources|support|crashtests|scrolling)/|html5lib_|domparsing/(stream-|positional-|html-insertion-methods|all-stream)|trusted-types|sanitizer|-ref\.html$|\.tentative\.|-manual\.|/moveBefore/' | sort | while read -r file; do
    if grep -q -E 'testdriver|idlharness\.js|new Worker\(|importScripts|<iframe|createHTMLDocument\(\)\.open|window\.open\(|global=[a-z,]*worker[a-z,]*$' "$file" \
        && ! grep -q -E 'global=.*window' "$file"; then
        echo "skip $file"
    elif grep -q -x -F "$file" ../wpt.skip; then
        echo "skip $file"
    elif case "$file" in domparsing/*|html/syntax/*) grep -q -E 'document\.write|\.open\(\)|contentDocument|contentWindow|srcdoc' "$file";; *) false;; esac; then
        # The tests of the parser that write in a document being loaded, or in the one of a frame
        echo "skip $file"
    else
        echo "0/0 $file"
    fi
done
