<p align="center"><img src="https://github.com/nidium/Nidium/raw/master/resources/icons/nidium.iconset/nidium_128x128.png" /><br /><strong>nidium</strong><br /><a href="https://travis-ci.org/nidium/Nidium"><img src="https://travis-ci.org/nidium/Nidium.svg?branch=master" /></a><p>

## Introduction

nidium is an ongoing effort for a general purpose rendering engine to create apps and games that run on both desktop and mobile. It also offers a way to create server-side applications through **nidium-server** which shares all the non graphics related code base.

nidium helps you create graphical software with Javascript. It's **not** a NodeJS, QT, Chromium, or WebKit derivative. It has been designed from scratch and has a small codebase written in C++.

It leverages the combination of **Skia** Graphics from Google, and Mozilla's JavaScript Engine (**SpiderMonkey**) together with many more awesome libraries.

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

We're not trying to copy the Web. Think of it as a sandbox where you can quickly prototype new things, without any dependency to blink/webkit (e.g. like Electron does). This allows us to add various optimizations and non standard things. Moreover, nidium is small (nidium statically linked with all of its dependencies is about 20 MB).

Also, nidium aims to target a large spectrum of devices and our short term goal is to run it on low-power devices (mobile, rpi, ...)

By the way, it uses SpiderMonkey as its JavaScript engine, and we believe that Mozilla needs some love too!

## Work in progress

nidium is still a **work in progress** and several key features are missing:

* App distribution (create actual app out of nidium)
* Microsoft Windows support
* Good documentation

## Layout engine

nidium ships with its own layout engine. That is, every element has its own memory buffer (retained mode), pretty similar to HTML elements.

The layout engine allows several "layout" operations to be made on each element (relative position, opacity, drag'n'drop, margin, scrolling, overflow, and so on).

On top of it, an NML file gets a standard DOM with CSS, enough to run [Vue.js](https://github.com/vuejs/vue) and [React](https://github.com/facebook/react) unmodified. Applications written for Vite (TypeScript, JSX, Vue single file components) are built for nidium by `tools/vite-plugin-nidium`. See `docs/apps`.

## Network and event loop

nidium uses its own high-performance library ([libapenetwork](https://github.com/nidium/libapenetwork)) which handles all the networking operations in a non-blocking, async way.

## Building nidium

nidium is built with [CMake](https://cmake.org). `src/libapenetwork` is a git submodule, clone with `--recursive`.

On macOS (Apple Silicon) you need Xcode, CMake 3.25 or later, Ninja, Python 3, Rust and cbindgen (both used by SpiderMonkey):

```
$ brew install cmake ninja rust cbindgen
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
| `debug` | Debug build, with a debug build of SpiderMonkey | `bin-debug/` |
| `server` | `nidium-server` alone, without the graphical dependencies | `bin/` |

Options (`cmake --preset release -DNIDIUM_EMBED=ON`):

| Option | Default | |
|---|---|---|
| `NIDIUM_FRONTEND`, `NIDIUM_SERVER` | `ON` | The products to build |
| `NIDIUM_AUDIO`, `NIDIUM_WEBGL`, `NIDIUM_UI_CONSOLE` | `ON` | Features of the frontend |
| `NIDIUM_METAL` | `ON` on macOS | Draw with Metal. `OFF`: with OpenGL, the only choice on the other systems |
| `NIDIUM_WEBGL_ANGLE` | `ON` on macOS | WebGL through ANGLE, on Metal. `OFF` (which also turns `NIDIUM_METAL` off): on the OpenGL of the system |
| `NIDIUM_EMBED` | `OFF` | Package the framework (`src/Embed`) in the executable. It is read from the sources otherwise |
| `NIDIUM_GL_DEBUG` | `ON` in debug | Check the errors of OpenGL after each call |
| `NIDIUM_SERVER_NO_FORK` | `OFF` | Run the JS in the main process of the server, to debug it |
| `NIDIUM_ASAN` | `OFF` | Address sanitizer |
| `NIDIUM_UNIT_TESTS` | `OFF` | Build the C++ unit tests (`libnidiumcore-unittests`, `network-unittests`) |
| `NIDIUM_DEPS_DIR` | `build/deps` | Where the dependencies are downloaded and built |

`tools/package.py frontend` (or `server`) builds a package in `build/package`.

Linux was not built since nidium was updated (SpiderMonkey 153, Skia m159, SDL3...): the CMake files have what it needs,
but expect some work. On a Debian based system the dependencies should be:

```
$ apt-get install git cmake ninja-build clang make patch curl python3 pkg-config cargo cbindgen nasm libgtk-3-dev libnotify-dev libx11-dev libgl-dev libfontconfig1-dev libfreetype-dev libasound2-dev
```

## Documentation

The documentation is in this repository: the [guides](docs/en/guide), starting with [hello world](docs/en/guide/getting-started/hello-world.md), and the API reference (`docs/*.py`, written as markdown in `docs/en/api` by `tools/doc2md.py`).

There is no nidium website anymore: `nidium.com` doesn't belong to the project, don't download anything from it.

## Videos - nidium in action

- [http://p.nf/nidium-vids/](http://p.nf/nidium-vids/)

## Bug reports and Collaboration

Feel free to report any bug or issue [to us](https://github.com/nidium/Nidium/issues).

If you feel that something is not clear, that could be an issue worth reporting and solving.

## License

Copyright 2017 Nidium Inc. All rights reserved.
Use of this source code is governed by a MIT license that can be found in the LICENSE file.
