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
    cd /
    [[ -d "$WORK/build/Documents.app" ]] && "$LSREGISTER" -u "$WORK/build/Documents.app"
    rm -rf "$DATA.documents" "$CACHE.documents"
    rm -rf "$WORK" "$DATA" "$CACHE"
    rm -rf "$DATA.files" "$DATA.shown" "$CACHE.files" "$CACHE.shown"
}
trap cleanup EXIT
LSREGISTER=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister

[[ -x "$NIDIUM" ]] || { print "No nidium at $NIDIUM"; exit 1; }

cd "$WORK"

# {{{ init
check "init makes an application" "$NIDIUM" init app --name "CLI Test" --identifier "$IDENTIFIER"
check "init: index.nml" test -f app/index.nml
check "init: main.js" test -f app/main.js
check "init refuses to write over" zsh -c "! '$NIDIUM' init app"
mkdir mine && print "my work" > mine/main.js
check "init leaves a main.js that is there" zsh -c "! '$NIDIUM' init mine && grep -q 'my work' mine/main.js && test ! -e mine/index.nml"
check "init: an identifier from a name with accents" zsh -c "'$NIDIUM' init 'Été' && grep -q '<identifier>com.example.ete<' 'Été/index.nml'"
check "init: an identifier from a name without ASCII" zsh -c "'$NIDIUM' init '日本' && grep -q '<identifier>com.example.app<' '日本/index.nml'"
check "the NML of init is XML" xmllint --noout app/index.nml
check "build refuses the identifier of nidium" zsh -c "'$NIDIUM' build app --identifier org.nidium.nidium 2>&1 | grep -q \"nidium's identifier\""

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

# {{{ What goes in an application, and what a build that fails leaves
"$NIDIUM" init files --name Files --identifier "$IDENTIFIER.files" >/dev/null
print "SECRET=1" > files/.env
mkdir -p files/.tool files/node_modules/x files/data
touch files/.tool/x files/node_modules/x/x files/data/kept files/.kept
FILES="Files.app/Contents/Resources/app"
check "build without a directory: the current one" zsh -c "cd files && '$NIDIUM' build --include .kept"
check "hidden files and node_modules are left out" \
    zsh -c "test ! -e files/build/$FILES/.env -a ! -e files/build/$FILES/.tool -a ! -e files/build/$FILES/node_modules"
check "the other files, and --include" test -e "files/build/$FILES/data/kept" -a -e "files/build/$FILES/.kept"
touch files/build/Files-1.0.0.dmg
check "build next to the files" "$NIDIUM" build files --output files
check "what was built there before isn't in it" \
    zsh -c "test -z \"\$(find files/$FILES -mindepth 1 -name '*.app' -o -mindepth 1 -name '*.dmg')\""
check "--force: an identity that isn't there leaves the application" \
    zsh -c "! '$NIDIUM' build files --output files --force --sign Nobody && codesign --verify --deep --strict files/Files.app"
print "not a picture" > bad.png
check "--force: an icon that isn't one leaves the application" \
    zsh -c "! '$NIDIUM' build files --output files --force --icon bad.png && codesign --verify --deep --strict files/Files.app"
sips -z 512 1024 app/icon.png --out wide.png >/dev/null 2>&1
sed 's#</meta>#<icon>../wide.png</icon></meta>#' files/index.nml > files/named.nml
check "the <icon> of the NML" zsh -c "'$NIDIUM' build files --nml named.nml --output other 2>&1 | grep -q \"isn't a square\""
rm files/named.nml
check "an icon that isn't a square" zsh -c "'$NIDIUM' build files --output other --icon wide.png 2>&1 | grep -q \"isn't a square\""
check "a build number that isn't one" zsh -c "! '$NIDIUM' build files --output other --build-number abc"
check "a build that fails leaves nothing" zsh -c "test -z \"\$(ls -A other 2>/dev/null)\" -a -z \"\$(find files -maxdepth 1 -name '.nidium-build*')\""

# The script of a bundle with a quarantine, run directly (macOS doesn't start its executable)
ditto "$BUNDLE" Downloaded.app
find Downloaded.app -print0 | xargs -0 xattr -w com.apple.quarantine "0083;00000000;Safari;"
check "the quarantine of a download isn't copied" \
    zsh -c "zsh -f Downloaded.app/Contents/Resources/cli/nidium.zsh build files --output clean && ! xattr -r clean/Files.app | grep -q quarantine"
# }}}

