#!/bin/bash

# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Build V8 as one static library. Must be executed from its sources (fetch.sh).
#
# V8 is built by its own build files (GN), with the compiler and the C++ library of the
# system instead of the ones Chromium downloads : nidium and V8 must agree on the
# layout of what the headers of V8 have of the standard library. gn is built first,
# from its sources.
#
# There is a build directory for each configuration, out/release and out/debug.
# What nidium needs :
#   include, out/<configuration>/gen/include    the headers (the second has v8-gn.h :
#                                               what the library was built with, read
#                                               by the headers when V8_GN_HEADER is defined)
#   out/<configuration>/obj/libv8_monolith.a    V8, its platform, and what it is made
#                                               with (ICU and its data, abseil...)
#
# usage: build.sh [release|debug]

set -e

TOOLS=$(cd "$(dirname "$0")" && pwd -P)
SRC=$(pwd -P)
MODE=${1:-release}
OUT=out/$MODE

# The flags of the other dependencies are not wanted
unset CFLAGS CXXFLAGS CPPFLAGS LDFLAGS CC CXX

if [ ! -x gn/out/gn ]; then
    (
        cd gn
        # Without CXX its script wants the toolchain of Chromium, which it downloads
        CXX=clang++ python3 build/gen.py --no-last-commit-position --allow-warnings
        # What it makes from the history of its repository, which isn't there
        {
            echo '#ifndef OUT_LAST_COMMIT_POSITION_H_'
            echo '#define OUT_LAST_COMMIT_POSITION_H_'
            echo '#define LAST_COMMIT_POSITION_NUM 0'
            echo '#define LAST_COMMIT_POSITION "0"'
            echo '#endif'
        } > out/last_commit_position.h
        ninja -C out gn
    )
fi

# A header that uses size_t with what <new> declares of it : the C++ library of clang
# does, the one of GCC only has std::size_t there
header=third_party/partition_alloc/src/partition_alloc/internal_allocator_forward.h
grep -q '<cstddef>' $header || perl -pi -e 's/^#include <new>$/#include <cstddef>\n#include <new>/' $header

# What gclient writes from DEPS (gclient_gn_args), only read for Android
{
    ndk=$(sed -nE "s/^  'android_ndk_version': Str\('([^']*)'\),.*/\1/p" DEPS)
    echo "android_ndk_version = \"$ndk\""
    echo "checkout_src_internal = false"
} > build/config/gclient_args.gni

# The compiler : <base>/bin/clang++, and its runtime library in <base>/lib/clang/<version>
resource=$(clang -print-resource-dir)
clang_version=$(basename "$resource")
clang_base=$(cd "$resource/../../.." && pwd -P)
test -x "$clang_base/bin/clang++"

if [ "$(uname -s)" = "Linux" ]; then
    # A directory laid out as the clang of Chromium, made of links to the compiler of
    # the system :
    # - the build files look for its runtime library in lib/<target>/libclang_rt.builtins.a,
    #   and the one of a distribution is lib/linux/libclang_rt.builtins-<cpu>.a ;
    # - assembly files are compiled without the wrapper (cc.sh) : clang and clang++
    #   are scripts that go through it.
    builtins=$(clang --rtlib=compiler-rt -print-libgcc-file-name)
    test -f "$builtins"
    layout=$SRC/out/clang
    rtdir=$layout/lib/clang/$clang_version/lib/$(uname -m)-unknown-linux-gnu
    rm -rf "$layout"
    mkdir -p "$rtdir" "$layout/bin"
    ln -s "$builtins" "$rtdir/libclang_rt.builtins.a"
    for tool in "$clang_base"/bin/*; do
        name=$(basename "$tool")
        case $name in
            clang | clang++)
                printf '#!/bin/sh\nexec "%s" "%s" "$@"\n' "$TOOLS/cc.sh" "$tool" > "$layout/bin/$name"
                chmod +x "$layout/bin/$name"
                ;;
            *) ln -s "$tool" "$layout/bin/$name" ;;
        esac
    done
    clang_base=$layout
fi

mkdir -p "$OUT"
{
    if [ "$MODE" = "debug" ]; then
        # The checks of the API (a handle without scope, the wrong thread, the wrong
        # isolate...) and the verification of the heap
        echo 'is_debug = true'
        echo 'v8_enable_verify_heap = true'
        echo 'symbol_level = 1'
    else
        echo 'is_debug = false'
        echo 'symbol_level = 0'
    fi

    echo 'is_component_build = false'
    echo 'v8_monolithic = true'
    # The snapshot of the heap is in the library, not in a file beside the executable
    echo 'v8_use_external_startup_data = false'
    # v8-gn.h
    echo 'v8_generate_external_defines_header = true'

    # The toolchain of the system
    echo 'is_clang = true'
    echo "clang_base_path = \"$clang_base\""
    echo "clang_version = \"$clang_version\""
    echo 'clang_use_chrome_plugins = false'
    echo 'use_custom_libcxx = false'
    echo 'use_sysroot = false'
    echo 'treat_warnings_as_errors = false'
    echo 'fatal_linker_warnings = false'
    # The build files give options only the clang of Chromium has. The wrapper is
    # named with what it is made of : when it changes the commands do, and ninja
    # compiles everything again
    echo "cc_wrapper = \"env NIDIUM_CC=$(cksum < "$TOOLS/cc.sh" | cut -d' ' -f1) $TOOLS/cc.sh\""
    # No Rust : Temporal and the ICU4X implementations of Intl are crates
    echo 'enable_rust = false'
    echo 'v8_enable_temporal_support = false'
    echo 'v8_enable_ecma402_icu4x = false'
    # A generator that needs the libclang of Chromium : Torque does it without
    echo 'v8_use_metagen = false'

    # The allocator of Chromium must not replace malloc, nor the new of the C++ library
    echo 'use_allocator_shim = false'
    echo 'use_partition_alloc_as_malloc = false'

    # A buffer of the sandbox must be allocated in it : nidium gives V8 the memory of
    # its own objects (a mapped buffer of WebGPU, a file, a video frame) as it is.
    # Pointer compression stays (half the size of the heap).
    echo 'v8_enable_sandbox = false'

    # Intl, with the data of ICU in the library
    echo 'v8_enable_i18n_support = true'
    echo 'icu_use_data_file = false'

    # With v8-gn.h, gc-info.cc tests this define before anything includes it, and
    # doesn't compile. Without : an atomic read for each allocation of the C++ heap.
    echo 'cppgc_enable_object_section_gcinfo = false'

    echo 'v8_enable_fuzztest = false'

    if [ "$(uname -s)" = "Darwin" ]; then
        target="${MACOSX_DEPLOYMENT_TARGET:-11.0}"
        # What a debug build prints with std::format needs the C++ library of
        # macOS 13.3. Only the debug one: it's not what is distributed.
        if [ "$MODE" = "debug" ]; then
            target=$(printf '%s\n13.3\n' "$target" | sort -t. -k1,1n -k2,2n | tail -1)
        fi
        echo "mac_deployment_target = \"$target\""
        # Xcode has no lld
        echo 'use_lld = false'
    fi
} > "$OUT/args.gn"

gn/out/gn gen "$OUT" --script-executable=python3

ninja -C "$OUT" v8_monolith

test -f "$OUT/obj/libv8_monolith.a"
test -f "$OUT/gen/include/v8-gn.h"
