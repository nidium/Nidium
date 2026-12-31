# CLAUDE.md

This file is read at the start of every session: it only has what any change needs (commands, rules, where things
are). How each part works, why, what was measured and what was hit is in `notes/`, one file per area.
**Read the note of an area before changing it** (the table in "Where things are"), and write what you learn
there, not here ("Keeping this up to date", at the end).

## What this is

nidium is a C++ rendering engine/runtime for apps written in JavaScript, without a browser: V8 15.9 (JS;
SpiderMonkey until 2026-12-19), Skia m159 (2D: Graphite on Metal on macOS and iOS, Ganesh on OpenGL 3.2 core otherwise), ANGLE (WebGL), Dawn (WebGPU, macOS and Windows), Stylo
(CSS), Yoga 3 (layout), HarfBuzz (text, through the paragraphs of Skia), SDL3 (window/input), FFmpeg 9 and cubeb
(audio/video) and libapenetwork (event loop, sockets, TLS with OpenSSL 4, DNS with the resolver of the system on macOS and iOS, c-ares on Linux).

Two products share the same core:

- **frontend**: `bin/nidium.app` (`bin/nidium` on Linux), runs `.nml` files (markup + JS). An NML file gets a
  standard DOM (`src/Embed/dom`, what React and Vue need); `<application dom="none">` gives native canvases only.
- **server**: `bin/nidium-server`, headless, runs `.js` files (has a REPL with `-i`). Neither released nor
  documented for now (decided 2026-12-17 and 18), but it builds and its tests pass.

The code dates from 2016-2018 and was revived in December 2026. Platforms: arm64 macOS (Metal) and Linux (arm64 and
x86_64, OpenGL; Vulkan as an option) and Windows 11 (x64, Graphite on Direct3D 11, frontend only: `notes/build.md`). Intel macs weren't tested since; Android isn't supported.

## Build

