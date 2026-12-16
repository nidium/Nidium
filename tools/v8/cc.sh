#!/bin/sh

# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# The build files of Chromium give the compiler options only its own clang has (it is
# built from the head of LLVM) : the compiler of the system stops on them. This is the
# "cc_wrapper" of the build of V8 (build.sh) : it runs the command it is given without
# these options, which are about diagnostics and what the sanitizers assume.
#
# One more is dropped, about who links : relocations in a compact format (CREL) that
# only lld reads, which the build files ask for on Linux. The library is linked in
# nidium by the linker of the system.
#
# usage: cc.sh COMPILER ARGUMENT...

first=1
for arg; do
    if [ $first = 1 ]; then
        set --
        first=0
    fi
    case $arg in
        -fdiagnostics-show-inlining-chain | -fno-lifetime-dse | \
        -fsanitize-ignore-for-ubsan-feature=* | \
        -Wa,--crel,--allow-experimental-crel) ;;
        *) set -- "$@" "$arg" ;;
    esac
done

exec "$@"
