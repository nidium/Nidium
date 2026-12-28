#!/bin/zsh -f

# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# The command line tool of nidium on macOS : `nidium <command>`. The executable of
# Nidium.app runs this script when it's given one of its commands (src/Frontend/app/osx/main.mm),
# with NIDIUM_EXECUTABLE set to itself. It only uses what macOS has (codesign, notarytool,
# hdiutil, iconutil, sips, plutil, xmllint, ditto) : nothing to install.
#
# `nidium help` says what it does ; docs/guide/getting-started/macos.md explains it.

emulate -L zsh
setopt pipe_fail extended_glob null_glob

# {{{ Where nidium is
if [[ -z "${NIDIUM_EXECUTABLE:-}" ]]; then
    # Run directly : Contents/Resources/cli/nidium.zsh -> Contents/MacOS/nidium
    NIDIUM_EXECUTABLE="${0:A:h:h:h}/MacOS/nidium"
fi

NIDIUM_BUNDLE="${NIDIUM_EXECUTABLE:A:h:h:h}"
PROGRAM="nidium"
# }}}

# What a command makes on its way, removed when it ends, also on an error
TEMPORARY=()
cleanup() {
    (( ZSH_SUBSHELL == 0 && ${#TEMPORARY} )) && rm -rf -- "${TEMPORARY[@]}"
}
trap cleanup EXIT

# {{{ Output
if [[ -t 1 && -z "${NO_COLOR:-}" ]]; then
    C_STEP=$'\e[1;34m' C_OK=$'\e[32m' C_WARN=$'\e[33m' C_ERR=$'\e[31m' C_DIM=$'\e[2m' C_OFF=$'\e[0m'
else
    C_STEP="" C_OK="" C_WARN="" C_ERR="" C_DIM="" C_OFF=""
fi

step() { print -r -- "${C_STEP}==>${C_OFF} $*"; }
info() { print -r -- "    $*"; }
ok() { print -r -- "${C_OK}✓${C_OFF} $*"; }
warn() { print -ru2 -- "${C_WARN}warning:${C_OFF} $*"; }

# An error, what to do about it (the lines after the first), and the exit code 1
die() {
    print -ru2 -- "${C_ERR}error:${C_OFF} $1"
    shift
    for line in "$@"; do
        print -ru2 -- "  $line"
    done
    exit 1
}

# Prints a command, then runs it ; its output is shown when it fails
run() {
    print -r -- "${C_DIM}\$ ${(q-)@}${C_OFF}"
    "$@"
}
# }}}

# {{{ Help
help_main() {
    cat <<EOF
nidium: run an application of nidium, or make a macOS application of it.

Usage:
  nidium <file.nml | directory>         Run an application (as opening it with Nidium.app)
  nidium <command> [options]

Commands:
  init <directory>        Make a new application: index.nml, main.js, style.css
  run <directory|nml>     Run an application from the terminal (its output here)
  build <directory|nml>   Make <Name>.app: its identifier, icon, version, its own data
  sign <App.app>          Sign an application again, with another identity
  dmg <App.app>           Make a disk image (.dmg) of an application, to distribute it
  notarize <file>         Have Apple notarize an .app, a .dmg or a .zip, and staple its ticket
  verify <file>           Check the signature, the notarization and what Gatekeeper says
  publish <directory|nml> build, sign, dmg, notarize and verify, in one command
  notary-setup            Save the credentials of the notarization in the keychain, once
  doctor                  Check what publishing needs: Xcode's tools, the certificates
  install-cli             Put the nidium command in the PATH
  version                 The version of nidium, and where it is
  help [command]          This, or the options of a command

An application is a directory with an NML file (index.nml): its <meta> has its
<title> (the name of the .app), its <identifier> (com.example.notes) and its
<version>. icon.png (1024 x 1024) next to it is its icon.

From a directory to an application that runs on any Mac:
  nidium doctor                                   # what is missing
  nidium notary-setup --profile notary --apple-id you@example.com --team-id ABCDE12345
  nidium publish ./notes --identity "Developer ID Application" --keychain-profile notary

Without a Developer ID, "nidium build ./notes" makes an application that runs on this Mac.

Run "nidium help <command>" for its options.
EOF
}

help_init() {
    cat <<EOF
nidium init <directory> [options]

Makes a new application in <directory> (made if needed): index.nml, main.js and
style.css, an application of the DOM that "nidium run" opens at once.

Options:
  --name <name>              Its title (default: the name of the directory)
  --identifier <id>          Its identifier (default: com.example.<name>)
  --force                    Write over the files that are there (without it, none is touched)
EOF
}

help_run() {
    cat <<EOF
nidium run [directory|file.nml] [arguments]

Runs an application of nidium in the terminal: what it prints (console.log) is
shown here, and the command ends when its window is closed. A directory runs its
index.nml (or its only .nml); without one, it's the current directory. The arguments
are given to the application (process.argv).

Environment: NIDIUM_MUTE=1 (no sound), NIDIUM_HIDDEN_WINDOW=1 (no window).
EOF
}

help_build() {
    cat <<EOF
nidium build [directory|file.nml] [options]

Makes a macOS application, <output>/<Name>.app, of an application of nidium: a copy
of Nidium.app that opens it, with its files in Contents/Resources/app. Without a
directory, it's the current one.

What it is comes from the <meta> of its NML, or the options:
  --name <name>              <title>: the name of the .app, its menus, the Dock
  --identifier <id>          <identifier>: com.example.notes. Required, and never
                             changed once the application is distributed: it's
                             what macOS knows it by, and where its data is
  --version <x.y.z>          <version>: what the Finder shows. Default: 1.0.0
  --build-number <n>         <build>: CFBundleVersion. Default: the version
  --icon <file>              icon.png (a square, 1024 x 1024; macOS doesn't round it: draw
                             its shape) or an .icns. Default: <icon>, then icon.icns
                             or icon.png next to the NML, else nidium's
  --copyright <text>         <copyright>: shown in the Finder
  --category <type>          <category>: public.app-category.productivity...
  --microphone <reason>      <microphone>: it uses the microphone, and why (what
                             macOS asks the user)
  --unsigned-libraries       It loads libraries another team signed, or nobody
                             (native modules, ctypes): turns library validation off.
                             The libraries in the directory are signed with the
                             application: only an ad hoc signature needs it for them
  --nml <file>               The NML in the directory, if it isn't index.nml

The documents it opens are only in the <meta>, one element per extension:
  <document extension="notes" name="Notes Document" icon="document.png"/>
The Finder then opens them with it: the application gets their paths with the
"openfiles" event of its window. type="public.png" for a type that macOS or another
application has already.

How:
  --output <directory>       Where the .app goes. Default: ./build
  --sign <identity>          Sign with this identity of the keychain ("Developer ID
                             Application" to distribute it). Default: an ad hoc
                             signature, which runs on this Mac only
  --exclude <pattern>        Files of the directory to leave out (repeatable).
                             Always out: hidden files (.git, .env...), node_modules,
                             native/, the applications nidium build made there
  --include <pattern>        Hidden files to keep after all (repeatable)
  --force                    Replace an application that is there

The application keeps its data (private://, the DB module) in
~/Library/Application Support/<identifier>/, its cache in ~/Library/Caches/<identifier>/.
A project of Vite is built first (npm run build): give its dist/ directory.
EOF
}

help_sign() {
    cat <<EOF
nidium sign <App.app> --identity <identity>

Signs an application made by "nidium build" again, with the hardened runtime and
the entitlements it was built with. Use it after changing what is in the bundle.

  --identity <identity>      A signing identity of the keychain: its name, "Developer ID
                             Application" when there is one, its SHA-1, or - (ad hoc)
EOF
}

help_dmg() {
    cat <<EOF
nidium dmg <App.app> [options]

Makes a disk image of an application: the application and a link to /Applications,
what one drags to install it.

  --output <file.dmg>        Default: <Name>-<version>.dmg next to the application
  --identity <identity>      Sign the image too (to notarize it: a Developer ID)
EOF
}

help_notarize() {
    cat <<EOF
nidium notarize <App.app | file.dmg | file.zip> [credentials]

Sends what was signed with a Developer ID to Apple, waits for its answer (a few
minutes, more the first time), and staples the ticket to it, so that Gatekeeper
accepts it without the network. When Apple refuses, its log says why.

Credentials (one of):
  --keychain-profile <name>  A profile saved by "nidium notary-setup" (recommended)
  --key <AuthKey.p8> --key-id <id> --issuer <uuid>
                             An API key of App Store Connect (for a CI)
Or the environment: NIDIUM_NOTARY_PROFILE, or NIDIUM_NOTARY_KEY, NIDIUM_NOTARY_KEY_ID
and NIDIUM_NOTARY_ISSUER.
EOF
}

help_verify() {
    cat <<EOF
nidium verify <App.app | file.dmg>

Checks what a user's Mac will check: the signature (whole and valid), who signed it,
the hardened runtime, the notarization ticket, and what Gatekeeper decides (spctl).
Ends with an error when one of them fails.
EOF
}

help_publish() {
    cat <<EOF
nidium publish [directory|file.nml] [--identity <identity>] [credentials] [build options]

Everything, in order: build (signed with the identity), dmg (signed), notarize the
image (which notarizes the application in it), staple both, verify. What it gives:
<output>/<Name>.app and <output>/<Name>-<version>.dmg, ready to distribute. They
replace the ones of a publish before. The identifier has to be yours: com.example is refused.

  --identity <identity>      A "Developer ID Application" identity (nidium doctor lists them).
                             Default: the one of the keychain, when there is only one
  --keychain-profile <name>  Or --key/--key-id/--issuer: see "nidium help notarize"
  --no-notarize              Stop before the notarization (to try the rest)

The options of "nidium build" apply (--name, --version, --icon, --output...).
EOF
}

help_notary_setup() {
    cat <<EOF
nidium notary-setup --profile <name> [credentials]

Saves the credentials of the notarization in the keychain, under <name>, once:
"nidium notarize --keychain-profile <name>" uses them after.

With an Apple ID:
  --apple-id <email> --team-id <team>
                             The password is an app-specific password
                             (account.apple.com, Sign-In and Security), asked
                             here, or --password <password>
With an API key of App Store Connect (Users and Access, Integrations):
  --key <AuthKey.p8> --key-id <id> --issuer <uuid>
EOF
}

help_doctor() {
    cat <<EOF
nidium doctor [--keychain-profile <name>]

Checks what building and publishing need: macOS, Xcode's command line tools
(codesign, notarytool, stapler), the signing identities of the keychain (a
"Developer ID Application" one to distribute), and with --keychain-profile, that
the credentials of the notarization work.
EOF
}

help_install_cli() {
    cat <<EOF
nidium install-cli [--dir <directory>] [--force]

Puts the nidium command in the PATH: a link to the executable of this Nidium.app.
Default: /usr/local/bin (in the PATH of every Mac). When it can't be written, the
command to run with sudo is printed. Another program named nidium that is there is
only replaced with --force.
EOF
}

help_version() {
    print "nidium version: the version of nidium, the bundle and the executable."
}

help_for() {
    case "$1" in
        init) help_init ;;
        run) help_run ;;
        build) help_build ;;
        sign) help_sign ;;
        dmg) help_dmg ;;
        notarize) help_notarize ;;
        verify) help_verify ;;
        publish) help_publish ;;
        notary-setup) help_notary_setup ;;
        doctor) help_doctor ;;
        install-cli) help_install_cli ;;
        version) help_version ;;
        "" | help) help_main ;;
        *) die "no command named \"$1\"" "nidium help lists them." ;;
    esac
}
# }}}