CMake only (3.25+, with Ninja). `src/libapenetwork` is a git submodule. On macOS: Xcode, `cmake`, `ninja`,
`python3`, `git` and `rust`; for iOS, `llvm-ar` too (`brew install llvm`: V8's build archives with it).

```sh
cmake --preset release            # build/release, also downloads and builds the dependencies (once: ~15 min, V8 is most of it)
cmake --build --preset release    # -> bin/nidium.app and bin/nidium-server
```

- Presets: `release` (`bin/`), `debug` (debug V8, `bin-debug/`), `server`, `sanitize`,
  `sanitize-frontend`, `ios-sim` and `ios` (cross-compiled, with their own dependencies; they need rustup:
  "iOS" in `notes/build.md`). Independent of each other.
- The dependencies are in `cmake/Dependencies.cmake` (an archive with its SHA-256, or a commit: never a branch
  nor a tag), built when cmake configures, in `build/deps`. Logs: `build/deps/.log/<name>.log`. To force one:
  delete `build/deps/.stamp/<name>.build` (or `.fetch`) and configure again.
- A source file has to be listed in `src/CMakeLists.txt` to be built. `libnidiumcore` (Core, IO, Net, most of
  Binding) is built once per product, `libnidium` is the graphical part.
- `-DNIDIUM_SERVER_NO_FORK=ON` to debug the server (the JS runs in the main process).
- Linux builds run in the `ubuntu` machine of OrbStack, to `bin-linux/`: `notes/platforms.md`.

## Run

```sh
./bin/nidium.app/Contents/MacOS/nidium                # src/Embed/default.nml
./bin/nidium.app/Contents/MacOS/nidium path/to/index.nml
./bin/nidium-server script.js
```

Cocoa takes any argument that doesn't start with `-` for a file to open (so `--key=value` for the frontend).
The frontend reads its JS (`preload.js`, the DOM) from `src/Embed/` at run time (`embed://`): changes there need
no build.

Whatever runs nidium for tests, or for an application nobody listens to, sets `NIDIUM_MUTE=1` (no sound), and
`NIDIUM_HIDDEN_WINDOW=1` on a desktop somebody uses (no window; frames are drawn and pixels can be read as usual).

## Tests

The network tests need `tests/tests-server` running locally (its README; 127.0.0.1, ports 8888 & 8443 by default).

```sh
cd tests/jsunittest
../../bin/nidium-server unittests.js                                      # tests server on ports 8888 & 8443
../../bin/nidium-server unittests.js --tests-server 127.0.0.1 --tests-server-port 18888 --tests-server-secure-port 18443
../../bin/nidium-server unittests.js --file File/File.js                  # a single suite
cd ../../bin && ./nidium.app/Contents/MacOS/nidium ../tests/jsunittest/unittests.nml --frontend

tests/dom/run.sh wpt|interact|display|styles|changes|targets|reload|dev    # the DOM (see tests/dom/README.md)
tests/webgl/run.sh [--version 2]                        # WebGL conformance (see tests/webgl/README.md)
```

Expected on macOS: the 315 server tests, and the 679 frontend ones. On Linux: 315 and all 653, on a machine with
no GPU and no emoji font included (three tests and two of their causes were fixed on 2026-12-31, `notes/tests.md`;
only Linux was re-measured: the two visual ones were failing everywhere, and the samples one on Windows too).
On Windows: 643. On an iPhone the frontend: 433 (`notes/tests.md` says how). C++ tests (`-DNIDIUM_UNIT_TESTS=ON`): 150
and 100 (99 on Linux; 150 and 91 on Windows: `cmake --preset windows`, `notes/build.md`). The other counts are in `notes/tests.md` and in the note of each area.

What to run after a change, beyond the suites of what changed:

| Changed | Also run |
|---|---|
| Bindings (`src/Binding`) | the tests with the debug V8 and its stress flags (`NIDIUM_V8_FLAGS`, `notes/bindings.md`) |
| What draws (canvases, compositor, Skia, WebGL, WebGPU) | the frontend tests of the OpenGL build (`build/gl`, `-DNIDIUM_METAL=OFF`: `notes/skia.md`; it draws with Ganesh), and a run with `NIDIUM_VERIFY_REDRAW=1` |
| Something static, or what lives with the window or the isolate | `tests/dom/run.sh reload` (also with `build/gl` and the debug V8) |
| `src/AV` | its suites with the other output (`-DNIDIUM_AUDIO_BACKEND=portaudio`: `notes/av.md`) |
| The display tree, `dom/display.js`, the walk or the steps of a frame | `tests/dom/run.sh interact`, `display`, `styles`, `targets`, `changes` |
| The host of Stylo | `cargo test --release --locked --lib` in `tools/stylo-host`, then `run.sh styles` |
| The module loader, the Vite plugin | `tests/dom/run.sh dev` |
| `ape_websocket.c` | `tests/autobahn/run.sh` (Docker): 301 of 301 on each side |
| The WebGL binding | `tests/webgl/run.sh` and `--version 2` (`--update` records progress, commit the file) |
| Something JS sees | its page of `docs/api`, then `tools/check_docs.py` |
| The CLI of macOS (`resources/osx/cli`, `app/osx`) | `tests/cli/macos.sh`, with a build that embeds (`notes/release.md`) |
| A dependency, what is linked or exported | `readelf -d bin/nidium \| grep NEEDED` on Linux, `hello-module` (`notes/release.md`, `notes/platforms.md`) |

New graphical tests go in `CanvasPixels.js` (colors of pixels), layout ones in `Layout.js`, HTTP ones in
`tests/jsunittest/HTTP` and `tests/gunittest/http.cpp`, not in the tests server.

## Rules

For any change:

- `nidium.com` and its subdomains don't belong to the project anymore: nothing (test, example, link) may use them.
- OpenGL (Ganesh) is what Linux has, Metal (Graphite) is the default on macOS: both paths must keep building and working.
- A process never ends with `exit()` nor by returning from `main()` once the JS engine runs: `Core::Utils::Exit()`.
- There is no `require()` and no CommonJS: ES modules only (`import`, native modules included).
  One exception: the embedded modules of Node.js (`src/Binding/node`, `readable-stream`) have a private `require()`
  that only knows them and that applications never see (`notes/node.md`).
- `.clang-format` describes the style, but the tree was never formatted: format the lines you change
  (`git clang-format`), not whole files.
- When a branch is merged, its worktree, its builds and the branch go in the same step (a worktree has its own `build/deps`: 8 to 16 GB),
  as do the builds made for one test. Before: nothing uncommitted, and no commit that is only there, in `src/libapenetwork` too
  (`git log HEAD --branches --not --remotes`, after a fetch).
- What is found and not done goes in `ROADMAP.md`, with its status; what is done is removed from it.

JS engine, V8 (the full list is in `notes/bindings.md`: read it before writing a binding):

- Include `Binding/JSApi.h`, never `<v8.h>` alone.
- A `v8::Local` lives in a `HandleScope`: a native has the one of its call, a callback of the loop the one of
  its turn, a loop that makes handles at each step opens its own. A native object never keeps a `Local`: a
  `JSHeap` it visits in `jsTrace()`, or a `JSPersistent`. An empty `Local` given to V8 crashes it: initialize
  what may be read before it's set (`v8::Undefined(cx)`).
- Calls from C++ to JS go through `JSUtils::CallFunction*()` (or need a `JSAutoEntry`): the jobs of the
  promises run when the outermost one returns. A native throws and returns false; nothing waits to be looked
  at: what a native must turn into something else (a rejected promise) is caught with a `JSAutoCatch`.
- `m_Instance` is weak, and null between the collection and the destructor: check it in what is reached without
  going through JS (a message, a callback of the loop). An object that waits for something calls `root()`.
  Destructors run when the C++ heap sweeps, in any order: no JS, no other native object.
- An isolate belongs to a thread; strings for the engine are UTF-8.
- The bindings of WebGPU and of WebGL (ANGLE) are generated from their IDL (`tools/webgpu`, `tools/webgl`): what
  isn't deduced goes in their `rules.py`, never in the generated files.

Drawing:

- A frame is only run when something may have changed, only drawn if it would show something else, and only where
  it changed (Metal). Native code that changes what is displayed without JS calls `Context::requestFrame()`, and
  whatever makes a canvas draw somewhere has to be in its `Composition` and inside its `bounds`
  (`notes/graphics.md`).
- With OpenGL, Skia and ANGLE have their own context: raw GL calls go through `NIDIUM_GL_CALL*`. With
  Metal nothing may call OpenGL.

DOM and applications:

- The DOM and CSS are what React and Vue need, not the ones of a browser: simple and fast come first, the
  web-platform-tests only catch regressions. Ask before adding what no target application uses.
- Stylo is the only style engine, the display tree (`Graphics/DisplayTree`) the only display; nothing in JS parses
  CSS, and there is no HTML parser, on purpose (markup is XML).

Releases and documentation:

- A release has to run on other Linux distributions: nothing may call what glibc got after 2.35, and a library
  that isn't everywhere is built in or loaded, never linked. The executables export a list (`cmake/exports`),
  where what a native module calls has to be.
- `docs/` is published (www.nidium.org/docs) and is for who builds applications: a new page goes in
  `docs/menu.json`, nidium-server is left out, and `tools/check_docs.py` fails when the reference and the engine
  differ (`notes/docs.md`).

## Where things are

| Area | Code | Note |
|---|---|---|
| Build: presets, options, how the dependencies are built, `NIDIUM_EMBED` | `CMakeLists.txt`, `cmake/`, `src/CMakeLists.txt` | `notes/build.md` |
| Versions of the dependencies, how to update one, Yoga and SDL | `cmake/Dependencies.cmake`, `patch/` | `notes/dependencies.md` |
| Packages, signing, releases, CI, size of the executables | `tools/package.py`, `tools/release.py`, `.github/workflows` | `notes/release.md` |
| Linux (building in OrbStack, the Linux of a release, x86_64, what is specific), arm64 macOS pitfalls | `src/Interface/linux`, `tools/ci` | `notes/platforms.md` |
| Tests: suites, tests server, sanitizers, how to write a test | `tests/` | `notes/tests.md` |
| Style, benchmark, tracing frames, profiling natives and JS | `tests/bench`, `Binding/NativeProfile.h` | `notes/tools.md` |
| Tasks, messages between threads, the event loop, timers | `src/Core`, `src/libapenetwork` (C) | `notes/core.md` |
| Streams, HTTP client and server, TLS, DNS | `src/IO`, `src/Net` | `notes/network.md` |
| The modules of Node.js (`node:fs`, `path`, `os`, `process`, `child_process`, `events`, `stream`, `zlib`) | `src/Binding/node`, `Binding/JSNode.*`, `Core/Files.*`, `ChildProcess.*`, `Compressor.*` | `notes/node.md` |
| Web Crypto (`crypto.subtle`, on OpenSSL) | `Binding/JSCrypto*` | `notes/crypto.md` |
| Bindings (`ClassMapper`, typed natives), ES modules, V8 and its rules, the GC, iOS's V8 | `src/Binding`, `tools/v8` | `notes/bindings.md` |
| Canvases, records, CSS boxes, the display tree, frames, partial redraw | `src/Graphics`, `src/Frontend` | `notes/graphics.md` |
| Skia, Metal, Vulkan, OpenGL, images, text (`Paragraph`) | `src/Graphics`, `cmake/skia`, `cmake/angle` | `notes/skia.md` |
| Stylo and its host | `tools/stylo-host`, `Binding/StyloLibrary.*` | `notes/stylo.md` |
| WebGL (ANGLE, generated) | `Binding/JSWebGL*`, `tools/webgl`, `tests/webgl` | `notes/webgl.md` |
| WebGPU (Dawn, generated) | `Binding/JSWebGPU*`, `tools/webgpu` | `notes/webgpu.md` |
| Audio graph, video, output, microphone, FFmpeg, HDR | `src/AV` | `notes/av.md` |
| Applications: NML, scripts, Vite, scrolling, keys, the window | `src/Embed`, `src/Frontend`, `tools/vite-plugin-nidium` | `notes/applications.md` |
| DOM: nodes, events, selectors, markup, styles, the window | `src/Embed/dom` | `notes/dom.md` |
| DOM: display, scrolling, text, paint, `<canvas>`, media, focus, text fields | `src/Embed/dom`, `Graphics/DisplayTree.*` | `notes/dom-display.md` |
| The documentation | `docs/`, `tools/check_docs.py` | `notes/docs.md` |
| What isn't done | | `ROADMAP.md` |

Not in a note: `src/Interface` is the window and the OS, one directory per platform (`sdl/` is the window and the events of
macOS and Linux, which the two derive from; `UIInterface` has no SDL); `src/Embed` is the JS of the
frontend (`preload.js`, the first module of an application, `dom/`, and `additions/` to the native classes).
`examples/` is published with the code (`dom-showcase`: every part of the DOM). Other applications are in `~/dev/nidium-demo/demos/` (`slingshot`, `kitchen`, `dom-form`, `onde-vue`, `vite-vue`).

## Keeping this up to date

- This file stays short: a command, a rule that holds for any change, a line of the table. If it's about one
  area, it goes in the note of that area.
- `notes/<area>.md`: what exists and how it works, why it's that way, what was measured (with its date), what
  was hit. Change the note in the commit that changes the code; a new note gets a line in the table above.
- `ROADMAP.md`: what is planned, what waits for a decision, what was put aside. It's ours: ignored by git, never
  pushed; when the work moves to another machine, it's copied there with the commits.
- `docs/`: what who builds applications needs, published. The READMEs of `tests/dom`, `tests/webgl`,
  `tests/bench`, `tests/tests-server` and `tools/vite-plugin-nidium` say how to use each.
