#!/bin/bash

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Build SpiderMonkey. Must be executed from its sources.
#
# There is a build directory for each configuration, obj-release and obj-debug. What
# is needed by nidium is copied in its "nidium" directory.
#
# usage: build.sh [release|release-perf|debug]
#
# release-perf is release, with what tells a profiler the names of the compiled code (IONPERF)
#
# NIDIUM_ICU_LOCALES : the languages of the data of ICU ("en,fr,de"), all of them without it
# (see icudata.sh)
# NIDIUM_MOZJS_OPTIONS : more options of configure, after the ones of this script (which they
# override) : the target (iOS), the portable baseline interpreter (cmake/Dependencies.cmake)

set -e

TOOLS=$(cd "$(dirname "$0")" && pwd -P)
SRC=$(pwd -P)
OBJ=obj-${1:-release}

{
    echo "mk_add_options MOZ_OBJDIR=$SRC/$OBJ"
    echo "ac_add_options --enable-project=js"
    echo "ac_add_options --disable-shared-js"
    echo "ac_add_options --disable-jemalloc"
    echo "ac_add_options --disable-tests"
    # Don't download any toolchain
    echo "ac_add_options --disable-bootstrap"
    echo "ac_add_options --enable-ctypes"
    # ctypes needs NSPR to load libraries, prlink.h replaces it
    echo "export CXXFLAGS=\"-I$TOOLS\""

    if [ "$1" = "debug" ]; then
        echo "ac_add_options --enable-debug"
        echo "ac_add_options --disable-optimize"
    else
        echo "ac_add_options --disable-debug"
        echo "ac_add_options --disable-debug-symbols"
        echo "ac_add_options --enable-optimize"
    fi

    if [ "$1" = "release-perf" ]; then
        echo "ac_add_options --enable-jitdump"
    fi

    if [ "$(uname -s)" = "Darwin" ] && [ -z "$NIDIUM_IOS_SDK" ]; then
        echo "ac_add_options --enable-macos-target=${MACOSX_DEPLOYMENT_TARGET:-11.0}"
    fi

    for option in $NIDIUM_MOZJS_OPTIONS; do
        echo "ac_add_options $option"
    done
} > mozconfig.nidium

# The flags of the other dependencies are not wanted
unset CFLAGS CXXFLAGS CPPFLAGS LDFLAGS CC CXX

export MOZCONFIG=$SRC/mozconfig.nidium
# Instead of ~/.mozbuild
export MOZBUILD_STATE_PATH=$SRC/.mozbuild
# Don't install python packages from the network
export MACH_BUILD_PYTHON_NATIVE_PACKAGE_SOURCE=none
export DISABLE_TELEMETRY=1
export MOZ_NOSPAM=1

mkdir -p "$MOZBUILD_STATE_PATH"

"$TOOLS/icudata.sh" "${NIDIUM_ICU_LOCALES:-all}"

python3 ./mach --no-interactive build

OUT=$SRC/$OBJ/nidium
rm -rf "$OUT" && mkdir -p "$OUT"

cp "$OBJ/js/src/build/libjs_static.a" "$OUT"
# The name of the directory depends on the target and on the kind of build
cp "$OBJ"/*/{release,debug}/libjsrust.a "$OUT" 2> /dev/null || true
test -f "$OUT/libjsrust.a"

# There is no library for the support code of mozilla (mozglue, mfbt, ...) : use the
# objects linked with the JS shell
(cd "$OBJ/js/src/shell" && grep '^\.\./\.\./\.\./' js.list | xargs ar rcs "$OUT/libmozglue.a")

# js-config.h is supposed to contain everything that has an effect on the public
# headers, but some defines are missing. Without them, the layout of some classes
# (CompileOptions, AutoCheckCannotGC, ...) isn't the same in nidium and SpiderMonkey.
{
    echo '#ifndef nidium_js_config_h__'
    echo '#define nidium_js_config_h__'
    cat "$OBJ/js/src/js-config.h"
    grep -E '^#define (ENABLE_[A-Z0-9_]+|JS_JITSPEW|MOZ_DIAGNOSTIC_ASSERT_ENABLED)\b' \
        "$OBJ/js/src/js-confdefs.h" | while read -r define name value; do
        printf '#ifndef %s\n%s %s %s\n#endif\n' "$name" "$define" "$name" "$value"
    done
    echo '#endif'
} > "$OUT/js-config.h"
