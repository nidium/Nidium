#!/bin/sh

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# What builds the nidium that is released for Linux, in a container of Ubuntu 22.04 (as root) :
#
#   docker run -it -v $PWD:/src ubuntu:22.04
#   sh /src/tools/ci/linux-env.sh && . ~/.cargo/env && export CC=clang CXX=clang++
#
# An executable runs with the glibc it was linked with and the ones after it : 22.04 has
# the 2.35, so what is built there runs on the distributions of 2022 and later (Debian 12,
# Ubuntu 22.04, Fedora 36...). The compilers aren't the ones of that distribution, which are
# too old : clang comes from apt.llvm.org, rustc from rustup, cmake from pip. The C++ library
# is the one of GCC 12, and it's linked in the executables. python3-venv is for the tests
# server, gdb for the stack of what crashes (stack-on-crash.sh).

set -e

LLVM=21
# Not the last one : the dependencies the CI keeps are the ones of a compiler (build.yml), and the day
# of a new Rust it built them all again, V8 included
RUST=1.100.1

export DEBIAN_FRONTEND=noninteractive
apt-get update -q
apt-get install -y -q --no-install-recommends \
    ca-certificates curl wget gnupg lsb-release software-properties-common git zstd file xxd m4 nasm \
    build-essential gcc-12 g++-12 libstdc++-12-dev ninja-build python3 python3-pip pkg-config \
    libgtk-3-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev \
    libxtst-dev libxkbcommon-dev libwayland-dev libdecor-0-dev libfontconfig-dev libfreetype-dev \
    libgl-dev libegl-dev libgles-dev libdrm-dev libgbm-dev libasound2-dev libpulse-dev libffi-dev \
    xvfb xauth libgl1-mesa-dri python3-venv gdb

wget -q -O /tmp/llvm.sh https://apt.llvm.org/llvm.sh
sh -c "bash /tmp/llvm.sh $LLVM" > /tmp/llvm.log 2>&1 || { tail -20 /tmp/llvm.log; exit 1; }
apt-get install -y -q --no-install-recommends libclang-$LLVM-dev lld-$LLVM llvm-$LLVM
for tool in clang clang++ lld ld.lld llvm-ar llvm-nm llvm-objcopy llvm-objdump llvm-strip llvm-ranlib \
            llvm-symbolizer llvm-config; do
    [ -e /usr/bin/$tool-$LLVM ] && ln -sf /usr/bin/$tool-$LLVM /usr/local/bin/$tool
done

pip3 install -q cmake

curl -sSf https://sh.rustup.rs | sh -s -- -y --profile minimal --default-toolchain $RUST > /tmp/rustup.log 2>&1 || { tail -20 /tmp/rustup.log; exit 1; }

# The tests don't run as root : nidium can change its user (process.setOwner()), and root really does
id ci > /dev/null 2>&1 || useradd -m ci

ldd --version | head -1
clang --version | head -1
"$HOME/.cargo/bin/rustc" --version
cmake --version | head -1
