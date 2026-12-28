<p align="center">
  <img src="https://github.com/nidium/Nidium/raw/master/resources/icons/nidium.iconset/nidium_128x128.png" alt="" /><br />
  <strong>nidium</strong><br />
  The rendering engine for modern applications
</p>
<p align="center">
  <a href="https://github.com/nidium/Nidium/actions/workflows/build.yml"><img src="https://github.com/nidium/Nidium/actions/workflows/build.yml/badge.svg?branch=master" alt="Build" /></a>
  <a href="https://github.com/nidium/Nidium/releases/latest"><img src="https://img.shields.io/github/v/release/nidium/Nidium" alt="Latest release" /></a>
</p>
<p align="center">
  <a href="https://www.nidium.org/downloads">Download</a> ·
  <a href="https://www.nidium.org/docs">Documentation</a> ·
  <a href="https://discord.gg/PvyCdnqWya">Discord</a>
</p>

## Introduction

nidium runs applications written in JavaScript, without a browser. It has its own GPU rendering engine, its own DOM and its own network library, with CSS, layout, audio and video built in.

It's **not** a derivative of Chromium, WebKit, Electron or Node.js. It was designed from scratch, in C++, on top of libraries such as [Skia](https://skia.org) (2D graphics) and [V8](https://v8.dev) (JavaScript).

You write applications as you would for the web, with React, Vue, Solid, Svelte or a similar framework, or you draw on canvases directly:

* **Interfaces**: a DOM with CSS, made for frameworks
* **Graphics**: Canvas 2D, WebGL, WebGPU (macOS, Windows), and your own shaders on a 2D canvas. Libraries such as three.js run unmodified
* **Animations**: CSS transitions and `@keyframes`, `element.animate()`, and blocks that animate any value
* **Audio and video**: playback, and an audio graph whose nodes can run JavaScript on the audio thread
* **Network**: `fetch()`, HTTP, WebSocket, TCP and UDP sockets, clients and servers
* **System**: files, threads, a key/value database, native modules and calls to C libraries
* **Modern JavaScript**: ES modules, npm packages, and Vite with hot reload

## Get started

