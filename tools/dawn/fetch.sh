#!/bin/sh

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Dawn (WebGPU) has no release and no archive : its sources are fetched with git, at a
# commit, in the current directory, with the few third party sources its CMake build
# needs for the Metal backend, at the commits its DEPS file gives. The mirror on GitHub
# doesn't have the branches of the releases of Chrome.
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

# Without the tests : 380 MB of shaders and their expected translations
get . https://dawn.googlesource.com/dawn "$COMMIT" '/*' '!/test/' '!/webgpu-cts/' '!/third_party/gn/'

# 'third_party/abseil-cpp': { 'url': '{chromium_git}/chromium/src/third_party/abseil-cpp@<commit>',
for dep in abseil-cpp jinja2 markupsafe spirv-headers/src webgpu-headers/src; do
    line=$(grep -A1 "^  'third_party/$dep': {" DEPS | grep "'url':")
    path=$(echo "$line" | sed -E "s/.*\{chromium_git\}([^@]*)@.*/\1/")
    commit=$(echo "$line" | sed -E "s/.*@([0-9a-f]{40}).*/\1/")
    [ ${#commit} -eq 40 ] || { echo "No commit for third_party/$dep in DEPS" >&2; exit 1; }
    rm -rf "third_party/$dep"
    get "third_party/$dep" "$CHROMIUM$path" "$commit"
done

# The specification, for its IDL : what the bindings of nidium are generated from
# (tools/webgpu), with the description Dawn has of its own API (src/dawn/dawn.json)
line=$(grep -A1 "^  'third_party/gpuweb': {" DEPS | grep "'url':")
commit=$(echo "$line" | sed -E "s/.*@([0-9a-f]{40}).*/\1/")
[ ${#commit} -eq 40 ] || { echo "No commit for third_party/gpuweb in DEPS" >&2; exit 1; }
rm -rf third_party/gpuweb
get third_party/gpuweb "$CHROMIUM/external/github.com/gpuweb/gpuweb" "$commit" '/webgpu.idl' '/LICENSE.md'
