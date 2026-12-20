#!/bin/zsh

# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# The command line tool of macOS (resources/osx/cli/nidium.zsh), end to end, with ad hoc
# signatures (no Developer ID needed):
#
#   tests/cli/macos.sh [path/to/nidium.app]
#
# The nidium given has to be a build with -DNIDIUM_EMBED=ON (default: bin-embed/nidium.app, see
# notes/release.md). Prints CLI <passed>/<total>; exits 1 when one fails.

emulate -L zsh
setopt pipe_fail

ROOT="${0:A:h:h:h}"
BUNDLE="${1:-$ROOT/bin-embed/nidium.app}"
NIDIUM="$BUNDLE/Contents/MacOS/nidium"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/nidium-cli.XXXXXX")"
IDENTIFIER="org.nidium.test.cli-$$"
DATA="$HOME/Library/Application Support/$IDENTIFIER"
CACHE="$HOME/Library/Caches/$IDENTIFIER"
PASSED=0 TOTAL=0

export NO_COLOR=1 NIDIUM_MUTE=1 NIDIUM_HIDDEN_WINDOW=1

check() {
    local name="$1"
    shift
    TOTAL=$((TOTAL + 1))
    if "$@" >/dev/null 2>&1; then
        PASSED=$((PASSED + 1))
    else
        print -r -- "FAIL $name"
    fi
}

cleanup() {
    rm -rf "$WORK" "$DATA" "$CACHE"
}
trap cleanup EXIT

[[ -x "$NIDIUM" ]] || { print "No nidium at $NIDIUM"; exit 1; }

cd "$WORK"

# {{{ init
check "init makes an application" "$NIDIUM" init app --name "CLI Test" --identifier "$IDENTIFIER"
check "init: index.nml" test -f app/index.nml
check "init: main.js" test -f app/main.js
check "init refuses to write over" zsh -c "! '$NIDIUM' init app"
check "the NML of init is XML" xmllint --noout app/index.nml

# What the application does in the test : a value kept from a run to the next, then it ends
cat >> app/main.js <<'EOF'

import DB from "DB";
const db = new DB("private://test");
const runs = (db.get("runs") || 0) + 1;
db.set("runs", runs);
console.log("RESULT runs=" + runs + " dom=" + (typeof document.getElementById)
            + " css=" + getComputedStyle(document.querySelector("main")).display);
setTimeout(() => process.exit(0), 50);
EOF
sips -s format png -z 1024 1024 "$BUNDLE/Contents/Resources/nidium.icns" --out app/icon.png >/dev/null 2>&1
# }}}

# {{{ build
APP="$WORK/build/CLI Test.app"

check "build" "$NIDIUM" build app --version 2.3.4 --copyright "Test"
check "build: the .app" test -d "$APP"
plist() { /usr/libexec/PlistBuddy -c "Print :$1" "$APP/Contents/Info.plist" 2>/dev/null; }
check "Info.plist: identifier" test "$(plist CFBundleIdentifier)" = "$IDENTIFIER"
check "Info.plist: name" test "$(plist CFBundleName)" = "CLI Test"
check "Info.plist: version" test "$(plist CFBundleShortVersionString)" = "2.3.4"
check "Info.plist: the NML" test "$(plist NidiumApplication)" = "app/index.nml"
check "Info.plist: nidium's document types are gone" zsh -c "! /usr/libexec/PlistBuddy -c 'Print :CFBundleDocumentTypes' '$APP/Contents/Info.plist'"
check "Info.plist: no microphone without --microphone" zsh -c "! /usr/libexec/PlistBuddy -c 'Print :NSMicrophoneUsageDescription' '$APP/Contents/Info.plist'"
check "its executable is named after it" test -x "$APP/Contents/MacOS/CLI Test"
check "its icon" test -s "$APP/Contents/Resources/AppIcon.icns"
check "the files of the application" test -f "$APP/Contents/Resources/app/main.js"
check "icon.png isn't copied" test ! -e "$APP/Contents/Resources/app/icon.png"
check "the CLI isn't in it" test ! -e "$APP/Contents/Resources/cli"
check "signed, whole" codesign --verify --deep --strict "$APP"
check "hardened runtime" zsh -c "codesign -dv '$APP' 2>&1 | grep -q 'flags=.*runtime'"
check "the JIT entitlement" zsh -c "codesign -d --entitlements - --xml '$APP' 2>/dev/null | grep -q allow-jit"
check "build refuses an application that is there" zsh -c "! '$NIDIUM' build app"
# }}}

# {{{ The application runs on its own
OUT1="$("$APP/Contents/MacOS/CLI Test" -ApplePersistenceIgnoreState YES 2>&1)"
OUT2="$("$APP/Contents/MacOS/CLI Test" help -ApplePersistenceIgnoreState YES 2>&1)"
check "it runs its own NML, with the DOM" zsh -c "print -r -- '$OUT1' | grep -q 'RESULT runs=1 dom=function css=flex'"
check "its data is kept (Application Support), a command is its argument" \
    zsh -c "print -r -- '$OUT2' | grep -q 'RESULT runs=2'"
check "its data directory" test -d "$DATA"
check "its cache directory" test -d "$CACHE"
check "running it leaves its signature whole" codesign --verify --deep --strict "$APP"
# }}}

# {{{ dmg, sign, verify, notarize
check "dmg" "$NIDIUM" dmg "$APP"
check "dmg: the image" test -s "$WORK/build/CLI Test-2.3.4.dmg"
check "verify: an ad hoc signature isn't ready to distribute" zsh -c "! '$NIDIUM' verify '$APP'"
check "sign again (ad hoc)" "$NIDIUM" sign "$APP" --identity -
check "sign keeps the entitlements" zsh -c "codesign -d --entitlements - --xml '$APP' 2>/dev/null | grep -q allow-jit"
check "notarize refuses what no Developer ID signed" \
    zsh -c "'$NIDIUM' notarize '$APP' --keychain-profile none 2>&1 | grep -q 'Developer ID'"
# }}}

# {{{ Errors that say what to do
cat > nameless.nml <<'EOF'
<application><meta><title>X</title></meta></application>
EOF
check "build: no identifier" zsh -c "'$NIDIUM' build nameless.nml 2>&1 | grep -q 'no identifier'"
check "build: an identifier that isn't one" \
    zsh -c "'$NIDIUM' build nameless.nml --identifier 'not one' 2>&1 | grep -q \"isn't an identifier\""
print '<application><meta>' > broken.nml
check "build: an NML that isn't XML" zsh -c "'$NIDIUM' build broken.nml 2>&1 | grep -q \"isn't valid XML\""
check "an unknown command" zsh -c "'$NIDIUM' help nothing 2>&1 | grep -q 'no command named'"
check "help of each command" zsh -c "for c in init run build sign dmg notarize verify publish notary-setup doctor install-cli; do '$NIDIUM' help \$c | grep -q . || exit 1; done"
# }}}

print "CLI $PASSED/$TOTAL"
(( PASSED == TOTAL ))