# {{{ Helpers
# The value of an option : --name value or --name=value
needs_value() {
    [[ -n "${2:-}" ]] || die "$1 needs a value" "nidium help $COMMAND says what it is."
}

# The NML of a directory (index.nml, or its only .nml), or the file given
find_nml() {
    local target="$1" nml="${2:-}"

    if [[ -f "$target" ]]; then
        [[ "$target" == *.nml ]] || die "$target isn't an NML file" "Give the directory of the application, or its .nml."
        print -r -- "${target:A}"
        return
    fi

    [[ -d "$target" ]] || die "$target isn't there"

    if [[ -n "$nml" ]]; then
        [[ -f "$target/$nml" ]] || die "$target/$nml isn't there"
        print -r -- "${target:A}/$nml"
        return
    fi

    if [[ -f "$target/index.nml" ]]; then
        print -r -- "${target:A}/index.nml"
        return
    fi

    local found=("$target"/*.nml)

    if (( ${#found} == 1 )); then
        print -r -- "${found[1]:A}"
        return
    fi

    if (( ${#found} == 0 )); then
        die "$target has no .nml" "An application is a directory with an NML file: nidium init makes one."
    fi

    die "$target has more than one .nml and no index.nml" "Say which with --nml <file>."
}

# A value of the <meta> of an NML : <title>, <identifier>...
nml_meta() {
    xmllint --xpath "string(/application/meta/$2)" "$1" 2>/dev/null | sed -e 's/^[[:space:]]*//' -e 's/[[:space:]]*$//'
}

check_nml() {
    xmllint --noout "$1" 2>/dev/null || {
        local why="$(xmllint --noout "$1" 2>&1 | head -3)"
        die "$1 isn't valid XML" "$why" "An NML file is XML: every tag closed, & written &amp;."
    }
}

# An icon has to be a square sips can read (or an .icns)
check_icon() {
    [[ "$1" == *.icns ]] && return
    local width="$(sips -g pixelWidth "$1" 2>/dev/null | awk '/pixelWidth/ {print $2}')"
    local height="$(sips -g pixelHeight "$1" 2>/dev/null | awk '/pixelHeight/ {print $2}')"
    [[ "$width" == <-> && "$height" == <-> ]] || die "$1 isn't a picture sips can read"
    (( width == height )) || die "the icon isn't a square ($width x $height)" "1024 x 1024 pixels: $1"
    (( width >= 1024 )) || warn "the icon ${1:t} is $width pixels wide: 1024 makes it sharp everywhere"
}

# make_icns <picture or .icns> <output .icns> <work directory>
make_icns() {
    if [[ "$1" == *.icns ]]; then
        cp -X "$1" "$2" || die "can't copy $1"
        return
    fi

    local iconset="$3/${2:t:r}.iconset" size
    mkdir -p "$iconset"
    for size in 16 32 128 256 512; do
        sips -s format png -z $size $size "$1" --out "$iconset/icon_${size}x${size}.png" >/dev/null \
            && sips -s format png -z $((size * 2)) $((size * 2)) "$1" \
                    --out "$iconset/icon_${size}x${size}@2x.png" >/dev/null \
            || die "sips can't resize $1"
    done
    iconutil -c icns "$iconset" -o "$2" || die "iconutil failed on $1"
}

# The type of the system for an extension (public.png), nothing when it has none
system_type() {
    osascript -l JavaScript - "$1" 2>/dev/null <<'EOF'
// The framework of UTType can't be imported by its name : AppKit loads it
ObjC.import("AppKit");
function run(args) {
    const type = $.NSClassFromString("UTType").typeWithFilenameExtension(args[0]);
    const name = type.isNil() ? "" : ObjC.unwrap(type.identifier);
    return /^(public|com\.apple|com\.adobe\.pdf)\b/.test(name) ? name : "";
}
EOF
}

# An identity of the keychain, as codesign takes it
resolve_identity() {
    local identity="$1"

    if [[ "$identity" == "-" ]]; then
        print -- "-"
        return
    fi

    local identities="$(security find-identity -v -p codesigning 2>/dev/null)"

    if [[ "$identity" =~ '^[0-9A-Fa-f]{40}$' ]]; then
        print -r -- "$identity"
        return
    fi

    # By the start of its name, or a part of it : "Developer ID Application" is the one there is
    local found=("${(@f)$(print -r -- "$identities" | grep -F -- "\"$identity" | sort -u -k2,2)}")

    [[ -n "${found[1]}" ]] \
        || found=("${(@f)$(print -r -- "$identities" | grep '"' | grep -F -- "$identity" | sort -u -k2,2)}")

    if [[ -z "${found[1]}" ]]; then
        die "no signing identity \"$identity\" in the keychain" \
            "nidium doctor lists the ones there are. To distribute an application, a" \
            "\"Developer ID Application\" certificate (developer.apple.com, Certificates)."
    fi

    if (( ${#found} > 1 )); then
        die "more than one signing identity is \"$identity\"" "${found[@]}" \
            "Give more of its name, or its SHA-1 (the 40 characters)."
    fi

    print -r -- "${found[1]}" | sed -E 's/^ *[0-9]+\) ([0-9A-F]{40}) .*/\1/'
}

identity_name() {
    [[ "$1" == "-" ]] && { print "ad hoc"; return; }
    security find-identity -v -p codesigning 2>/dev/null | grep -F "$1" | head -1 | sed -E 's/^[^"]*"(.*)"$/\1/'
}

# The arguments of notarytool for the credentials given or in the environment
NOTARY_ARGS=()
notary_credentials() {
    local profile="${OPT_PROFILE:-${NIDIUM_NOTARY_PROFILE:-}}"
    local key="${OPT_KEY:-${NIDIUM_NOTARY_KEY:-}}" key_id="${OPT_KEY_ID:-${NIDIUM_NOTARY_KEY_ID:-}}"
    local issuer="${OPT_ISSUER:-${NIDIUM_NOTARY_ISSUER:-}}"

    if [[ -n "$profile" ]]; then
        NOTARY_ARGS=(--keychain-profile "$profile")
    elif [[ -n "$key" && -n "$key_id" && -n "$issuer" ]]; then
        [[ -f "$key" ]] || die "the key $key isn't there"
        NOTARY_ARGS=(--key "$key" --key-id "$key_id" --issuer "$issuer")
    else
        die "the notarization needs credentials" \
            "--keychain-profile <name> (saved once by nidium notary-setup), or --key, --key-id and" \
            "--issuer (an API key of App Store Connect). nidium help notarize says more."
    fi
}

# Version of an application
app_plist() {
    /usr/libexec/PlistBuddy -c "Print :$2" "$1/Contents/Info.plist" 2>/dev/null
}

check_app() {
    [[ -d "$1" && -f "$1/Contents/Info.plist" ]] || die "$1 isn't an application (a .app)"
}

# Whether an application was made by nidium build
is_built() {
    [[ -n "$(app_plist "$1" NidiumApplication)" ]]
}

# A build of nidium for its developers reads its JavaScript (the DOM) from its source tree :
# a copy of it elsewhere would have none
is_embedded() {
    [[ "$(app_plist "$NIDIUM_BUNDLE" NidiumEmbedded)" == "true" ]]
}

# A path, as a pattern of rsync that is only this path
rsync_literal() {
    print -r -- "$1" | sed -E 's/([][*?\\])/\\\1/g'
}

# The entitlements of an application, as it was signed (the hardened runtime keeps them)
current_entitlements() {
    codesign -d --entitlements - --xml "$1" 2>/dev/null
}
# }}}

# {{{ Signing
# Signs a bundle : what it has of executable code first, then itself
sign_bundle() {
    local app="$1" identity="$2" entitlements="$3"
    local options=(--force --options runtime)

    [[ "$identity" != "-" ]] && options+=(--timestamp)

    local libraries=0

    # Libraries and executables the application brought (native modules) : signed first,
    # the bundle's signature covers them
    local file
    for file in "$app"/Contents/Resources/app/**/*(.DN); do
        if file -b "$file" | grep -q "Mach-O"; then
            libraries=1
            run codesign "${options[@]}" --sign "$identity" "$file" >/dev/null || die "can't sign $file"
        fi
    done

    run codesign "${options[@]}" --entitlements "$entitlements" --sign "$identity" "$app" \
        || die "codesign failed on $app" "nidium doctor checks the identity and the tools."

    if (( libraries )) && [[ "$identity" == "-" ]] \
        && ! grep -q disable-library-validation "$entitlements"; then
        warn "it has libraries, which macOS doesn't load with an ad hoc signature: --unsigned-libraries"
    fi
}
# }}}

# {{{ Commands
cmd_version() {
    local version="$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$NIDIUM_BUNDLE/Contents/Info.plist" 2>/dev/null)"

    print -r -- "nidium ${version:-?}"
    print -r -- "bundle:     $NIDIUM_BUNDLE"
    print -r -- "executable: $NIDIUM_EXECUTABLE"
}

cmd_init() {
    local dir="" name="" identifier="" force=0

    while (( $# )); do
        case "$1" in
            --name) needs_value "$1" "${2:-}"; name="$2"; shift ;;
            --name=*) name="${1#*=}" ;;
            --identifier) needs_value "$1" "${2:-}"; identifier="$2"; shift ;;
            --identifier=*) identifier="${1#*=}" ;;
            --force) force=1 ;;
            -*) die "unknown option $1" "nidium help init lists them." ;;
            *) [[ -z "$dir" ]] || die "one directory only"; dir="$1" ;;
        esac
        shift
    done

    [[ -n "$dir" ]] || die "which directory?" "nidium init <directory>"

    [[ -n "$name" ]] || name="${dir:A:t}"
    if [[ -z "$identifier" ]]; then
        # "Été" is ete ; a name without any letter of ASCII gives "app"
        local short="$(print -r -- "$name" | iconv -f UTF-8 -t ASCII//TRANSLIT 2>/dev/null | tr '[:upper:]' '[:lower:]' \
            | sed -E "s/['\"\`^~]//g; s/[^a-z0-9]+/-/g; s/^-+|-+\$//g")"
        identifier="com.example.${short:-app}"
    fi

    if (( ! force )); then
        local file there=()
        for file in index.nml main.js style.css; do
            [[ -e "$dir/$file" ]] && there+=("$file")
        done
        (( ${#there} == 0 )) || die "$dir already has ${(j:, :)there}" "Nothing was written: --force writes over what is there."
    fi

    mkdir -p "$dir" || die "can't make $dir"

    # The title is text of XML
    local xml_name="${name//&/&amp;}"
    xml_name="${xml_name//</&lt;}"

    cat > "$dir/index.nml" <<EOF
<application>
    <meta>
        <title>$xml_name</title>
        <identifier>$identifier</identifier>
        <version>1.0.0</version>
        <viewport>800x600</viewport>
    </meta>
    <assets>
        <script type="module" src="main.js"></script>
    </assets>
    <layout>
        <link rel="stylesheet" href="style.css"/>
        <main>
            <h1>$xml_name</h1>
            <p id="count">Clicked 0 times</p>
            <button id="button">Click</button>
        </main>
    </layout>
</application>
EOF

    cat > "$dir/main.js" <<'EOF'
// The document is ready when the scripts of <assets> run
let clicks = 0;

document.getElementById("button").addEventListener("click", () => {
    clicks++;
    document.getElementById("count").textContent = `Clicked ${clicks} times`;
});
EOF

    cat > "$dir/style.css" <<'EOF'
main {
    display: flex;
    flex-direction: column;
    align-items: center;
    gap: 12px;
    padding: 40px;
    font-family: system-ui;
}

button {
    padding: 8px 20px;
    font-size: 16px;
}
EOF

    ok "made $dir: index.nml, main.js, style.css"
    info "Run it:        nidium run ${(q-)dir}"
    info "Its icon:      $dir/icon.png, 1024 x 1024"
    info "An application: nidium build ${(q-)dir}"
}

cmd_run() {
    local target="."

    # Without an application, the one of the current directory
    if [[ -n "${1:-}" && "$1" != -* ]]; then
        target="$1"
        shift
    fi

    local nml
    nml="$(find_nml "$target")" || exit 1

    exec "$NIDIUM_EXECUTABLE" "$nml" "$@"
}

cmd_build() {
    local target="" nml_name="" name="" identifier="" version="" build_number="" icon="" copyright=""
    local category="" microphone="" unsigned_libraries=0 output="build" identity="-" force=0
    local excludes=() includes=()

    while (( $# )); do
        case "$1" in
            --name) needs_value "$1" "${2:-}"; name="$2"; shift ;;
            --identifier) needs_value "$1" "${2:-}"; identifier="$2"; shift ;;
            --version) needs_value "$1" "${2:-}"; version="$2"; shift ;;
            --build-number) needs_value "$1" "${2:-}"; build_number="$2"; shift ;;
            --icon) needs_value "$1" "${2:-}"; icon="$2"; shift ;;
            --copyright) needs_value "$1" "${2:-}"; copyright="$2"; shift ;;
            --category) needs_value "$1" "${2:-}"; category="$2"; shift ;;
            --microphone) needs_value "$1" "${2:-}"; microphone="$2"; shift ;;
            --unsigned-libraries) unsigned_libraries=1 ;;
            --nml) needs_value "$1" "${2:-}"; nml_name="$2"; shift ;;
            --output) needs_value "$1" "${2:-}"; output="$2"; shift ;;
            --sign) needs_value "$1" "${2:-}"; identity="$2"; shift ;;
            --exclude) needs_value "$1" "${2:-}"; excludes+=("$2"); shift ;;
            --include) needs_value "$1" "${2:-}"; includes+=("$2"); shift ;;
            --force) force=1 ;;
            --*=*) set -- "${1%%=*}" "${1#*=}" "${@:2}"; continue ;;
            -*) die "unknown option $1" "nidium help build lists them." ;;
            *) [[ -z "$target" ]] || die "one application at a time"; target="$1" ;;
        esac
        shift
    done

    [[ -n "$target" ]] || target="."

    local nml
    nml="$(find_nml "$target" "$nml_name")" || exit 1
    local source="${nml:h}"

    check_nml "$nml"

    [[ -n "$name" ]] || name="$(nml_meta "$nml" title)"
    [[ -n "$identifier" ]] || identifier="$(nml_meta "$nml" identifier)"
    [[ -n "$version" ]] || version="$(nml_meta "$nml" version)"
    [[ -n "$build_number" ]] || build_number="$(nml_meta "$nml" build)"
    [[ -n "$copyright" ]] || copyright="$(nml_meta "$nml" copyright)"
    [[ -n "$category" ]] || category="$(nml_meta "$nml" category)"
    [[ -n "$microphone" ]] || microphone="$(nml_meta "$nml" microphone)"

    [[ -n "$name" ]] || die "the application has no name" "Give it a <title> in the <meta> of $nml:t, or --name."
    [[ -n "$identifier" ]] || die "the application has no identifier" \
        "Give it an <identifier> in the <meta> of $nml:t (com.example.notes), or --identifier." \
        "It's what macOS knows it by, and where its data is: never change it once distributed."
    [[ "$identifier" =~ '^[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)+$' ]] \
        || die "\"$identifier\" isn't an identifier of a bundle" \
               "Letters, digits and dashes, in parts separated by dots: com.example.notes."
    [[ "$identifier" == "org.nidium.nidium" ]] && die "org.nidium.nidium is nidium's identifier" "Give the application its own."
    if (( ${IN_PUBLISH:-0} )) && [[ "${identifier:l}" == com.example.* ]]; then
        die "$identifier is an example" "Give the application an identifier of yours before it's published (it can't" \
            "change after): <identifier> in the <meta> of ${nml:t}, or --identifier."
    fi
    [[ -n "$version" ]] || version="1.0.0"
    [[ "$version" =~ '^[0-9]+(\.[0-9]+){0,2}$' ]] \
        || die "\"$version\" isn't a version macOS takes" "One to three numbers separated by dots: 1.2.3."
    [[ -n "$build_number" ]] || build_number="$version"
    [[ "$build_number" =~ '^[0-9]+(\.[0-9]+){0,2}$' ]] \
        || die "\"$build_number\" isn't a build number macOS takes" "One to three numbers separated by dots: 42."

    if [[ -z "$icon" ]]; then
        icon="$(nml_meta "$nml" icon)"
        [[ -z "$icon" || "$icon" == /* ]] || icon="$source/$icon"
    fi
    if [[ -z "$icon" ]]; then
        if [[ -f "$source/icon.icns" ]]; then
            icon="$source/icon.icns"
        elif [[ -f "$source/icon.png" ]]; then
            icon="$source/icon.png"
        fi
    fi
    [[ -z "$icon" || -f "$icon" ]] || die "the icon $icon isn't there"
    [[ -z "$icon" ]] || check_icon "$icon"

    # The documents it opens : <document extension="sick" name="Sick Document" icon="document.png"/>
    local -a document_extensions document_names document_icons document_types
    local documents="$(xmllint --xpath 'count(/application/meta/document)' "$nml" 2>/dev/null)" n
    for (( n = 1; n <= ${documents:-0}; n++ )); do
        local extension="$(nml_meta "$nml" "document[$n]/@extension")"
        local document_icon="$(nml_meta "$nml" "document[$n]/@icon")"
        local document_name="$(nml_meta "$nml" "document[$n]/@name")"
        local document_type="$(nml_meta "$nml" "document[$n]/@type")"

        extension="${extension#.}"
        [[ "$extension" =~ '^[A-Za-z0-9_-]+$' ]] \
            || die "a <document> of ${nml:t} has no extension, or one that isn't: \"$extension\"" \
                   "<document extension=\"notes\" name=\"Notes Document\"/>"
        (( ! ${document_extensions[(Ie)$extension]} )) || die "${nml:t} has two <document> for .$extension"
        [[ -z "$document_type" || "$document_type" =~ '^[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)+$' ]] \
            || die "\"$document_type\" isn't a type of macOS" "A <document> has type=\"public.png\", or none for a type of the application."
        if [[ -z "$document_type" ]]; then
            local known="$(system_type "$extension")"
            [[ -z "$known" ]] || die "macOS has a type for .$extension already ($known)" \
                "The application opens these files, they aren't its own: add type=\"$known\" to its <document>."
        fi
        [[ -z "$document_icon" || "$document_icon" == /* ]] || document_icon="$source/$document_icon"
        [[ -z "$document_icon" || -f "$document_icon" ]] || die "the icon $document_icon isn't there"
        [[ -z "$document_icon" ]] || check_icon "$document_icon"

        document_extensions+=("$extension")
        document_names+=("${document_name:-$name Document}")
        document_icons+=("$document_icon")
        document_types+=("$document_type")
    done

    # What an executable and a file name can have
    local executable="$(print -r -- "$name" | sed -E 's#[/:]+#-#g')"
    local destination="${output:A}/$executable.app"

    if [[ -e "$destination" ]] && (( ! force )); then
        # What the publish before made
        (( ${IN_PUBLISH:-0} )) && is_built "$destination" \
            && [[ "$(app_plist "$destination" CFBundleIdentifier)" == "$identifier" ]] \
            || die "$destination is there" "--force replaces it."
    fi

    [[ -x "$NIDIUM_EXECUTABLE" ]] || die "nidium's executable isn't at $NIDIUM_EXECUTABLE"

    is_embedded || die "this nidium ($NIDIUM_BUNDLE) can't be copied into an application" \
        "It reads its JavaScript from its source tree (a build without NIDIUM_EMBED). Use a release of" \
        "nidium, or a build configured with -DNIDIUM_EMBED=ON (tools/package.py makes one)."

    local signer
    signer="$(resolve_identity "$identity")" || exit 1

    step "Building $name ($identifier $version) from $nml"
    mkdir -p "${output:A}" || die "can't make $output"

    # Made next to where it goes, and moved there once it's whole : an error leaves the one before
    local work="${output:A}/.nidium-build.$$"
    local app="$work/$executable.app"
    TEMPORARY+=("$work")
    mkdir -p "$work" || die "can't write in $output"

    # Nidium.app, without what is nidium's alone
    run ditto "$NIDIUM_BUNDLE" "$app" || die "can't copy $NIDIUM_BUNDLE"
    rm -rf "$app/Contents/_CodeSignature" "$app/Contents/Resources/cli" "$app/Contents/Resources/nidium.icns"
    mv "$app/Contents/MacOS/${NIDIUM_EXECUTABLE:t}" "$app/Contents/MacOS/$executable" \
        || die "can't name the executable $executable"

    step "Copying the application into Contents/Resources/app"
    # The first pattern that matches decides. Hidden files are the ones of tools (.git, .env and its
    # secrets, .vscode) ; the icon is in AppIcon.icns
    local rsync_filters=() pattern
    for pattern in "${excludes[@]}"; do
        rsync_filters+=(--exclude "$pattern")
    done
    rsync_filters+=(--exclude .DS_Store --exclude .git --exclude "/**/.nidium-build.*" --exclude "/.nidium-build.*")
    for pattern in "${includes[@]}"; do
        rsync_filters+=(--include "$pattern")
    done
    rsync_filters+=(--exclude ".*" --exclude node_modules --exclude /native --exclude /icon.png --exclude /icon.icns)
    # The output, when it's in the directory of the application, and what was built there before
    [[ "${output:A}" == "$source"/* ]] \
        && rsync_filters+=(--exclude "/$(rsync_literal "${${output:A}#$source/}")")
    local built
    for built in "$source"/*.app(/N) "$source"/*/*.app(/N); do
        is_built "$built" || continue
        built="$(rsync_literal "${${built#$source/}%.app}")"
        rsync_filters+=(--exclude "/$built.app" --exclude "/$built-*.dmg")
    done
    run rsync -a "${rsync_filters[@]}" "$source/" "$app/Contents/Resources/app/" \
        || die "can't copy $source"

    step "Writing Info.plist"
    local plist="$app/Contents/Info.plist"
    local key
    for key in CFBundleDocumentTypes CFBundleURLTypes BreakpadProduct BreakpadProductDisplay \
               BreakpadReportInterval BreakpadRequestComments BreakpadRequestEmail BreakpadSendAndExit \
               BreakpadSkipConfirm BreakpadVendor BreakpadURL BreakpadVersion; do
        plutil -remove "$key" "$plist" 2>/dev/null
    done
    plutil -replace CFBundleIdentifier -string "$identifier" "$plist"
    plutil -replace CFBundleName -string "$name" "$plist"
    plutil -replace CFBundleDisplayName -string "$name" "$plist"
    plutil -replace CFBundleExecutable -string "$executable" "$plist"
    plutil -replace CFBundleShortVersionString -string "$version" "$plist"
    plutil -replace CFBundleVersion -string "$build_number" "$plist"
    plutil -replace NidiumApplication -string "app/${nml:t}" "$plist"
    [[ -n "$copyright" ]] && plutil -replace NSHumanReadableCopyright -string "$copyright" "$plist"
    [[ -n "$category" ]] && plutil -replace LSApplicationCategoryType -string "$category" "$plist"
    # nidium's own text is a generic one : an application says why it listens, or doesn't
    if [[ -n "$microphone" ]]; then
        plutil -replace NSMicrophoneUsageDescription -string "$microphone" "$plist"
    else
        plutil -remove NSMicrophoneUsageDescription "$plist" 2>/dev/null
    fi

    step "Making its icon"
    if [[ -z "$icon" ]]; then
        warn "no icon.png next to the NML, nor --icon: it has nidium's"
        cp -X "$NIDIUM_BUNDLE/Contents/Resources/nidium.icns" "$app/Contents/Resources/AppIcon.icns"
    else
        make_icns "$icon" "$app/Contents/Resources/AppIcon.icns" "$work"
    fi
    plutil -replace CFBundleIconFile -string "AppIcon" "$plist"
    plutil -remove CFBundleIconName "$plist" 2>/dev/null

    (( ${#document_extensions} )) && plutil -insert CFBundleDocumentTypes -json '[]' "$plist"
    local exported=0
    for (( n = 1; n <= ${#document_extensions}; n++ )); do
        local entry="CFBundleDocumentTypes.$((n - 1))" type="${document_types[n]}" rank=Alternate
        local extension="${document_extensions[n]}" icon_name=""

        if [[ -n "${document_icons[n]}" ]]; then
            icon_name="Document-$extension"
            make_icns "${document_icons[n]}" "$app/Contents/Resources/$icon_name.icns" "$work"
        fi
        # A type of its own : the application says to the system what it is
        if [[ -z "$type" ]]; then
            local declared="UTExportedTypeDeclarations.$exported"
            type="$identifier.${extension:l}" rank=Owner
            (( exported++ )) || plutil -insert UTExportedTypeDeclarations -json '[]' "$plist"
            plutil -insert "$declared" -json "{\"UTTypeIdentifier\": \"$type\", \"UTTypeConformsTo\": [\"public.data\", \"public.content\"],
                \"UTTypeTagSpecification\": {\"public.filename-extension\": [\"$extension\"]}}" "$plist" \
                && plutil -insert "$declared.UTTypeDescription" -string "${document_names[n]}" "$plist" \
                || die "can't declare the type of .$extension"
            [[ -z "$icon_name" ]] || plutil -insert "$declared.UTTypeIconFile" -string "$icon_name" "$plist"
        fi
        plutil -insert "$entry" -json "{\"CFBundleTypeRole\": \"Editor\", \"LSHandlerRank\": \"$rank\", \"LSItemContentTypes\": [\"$type\"]}" "$plist" \
            && plutil -insert "$entry.CFBundleTypeName" -string "${document_names[n]}" "$plist" \
            || die "can't declare the documents .$extension"
        [[ -z "$icon_name" ]] || plutil -insert "$entry.CFBundleTypeIconFile" -string "$icon_name" "$plist"
    done

    step "Signing ($(identity_name "$signer"))"
    local entitlements="$work/entitlements"
    cat > "$entitlements" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<!-- The JIT of the JavaScript engine -->
	<key>com.apple.security.cs.allow-jit</key>
	<true/>
EOF
    if (( unsigned_libraries )); then
        cat >> "$entitlements" <<EOF
	<key>com.apple.security.cs.disable-library-validation</key>
	<true/>
EOF
    fi
    if [[ -n "$microphone" ]]; then
        cat >> "$entitlements" <<EOF
	<key>com.apple.security.device.audio-input</key>
	<true/>
EOF
    fi
    print "</dict>\n</plist>" >> "$entitlements"

    sign_bundle "$app" "$signer" "$entitlements"

    # The quarantine of a Nidium.app that was downloaded : ditto copies it, and what is written in a
    # bundle that has it gets it too. This application was made here
    xattr -dr com.apple.quarantine "$app" 2>/dev/null

    rm -rf "$destination" && mv "$app" "$destination" || die "can't write $destination"
    app="$destination"
    rm -rf "$work"

    # macOS sees a new application
    /System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister \
        -f "$app" 2>/dev/null

    ok "$app"
    info "Its data:      ~/Library/Application Support/$identifier/"
    info "Open it:       open \"$app\""
    if (( ${IN_PUBLISH:-0} )); then
        :
    elif [[ "$signer" == "-" ]]; then
        info "It runs on this Mac. For others: nidium publish (nidium help publish)."
    else
        info "Next:          nidium dmg \"$app\" --identity \"$identity\", then nidium notarize"
    fi

    BUILT_APP="$app"
    BUILT_VERSION="$version"
    BUILT_NAME="$executable"
}

cmd_sign() {
    local app="" identity=""

    while (( $# )); do
        case "$1" in
            --identity) needs_value "$1" "${2:-}"; identity="$2"; shift ;;
            --identity=*) identity="${1#*=}" ;;
            -*) die "unknown option $1" "nidium help sign lists them." ;;
            *) app="$1" ;;
        esac
        shift
    done

    [[ -n "$app" ]] || die "which application?" "nidium sign <App.app> --identity <identity>"
    [[ -n "$identity" ]] || die "which identity?" "--identity: nidium doctor lists the ones of the keychain."
    check_app "$app"

    local signer
    signer="$(resolve_identity "$identity")" || exit 1
    local entitlements="${TMPDIR:-/tmp}/nidium-sign.$$.entitlements"
    TEMPORARY+=("$entitlements")

    current_entitlements "$app" > "$entitlements"
    [[ -s "$entitlements" ]] || die "$app has no entitlements to keep" "It wasn't made by nidium build: build it again."

    step "Signing ${app:t} ($(identity_name "$signer"))"
    sign_bundle "${app:A}" "$signer" "$entitlements"
    rm -f "$entitlements"
    ok "signed ${app:A}"
}

cmd_dmg() {
    local app="" out="" identity=""

    while (( $# )); do
        case "$1" in
            --output) needs_value "$1" "${2:-}"; out="$2"; shift ;;
            --output=*) out="${1#*=}" ;;
            --identity) needs_value "$1" "${2:-}"; identity="$2"; shift ;;
            --identity=*) identity="${1#*=}" ;;
            -*) die "unknown option $1" "nidium help dmg lists them." ;;
            *) app="$1" ;;
        esac
        shift
    done

    [[ -n "$app" ]] || die "which application?" "nidium dmg <App.app>"
    check_app "$app"
    app="${app:A}"

    local name="$(app_plist "$app" CFBundleName)" version="$(app_plist "$app" CFBundleShortVersionString)"
    [[ -n "$out" ]] || out="${app:h}/${app:t:r}-$version.dmg"
    out="${out:A}"

    step "Making ${out:t}"
    local staging="${TMPDIR:-/tmp}/nidium-dmg.$$"
    TEMPORARY+=("$staging")
    rm -rf "$staging" && mkdir -p "$staging"
    run ditto "$app" "$staging/${app:t}" || die "can't copy $app"
    ln -s /Applications "$staging/Applications"
    rm -f "$out"
    # diskutil image (macOS 26 and later) replaces hdiutil create, which is deprecated there
    local made
    if diskutil image create from -h >/dev/null 2>&1; then
        print -r -- "${C_DIM}\$ diskutil image create from --format UDZO --volumeName ${(q-)name} ...${C_OFF}"
        made="$(diskutil image create from --format UDZO --volumeName "$name" "$staging" "$out" 2>&1)" \
            || die "diskutil couldn't make $out" "$made"
    else
        print -r -- "${C_DIM}\$ hdiutil create -volname ${(q-)name} -format UDZO ...${C_OFF}"
        made="$(hdiutil create -volname "$name" -srcfolder "$staging" -ov -format UDZO "$out" 2>&1)" \
            || die "hdiutil couldn't make $out" "$made"
    fi
    rm -rf "$staging"

    if [[ -n "$identity" ]]; then
        local signer
        signer="$(resolve_identity "$identity")" || exit 1
        local options=(--force)
        [[ "$signer" != "-" ]] && options+=(--timestamp)
        run codesign "${options[@]}" --sign "$signer" "$out" || die "can't sign $out"
    fi

    ok "$out"
    DMG="$out"
}

cmd_notarize() {
    local target=""

    while (( $# )); do
        case "$1" in
            --keychain-profile) needs_value "$1" "${2:-}"; OPT_PROFILE="$2"; shift ;;
            --key) needs_value "$1" "${2:-}"; OPT_KEY="$2"; shift ;;
            --key-id) needs_value "$1" "${2:-}"; OPT_KEY_ID="$2"; shift ;;
            --issuer) needs_value "$1" "${2:-}"; OPT_ISSUER="$2"; shift ;;
            --*=*) set -- "${1%%=*}" "${1#*=}" "${@:2}"; continue ;;
            -*) die "unknown option $1" "nidium help notarize lists them." ;;
            *) target="$1" ;;
        esac
        shift
    done

    [[ -n "$target" ]] || die "what to notarize?" "nidium notarize <App.app | file.dmg | file.zip>"
    [[ -e "$target" ]] || die "$target isn't there"
    target="${target:A}"
    notary_credentials

    # Apple only notarizes what a Developer ID signed, with the hardened runtime and a timestamp
    local authority="$(codesign -dv --verbose=2 "$target" 2>&1 | grep '^Authority=' | head -1)"
    local who="${authority#Authority=}"
    if [[ "$target" != *.zip && "$authority" != *"Developer ID Application"* ]]; then
        die "${target:t} isn't signed with a Developer ID (${who:-ad hoc})" \
            "Apple only notarizes what a \"Developer ID Application\" certificate signed:" \
            "nidium build --sign \"Developer ID Application\", or nidium publish."
    fi

    local submit="$target" zip=""
    if [[ -d "$target" ]]; then
        zip="${TMPDIR:-/tmp}/${target:t:r}.$$.zip"
        TEMPORARY+=("$zip")
        run ditto -c -k --keepParent "$target" "$zip" || die "can't zip $target"
        submit="$zip"
    fi

    step "Sending ${target:t} to Apple, and waiting for its answer (minutes)"
    local answer
    answer="$(xcrun notarytool submit "$submit" --wait --output-format json "${NOTARY_ARGS[@]}" 2>&1)"
    local id="$(print -r -- "$answer" | sed -nE 's/.*"id" *: *"([^"]+)".*/\1/p' | head -1)"
    local notary_status="$(print -r -- "$answer" | sed -nE 's/.*"status" *: *"([^"]+)".*/\1/p' | head -1)"
    [[ -n "$zip" ]] && rm -f "$zip"

    if [[ "$notary_status" != "Accepted" ]]; then
        print -ru2 -- "$answer"
        if [[ -n "$id" ]]; then
            print -ru2 -- "--- Apple's log of the submission $id ---"
            xcrun notarytool log "$id" "${NOTARY_ARGS[@]}" >&2
        fi
        die "Apple didn't notarize ${target:t} (${notary_status:-no answer})" \
            "Its log, above, says what: code not signed, no hardened runtime, no timestamp..."
    fi
    ok "notarized (submission $id)"

    if [[ "$target" == *.zip ]]; then
        info "A .zip can't keep a ticket: staple the .app it has, then zip it again."
        return
    fi

    step "Stapling the ticket to ${target:t}"
    run xcrun stapler staple "$target" >/dev/null || die "stapler couldn't staple ${target:t}"
    ok "${target}"
}

cmd_verify() {
    local target="${1:-}" failed=0

    [[ -n "$target" ]] || die "what to verify?" "nidium verify <App.app | file.dmg>"
    [[ -e "$target" ]] || die "$target isn't there"
    target="${target:A}"

    step "Verifying ${target:t}"

    if codesign --verify --deep --strict "$target" 2>/dev/null; then
        ok "signature: whole and valid"
    else
        print -r -- "${C_ERR}✗${C_OFF} signature: $(codesign --verify --deep --strict "$target" 2>&1 | tail -1)"
        failed=1
    fi

    local details="$(codesign -dv --verbose=2 "$target" 2>&1)"
    local authority="$(print -r -- "$details" | grep '^Authority=' | head -1)"
    info "signed by: ${${authority#Authority=}:-ad hoc (this Mac only)}"
    if [[ -d "$target" ]]; then
        if print -r -- "$details" | grep -q 'flags=.*runtime'; then
            ok "hardened runtime"
        else
            print -r -- "${C_ERR}✗${C_OFF} no hardened runtime (Apple won't notarize it)"
            failed=1
        fi
    fi

    if xcrun stapler validate "$target" >/dev/null 2>&1; then
        ok "notarization ticket stapled"
    else
        print -r -- "${C_WARN}-${C_OFF} no notarization ticket (nidium notarize)"
    fi

    local assessment
    if [[ -d "$target" ]]; then
        assessment="$(spctl --assess --type execute -vv "$target" 2>&1)"
    else
        assessment="$(spctl --assess --type open --context context:primary-signature -vv "$target" 2>&1)"
    fi
    if [[ $? == 0 ]]; then
        ok "Gatekeeper accepts it: $(print -r -- "$assessment" | grep '^source=' | head -1)"
    else
        print -r -- "${C_WARN}-${C_OFF} Gatekeeper refuses it on another Mac: $(print -r -- "$assessment" | head -1)"
        failed=1
    fi

    (( failed )) && die "${target:t} isn't ready to distribute" "What failed is above."
    ok "${target:t} is ready to distribute"
}

cmd_publish() {
    local identity="" notarize=1 build_args=() target=""

    while (( $# )); do
        case "$1" in
            --identity) needs_value "$1" "${2:-}"; identity="$2"; shift ;;
            --keychain-profile) needs_value "$1" "${2:-}"; OPT_PROFILE="$2"; shift ;;
            --key) needs_value "$1" "${2:-}"; OPT_KEY="$2"; shift ;;
            --key-id) needs_value "$1" "${2:-}"; OPT_KEY_ID="$2"; shift ;;
            --issuer) needs_value "$1" "${2:-}"; OPT_ISSUER="$2"; shift ;;
            --no-notarize) notarize=0 ;;
            --sign) die "publish signs with --identity" ;;
            --*=*) set -- "${1%%=*}" "${1#*=}" "${@:2}"; continue ;;
            --unsigned-libraries | --force) build_args+=("$1") ;;
            -*) needs_value "$1" "${2:-}"; build_args+=("$1" "$2"); shift ;;
            *) [[ -z "$target" ]] || die "one application at a time"; target="$1" ;;
        esac
        shift
    done

    [[ -n "$target" ]] || target="."
    [[ -n "$identity" ]] || identity="Developer ID Application"
    # One, and only one : known before anything is built
    identity="$(resolve_identity "$identity")" || exit 1
    (( notarize )) && notary_credentials

    IN_PUBLISH=1
    cmd_build "$target" --sign "$identity" "${build_args[@]}"
    cmd_dmg "$BUILT_APP" --identity "$identity"

    if (( notarize )); then
        cmd_notarize "$DMG"
        # The ticket of the image is the application's too
        step "Stapling the ticket to ${BUILT_APP:t}"
        run xcrun stapler staple "$BUILT_APP" >/dev/null || warn "the ticket wasn't stapled to ${BUILT_APP:t}"
        cmd_verify "$DMG"
        cmd_verify "$BUILT_APP"
    fi

    print
    if (( notarize )); then
        ok "published: ready to distribute"
    else
        ok "built and signed, not notarized (--no-notarize): Gatekeeper refuses it on other Macs"
        info "Notarize it:     nidium notarize \"$DMG\" --keychain-profile <name>"
    fi
    info "The application: $BUILT_APP"
    info "The disk image:  $DMG"
}

