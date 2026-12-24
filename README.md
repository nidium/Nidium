<p align="center"><img src="https://github.com/nidium/Nidium/raw/master/resources/icons/nidium.iconset/nidium_128x128.png" /><br /><strong>nidium</strong><br /><a href="https://travis-ci.org/nidium/Nidium"><img src="https://travis-ci.org/nidium/Nidium.svg?branch=master" /></a><p>

## Introduction

nidium is an ongoing effort for a general purpose rendering engine to create apps and games that run on both desktop and mobile. The same core also builds **nidium-server**, a headless runtime for scripts, which isn't released for now.

nidium helps you create graphical software with Javascript. It's **not** a NodeJS, QT, Chromium, or WebKit derivative. It has been designed from scratch and has a small codebase written in C++.

It leverages the combination of **Skia** Graphics and the **V8** JavaScript engine, both from Google, together with many more awesome libraries.

It supports various common and well known APIs such as:

* **WebGL**
* **Canvas 2D Context**
* **WebSocket** (client & server)
* **ES modules** (`import`, npm packages)

And some other non standard:

* **UDP/TCP Socket** (client & server)
* **HTTP** (client & server)
* **File access**
* **Threading**
* **Threaded Audio**
* **Videos**
* **Fragment shader on 2D canvas**
* **Local Key/Value database**

It can seamlessly run various JavaScript libraries like Three.JS, PixiJS, Phaser (and probably a lot more without much modification).

## What problem(s) is nidium trying to solve

To put it simply, nidium aims to expose something close to web technology but in an easily hackable environment.

We're not trying to copy the Web. Think of it as a sandbox where you can quickly prototype new things, without any dependency to blink/webkit (e.g. like Electron does). This allows us to add various optimizations and non standard things. Moreover, nidium is one executable, statically linked with all of its dependencies: about 67 MB on macOS (25 MB compressed).

Also, nidium aims to target a large spectrum of devices and our short term goal is to run it on low-power devices (mobile, rpi, ...)


## Work in progress

nidium is still a **work in progress** and several key features are missing:

* App distribution (create actual app out of nidium)
* Microsoft Windows support
* Good documentation

## Layout engine

nidium ships with its own layout engine. That is, every element has its own memory buffer (retained mode), pretty similar to HTML elements.

The layout engine allows several "layout" operations to be made on each element (relative position, opacity, drag'n'drop, margin, scrolling, overflow, and so on).

On top of it, an NML file gets a standard DOM with CSS, enough to run [Vue.js](https://github.com/vuejs/vue), [React](https://github.com/facebook/react) and similar frameworks (Preact, Solid, Svelte) unmodified. Applications written for Vite (TypeScript, JSX, Vue single file components) are built for nidium by `tools/vite-plugin-nidium`. See the [guides](docs/README.md).

## Network and event loop

nidium uses its own high-performance library ([libapenetwork](https://github.com/nidium/libapenetwork)) which handles all the networking operations in a non-blocking, async way.

## Building nidium

nidium is built with [CMake](https://cmake.org). `src/libapenetwork` is a git submodule, clone with `--recursive`.

On macOS (Apple Silicon) you need Xcode, CMake 3.25 or later, Ninja, Python 3, git and Rust (and LLVM, for iOS):

```
$ brew install cmake ninja rust llvm
$ git clone --recursive https://github.com/nidium/Nidium.git
$ cd Nidium
$ cmake --preset release
$ cmake --build --preset release
$ ./bin/nidium.app/Contents/MacOS/nidium
```

`cmake --preset release` downloads and builds the dependencies in `build/deps`, the first time only. Each one is an archive
of a release or of a commit, checked with the SHA-256 written in [cmake/Dependencies.cmake](cmake/Dependencies.cmake):
nothing else is downloaded. It needs about 4GB of disk space and from 5 minutes to an hour, depending on the computer.
The log of each dependency is in `build/deps/.log`. `cmake --build` then builds `bin/nidium.app` and `bin/nidium-server`.

| Preset | | Executables |
|---|---|---|
| `release` | Optimized, with symbols | `bin/` |
| `debug` | Debug build, with a debug build of V8 (the checks of its API) | `bin-debug/` |
| `server` | `nidium-server` alone, without the graphical dependencies | `bin/` |
| `sanitize` | `nidium-server` and the unit tests with the address and undefined behavior sanitizers (`-DNIDIUM_SANITIZE=thread` for the thread sanitizer) | `build/sanitize/bin/` |
| `sanitize-frontend` | `nidium.app` with the address and undefined behavior sanitizers | `bin-sanitize/` |
| `ios-sim`, `ios` | The frontend for the simulator of iOS and for iOS devices (arm64), with their own dependencies (`notes/build.md`) | `bin-ios-sim/`, `bin-ios/` |

Options (`cmake --preset release -DNIDIUM_EMBED=ON`):

| Option | Default | |
|---|---|---|
| `NIDIUM_FRONTEND`, `NIDIUM_SERVER` | `ON` | The products to build |
| `NIDIUM_AUDIO`, `NIDIUM_WEBGL`, `NIDIUM_UI_CONSOLE` | `ON` | Features of the frontend |
| `NIDIUM_METAL` | `ON` on macOS | Draw with Metal. `OFF`: with OpenGL, the only choice on the other systems |
| `NIDIUM_WEBGL_ANGLE` | `ON` on macOS | WebGL through ANGLE, on Metal. `OFF`: on the OpenGL of the system (`NIDIUM_METAL` is then `OFF` by default) |
| `NIDIUM_WEBGPU` | `ON` on macOS | WebGPU, through Dawn (macOS only) |
| `NIDIUM_VULKAN` | `OFF` | Draw with Vulkan instead of OpenGL (Linux only; WebGL then needs `NIDIUM_WEBGL_ANGLE`) |
| `NIDIUM_EMBED` | `OFF` (`ON` on iOS) | Package the framework (`src/Embed`) in the executable. It is read from the sources otherwise |
| `NIDIUM_GL_DEBUG` | `ON` in debug | Check the errors of OpenGL after each call |
| `NIDIUM_SERVER_NO_FORK` | `OFF` | Run the JS in the main process of the server, to debug it |
| `NIDIUM_ASAN` | `OFF` | Address sanitizer |
| `NIDIUM_UNIT_TESTS` | `OFF` | Build the C++ unit tests (`libnidiumcore-unittests`, `network-unittests`) |
| `NIDIUM_DEPS_DIR` | `build/deps` | Where the dependencies are downloaded and built |

`tools/package.py frontend` (or `server`) builds a package in `build/package`.

Linux is built with clang, and was checked on Ubuntu 22.04 and 26.04 (arm64 and x86_64): the
[building guide](docs/guide/misc/building.md) has the packages it needs.

## Documentation

The documentation is on [www.nidium.org](https://www.nidium.org/docs). It's in this repository, as markdown: the [guides](docs/README.md) and the [API reference](docs/api), which `tools/check_docs.py` compares with the engine.

`nidium.com` doesn't belong to the project anymore: don't download anything from it.

## Videos - nidium in action

- [http://p.nf/nidium-vids/](http://p.nf/nidium-vids/)

## Bug reports and Collaboration

Feel free to report any bug or issue [to us](https://github.com/nidium/Nidium/issues).

If you feel that something is not clear, that could be an issue worth reporting and solving.

## License

Copyright 2017 Nidium Inc. All rights reserved.
Use of this source code is governed by a MIT license that can be found in the LICENSE file.