[Download nidium](https://www.nidium.org/downloads) for macOS (Apple silicon), Windows 11 (x64) or Linux (x86_64), then write [your first application](https://www.nidium.org/docs/guide/getting-started/first-application).

To use an existing framework, see [Building with Vite](https://www.nidium.org/docs/guide/getting-started/vite). nidium can also turn your application into a [macOS application](https://www.nidium.org/docs/guide/getting-started/macos), signed and notarized, or an [iOS application](https://www.nidium.org/docs/guide/getting-started/ios).

## What problems does nidium solve?

To put it simply, nidium aims to expose something close to web technology, but in an easily hackable environment.

We're not trying to copy the web. Think of it as a sandbox where you can quickly prototype new things, without depending on Blink or WebKit (as Electron does, for example). This lets us add all sorts of optimizations and non-standard features. And nidium is a single executable, with its dependencies built in: about 72 MB on macOS (26 MB compressed).

nidium also aims to run on a wide range of devices, and our short-term goal is low-power ones: phones, the Raspberry Pi...

## Work in progress

nidium's features still change, and it isn't ready for production yet. macOS on Apple silicon is the main platform.

| | |
|---|---|
| macOS (Apple silicon) | Everything |
| Windows 11 (x64) | Everything but notifications, the tray icon and dropping files on the window |
| Linux (x86_64) | No WebGPU |
| Linux (arm64) | The same, but there is no download yet: build it from the sources |
| iOS | Runs, built from the sources |
| Android | Not supported yet |

## Composition and layout

nidium has its own composition and layout engine, and uses [Yoga](https://www.yogalayout.dev), the flexbox engine of React Native, to compute flexboxes.

* **Layout**: Yoga gives each element its position and its size. nidium adds what flexbox doesn't do: text and the elements inside it, scrolling, and long lists, where only the rows near the screen are laid out.
* **Composition**: elements form a tree that nidium keeps from one frame to the next (retained mode), as a browser does. nidium handles their order, clipping, opacity, transforms and animations. A frame is only drawn when something changed and, on macOS and Windows, only where it changed.

## Network and event loop

nidium uses its own library, [libapenetwork](https://github.com/nidium/libapenetwork), for its event loop and for all its network operations, which never block.

## Building nidium

nidium is built with [CMake](https://cmake.org). `src/libapenetwork` is a git submodule, clone with `--recursive`.

On macOS (Apple Silicon) you need Xcode, CMake 3.25 or later, Ninja, Python 3, git and Rust ([iOS](docs/guide/getting-started/ios.md) needs more):

```
$ brew install cmake ninja rust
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
| `windows` | The frontend and the unit tests on Windows, which has no other preset | `bin/` |
| `ios-sim`, `ios` | The frontend for the simulator of iOS and for iOS devices (arm64), with their own dependencies (`notes/build.md`) | `bin-ios-sim/`, `bin-ios/` |

Options (`cmake --preset release -DNIDIUM_EMBED=ON`):

| Option | Default | |
|---|---|---|
| `NIDIUM_FRONTEND`, `NIDIUM_SERVER` | `ON` | The products to build |
| `NIDIUM_AUDIO`, `NIDIUM_WEBGL`, `NIDIUM_UI_CONSOLE` | `ON` | Features of the frontend |
| `NIDIUM_METAL` | `ON` on macOS | Draw with Metal. `OFF`: with OpenGL, as on Linux. Windows always draws with Direct3D |
| `NIDIUM_WEBGL_ANGLE` | `ON` | WebGL through ANGLE, on Metal, Direct3D, or the OpenGL ES of the system (Linux). `OFF` (not on Windows): on the OpenGL of the system (`NIDIUM_METAL` is then `OFF` by default) |
| `NIDIUM_WEBGPU` | `ON` on macOS and Windows | WebGPU, through Dawn (macOS, iOS and Windows) |
| `NIDIUM_VULKAN` | `OFF` | Draw with Vulkan instead of OpenGL (Linux only; WebGL then needs `NIDIUM_WEBGL_ANGLE`) |
| `NIDIUM_EMBED` | `OFF` (`ON` on iOS) | Package the framework (`src/Embed`) in the executable. It is read from the sources otherwise |
| `NIDIUM_GL_DEBUG` | `ON` in debug | Check the errors of OpenGL after each call |
| `NIDIUM_SERVER_NO_FORK` | `OFF` | Run the JS in the main process of the server, to debug it |
| `NIDIUM_SANITIZE` | | `address` or `thread`: build with this sanitizer |
| `NIDIUM_UNIT_TESTS` | `OFF` | Build the C++ unit tests (`libnidiumcore-unittests`, `network-unittests`) |
| `NIDIUM_DEPS_DIR` | `build/deps` | Where the dependencies are downloaded and built |

`tools/package.py frontend` (or `server`) builds a package in `build/package`.

Linux is built with clang, and was checked on Ubuntu 22.04 and 26.04 (arm64 and x86_64): the
[building guide](docs/guide/misc/building.md) has the packages it needs. It also explains how to build on Windows 11.

## Documentation

The documentation is on [www.nidium.org](https://www.nidium.org/docs). Its sources are in this repository, as markdown: the [guides](docs/README.md) and the [API reference](docs/api).

nidium.com doesn't belong to the project anymore: don't download anything from it.

## Bugs, questions and contributions

Report a bug, or something that isn't clear, in the [issues](https://github.com/nidium/Nidium/issues). To ask a question or show what you're building, come to [Discord](https://discord.gg/PvyCdnqWya). To change nidium itself, start with [Contributing](docs/guide/misc/contributing.md).

## License

nidium is released under the MIT license, and includes third-party libraries that have their own: see [LICENSE](LICENSE).