cmd_notary_setup() {
    local profile="" apple_id="" team_id="" password=""

    while (( $# )); do
        case "$1" in
            --profile) needs_value "$1" "${2:-}"; profile="$2"; shift ;;
            --apple-id) needs_value "$1" "${2:-}"; apple_id="$2"; shift ;;
            --team-id) needs_value "$1" "${2:-}"; team_id="$2"; shift ;;
            --password) needs_value "$1" "${2:-}"; password="$2"; shift ;;
            --key) needs_value "$1" "${2:-}"; OPT_KEY="$2"; shift ;;
            --key-id) needs_value "$1" "${2:-}"; OPT_KEY_ID="$2"; shift ;;
            --issuer) needs_value "$1" "${2:-}"; OPT_ISSUER="$2"; shift ;;
            --*=*) set -- "${1%%=*}" "${1#*=}" "${@:2}"; continue ;;
            *) die "unknown argument $1" "nidium help notary-setup" ;;
        esac
        shift
    done

    [[ -n "$profile" ]] || die "which name for the profile?" "--profile <name>, then nidium notarize --keychain-profile <name>"

    local args=("$profile")
    if [[ -n "$OPT_KEY" ]]; then
        [[ -n "${OPT_KEY_ID:-}" && -n "${OPT_ISSUER:-}" ]] || die "an API key needs --key-id and --issuer"
        args+=(--key "$OPT_KEY" --key-id "$OPT_KEY_ID" --issuer "$OPT_ISSUER")
    elif [[ -n "$apple_id" ]]; then
        [[ -n "$team_id" ]] || die "an Apple ID needs --team-id" "The team of the Developer ID: nidium doctor shows it."
        args+=(--apple-id "$apple_id" --team-id "$team_id")
        [[ -n "$password" ]] && args+=(--password "$password")
    else
        die "which credentials?" "--apple-id and --team-id, or --key, --key-id and --issuer: nidium help notary-setup"
    fi

    step "Saving the credentials of the notarization as \"$profile\" in the keychain"
    xcrun notarytool store-credentials "${args[@]}" || die "notarytool couldn't save them"
    ok "saved: nidium notarize --keychain-profile $profile"
}

