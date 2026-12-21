---
title: Building from the sources
description: "Building nidium"
---

# Building from the sources

nidium is built with [CMake](https://cmake.org). In order to build it you need about 4GB of disk space. A build from scratch takes from 5 minutes to an hour, depending on the speed of your computer.

## macOS dependencies

Building nidium on macOS (Apple Silicon) requires Xcode, CMake 3.25 or later, Ninja, Python 3, git and Rust.
Builds for iOS also need LLVM and rustup: see [An application for iOS](../getting-started/ios.md).

```bash
$ brew install cmake ninja rust
```

## GNU/Linux dependencies

nidium is built with clang, and was checked on Ubuntu 22.04 and 26.04 (arm64 and x86_64). On a **debian** based system :

```bash
$ apt-get install build-essential clang lld llvm libclang-dev cmake ninja-build python3 pkg-config git curl m4 nasm rustc cargo \
    libgtk-3-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxtst-dev \
    libxkbcommon-dev libwayland-dev libdecor-0-dev libfontconfig-dev libfreetype-dev libgl-dev libegl-dev libgles-dev \
    libdrm-dev libgbm-dev libasound2-dev libpulse-dev libffi-dev
$ export CC=clang CXX=clang++ PATH=$HOME/.cargo/bin:$PATH
```

The executable is then `bin/nidium`.

### An executable for other systems

What nidium is made of is in the executable: the JavaScript engine, Skia, FFmpeg, OpenSSL, the image decoders, the
C++ library. It asks the system for the C library, GTK 3 (with GLib), fontconfig, FreeType and OpenGL (`libGL`),
which a desktop has, and loads the others when it needs them: X11 or Wayland, PulseAudio or ALSA, ICU (any
version, to break text in lines), libnotify.

An executable runs with the C library it was built with and the later ones, not the earlier. The one of a
release is therefore built on an old distribution, Ubuntu 22.04 (glibc 2.35), with compilers that are not the
ones it has: `tools/ci/linux-env.sh` installs them in a container, and `tools/ci/linux-distro-test.sh` runs the
result in the container of another distribution.

## Building

```bash
$ git clone --recursive https://github.com/nidium/Nidium.git
$ cd Nidium
$ cmake --preset release
$ cmake --build --preset release
$ ./bin/nidium.app/Contents/MacOS/nidium     # macOS
$ ./bin/nidium                               # Linux
```

The first `cmake` command downloads and builds the third-party libraries in `build/deps` (the first time only), the second one builds nidium.

See the `README.md` of nidium for the presets and the options of the build.
