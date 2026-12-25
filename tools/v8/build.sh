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
# On Windows it runs in the bash of Git, in the environment of Visual Studio (vcvars64.bat) with its
# clang : the compiler is clang-cl, the C++ library the one of Microsoft, the C one is linked statically
# (/MT, as the build files do without components), and the library is obj/v8_monolith.lib.
#
# usage: build.sh [release|debug|ios|ios-sim]
#
# ios and ios-sim : a release build for the devices and the simulator of iOS (arm64), which
# compiles nothing to machine code at run time (jitless : an application of the App Store
# may not make memory executable), without WebAssembly (which needs it).

set -e

TOOLS=$(cd "$(dirname "$0")" && pwd -P)
SRC=$(pwd -P)
MODE=${1:-release}
OUT=out/$MODE

# The flags of the other dependencies are not wanted
unset CFLAGS CXXFLAGS CPPFLAGS LDFLAGS CC CXX

PYTHON=python3
WINDOWS=
case $(uname -s) in
    MINGW* | MSYS*)
        WINDOWS=1
        # "python3" is the one that opens the store of Windows
        PYTHON=python
        [ -n "$VSINSTALLDIR" ] && [ -n "$WindowsSDKVersion" ] || {
            echo "build.sh : run it in the environment of Visual Studio (vcvars64.bat)" >&2
            exit 1
        }
        # Before the tools of Git, which have a "link" too
        PATH="$(cygpath -u "$VCToolsInstallDir")bin/HostX64/x64:$PATH"
        # The Visual Studio that is installed, not the archive of Google
        export DEPOT_TOOLS_WIN_TOOLCHAIN=0
        export GYP_MSVS_OVERRIDE_PATH="${VSINSTALLDIR%\\}"
        # (what its scripts look for it with : they don't know the directory of the Build Tools)
        export vs2026_install="$GYP_MSVS_OVERRIDE_PATH"
        export WINDOWSSDKDIR="${WindowsSdkDir%\\}"
        ;;
esac

if [ ! -x gn/out/gn ]; then
    (
        cd gn
        # Without CXX its script wants the toolchain of Chromium, which it downloads
        # (on Windows it's the compiler of Visual Studio)
        [ -n "$WINDOWS" ] || export CXX=clang++
        $PYTHON build/gen.py --no-last-commit-position --allow-warnings
        # What it makes from the history of its repository, which isn't there
        {
            echo '#ifndef OUT_LAST_COMMIT_POSITION_H_'
            echo '#define OUT_LAST_COMMIT_POSITION_H_'
            echo '#define LAST_COMMIT_POSITION_NUM 0'
            echo '#define LAST_COMMIT_POSITION "0"'
            echo '#endif'
        } > out/last_commit_position.h
        ninja -C out gn${WINDOWS:+.exe}
    )
fi

# Changes to the sources of V8, made once : the line that was changed, or the one to change.
# Neither (V8 was updated) stops the build, instead of building without the change.
# usage: change <file> <what is there once changed> <perl expression that changes it>
change() {
    if grep -qF -- "$2" "$1"; then
        return
    fi
    perl -0pi -e "$3" "$1"
    if ! grep -qF -- "$2" "$1"; then
        echo "build.sh : $1 isn't what was expected, the change doesn't apply" >&2
        exit 1
    fi
}

# A header that uses size_t with what <new> declares of it : the C++ library of clang
# does, the one of GCC only has std::size_t there
change third_party/partition_alloc/src/partition_alloc/internal_allocator_forward.h \
    '#include <cstddef>' 's/^#include <new>$/#include <cstddef>\n#include <new>/m'

# The tools made for the Mac while building for iOS are linked with lld, which Xcode doesn't
# have : with its linker, as the build for the Mac is
change build/toolchain/mac/BUILD.gn 'use_lld = false  # nidium' \
    's/^(\s*)use_lld = (true|false)$/$1use_lld = false  # nidium/m'

# A monolithic V8 is compiled with the visibility of its symbols by default (all of them, its
# internals too). Hidden, as the other builds : with v8_expose_public_symbols (below), only its
# API is visible (V8_EXPORT), and the executables of nidium export that (cmake/exports), not
# 100,000 symbols of v8::internal that the linker would then have to keep (as Electron does)
change gni/v8.gni '(v8_enable_backtrace)) {  # nidium' \
    's/\(v8_enable_backtrace \|\| v8_monolithic\)\) \{/(v8_enable_backtrace)) {  # nidium/'

# The data of ICU (what Intl formats with) : the one Chromium has for iOS everywhere, 6.3 MB
# instead of 10.7 (fewer languages, no dictionary of the words of Chinese and Japanese)
change third_party/icu/BUILD.gn 'data_dir = "ios"  # nidium' \
    's/\} else \{\n  data_dir = "common"\n\}/} else {\n  data_dir = "ios"  # nidium\n}/'

