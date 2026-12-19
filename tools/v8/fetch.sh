#!/bin/sh

# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# V8 has no archive : its sources are fetched with git, at a commit, in the current
# directory, with what its build needs of the other repositories its DEPS file names, at
# the commits it gives. No depot_tools, no gclient, and none of the toolchains DEPS
# downloads (clang, Rust, a sysroot) : build.sh uses the compiler of the system.
#
# gn, which V8 is built with, is fetched too, at the revision DEPS asks for, in "gn" :
# build.sh builds it.
#
# usage: fetch.sh COMMIT

set -e

COMMIT=$1
CHROMIUM=https://chromium.googlesource.com

# get DIR URL COMMIT [sparse-checkout patterns : what is checked out, everything without any]
get() {
    dir=$1 url=$2 commit=$3
    shift 3
    mkdir -p "$dir"
    (
        cd "$dir"
        git init --quiet
        if [ $# -gt 0 ]; then
            git sparse-checkout set --no-cone "$@"
        fi
        # A server that doesn't filter sends everything, which only takes longer
        git fetch --quiet --depth 1 --filter=blob:none "$url" "$commit"
        git checkout --quiet FETCH_HEAD
        [ "$(git rev-parse HEAD)" = "$commit" ] || { echo "$dir isn't at $commit" >&2; exit 1; }
        rm -rf .git
    )
}

# The commit DEPS gives for a path, written one of two ways :
#   'build':
#     Var('chromium_url') + '/chromium/src/build.git' + '@' + '<commit>',
#   'third_party/abseil-cpp': {
#     'url': Var('chromium_url') + '/chromium/src/third_party/abseil-cpp.git' + '@' + '<commit>',
# dep PATH : prints "URL COMMIT"
dep() {
    line=$(grep -A2 "^  '$1':" DEPS | grep "Var('chromium_url')" | head -1)
    path=$(echo "$line" | sed -nE "s/.*Var\('chromium_url'\) \+ '([^'@]*)@?'.*/\1/p")
    commit=$(echo "$line" | sed -E "s/.*'([0-9a-f]{40})'.*/\1/")
    if [ ${#commit} -ne 40 ]; then
        # ...git@' + Var('partition_alloc_version')
        var=$(echo "$line" | sed -nE "s/.*@' \+ Var\('([a-z_]+)'\).*/\1/p")
        [ -n "$var" ] && commit=$(sed -nE "s/^  '$var': '([0-9a-f]{40})',.*/\1/p" DEPS)
    fi
    [ ${#commit} -eq 40 ] && [ -n "$path" ] || { echo "No commit for $1 in DEPS" >&2; exit 1; }
    echo "$CHROMIUM$path $commit"
}

# Without the tests of the engine (300 MB) but their build files, which gn reads
get . $CHROMIUM/v8/v8.git "$COMMIT" '/*' '!/test/' '/test/**/BUILD.gn' '/test/**/*.gni' \
    '/test/torque/'

# What a build of v8_monolith reads : the build files of Chromium, and the libraries V8
# is made with. ICU is the biggest (its data for every locale).
for path in build buildtools tools/clang \
            third_party/abseil-cpp third_party/dragonbox/src third_party/fast_float/src \
            third_party/fp16/src third_party/googletest/src third_party/highway/src \
            third_party/icu third_party/jinja2 third_party/llvm-libc/src third_party/markupsafe \
            third_party/partition_alloc third_party/simdutf third_party/zlib; do
    found=$(dep "$path")
    set -- $found
    rm -rf "$path"
    get "$path" "$1" "$2"
done

# gn : 'gn_version': 'git_revision:<commit>'
commit=$(sed -nE "s/^  'gn_version': 'git_revision:([0-9a-f]{40})',.*/\1/p" DEPS)
[ ${#commit} -eq 40 ] || { echo "No revision of gn in DEPS" >&2; exit 1; }
rm -rf gn
get gn https://gn.googlesource.com/gn "$commit"