cmd_doctor() {
    local problems=0

    while (( $# )); do
        case "$1" in
            --keychain-profile) needs_value "$1" "${2:-}"; OPT_PROFILE="$2"; shift ;;
            --keychain-profile=*) OPT_PROFILE="${1#*=}" ;;
            *) die "unknown argument $1" "nidium help doctor" ;;
        esac
        shift
    done

    step "nidium"
    cmd_version | sed 's/^/    /'
    if is_embedded; then
        ok "it can be copied into an application (nidium build)"
    else
        print -r -- "${C_ERR}✗${C_OFF} nidium build can't use it: its JavaScript is in its source tree (a build without NIDIUM_EMBED)"
        problems=1
    fi
    local in_path="$(whence -p nidium 2>/dev/null)"
    if [[ -n "$in_path" ]]; then
        ok "the nidium command: $in_path"
    else
        print -r -- "${C_WARN}-${C_OFF} nidium isn't in the PATH (nidium install-cli)"
    fi

    step "macOS $(sw_vers -productVersion)"

    step "Tools"
    local tool
    for tool in codesign hdiutil iconutil sips plutil xmllint ditto rsync spctl; do
        if whence -p "$tool" >/dev/null; then
            ok "$tool"
        else
            print -r -- "${C_ERR}✗${C_OFF} $tool"
            problems=1
        fi
    done
    if xcrun --find notarytool >/dev/null 2>&1 && xcrun --find stapler >/dev/null 2>&1; then
        ok "notarytool, stapler (xcode-select: $(xcode-select -p 2>/dev/null))"
    else
        print -r -- "${C_ERR}✗${C_OFF} notarytool and stapler: install Xcode's command line tools (xcode-select --install)"
        problems=1
    fi

    step "Signing identities"
    local identities="$(security find-identity -v -p codesigning 2>/dev/null | grep '"' )"
    if [[ -z "$identities" ]]; then
        print -r -- "${C_WARN}-${C_OFF} none: nidium build makes applications for this Mac only (ad hoc)"
    else
        print -r -- "$identities" | sed -E 's/^ *[0-9]+\) [0-9A-F]+ "(.*)"$/    \1/'
    fi
    if print -r -- "$identities" | grep -q "Developer ID Application"; then
        ok "a Developer ID Application identity: applications for every Mac"
    else
        print -r -- "${C_WARN}-${C_OFF} no \"Developer ID Application\" identity: to distribute, make one" \
                    "(developer.apple.com, Certificates; it needs the Apple Developer Program)"
    fi

    if [[ -n "${OPT_PROFILE:-}" ]]; then
        step "Notarization profile \"$OPT_PROFILE\""
        if xcrun notarytool history --keychain-profile "$OPT_PROFILE" >/dev/null 2>&1; then
            ok "Apple accepts its credentials"
        else
            print -r -- "${C_ERR}✗${C_OFF} it doesn't work: nidium notary-setup --profile $OPT_PROFILE"
            problems=1
        fi
    fi

    (( problems )) && die "something is missing" "What is above."
    ok "ready"
}

