# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

nidium is a C++ rendering engine/runtime for apps written in JavaScript, without a browser: SpiderMonkey 45 (JS),
Skia m58 on OpenGL (2D), ANGLE (WebGL shader translation only), Yoga (layout), SDL2 (window/input), FFmpeg + PortAudio
(audio/video) and libapenetwork (event loop, sockets, TLS).

Two products share the same core:

- **frontend**: `bin/nidium.app`, runs `.nml` files (markup + JS)
- **server**: `bin/nidium-server`, headless, runs `.js` files (has a REPL with `-i`)

The code dates from 2016-2018. It was ported to arm64 macOS / Python 3 in December 2026. Intel macs, Linux and Android were **not**
tested since; their code paths in the `configure_*` scripts still use the upstream build systems, which need Python 2.7.

## Build

The build tool, *konstructor*, is in another repository that has to be in the `PYTHONPATH`
(https://github.com/nidium/NidiumTools, cloned next to this one). `src/libapenetwork` is a git submodule.

```sh
export PYTHONPATH=$(pwd)/../NidiumTools/src
./configure_frontend --assume-yes     # -> bin/nidium.app
./configure_server --assume-yes       # -> bin/nidium-server
```

On macOS this needs Xcode, `cmake` and `ninja`. The scripts download, patch and build every dependency in `third-party/`,
copy the libraries to `build/third-party/`, run gyp, then ninja.

- After changing nidium sources only: `ninja -C build/out/Release` (it builds the product that was configured last).
- Both products share `build/out/Release`: rerun the matching `configure_*` to switch from one to the other.
- After changing a `.gyp`/`.gypi` file: rerun `configure_*`.
- After changing `cmake/*` or a patch: rerun `configure_*` with `--force-build <dep>` (or `--force <dep>` to also download
  it again). Konstructor only detects changes made to the dependency description, not to the files it refers to.
- `--debug` is a distinct configuration, dependencies are rebuilt in `third-party/.default-debug`.

## Run

```sh
./bin/nidium.app/Contents/MacOS/nidium                # src/Embed/default.nml
./bin/nidium.app/Contents/MacOS/nidium path/to/index.nml
./bin/nidium-server script.js
```

Cocoa handles any argument that doesn't start with `-` as a file to open.
The frontend reads its framework from `src/Embed/` at runtime (`embed://`), so changes to these files need no build.

## Tests

The JS tests are in `tests/jsunittest`, the list of suites in `unittests.js`. The network ones used `tests.nidium.com`,
which doesn't exist anymore: run `tests/tests-server` locally first (see its README).

```sh
cd tests/jsunittest
../../bin/nidium-server unittests.js --local-tests-server                 # ports 8888 & 8443
../../bin/nidium-server unittests.js --tests-server 127.0.0.1 --tests-server-port 18888 --tests-server-secure-port 18443
../../bin/nidium-server unittests.js --file File/File.js                  # a single suite
cd ../../bin && ./nidium.app/Contents/MacOS/nidium ../tests/jsunittest/unittests.nml --frontend --local-tests-server
```

Expected on macOS: every server test passes. Known frontend failures:

- `Canvas.*` compare screenshots with `skdiff`, which isn't built on macOS (the references are also 1x screenshots)
- `SourceNode open in*` expect the error code 0 (`ERR_NONE`) but get 1 (`ERR_FAILED_OPEN`), like the `Video` tests do
- `SourceNode seek`: 19.96 instead of 20, the audio latency is deduced from the position
- `Video.position`/`nextFrame`: the position after a seek varies from one run to another, not investigated
- `Image.src (non existent file)` depends on the content of nidium.com

C++ tests (gtest, `tests/gunittest` and `src/libapenetwork/tests`) are built by `--unit-tests`. Not tried since the port.

## Architecture

- `src/Core`: context, messages between threads (`Messages`/`SharedMessages`), paths & URL schemes (`Path`), LevelDB (`DB`)
- `src/IO`, `src/Net`: streams. `Path::CreateStream()` picks the `Stream` class from the scheme: `file://`, `http://`,
  `embed://`, `user://`, `private://`, ...
- `src/Binding`: everything exposed to JS. `NidiumJS` owns the runtime. A class is exposed with `ClassMapper<T>`
  (`ClassMapperWithEvents<T>` for event targets): declare with `NIDIUM_DECL_JSCALL(foo)`, implement `JS_foo()`, list it with
  `CLASSMAPPER_FN`.
- `src/Graphics`: `CanvasHandler` is the node of the tree of elements (position, Yoga layout, events) and owns a
  `CanvasContext`, either 2D (`SkiaContext`/`Canvas2DContext`) or WebGL (`Canvas3DContext`). `Frontend::Context` composes the
  tree on screen.
- `src/Frontend`: NML loading (`NML`), assets, frame & input handling
- `src/Interface`: window/OS integration, one directory per platform
- `src/AV`: audio graph & video. Audio sources are decoded in coroutines (libcoroutine), so their stream can be asynchronous
- `src/Embed`: JS part of the framework (elements, components, styles), starts with `preload.js`
- `src/libapenetwork` (C): event loop, timers, DNS, TLS. Everything, rendering included, is driven by its timers
- `docs/*.py`: API reference, parsed by `dokumentor.py` (NidiumTools, still Python 2)

`libnidiumcore` (Core, IO, Net, most of Binding) is used by both products, `libnidium` is the graphical part.
A file has to be listed in `gyp/*.gyp` to be built.

## Dependencies on macOS

`cmake/{mozjs,skia,angle}` replace the build systems of SpiderMonkey, Skia and ANGLE, which need Python 2.7 and don't know
about arm64 macs. They read the lists of files from the upstream `moz.build`/`.gni`/`.gypi`.

- **SpiderMonkey is interpreter only** (`JS_CODEGEN_NONE`): its arm64 JIT writes to RWX pages, which Apple Silicon forbids.
  No Intl API either. `ninja jseval` in `third-party/mozilla-central/js/src/obj` builds a small shell to test it alone.
- Skia decodes GIF/BMP itself, other formats go through CoreGraphics (`cmake/skia/SkImageGenerator_nidium.cpp`).
- FFmpeg 4.4 is the last branch having the API used by `src/AV`. OpenSSL 1.1.1 and the rest are old and unmaintained:
  don't expose this build to untrusted content.

## arm64 macOS pitfalls

Already hit once, worth checking first when something behaves differently than on x86_64:

- `mach_absolute_time()` isn't in nanoseconds, use `clock_gettime_nsec_np(CLOCK_UPTIME_RAW)`
- `va_list` is a `char *`: never overload a variadic function with a `va_list` version (see `Context::vlogArgs`)
- variadic arguments are always on the stack: calling a variadic function through a non variadic prototype breaks

## Ideas for what's next

Both are real ports rather than version bumps, keep this version as a reference to compare with:

1. **SpiderMonkey**: a recent ESR gives a JIT on Apple Silicon. ~3300 uses of JSAPI in 95 files; `JSRuntime`,
   `JSAutoByteString`, `JS_ReportError`, `JSAutoRequest`, private slots, ... have changed. `ClassMapper` is the place to start.
2. **Skia**: a recent version gives Metal (OpenGL is deprecated on macOS). nidium uses internals (`SkGpuDevice`, `GrGLTexture`,
   `SkDrawLooper`) and the per GL call callback added by `patch/skia_gr_gl_callback.patch`.

Also, `ape_ssl.c` doesn't verify the certificate of the servers it connects to.
