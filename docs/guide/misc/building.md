---
title: Building from the sources
description: "Building nidium"
---

# Building from the sources

nidium is built with [CMake](https://cmake.org). In order to build it you need about 4GB of disk space. A build from scratch takes from 5 minutes to an hour, depending on the speed of your computer.

## macOS dependencies

Building nidium on macOS (Apple Silicon) requires Xcode, CMake 3.25 or later, Ninja, Python 3, Rust and cbindgen :

```bash
$ brew install cmake ninja rust cbindgen
```

## GNU/Linux dependencies

nidium is built with clang, and was checked on Ubuntu 26.04 (arm64). On a **debian** based system :

```bash
$ apt-get install build-essential clang lld llvm libclang-dev cmake ninja-build python3 pkg-config git curl m4 rustc cargo \
    libgtk-3-dev libnotify-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxtst-dev \
    libxkbcommon-dev libfontconfig-dev libfreetype-dev libgl-dev libegl-dev libgles-dev libdrm-dev libgbm-dev libasound2-dev \
    libpulse-dev libpng-dev libjpeg-dev libwebp-dev
$ cargo install cbindgen
$ export CC=clang CXX=clang++ PATH=$HOME/.cargo/bin:$PATH
```

The executables are then `bin/nidium` and `bin/nidium-server`.

## Building

```bash
$ git clone --recursive https://github.com/nidium/Nidium.git
$ cd Nidium
$ cmake --preset release
$ cmake --build --preset release
$ ./bin/nidium.app/Contents/MacOS/nidium
```

The first command downloads and builds the third-party libraries in `build/deps` (the first time only), the second one builds `bin/nidium.app` and `bin/nidium-server`.

See the `README.md` of nidium for the presets and the options of the build.