# {{{ The command: links, directories, names that are nothing, the shell of the user
# Ends a command that waits (a window nobody closes) : it fails
limited() { perl -e 'alarm 15; exec @ARGV' -- "$@"; }
"$NIDIUM" init shown --identifier "$IDENTIFIER.shown" >/dev/null
print 'console.log("ARGS " + JSON.stringify(process.argv.slice(2))); setTimeout(() => process.exit(0), 50);' > shown/main.js
print "text" > text.txt
mkdir bin
check "install-cli" "$NIDIUM" install-cli --dir bin
check "install-cli again" "$NIDIUM" install-cli --dir bin
says() { local text="$1" out; shift; out="$(limited "$@" 2>&1)"; [[ "$out" == *"$text"* ]]; }
check "through its link: an NML" says 'ARGS []' bin/nidium shown/index.nml
check "through its link: a directory" says 'ARGS []' bin/nidium shown
check "run: the arguments are the application's" says 'ARGS ["text.txt","--x=1"]' "$NIDIUM" run shown text.txt --x=1
check "a command that isn't one" says 'no command named "biuld"' "$NIDIUM" biuld
check "an NML that isn't there" says "isn't there" "$NIDIUM" nothing.nml
rm bin/nidium && print "another program" > bin/nidium
check "install-cli leaves another program" zsh -c "! '$NIDIUM' install-cli --dir bin && grep -q another bin/nidium"
check "install-cli --force" zsh -c "'$NIDIUM' install-cli --dir bin --force && test -L bin/nidium"
mkdir home && print 'print FROM ZSHENV; sed() { print broken; }' > home/.zshenv
check "the .zshenv of the user isn't read" zsh -c "! ZDOTDIR='$WORK/home' '$NIDIUM' version | grep -q ZSHENV"
check "--help after the arguments" says "nidium build [directory" "$NIDIUM" build app --help
check "doctor: this build can be copied" says "it can be copied into an application" "$NIDIUM" doctor
check "publish refuses the identifier of an example" \
    says "is an example" "$NIDIUM" publish "Été" --identity - --no-notarize
check "publish" "$NIDIUM" publish shown --identity - --no-notarize --output published
check "publish again" "$NIDIUM" publish shown --identity - --no-notarize --output published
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

# {{{ The documents an application opens
"$NIDIUM" init documents --name Documents --identifier "$IDENTIFIER.documents" >/dev/null
cp app/icon.png documents/document.png
EXTENSION="nidiumtest$$"
sed -i '' "s#</meta>#<document extension=\"$EXTENSION\" name=\"Test \&amp; Document\" icon=\"document.png\"/><document extension=\"png\" type=\"public.png\"/></meta>#" documents/index.nml
# Listens late : what started it waits. Ends at the third file
cat > documents/main.js <<'EOF'
import { appendFileSync } from "node:fs";
const log = (line) => appendFileSync(process.env.TEST_LOG, line + "\n");
let count = 0;
log("started");
setTimeout(() => {
    window.addEventListener("openfiles", (e) => {
        log(e.type + " " + JSON.stringify(e.files));
        if ((count += e.files.length) >= 3) setTimeout(() => process.exit(0), 50);
    });
    log("listens");
}, 300);
setTimeout(() => process.exit(1), 12000);
EOF
check "build: with documents" "$NIDIUM" build documents
APP="$WORK/build/Documents.app"
check "documents: the name" test "$(plist CFBundleDocumentTypes:0:CFBundleTypeName)" = "Test & Document"
check "documents: a type of its own" test "$(plist CFBundleDocumentTypes:0:LSItemContentTypes:0)" = "$IDENTIFIER.documents.$EXTENSION"
check "documents: it's exported" test "$(plist UTExportedTypeDeclarations:0:UTTypeIdentifier)" = "$IDENTIFIER.documents.$EXTENSION"
check "documents: its extension" test "$(plist UTExportedTypeDeclarations:0:UTTypeTagSpecification:public.filename-extension:0)" = "$EXTENSION"
check "documents: its icon" test -s "$APP/Contents/Resources/$(plist CFBundleDocumentTypes:0:CFBundleTypeIconFile).icns"
check "documents: a type of the system" test "$(plist CFBundleDocumentTypes:1:LSItemContentTypes:0)" = "public.png"
check "documents: which isn't exported" test -z "$(plist UTExportedTypeDeclarations:1)"
check "documents: signed, whole" codesign --verify --deep --strict "$APP"
touch "Été.$EXTENSION" "b c.$EXTENSION" "d.$EXTENSION"
LOG="$WORK/documents.log"
real="${WORK:A}"
print -l started listens "openfiles [\"$real/Été.$EXTENSION\"]" "openfiles [\"$real/b c.$EXTENSION\",\"$real/d.$EXTENSION\"]" > expected.log
wait_for() { local i; for (( i = 0; i < 100; i++ )); do [[ "$(grep -c "$1" "$LOG" 2>/dev/null)" -ge "$2" ]] && return; sleep 0.1; done; return 1; }
documents_open() { open -g -a "$APP" --env TEST_LOG="$LOG" --env NIDIUM_MUTE=1 --env NIDIUM_HIDDEN_WINDOW=1 "$@"; }
documents_open "$PWD/Été.$EXTENSION"
check "documents: the one that starts it waits for the listener" wait_for openfiles 1
sleep 1
documents_open "$PWD/b c.$EXTENSION" "$PWD/d.$EXTENSION"
check "documents: several, while it's running (at rest)" wait_for openfiles 2
check "documents: what it got" zsh -c "test \"\$(iconv -f UTF-8-MAC -t UTF-8 '$LOG')\" = \"\$(cat '$WORK/expected.log')\""
sed 's# type="public.png"##' documents/index.nml > documents/bad.nml
check "build: a type that macOS has" zsh -c "'$NIDIUM' build documents --nml bad.nml --output other 2>&1 | grep -q 'type=\"public.png\"'"
sed "s#extension=\"$EXTENSION\"##" documents/index.nml > documents/bad.nml
check "build: a document without extension" zsh -c "'$NIDIUM' build documents --nml bad.nml --output other 2>&1 | grep -q 'has no extension'"
# }}}

APP="$WORK/build/CLI Test.app"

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
