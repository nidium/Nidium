---
description: Building nidium
---

nidium is built with [CMake](https://cmake.org). In order to build it you need about 4GB of disk space. A build from scratch takes from 5 minutes to an hour, depending on the speed of your computer.

## macOS dependencies

Building nidium on macOS (Apple Silicon) requires Xcode, CMake 3.25 or later, Ninja, Python 3, Rust and cbindgen :

```bash
$ brew install cmake ninja rust cbindgen
```

## GNU/Linux dependencies

nidium was not built on GNU/Linux since its dependencies were updated, expect some work. On a **debian** based system you should need the following dependencies :

```bash
$ apt-get install git cmake ninja-build clang make patch curl python3 pkg-config cargo cbindgen nasm libgtk-3-dev libnotify-dev libx11-dev libgl-dev libfontconfig1-dev libfreetype-dev libasound2-dev
```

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