if [ -n "$WINDOWS" ]; then
    # The SDK that is installed, instead of the one of Chromium
    sdk=${WindowsSDKVersion%\\}
    change build/vs_toolchain.py "SDK_VERSION = '$sdk'" "s/^SDK_VERSION = '[0-9.]+'/SDK_VERSION = '$sdk'/m"
    change build/toolchain/win/setup_toolchain.py "SDK_VERSION = '$sdk'" \
        "s/^SDK_VERSION = '[0-9.]+'/SDK_VERSION = '$sdk'/m"
    # and its last version of Windows : one the headers don't know counts for none, the oldest
    ntddi=$(sed -nE 's/^#define (NTDDI_WIN1[01]_[A-Z0-9]+) .*/\1/p' "$(cygpath -u "$WindowsSdkDir")Include/$sdk/shared/sdkddkver.h" | tail -1)
    [ -n "$ntddi" ] || { echo "build.sh : no version of Windows in sdkddkver.h" >&2; exit 1; }
    change build/config/win/BUILD.gn "NTDDI_VERSION=$ntddi" "s/NTDDI_VERSION=NTDDI_\w+/NTDDI_VERSION=$ntddi/g"
    # A library of the debugging tools, copied beside what is built : not needed, and not installed by default
    change build/vs_toolchain.py "('dbghelp.dll', True)" "s/\('dbghelp\.dll', False\)/('dbghelp.dll', True)/"
    # How the debugger of Visual Studio shows the classes of abseil : files of Chromium that aren't fetched
    perl -0pi -e 's/^.*tools\/win\/DebugVisualizers.*\n//mg' third_party/abseil-cpp/BUILD.gn
    # The time gclient writes, for the date in the executables
    mkdir -p build/util && echo 1700000000 > build/util/LASTCHANGE.committime
    # An option only the clang of Chromium has (cc.sh drops it elsewhere : no script can wrap the compiler here)
    perl -0pi -e 's/^.*fdiagnostics-show-inlining-chain.*\n//mg' build/config/compiler/BUILD.gn
fi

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
if [ -n "$WINDOWS" ]; then
    clang_version=${clang_version##*\\}
    # The short form of the path : the options for the linker aren't quoted, and there are spaces in "Program Files"
    clang_base=$(cygpath -ms "$clang_base")
fi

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

if [ "$(uname -s)" = "Darwin" ] && [[ $MODE == ios* ]]; then
    # For iOS the build files archive with llvm-ar, which Xcode doesn't have : the clang
    # of Xcode, and the llvm-ar of an LLVM (brew install llvm, or NIDIUM_LLVM_AR)
    llvm_ar=${NIDIUM_LLVM_AR:-$(command -v llvm-ar || echo /opt/homebrew/opt/llvm/bin/llvm-ar)}
    if [ ! -x "$llvm_ar" ]; then
        echo "V8 for iOS needs llvm-ar : brew install llvm, or NIDIUM_LLVM_AR=/path/to/llvm-ar" >&2
        exit 1
    fi
    layout=$SRC/out/clang-xcode
    rm -rf "$layout"
    mkdir -p "$layout/bin"
    for tool in "$clang_base"/bin/*; do
        ln -s "$tool" "$layout/bin/$(basename "$tool")"
    done
    ln -sf "$llvm_ar" "$layout/bin/llvm-ar"
    ln -s "$clang_base/lib" "$layout/lib"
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

    case $MODE in
        ios | ios-sim)
            echo 'target_os = "ios"'
            echo 'target_cpu = "arm64"'
            if [ "$MODE" = "ios" ]; then
                echo 'target_environment = "device"'
            else
                echo 'target_environment = "simulator"'
            fi
            echo "ios_deployment_target = \"${IPHONEOS_DEPLOYMENT_TARGET:-18.0}\""
            # A library, not an application : nothing to sign
            echo 'ios_enable_code_signing = false'
            # Ignition only : no Sparkplug, Maglev nor Turbofan, nothing made executable
            echo 'v8_jitless = true'
            echo 'v8_enable_sparkplug = false'
            echo 'v8_enable_maglev = false'
            echo 'v8_enable_turbofan = false'
            echo 'v8_enable_webassembly = false'
            # Not the lite mode V8's build gives iOS without Blink : without it the JS is 10% faster for
            # the same heap (notes/bindings.md, measured on an iPhone)
            echo 'v8_enable_lite_mode = false'
            # The cage of the compressed pointers reserves 4 GB of addresses at once, which iOS
            # refuses to an application without the entitlement of extended addressing,
            echo 'v8_enable_pointer_compression = false'
            # and so does the cage of the C++ heap (cppgc)
            echo 'cppgc_enable_caged_heap = false'
            ;;
    esac

    echo 'is_component_build = false'
    echo 'v8_monolithic = true'
    # Its API visible (V8_EXPORT), what native modules call : the rest is hidden (see gni/v8.gni)
    echo 'v8_expose_public_symbols = true'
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
    # The tools made for the machine that builds (mksnapshot, torque) when it isn't the target
    echo 'use_custom_libcxx_for_host = false'
    echo 'use_sysroot = false'
    echo 'treat_warnings_as_errors = false'
    echo 'fatal_linker_warnings = false'
    # The build files give options only the clang of Chromium has. The wrapper is
    # named with what it is made of : when it changes the commands do, and ninja
    # compiles everything again
    [ -n "$WINDOWS" ] || echo "cc_wrapper = \"env NIDIUM_CC=$(cksum < "$TOOLS/cc.sh" | cut -d' ' -f1) $TOOLS/cc.sh\""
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

gn/out/gn gen "$OUT" --script-executable=$PYTHON

# Some of its files take more than a GB to compile : as many jobs as there are 2 GB of memory, at most
# one per processor (a machine of 15 GB and 17 processors stopped with the compilers killed)
if [ -r /proc/meminfo ]; then
    memory=$(awk '/MemTotal/ { print int($2 / 1048576) }' /proc/meminfo)
else
    memory=$(( $(sysctl -n hw.memsize) / 1073741824 ))
fi
jobs=$(( memory / 2 ))
processors=$(getconf _NPROCESSORS_ONLN)
[ "$jobs" -gt "$processors" ] && jobs=$processors
[ "$jobs" -lt 1 ] && jobs=1

ninja -C "$OUT" -j "${NIDIUM_V8_JOBS:-$jobs}" v8_monolith

if [ -n "$WINDOWS" ]; then
    test -f "$OUT/obj/v8_monolith.lib"
else
    test -f "$OUT/obj/libv8_monolith.a"
fi
test -f "$OUT/gen/include/v8-gn.h"