cmd_install_cli() {
    local dir="/usr/local/bin" force=0

    while (( $# )); do
        case "$1" in
            --dir) needs_value "$1" "${2:-}"; dir="$2"; shift ;;
            --dir=*) dir="${1#*=}" ;;
            --force) force=1 ;;
            *) die "unknown argument $1" "nidium help install-cli" ;;
        esac
        shift
    done

    dir="${dir:a}"
    local link="$dir/nidium"

    # A disk image, or the copy macOS runs a download from : the link would soon lead nowhere
    if [[ "$NIDIUM_BUNDLE" == (/Volumes/*|*/AppTranslocation/*) ]]; then
        die "this nidium runs from ${NIDIUM_BUNDLE:h}" "Move Nidium.app to /Applications first, then run install-cli from there."
    fi

    # Another nidium's link can be replaced, not a program that has its name
    if (( ! force )) && [[ -e "$link" || -L "$link" ]] \
        && [[ ! -L "$link" || "$(readlink "$link")" != */Contents/MacOS/nidium ]]; then
        die "$link is there, and isn't a link of nidium" "--force replaces it, --dir <directory> puts nidium elsewhere."
    fi

    if [[ ! -d "$dir" ]] && ! mkdir -p "$dir" 2>/dev/null || [[ ! -w "$dir" ]]; then
        die "$dir can't be written" "Run it as an administrator:" \
            "sudo \"$NIDIUM_EXECUTABLE\" install-cli${dir:+ --dir \"$dir\"}" \
            "or choose a directory of your PATH: --dir <directory>"
    fi

    ln -sfn "$NIDIUM_EXECUTABLE" "$link" || die "can't make $link"
    ok "$link -> $NIDIUM_EXECUTABLE"

    if [[ ":$PATH:" != *":$dir:"* ]]; then
        warn "$dir isn't in your PATH: add it (export PATH=\"$dir:\$PATH\" in ~/.zshrc)"
    fi
}
# }}}

# {{{ Main
COMMAND="${1:-help}"
(( $# )) && shift

# --help, anywhere (after the application, "nidium run" gives it to it)
if [[ "$COMMAND" == run ]]; then
    [[ "${1:-}" == (-h|--help) ]] && { help_run; exit 0; }
elif [[ "$COMMAND" != -* ]] && (( ${@[(I)(-h|--help)]} )); then
    help_for "$COMMAND"
    exit 0
fi

case "$COMMAND" in
    help | -h | --help) help_for "${1:-}" ;;
    version | --version) cmd_version ;;
    init) cmd_init "$@" ;;
    run) cmd_run "$@" ;;
    build) cmd_build "$@" ;;
    sign) cmd_sign "$@" ;;
    dmg) cmd_dmg "$@" ;;
    notarize) cmd_notarize "$@" ;;
    verify) cmd_verify "$@" ;;
    publish) cmd_publish "$@" ;;
    notary-setup) cmd_notary_setup "$@" ;;
    doctor) cmd_doctor "$@" ;;
    install-cli) cmd_install_cli "$@" ;;
    *) die "no command named \"$COMMAND\"" "nidium help lists them." ;;
esac
# }}}
