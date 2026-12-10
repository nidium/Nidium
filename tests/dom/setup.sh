#!/bin/sh
# Fetches what the DOM tests run and that isn't in this repository :
# - wpt/ : the directories of web-platform-tests listed below, at a pinned commit
# - apps/node_modules/ : React and Vue, the versions of apps/package-lock.json (no install script is run)
set -e
cd "$(dirname "$0")"

WPT_COMMIT=21cebb8730a8134b7d1815b77ff8bdeab48de8ba

if [ ! -d wpt/.git ]; then
    git clone --quiet --filter=blob:none --no-checkout https://github.com/web-platform-tests/wpt.git wpt
fi

(
    cd wpt
    git sparse-checkout set --no-cone '/resources/testharness.js' '/dom/' '/url/' '/encoding/*.any.js' '/hr-time/' \
        '/html/webappapis/timers/' '/html/webappapis/microtask-queuing/' '/html/webappapis/structured-clone/' \
        '/html/webappapis/atob/' '/domparsing/' '/html/syntax/parsing/' '/common/' '/LICENSE.md' \
        '/encoding/resources/' '/fetch/data-urls/resources/base64.json' \
        '/css/cssom/' '/css/css-cascade/' '/css/css-variables/' '/css/css-nesting/' '/css/css-conditional/' \
        '/css/mediaqueries/' '/css/selectors/' '/css/support/'
    git fetch --quiet --depth 1 origin "$WPT_COMMIT"
    git checkout --quiet "$WPT_COMMIT"
)

(cd apps && npm ci --ignore-scripts --no-audit --no-fund)
