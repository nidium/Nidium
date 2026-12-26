---
title: Building from the sources
description: "Building nidium"
---

# Building from the sources

nidium is built with [CMake](https://cmake.org). The build needs about 4GB of disk space (6GB on Windows). A build from scratch takes from 5 minutes to an hour, depending on the speed of your computer.

## macOS dependencies

Building nidium on macOS (Apple Silicon) requires Xcode, CMake 3.25 or later, Ninja, Python 3, git and Rust.
Builds for iOS also need LLVM and rustup: see [An application for iOS](../getting-started/ios.md).

```bash
$ brew install cmake ninja rust
```

## GNU/Linux dependencies

nidium is built with clang, and was checked on Ubuntu 22.04 and 26.04 (arm64 and x86_64). On a **debian** based
system:

```bash
$ apt-get install build-essential clang lld llvm libclang-dev cmake ninja-build python3 pkg-config git curl m4 nasm rustc cargo \
    libgtk-3-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxtst-dev \
    libxkbcommon-dev libwayland-dev libdecor-0-dev libfontconfig-dev libfreetype-dev libgl-dev libegl-dev libgles-dev \
    libdrm-dev libgbm-dev libasound2-dev libpulse-dev libffi-dev
$ export CC=clang CXX=clang++ PATH=$HOME/.cargo/bin:$PATH
```

The executable is then `bin/nidium`.

### An executable for other systems

The executable contains nidium's dependencies: the JavaScript engine, Skia, FFmpeg, OpenSSL, the image decoders,
the C++ library. It needs the C library, GTK 3 (with GLib), fontconfig, FreeType and OpenGL (`libGL`) from the
system, which a desktop has, and loads other libraries when it needs them: X11 or Wayland, PulseAudio or ALSA, ICU
(any version, to break text in lines), libnotify.

An executable runs with the C library it was built with or a later version, but not with an earlier one. Releases
are therefore built on an old distribution, Ubuntu 22.04 (glibc 2.35), with newer compilers than its own:
`tools/ci/linux-env.sh` installs them in a container, and `tools/ci/linux-distro-test.sh` runs the result in a
container of another distribution.

## Windows dependencies

nidium is built on Windows 11, x64, with clang. It needs:

- Visual Studio 2026, or its Build Tools, with "Desktop development with C++", "C++ Clang tools for Windows" and the Windows 11 SDK
- CMake 3.25 or later, Ninja, Python 3, Rust and [NASM](https://www.nasm.us)
- [Git for Windows](https://gitforwindows.org), whose shell also builds some of the libraries. Turn off its conversion of line endings
  before you clone: `git config --global core.autocrlf false`
- a Perl for Windows, for OpenSSL: [Strawberry Perl](https://strawberryperl.com), or the `ucrt64` one of MSYS2

Build in the "x64 Native Tools Command Prompt" of Visual Studio, with its clang first in the `PATH`:

```bat
git clone --recursive https://github.com/nidium/Nidium.git
cd Nidium
set PATH=%VCINSTALLDIR%Tools\Llvm\x64\bin;%PATH%
cmake --preset windows
cmake --build --preset windows
bin\nidium.exe
```

nidium-server isn't available on Windows.

## Building

On macOS and Linux (the commands for Windows are above):

```bash
$ git clone --recursive https://github.com/nidium/Nidium.git
$ cd Nidium
$ cmake --preset release
$ cmake --build --preset release
$ ./bin/nidium.app/Contents/MacOS/nidium     # macOS
$ ./bin/nidium                               # Linux
```

The first `cmake` command downloads and builds the third-party libraries in `build/deps` (the first time only). The second one builds nidium.

See nidium's `README.md` for the build presets and options.
