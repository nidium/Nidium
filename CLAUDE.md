# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

nidium is a C++ rendering engine/runtime for apps written in JavaScript, without a browser: SpiderMonkey 153 ESR (JS),
Skia m159 (2D: on Metal on macOS, on OpenGL 3.2 core otherwise), ANGLE (WebGL: GLES on Metal on macOS, shader translation otherwise), Yoga 3 (layout), HarfBuzz 13 (text, through the paragraphs of Skia), SDL3 (window/input), FFmpeg 9 (audio/video), cubeb (audio output; PortAudio is an option) and libapenetwork (event loop, sockets, TLS with OpenSSL 4, DNS with c-ares).

Two products share the same core:

- **frontend**: `bin/nidium.app`, runs `.nml` files (markup + JS)
- **server**: `bin/nidium-server`, headless, runs `.js` files (has a REPL with `-i`)

The code dates from 2016-2018. In December 2026 it was ported to arm64 macOS / Python 3, then to SpiderMonkey 153 and
Skia m159, and built again on Linux (Ubuntu 26.04, arm64 and x86_64, see Build). Intel macs weren't tested since.
Android isn't supported anymore: SpiderMonkey 153 wasn't ported to it, and its sources were removed (git has them, before
December 2026). The Windows code of libapenetwork, which never built, was removed too.

## Build

CMake only (3.25+, with Ninja): no other repository, no `PYTHONPATH`. `src/libapenetwork` is a git submodule.
On macOS this needs Xcode, `cmake`, `ninja`, `python3`, `rust` and `cbindgen`.

```sh
cmake --preset release            # build/release, also downloads and builds the dependencies (once, ~4 min on 18 cores)
cmake --build --preset release    # -> bin/nidium.app and bin/nidium-server
```

- Presets: `release` (RelWithDebInfo, `bin/`), `debug` (debug SpiderMonkey, `bin-debug/`), `server` (no frontend, so no
  graphical dependency), `sanitize` and `sanitize-frontend` (see Tests). The builds are independent, all can be built
  at any time.
- Options: `NIDIUM_FRONTEND`, `NIDIUM_SERVER`, `NIDIUM_AUDIO`, `NIDIUM_AUDIO_BACKEND` (`cubeb`, the default, or `portaudio`), `NIDIUM_CUBEB_RUST`, `NIDIUM_WEBGL`, `NIDIUM_WEBGL_ANGLE`, `NIDIUM_WEBGPU`, `NIDIUM_METAL`, `NIDIUM_VULKAN`, `NIDIUM_UI_CONSOLE`, `NIDIUM_EMBED`,
  `NIDIUM_GL_DEBUG`, `NIDIUM_SERVER_NO_FORK`, `NIDIUM_SANITIZE`, `NIDIUM_UNIT_TESTS`, `NIDIUM_DEPS_DIR`, `NIDIUM_BIN_DIR`, `NIDIUM_ICU_LOCALES`.
- The targets are in `src/CMakeLists.txt` (and `src/libapenetwork/CMakeLists.txt`, which also builds alone with the
  libraries of the system). `libnidiumcore` is built once per product (`nidiumcore-server`, `nidiumcore-frontend`):
  some of its files depend on `NIDIUM_PRODUCT_FRONTEND`.
- The dependencies are described in `cmake/Dependencies.cmake` with `nidium_dependency()` (`cmake/NidiumDependency.cmake`):
  an archive (URL + SHA-256) or a fetch command, patches, shell commands, and what nidium uses. They are downloaded and
  built **when cmake configures**, in `build/deps` (shared by all the presets, `NIDIUM_DEPS_DIR`), and used through the
  `dep::<name>` targets. Logs: `build/deps/.log/<name>.log`.
- A dependency is fetched again when its description or one of its patches changes, and built again when its commands,
  a dependency or a watched file (`cmake/skia`, `cmake/angle`, `cmake/yoga`, `tools/mozjs`) changes: the stamps in
  `build/deps/.stamp` are hashes of all that, and ninja reruns cmake when one of these files changes. To force a
  dependency: delete its `.stamp/<name>.build` (or `.fetch`) and rerun `cmake --preset ...`.
- The stamps have the paths of the sources (the scripts of `tools/`): another checkout (a git worktree)
  configured with the same `NIDIUM_DEPS_DIR` fetches SpiderMonkey again there, which removes what was built for
  the first one. Give a second checkout its own directory (the default), or build other commits in place.
- The frontend finds `src/Embed` relatively to its bundle (`<root>/<dir>/nidium.app`), so the executables must be in a
  directory of the root of the sources, unless `NIDIUM_EMBED` is used: `src/Embed` is then an image in the
  executable (packed by `dir2nvfs`), which runs from anywhere. A script read from it keeps its URL as a name
  (`embed://preload.js`, `Assets::Item::download()`), so that its `import "./dom/index.js"` is looked for in
  the image. Checked on Linux (2026-12-11: the DOM tests give the same results and `default.nml` starts), not on
  macOS.
- `-DNIDIUM_SERVER_NO_FORK=ON` runs the JS in the main process. Use it to debug: otherwise a crashed worker is restarted
  (with a delay up to 16s), and `lldb` with `follow-fork-mode` ends up with hundreds of processes.
- `build/<preset>/compile_commands.json` is generated for the editors.
- `tools/package.py frontend|server` builds a package in `build/package`; `--from bin` packages a build that
  exists (configured with `-DNIDIUM_EMBED=ON`, its executables are stripped in place). The `.dmg` is made by
  `tools/installer/osx/create-dmg`, whose AppleScript asks the Finder for the layout of the window: without
  it (no session) the image is made anyway, without background nor places for its icons. A package is named
  after the tag of its commit (`Nidium_frontend_1.2.3_Darwin_arm64.dmg`), after the date and the commit
  without one.
  On macOS what is packaged is signed for the **hardened runtime**, with the entitlements of
  `resources/osx/nidium.entitlements` (no comment in that file: it's embedded as it is): `allow-jit`, without
  which `JS_Init()` fails (the server then restarts its worker for ever); `disable-library-validation`,
  without which `dlopen()` refuses a native module or a library of ctypes that somebody else signed; the
  microphone. Ad hoc by default; `--sign "Developer ID Application"` signs with that certificate of the
  keychain, and `--notarize [profile]` sends the `.dmg` (and the server, zipped) to Apple, waits, and
  staples the ticket to the `.dmg` (credentials: a profile of `xcrun notarytool store-credentials`, or
  `NIDIUM_NOTARY_KEY`, `NIDIUM_NOTARY_KEY_ID`, `NIDIUM_NOTARY_ISSUER`). The hardened runtime is enforced
  with an ad hoc signature too, which is how it's tried without a certificate: `codesign --force --options
  runtime --entitlements resources/osx/nidium.entitlements --sign -` on a copy, then the tests. Signing
  with a real identity and notarizing were never run (2026-12-18).
- A release is a tag `v1.2.3` on a commit whose `CMakeLists.txt` has that version (`project(nidium VERSION`:
  what `NIDIUM_VERSION_STR` and the bundle say; three numbers, for npm later). `tools/release.py 1.2.3` writes
  the version, commits and tags (`1.2.3-rc.1`: a prerelease of 1.2.3), and pushes nothing: `git push origin
  master v1.2.3` starts the CI, which checks the tag (`tools/release.py --check`), builds, signs and
  notarizes, and drafts a release on GitHub with the packages and their `SHA256SUMS`, to publish by hand.
- The size of the executables (2026-12-18, stripped with `strip -x`, which is all `strip` has to give:
  0.4 MB more without `-x`): 57.5 MB for the frontend of macOS and 26.9 MB for the server (88.6 and 41.5
  before), 58.2 and 31.5 on Linux arm64. What made the difference, to keep when something is added:
  - The executables export a list (`cmake/exports/macos.txt`, `linux.txt`: the API of SpiderMonkey,
    `Nidium::`, libapenetwork; `nidium_executable_exports()` in `src/CMakeLists.txt`), not everything
    (`-rdynamic`): an exported symbol is a root for the linker, so nothing was ever removed as dead code.
    What a native module calls has to be in the list: `hello-module` (below, Tests) is the check.
  - FFmpeg is configured with `--disable-everything`, then the decoders, parsers and demuxers of the lists
    of `cmake/Dependencies.cmake`, and its `file` protocol (a `Video` opens a file of the disk by its
    path). A format that doesn't open isn't in the lists.
  - The data of ICU in SpiderMonkey (what `Intl` formats with) is built again with the languages of
    `NIDIUM_ICU_LOCALES` (25 by default, 3.6 MB; `all` keeps the 251 of Firefox, 12.9 MB) by
    `tools/mozjs/icudata.sh`, before the engine: the tools of ICU, then its data with the filter of
    Firefox plus the languages (`icu_filter.py`), then the time zone files of the data of Firefox, which
    are newer than the sources of ICU. A language that isn't there isn't in `Intl.supportedLocalesOf()`
    and is formatted as the language of the system (how `Intl` resolves any language it doesn't know: its
    plural rules too); the collator (ICU4X, every language), the boundaries of the segmenter and the time
    zones don't depend on it.
  - OpenSSL is configured without what TLS doesn't use (`no-quic`, `no-sm2`...: the list of
    `cmake/Dependencies.cmake`).
  To see where the bytes are: link with `-Wl,-map,file` and add the sizes of the symbols per archive.
  Link time optimization is only in the host of Stylo. For nidium's own code alone (ThinLTO, measured on
  macOS) the executable is 0.45 MB bigger: nothing to gain without the engines built for it too.
- CI (`.github/workflows/build.yml`, GitHub Actions: the repository is public, so its hosted runners are
  free and without a limit of minutes, the Apple Silicon ones included; 20 jobs at once, 5 of macOS): each
  push to master, each pull request (but the ones that only change markdown or `docs/`) and each tag
  `v*` builds the `release` preset with `-DNIDIUM_EMBED=ON -DNIDIUM_SERVER=OFF` on `macos-26` (arm64) and
  on Linux x86_64, in a container of Ubuntu 22.04 (see the Linux of a release, below). Only the frontend: nidium-server is neither built nor released there (decided
  2026-12-18; `tools/package.py server` still makes its package by hand). The frontend runs the suites
  that need no tests server, `Paragraph.js`, `Layout.js`, `ImageFormats.js` and the native module of the
  tests (one suite per process, `--file=`: under Xvfb on Linux, with `NIDIUM_HIDDEN_WINDOW=1` on macOS,
  which no runner ran yet), and `tests/dom/run.sh interact` on Linux; it's packaged with `tools/package.py
  frontend --from bin`, and what was packaged (stripped, hardened) runs two suites again: the `.dmg` and the
  `.run` are the artifacts of the run (14 days; 90 for a tag). A job in a container is root, and the tests
  of Linux run as a `ci` user (`runuser`): see what root does to them in the x86_64 container, below.
  The `distributions` job then unpacks the `.run` in the containers of other distributions (Debian 12,
  Ubuntu 24.04 and 26.04, Fedora, AlmaLinux 10, openSUSE Tumbleweed, Arch) and runs
  `tools/ci/linux-distro-test.sh` there; a release waits for it.
  For a tag, or a run started by hand with `sign`, the packages of macOS are signed and notarized with
  the secrets of the repository (`MACOS_CERTIFICATE`, the `.p12` in base64, `MACOS_CERTIFICATE_PASSWORD`,
  `MACOS_NOTARY_KEY`, `MACOS_NOTARY_KEY_ID`, `MACOS_NOTARY_ISSUER`: the top of the file says what each
  is); a tag without them fails. `build/deps` is cached, by runner, compiler
  and rustc (which the stamps don't know) and by a hash of what describes the dependencies (`cmake`, `patch`,
  `tools/mozjs`, `tools/dawn`, `tools/stylo-host`): a cache of an older commit is restored and the stamps
  build again what changed. The commands of the dependencies have the number of processors (`make -j`), so
  a cache is only good for runners of the same size. A dependency that fails leaves its logs as an artifact.
- Linux (Ubuntu 26.04 arm64, clang 21): the packages are `build-essential clang lld llvm libclang-dev cmake
  ninja-build python3 pkg-config git curl m4 rustc cargo libgtk-3-dev libx11-dev libxext-dev
  libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxtst-dev libxkbcommon-dev libwayland-dev
  libdecor-0-dev libfontconfig-dev libfreetype-dev libgl-dev libegl-dev libgles-dev libdrm-dev libgbm-dev
  libasound2-dev libpulse-dev` (without the two of Wayland SDL has no Wayland driver), and `cargo install cbindgen` (SpiderMonkey wants 0.29.4 or later, Ubuntu has 0.29.2).
  On the Mac the Linux build runs in the `ubuntu` machine of OrbStack (`orb -m ubuntu <command>`), on the sources
  of this tree (the machine sees `/Users`), with its own build and dependency directories on its disk, and the
  executables in `bin-linux/` (ignored by `.git/info/exclude`):
  `. ~/nidium-build/env.sh && cmake -S $SRC -B ~/nidium-build/release -G Ninja
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DNIDIUM_DEPS_DIR=$HOME/nidium-deps -DNIDIUM_BIN_DIR=$SRC/bin-linux`
  (`$SRC` is this checkout, by its path on the Mac; `env.sh` puts `~/.cargo/bin` first in the `PATH` and sets `CC=clang CXX=clang++`). An edit made on the Mac
  doesn't always make ninja configure again there (the times of the files through the mount): run `cmake
  ~/nidium-build/release` after changing a CMake file. The frontend runs under Xvfb (no display in the machine):
  `xvfb-run -a -s "-screen 0 1600x1000x24" bin-linux/nidium ...`, with the OpenGL of Mesa. The tests server of
  the Mac is `host.orb.internal` from there: give `--tests-server host.orb.internal` to the suites (and
  `--tests-server-port`, `--tests-server-secure-port` when it doesn't listen on 8888 and 8443), their default
  is 127.0.0.1. Expected (2026-12-18): the 189 server tests, 394 of the 403 frontend ones
  (`ROADMAP.md` has the others), and `tests/dom/run.sh` with `NIDIUM=bin-linux/nidium`: the same counts as on macOS for
  `wpt`, `interact`, `styles` and the targets (three-scene is skipped; `react-todo` and `vue-sfc` are built on the Mac, the machine has no node), 212 of 217 for `display`. On Linux the cache (`private://`) is `$XDG_CACHE_HOME/nidium/`.
- The Linux of a release has to run on other distributions than the one that built it (2026-12-18). What
  nidium is made of is in the executable, the C++ library included (`-static-libstdc++ -static-libgcc`,
  and `--as-needed`: `nidium_executable_exports()`), and libpng, libjpeg-turbo and libwebp, which nidium
  builds for Skia (`libjpeg.so.8` only exists on Debian and Ubuntu). It asks the system for libc, libm,
  GTK 3 with GLib, fontconfig, FreeType and libGL (nidium's own OpenGL calls and the GLX of Skia), and
  loads the rest when it's needed: X11, Wayland and libdecor (SDL), PulseAudio or ALSA (cubeb), ICU for
  the line breaks (any version; without it a message and no window, `Paragraph.cpp`), libnotify at the
  first notification (`Interface/linux/System.cpp`). `readelf -d bin/nidium | grep NEEDED` is the check
  after adding a dependency: a library that isn't everywhere is built in or loaded, never linked.
  An executable needs the glibc it was built with or a later one (`objdump -T bin/nidium | grep -o
  "GLIBC_[0-9.]*" | sort -V | tail -1`): a release is built in a container of Ubuntu 22.04 (glibc 2.35),
  where `tools/ci/linux-env.sh` installs the compilers that distribution doesn't have (clang 21 from
  apt.llvm.org, rustup, cmake from pip; the C++ headers are the ones of GCC 12). Nothing of nidium may
  call what glibc got after 2.35 (`strlcpy()` is 2.38: the build there fails). `tools/ci/linux-distro-test.sh
  NIDIUM TESTS` runs an executable in the container of another distribution (`docker run --rm -v ...
  debian:12 sh .../linux-distro-test.sh ...`): passed on Ubuntu 22.04, 24.04 and 26.04, Debian 12 and 13,
  Fedora 45, openSUSE Tumbleweed, Arch and AlmaLinux 10 (Xwayland in a headless mutter: RHEL 10 has no Xvfb).
  AlmaLinux 9 (glibc 2.34) doesn't run it (`ROADMAP.md`). The job of the CI was replayed step by step in
  such a container, x86_64 and emulated: 65.0 MB stripped, a `.run` of 25.4 MB.
- x86_64 (2026-12-18) was built and run in a container of OrbStack, emulated (`docker run --platform
  linux/amd64 ubuntu:26.04`, the sources mounted read only, the build and the dependencies in a volume; `nasm`
  is needed for FFmpeg, `xxd` for `NIDIUM_EMBED`): 20 minutes for everything on 18 cores. What is the
  container's and not nidium's: GNU tar extracts nothing under the emulation (`openat2` isn't there:
  `libarchive-tools`, and `bsdtar` as `tar` first in the `PATH`); the tests run as root, where
  `process.setOwner(1000, 1000)` of `Process/process.js` really changes the user, so every test after it that
  writes a file fails (errno 13: 1 of the server ones, 9 of the frontend ones); no sound server (19 tests of
  `AV`); `gdb` can't trace an emulated process (a `SIGSEGV` handler in a library given to `LD_PRELOAD`, with
  `backtrace_symbols_fd()`, then `llvm-symbolizer`, is what found the crash below). With that: the 189 server
  tests, `tests/dom/run.sh interact`, and the frontend tests as on arm64.
- What is specific to Linux (`src/Interface/linux`, `src/Frontend/app/linux`):
  - Nothing calls X11 or GLX directly: the window, the events and the cursors are the ones of SDL, and Skia gets
    the OpenGL functions from `SDL_GL_GetProcAddress()` (`GLContext::createInterface()`), so the same executable
    runs with X11 (GLX) and Wayland (EGL). The names of EGL Skia asks for (`eglQueryString`) are only
    looked up when the context is one of EGL (`SDL_EGL_GetCurrentDisplay()`): GLX makes a function that does
    nothing for any name it's asked, whose result is what a register had (null on arm64, a pointer Skia read
    on x86_64: every start crashed there). SDL is asked for X11 first, then Wayland (`SDL_HINT_VIDEO_DRIVER`
    in `UIInterface::createWindow()`): X11 is what the tests run with, `SDL_VIDEODRIVER=wayland` forces the
    other (checked in a headless weston only). The window has one pixel per point (no
    `SDL_WINDOW_HIGH_PIXEL_DENSITY` and a pixel ratio of 1): a compositor that scales enlarges it.
  - GTK (dialogs, the console window) is initialized with `gtk_init_check()` after the window exists; without a
    display for it `System::initSystemUI()` returns false and an alert is written to stderr.
  - `main()` sets the locale of the user but keeps `LC_NUMERIC` to "C", and GTK is told not to set it
    (`gtk_disable_setlocale()`): with a decimal comma (fr_FR, de_DE...) `strtod()` and `printf()` would read
    and write "0,5", and no `rgba()` color nor length would parse. `OS.language` is a BCP 47 tag made from
    `LC_MESSAGES` ("fr_FR.UTF-8" gives "fr-FR").
- A process never ends with `exit()` nor by returning from `main()` once the JS engine runs:
  `Core::Utils::Exit()` (`_exit()` after a flush). `exit()` runs the destructors of the globals while the
  helper threads of SpiderMonkey wait on one of its mutexes, which glibc refuses to destroy: every exit
  crashed on Linux (the frontend, the server on SIGTERM and `dir2nvfs`). macOS only hit it once in a while.

## Run

```sh
./bin/nidium.app/Contents/MacOS/nidium                # src/Embed/default.nml
./bin/nidium.app/Contents/MacOS/nidium path/to/index.nml
./bin/nidium-server script.js
```

Cocoa handles any argument that doesn't start with `-` as a file to open.
The frontend reads its JS (`preload.js`, the DOM) from `src/Embed/` at runtime (`embed://`), so changes to these files need no build.

## Tests

The JS tests are in `tests/jsunittest`, the list of suites in `unittests.js`. The suites are ES modules, imported
by the runner (`tests/testrunner.js`): what they share is on the global object (`Tests`, `Assert`, the locations
of the tests server). The frontend runs them in `<application dom="none">`, on native canvases. Options are
`--key value`, or `--key=value` for the frontend (Cocoa takes a value alone for a file to open). The network ones need `tests/tests-server`
running locally (see its README): 127.0.0.1, ports 8888 & 8443 unless the options below say otherwise.
`nidium.com` and its subdomains don't belong to the project anymore: nothing (test, example, link) may use them.

```sh
cd tests/jsunittest
../../bin/nidium-server unittests.js                                      # tests server on ports 8888 & 8443
../../bin/nidium-server unittests.js --tests-server 127.0.0.1 --tests-server-port 18888 --tests-server-secure-port 18443
../../bin/nidium-server unittests.js --file File/File.js                  # a single suite
cd ../../bin && ./nidium.app/Contents/MacOS/nidium ../tests/jsunittest/unittests.nml --frontend
```

Expected on macOS: the 189 server tests pass, and 426 of the 428 frontend ones, with Metal as with the two OpenGL builds (see `NIDIUM_METAL` in the Skia section). Known frontend failures:

- `Canvas.fillRect` and `Canvas.left` compare screenshots with `skdiff`, which isn't built (the references are also 1x
  screenshots). Add new graphical tests to `CanvasPixels.js`, which checks the color of some pixels, and layout tests to
  `Layout.js`, which checks the geometry computed by Yoga.

The tests of `JS/JS_modules.js` need the `/http/module-*.js` routes of the tests server, and the PUT and DELETE ones of
`HTTP/HTTPClient.js` its `/http/method` route: restart (or rebuild the Docker
image of) one started before they were added.

`NIDIUM_MUTE=1` makes the audio output silent (the graph runs as usual, the samples that go out are zeros): what runs
tests or applications nobody listens to sets it, as `tests/dom/run.sh` does.
`NIDIUM_HIDDEN_WINDOW=1` never shows the window, and on macOS the application has no icon and doesn't come to the
front (`UIInterface::createWindow()`): everything else runs as usual, frames are drawn at each refresh and the
window can be read back (`getScreenData()`), so the tests that read pixels pass with it. For test runs on a
desktop somebody uses: `tests/webgl/run.sh` starts hundreds of them.

`tests/webgl` runs the WebGL conformance tests of Khronos against the WebGL of nidium (see its README):
`setup.sh` fetches them, `run.sh` runs the 940 pages of WebGL 1, each in its own hidden nidium, and compares
with `cts.expected` as `tests/dom/run.sh wpt` does with `wpt.expected`; `run.sh --version 2` runs the 2072
pages of WebGL 2 on a WebGL 2 context and compares with `cts2.expected`.

`Modules/Modules_libHello.js` (not in the list of suites) loads a native module, `tests/jsunittest/Modules/hello.cpp`,
built by `cmake --build --preset release --target hello-module`: it only loads if the executable exports what
a module uses (see the size of the executables, in Build).

C++ tests (gtest, `tests/gunittest` and `src/libapenetwork/tests`) are built by `-DNIDIUM_UNIT_TESTS=ON`:
`libnidiumcore-unittests` (143 tests) and `network-unittests` (67 tests) in the directory of the executables, all pass.

Sanitizers (only nidium and libapenetwork are instrumented, not the dependencies). All the runs below are clean:

```sh
cmake --preset sanitize && cmake --build --preset sanitize        # ASan + UBSan : build/sanitize/bin (server, gtest)
cmake --preset sanitize -B build/tsan -DNIDIUM_SANITIZE=thread -DNIDIUM_BIN_DIR=$PWD/build/tsan/bin   # TSan
cmake --preset sanitize-frontend && cmake --build --preset sanitize-frontend   # ASan + UBSan : bin-sanitize/nidium.app
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 ../../build/sanitize/bin/nidium-server unittests.js ...
```

- The address sanitizer changes the layout of the classes of Skia (`SK_SANITIZE_ADDRESS` adds a member to `TArray`): the
  frontend then needs a Skia built with it, which cmake builds next to the normal one (`out/Static-asan`). A crash in
  `GrGLInterface::validate()` at startup means the two don't match.
- Leaks aren't detected on macOS (`detect_leaks` isn't supported by the clang of Xcode).

Other tools:

- `.clang-format` describes the style, but the tree was never formatted in one pass: format the lines you change
  (`git clang-format`), not whole files. `clang-format` is in Xcode (`xcrun clang-format`).
- `.clang-tidy` has the checks worth reading (155 findings left in December 2026, mostly style and false positives of the
  analyzer). `clang-tidy` isn't in Xcode: `brew install llvm`, then
  `run-clang-tidy -p build/release -extra-arg=-isysroot -extra-arg=$(xcrun --show-sdk-path) 'src/(Core|IO|Net)/'`.
- `tests/bench` is a benchmark application (N canvases; static, moving, repainted or idle), see its README.
- `NIDIUM_NO_JIT=1` runs the engine without anything that compiles to machine code
  (`JS::DisableJitBackend()` before `JS_Init()`, `NidiumJS::Init()`): no baseline interpreter, no compiler,
  no compiled regular expressions, no WebAssembly. What a platform that forbids it would have (iOS): to see
  what an application costs there.
- `NIDIUM_TRACE_FRAMES=1` prints a line each second, from the thread of the display (so also while the main
  one waits), with how many times each stage of a frame ran (`Interface/FrameTrace.h`): the refreshes of the
  display, the loop woken for them, the ticks, the frames needed, run and drawn, the images given to the
  window and the ones sent to the window server, the resizes, and for the canvases of WebGPU the textures
  asked, the images that came of them and what was shown. The stage after which the numbers are zero is where
  a window that doesn't show what it should stops.
- `NIDIUM_NATIVE_PROFILE=5` prints, every 5 seconds on stderr, what the natives cost (`Binding/NativeProfile.h`):
  for each method, getter and setter of the classes made with `ClassMapper` (they all go through `JSCall()` and
  the like, where the scope is), how many calls, the time in the native itself and with what it called, and
  what a call costs. `NIDIUM_PROFILE_SCOPE("a name")` times something else the same way: a frame
  (`Context::frame()`), the `requestAnimationFrame()` callbacks, the two hooks of the DOM, what a WebGPU canvas
  shows. The self time of "frame callbacks" is what was JS in them, the natives they called are counted
  apart: it's how the JS and the bindings of an application are told apart. Without the variable it's the test
  of a boolean in each native. JS opens scopes of the same table with `__nidium__.profile.begin("a name")` and
  `end()` (`__nidium__.profile.enabled` tells if anything is timed): `src/Embed/dom/profile.js` does it for
  what the DOM does (the rules an element matches, the styles computed, the boxes, the text, the paint...),
  by wrapping the methods of `StyleEngine` and `Display` when the profile is on, and only then.
- `-DNIDIUM_JS_PERF=ON` (Linux) builds the engine with `--enable-jitdump`, in its own directory beside the release
  one: with `IONPERF=func PERF_SPEW_DIR=/tmp/spew` it writes what it compiles in `jit-<pid>.dump`, and `perf` then
  names the JS (function, file, line, and how it was compiled: Ion, baseline, an inline cache) where it only had
  addresses: `perf record -k 1 -g -p <pid>`, `perf inject --jit -i perf.data -o jit.data`, `perf report -i jit.data`.
  The stacks stop at compiled JS (it has no frame pointers): what is under a native called from JS isn't attributed
  to its callers, `--call-graph dwarf` on a few events (`-e syscalls:sys_enter_ioctl`) is what says who asked.

## Architecture

- `src/Core`: context, messages between threads (`Messages`/`SharedMessages`), paths & URL schemes (`Path`), LevelDB (`DB`).
  The tasks of a `Managed` object (`addTask()`) run one after the other, in order, on worker threads created when they
  are needed (8 at most, `TaskManager`): an object with tasks waits in one list shared by the workers, which take one
  task at a time, so a slow object doesn't delay the others. A task that is dropped (`cancelTasks()`, end of the
  manager) gets its disposer called instead (`Task::setDisposer()`), to release what its arguments own.
  A class running tasks calls `cancelTasks()` first in its destructor, and one that owns the
  payload of its messages (`onMessageLost()`) calls `cleanupMessages()` there: the base destructors run too late for both.
  A message isn't addressed to its `Messages` object but to the target of the object, a block that outlives it (each
  message and each handle has a reference): `postMessage()` returns false once the object stopped accepting messages
  (`cleanupMessages()`, destructor), the message is deleted and what it refers to is left to the caller. A thread whose
  life isn't bound to the one of the object keeps a `Messages::Handle` (`messagesHandle()`), never a pointer: the
  sources of `src/AV` send their events this way (`AVSourceEventInterface::setEventTarget()`). Messages are always
  given to `onMessage()` by the thread of the loop, so the object must be destroyed by that thread.
- **Stylo**, the style engine of Servo and Firefox, is the only style engine (since 2026-12-18: the cascade in
  JS, `cascade.js`, and the selector engine in C++, `src/Style` with `StyleNode` and `StyleRules`, were
  removed, with the switches that chose between them). It styles the display tree (below), so every document,
  and what is native never knows the DOM (`ROADMAP.md`).
  `tools/stylo-host` (Rust, a C interface: `capi.rs`) hosts it, and `Binding/StyloLibrary.{h,cpp}` is what
  calls the host (`NIDIUM_STYLO_FUNCTIONS` is the list of its functions: one added to `capi.rs` is added there).
  What the host does that Stylo doesn't for such a tree: each child of the root is a root (`roots()`, each a
  `:root`); names keep their case and have no namespace unless they are given one (the DOM gives the one of
  HTML); `known()` renames the properties nidium has under another name, in declarations only; the colors
  given to what paints are sRGB (`displayed_colors()`: `oklch()`, `color()`... converted, `getComputedStyle()`
  keeps the computed value); `style_changes()` tells which structs of a style differ from the one before
  (`struct_bit()`: a property that isn't in its list is read again at each restyle), the color of the text
  included, which `currentcolor` follows; a value that doesn't fit the buffer of the caller gives its length,
  and C++ asks again (`Styler::read()`). It reads no file: a sheet is given as its text, with its
  URL and its media queries, and gets a number (`add_sheet()`, which puts it after the others or before
  the one `before` names; `remove_sheet()`): one that comes or goes only invalidates what its rules can be
  about. What a sheet imports is asked, while it's parsed, to who gives it (`Importer`, a
  `StylesheetLoader` of Stylo over a callback: the `importer` of `tree.addSheet()`), 8 levels deep at most;
  what can't be read is an empty sheet. It also tells what CSS says without a tree: whether media queries
  match the window (`media_matches()`), a condition of `@supports` (`supports()`), what declarations give
  a property (`declared()`: a longhand of a shorthand, a shorthand of its longhands), the longhands
  (`longhands()`). These are `tree.matchMedia()`, `DisplayTree.supports()`, `declared()` and `longhands()`
  for JS, and `node.computed(property, pseudo, true)` gives colors as they are painted. It also answers the selectors (`matches()`, `closest()`, `query()`:
  `style::dom_apis`, a cache of parsed selectors), which `DisplayNode` has for JS.
  Stylo has no stable interface: `Cargo.toml` pins the commit the host was written against. Many features of CSS are
  behind preferences that are off by default, without a word (`:has()` never matched until 2026-12-17): `prefs()` in
  `lib.rs` turns on the ones nidium has; look at `stylo_static_prefs/preferences.toml` first when something is ignored.
  What a `:has()` depends on isn't followed by Stylo in such a host: `has_changed()` and `restyle_anchors()` do it.
  A panic of the host ends the application.
  Its tests: `cargo test --release --locked --lib` in `tools/stylo-host` (give another `CARGO_TARGET_DIR`), which need
  no nidium: a rule that isn't applied is reproduced there first. Then `tests/dom/run.sh styles`.
  The host is a dependency of the frontend, always:
  cargo builds `tools/stylo-host` as a static library when cmake configures (the crates of its `Cargo.lock`
  are downloaded then), again when its sources change, and the frontend links it. It's built as one unit (fat
  LTO): the executable exports its symbols, and its linker would otherwise keep the whole library.
  On Linux everything but its C interface is then made local (`ld -r`, `objcopy`): SpiderMonkey has the standard
  library of Rust too, and the linker refuses what is defined twice.
  `NIDIUM_STYLO_LIB` names another build of the host to load instead (the `.dylib` that `cargo build --release`
  makes there), which is how a change of the host is tried without configuring again.
- `src/IO`, `src/Net`: streams. `Path::CreateStream()` picks the `Stream` class from the scheme: `file://`, `http://`,
  `embed://`, `user://`, `private://`, ...
  `HTTPStream` keeps the body in anonymous memory that never moves (packets are read by the audio thread while data
  arrives). Without `Content-Length` it reserves 1 GB of address space; a stream read by packets discards what was read.
- HTTP (`src/Net`): `HTTPParser` (`HTTPParser.h`) is the only code that calls llhttp, for the client (`HTTP`), the
  connections of the server (`HTTPClientConnection`) and the handshake of a WebSocket client. `parse()` is given
  what was received and stops at the end of each message (llhttp is paused in `on_message_complete`): what a
  complete message leads to (a response to write, the next request, the connection closed, the object deleted) is
  done by the caller once `parse()` returned, never from a callback of llhttp, which is what made the binding
  fragile before 2026-12-15. The two hooks that run inside (`onHTTPHeaders()`, `onHTTPBody()`) can call `reset()`,
  which is applied when llhttp returns (`kStatus_Aborted`), nothing more. It keeps the headers (`HTTPHeaders`:
  lower case names, the values of a name joined; the trailers of a chunked body are read and dropped, merged
  they would pass for headers), and has the limits (64 KB of headers, 512 of them, a body size).
  `HTTPURL` (`HTTP.h`) is the URLs of `http(s)://` and `ws(s)://`, read by ada: nothing else parses one.
  - Client (`HTTP`, one connection, one request at a time): the delegate is told last (`onRequest()`, `onError()`),
    and can start another request from there (`m_Generation` tells what follows that the request isn't the same
    anymore). Interim responses (1xx) are skipped, redirections (301, 302, 303, 307, 308) are followed in
    `responseEnded()`, the timeout is about silence (`m_LastActivity`), and a kept connection the server closed
    before any byte of the response is replaced once (`m_Reused`).
  - Server: the requests of a connection are handled one at a time. What a client sends while its response isn't
    ended waits in `m_Backlog` (1 MB at most) and is read from a timer of 0 ms once it is (`Drain`). It also
    waits while the client has more than 1 MB of responses to read (`outputBlocked()`, what the socket still has
    to send: libapenetwork queues what can't be written without any limit, and never calls `on_drain`, so the
    timer asks again every 20 ms). A `CONNECT` is answered 405 and closed: llhttp ends it at its headers. A connection
    is never deleted while one of its functions runs (`m_Busy`, `m_Destroyed`): JS called from there can stop the
    server. `HTTPResponse` is detached from its connection when either goes: `write()` and `end()` then do
    nothing and return false. The headers `writeHead()` gives are sent with the first write, with `end()`, or when
    the handler returns.
  - Tests: `tests/gunittest/http.cpp` (the parser fed any number of bytes at a time, the limits, the URLs, the
    request line), and `tests/jsunittest/HTTP`: the client against servers that are sockets, which answer exact
    bytes (`fakeServer()`), the server with clients that are sockets (`raw()`). A new case goes there, not to the
    tests server.
- `src/Binding`: everything exposed to JS. `NidiumJS` owns the runtime. A class is exposed with `ClassMapper<T>`
  (`ClassMapperWithEvents<T>` for event targets): declare with `NIDIUM_DECL_JSCALL(foo)`, implement `JS_foo()`, list it with
  `CLASSMAPPER_FN`.
  A method that only needs its arguments is a typed native (`Binding/JSArgs.h`): declare it with C++ parameters
  (`void JS_drawArrays(GLenum mode, GLint first, GLsizei count)`) and list it with `CLASSMAPPER_FN_TYPED(cls, drawArrays)`.
  The arguments are converted from the types of the parameters: numbers, `bool`, `JS::HandleString/Object/Value`,
  `Foo &` for a native object that must be given and `Foo *` when null is accepted ("Invalid argument" otherwise),
  `std::optional<>` for the last arguments that can be left out, and `JSContext *` first if needed. What it returns
  is the result (a null `JSObject *`/`JSString *` with a pending exception fails the call).
  The other natives convert with `ConvertArgs(cx, args, required, &a, &b...)`, also chosen by the type of each
  variable (a `JS::Rooted` for strings, objects and values); what isn't given is left untouched.
  ES modules are loaded by `JSModuleLoader` (the load hook of the engine, used by static imports and `import()`):
  a module is known by the location `Core::Path` gives, files are read at once when their scheme allows it and through
  the messages of their `Stream` otherwise (each file once, every import of it waits in its `Fetch`). The file given
  to the server (whatever its extension), `preload.js` and the `<script type="module">` of `<assets>` are main modules
  (`NidiumJS::LoadModule*()`); the errors nobody handles are reported like any unhandled rejection.
  **There is no `require()` and no CommonJS** (removed in December 2026): a CommonJS file is read as a module, where
  `module` doesn't exist, and a CommonJS package of npm (React) goes through a bundler (Vite, below). Plain names
  are first the native modules of nidium (`JSModuleLoader::RegisterNative()`: `OS`, `VM`, `DB`): the object a
  module makes is the default export, and each of its own properties, the methods included, a named export
  (`import OS, { platform } from "OS"`, `loadNative()`). Then packages (`modules`, `node_modules`, `package.json`:
  `exports` with the `nidium`, `browser`, `import`, `module` and `default` conditions, `module`, `main`), then the
  directories of `NIDIUM_MODULE_PATH`. A shared library (`.dylib`, `.so`, `NIDIUM_JS_REGISTER_MODULE()`) is
  imported by its path. `load()` still runs a classic script in the global scope. See
  `docs/guide/system/modules.md`. Only the main context has a loader: `import()` is rejected in a `Thread`.
- `src/Graphics`: `CanvasHandler` is the node of the tree of elements (position, Yoga layout, events) and owns a
  `CanvasContext`, either 2D (`SkiaContext`/`Canvas2DContext`), WebGL (`Canvas3DContext`) or WebGPU (`JSGPUCanvasContext`, see the WebGPU section). `Frontend::Context` composes the
  tree on screen (`Context::frame()`): Skia draws the 2D canvases in the framebuffer of the window, each run of them
  as one set of images (`CanvasContext::composeImage()` gives the texture of a canvas, not a copy; drawing them one
  by one is ten times slower, Skia tries to merge each draw with the previous ones). A canvas with its own OpenGL
  program (a shader, deformed vertices, WebGL) is drawn directly (`preComposeOn()`): Skia is flushed before, and
  its state reset after.
  A 2D canvas with `ownSurface = false` has no surface: its
  `SkiaContext` records what is drawn (`CreateRecording()`), and the frame draws the record on the window
  (`composePicture()`), clipped to the size the surface would have. Repainting it costs no render pass, and it has no
  texture. A record that costs to draw again (a path, a shadow: `willDraw(cost)`) and wasn't changed for 3 frames is
  drawn once in a texture (`cachePicture()`), dropped when the canvas is drawn again. A translucent canvas
  is drawn as a whole (in a layer, 20 us each) unless its record is one shape (`willDraw(cost, flat)`,
  `recordNeedsLayer()`): the frame then plays it with paints that have its opacity (`OpacityCanvas` in
  `Context.cpp`), which is what hundreds of translucent elements that move need. What needs pixels gives the
  context a surface for good (`useSurface()`: reading or writing pixels, `clearRect()` of a part, another blend mode,
  a shader, 5 frames drawn over each other without `clear()`). The state of the SkCanvas is rebuilt on the new canvas
  each time (`restoreCanvasState()`: `_State` keeps the clips and the matrix of each `save()`), so add what changes
  the SkCanvas state there. A function of `SkiaContext` that draws calls `willDraw()`.
  A canvas can also be a box of CSS (`canvas.setBox(boxStyle, paragraph)`, `CanvasHandler::setBox()`): its context
  is a `BoxContext` (`CONTEXT_BOX`), native and owned by the `CanvasHandler`, which paints a background, borders,
  shadows, an outline and a text from a shared `BoxStyle`, with the functions of `SkiaContext` (so the same pixels
  as JS gives). It draws through a `SkiaContext` it makes for the time of the painting and only keeps its
  record (`SkiaContext::takeRecord()`, a `CanvasRecord`: the picture and what the compositor needs to know of it,
  also what a 2D context that records has), which is much lighter than a context. No `paint` event, no JS when it's
  painted (`docs/guide/graphics/canvas.md` for applications).
  `Graphics/DisplayTree.{h,cpp}` makes such boxes from a tree of nodes (`DisplayTree`, `DisplayNode`,
  `DisplayStyle`; `Binding/JSDisplay.cpp` for JS, `docs/guide/graphics/display.md`): elements that have a style
  and texts, of which it makes the boxes, the runs (a paragraph for the text and the inline elements between two
  blocks), the spans and the atoms (`syncChildren()`, `collect()`, `endRun()`, `settle()`, `order()`,
  `layout()`, `place()`: the algorithm `dom/display.js` had in JS until 2026-12-18, see Text in the DOM
  section). Its canvases are `CanvasHandler`s without a JS object, owned by their
  node. The frame calls `flush()` before the layout and `place()` after it (`Context::m_DisplayTrees`). Nodes
  are embedded in their JS object and finalized in any order: an item (a box, a run) takes itself out of what
  holds it when it goes, and a run keeps the text styles it was made with (`shared_ptr`, compared by value:
  the `DisplayStyle` they come from can be gone).
  The tree also computes the styles (`DisplayTree::addSheet()`, `adopt()`, `styleFlush()`;
  `Graphics/ComputedDisplayStyle.cpp` makes a `DisplayStyle` from computed values), and is what displays a
  document: `dom/display.js` gives each node of the DOM one native node and tells it what the document is
  told (see Display, in the DOM section). What the tree doesn't draw (a field, an image, a `<canvas>`, a
  control, a background with layers, a box that scrolls) is a canvas of `display.js` given to the node as
  its box (`node.setCanvas()`, a "foreign" box), painted and driven by the code of `display.js`, with a
  style read from Stylo: to become native one by one (`ROADMAP.md`). `getComputedStyle()` is answered by
  the tree too, pseudo-elements included (`node.computed(property, pseudo)`).
  After a change of the tree or of `display.js`: `tests/dom/run.sh interact` (61 checks through what an
  application can ask), `run.sh display` (230; 212 of 217 on Linux), `run.sh styles` (random documents,
  selectors and changes: the styles have to be the ones of the rules an element `matches()`, which is still
  `selectors.js`, so two engines are compared) and `run.sh targets`.
  What 5,000 nodes whose style changes at each frame cost (2026-12-17, a frame of 14.8 ms): Stylo 2.7 ms,
  giving the styles to the nodes 5.4 ms (the values come as text, a `DisplayStyle` is made of each),
  the boxes 1.7 ms, the layout and the window 2.7 ms. `ROADMAP.md` has the detail and what would cut it.
  What is behind a canvas can be drawn by nidium (`canvas.backgroundEffect`, `BoxStyle`'s `effect`, `backdrop-filter`):
  `Graphics/BackgroundEffect.{h,cpp}` filters what the window has there (blur, colors) and runs a shader (SkSL), `Context::frame()`
  says when. The canvas keeps the filtered image (`CanvasHandler::backdrop()`) with a number made of everything that was composed
  under it (`Composed::under`): the same number, the same image, so what moves over it costs no blur. An effect is a part of the key
  of its canvas, with its own pixels (`Composition::effect`, `effectBounds`). An image that has to be made again reads pixels this
  frame draws: the parts of a partial redraw are joined until one has all of what it reads (around a part the window has an older
  frame, with what was over the effect). `NIDIUM_VERIFY_REDRAW=1` makes the effects again for the full redraw: without that join
  it finds hundreds of frames. The other differences it finds (1 to 5 in 255 on the edge of a round corner cut by a part) are the ones of
  Skia, with or without effect. `getFrameStats().backdrops` counts the images made.
  A canvas and its context are two JS objects: the context traces its canvas, and each one tells the other when
  it's destroyed (`CanvasHandler::detachContext()`), `CanvasContext::getHandler()` can be null.
  The surface of a canvas has the size of its layout, in pixels of the display, unless it was given its own
  (`canvas.setSurfaceSize()`, `CanvasHandler::hasSurfaceSize()`, before its context is made): the layout then
  leaves it alone, the frame stretches it to the canvas (`Context::frame()`, and `getComposedSize()` for the ones
  drawn with `preComposeOn()`), and a unit of its contexts is a pixel of it. Each context therefore has its
  pixel ratio (`CanvasContext::getPixelRatio()`, `SkiaContext::m_Ratio`): what a context draws or measures never
  asks the system for the one of the display.
  A canvas without context has no surface: it's laid out, gets the mouse events and the `paint` event, but isn't
  composed. The surfaces are kept by `SurfaceCache`: the one of a destroyed canvas is given to the next canvas of the
  same size, or released after 1 to 2s (`SurfaceCache::sweep()`). What a context does to the SkCanvas of its
  surface is above a `save()` the surface makes (`CanvasSurface::Guard()`): the first clips of a context have no
  `save()` before them, and a clip can't be made bigger, so `reset()` drops everything down to this one for the
  next canvas. Don't `restoreToCount(1)` such a canvas elsewhere.
- `src/Frontend`: NML loading (`NML`), assets, frame & input handling.
  A frame is only drawn when something may have changed (`Context::needsFrame()`): some JS ran, a message was
  delivered, an event of the window arrived or a `requestAnimationFrame()` callback waits. Native code changing what is
  displayed without any of these calls `Context::requestFrame()` (see `JSVideo::frameCallback()`).
  A frame that runs (callbacks, layout, events, `paint`) only draws and presents the window if it would show something
  else: `Context::frame()` first asks every canvas of the composition list what it displays (`composePicture()`,
  `composeImage()`), and compares the list (`Context::Composition`: the canvas, its position, clip and opacity, and
  what identifies its pixels) with the one of the last frame drawn. JS that changes nothing visible (a timer, drawing
  on a hidden canvas) then costs the layout, not a frame. The two hooks the DOM has in each frame
  (`_onbeforelayout`, `_onafterlayout`) are JS too: one that says it had nothing to do (it returns true, or
  null for the second) isn't counted (`JSWindow::idleEntries()`), so a document at rest runs no frame at all
  (it ran one at each refresh until December 2026). One that did something is counted: the listeners of the
  events it fired can have changed what is displayed after it looked. What identifies the pixels: the id of the record or of the
  snapshot of the surface (Skia changes it when something is drawn), a counter for WebGL through ANGLE (any call) and
  for a `ShaderLayer` (the program ran again). A context that can't tell leaves `Composed::content` to 0 and the window
  is always drawn: the canvases drawn with `preComposeOn()` (shaders and WebGL of the OpenGL builds). With OpenGL the
  same picture is drawn twice before frames are skipped (two buffers). What makes the window lose its content calls
  `Context::forceDraw()`. `document.getFrameStats()` counts the frames run and the ones drawn (used by the tests).
  `NIDIUM_NO_FRAME_SKIP=1` draws every frame that is run (what was done before, to compare), and
  `NIDIUM_CONTINUOUS_FRAMES=1` runs and draws a frame at every refresh, as in 2018.
  A frame that is drawn only draws the parts of the window that changed (Metal only): the difference between the
  two lists gives the damage (`damageBetween()` in `Context::frame()`: where each canvas that changed, came or went
  was and is, `Composition::bounds`; a change of order gives up and draws everything), each part is drawn alone
  (clip, clear, then only the canvases that touch it, in order), and the rest of the image is left as it is. The
  window has 2 or 3 images used in turn, and the one a frame draws in is 2 or 3 frames old: each image accumulates
  the damage of the frames it missed (`MetalContext::addDamage()`, given back by `nextSurface()`), and is drawn
  entirely the first time and after `damageAll()`. Whatever makes a canvas draw somewhere must therefore be in its
  `Composition` (the key that is compared) and inside its `bounds`: something drawn on the window that isn't there
  stays wrong on screen. `NIDIUM_VERIFY_REDRAW=1` checks it: each frame that drew a part of the window is compared,
  pixel by pixel, with the whole window drawn apart, and a difference prints a `[redraw] MISMATCH` line (also
  counted in `document.getFrameStats().mismatches`). Run the frontend tests and a few applications with it after
  changing the composition; `NIDIUM_NO_PARTIAL_REDRAW=1` draws the whole window, to compare. Known
  differences, which aren't forgotten parts: a background with round corners that is a gradient or an image
  (`dom/paint.js` clips to the round shape, then fills a rectangle) is smoothed differently by Skia when
  another clip is there, so the pixels of such corners differ a little (`dom-showcase`, Animation page).
  With OpenGL the
  window is always drawn entirely (the content of the back buffer after a swap isn't known; `EGL_EXT_buffer_age`
  would tell on Linux).
  On macOS the frames are paced by the display: a `CVDisplayLink` thread calls `UIInterface::displayTick()` at each
  refresh, which wakes the loop up to run `UIInterface::tick()` (events of the system, then a frame if needed), and the
  buffers are swapped without waiting (swap interval 0), so the loop is never blocked by the display.
  `requestAnimationFrame()` callbacks get the time the frame will be displayed at. When the link doesn't tick (display
  asleep, or `NIDIUM_NO_DISPLAY_LINK=1`), the `HandleEvents` timer runs `tick()` every 8ms as before
- `src/Interface`: window/OS integration, one directory per platform
- `src/AV`: audio graph & video. Each audio source that reads a file or a stream has its decode thread
  (`AudioSource::decodeThread()`), which fills the ring buffer of the source and sleeps when it's full; `wakeup()` is
  called by what gives it work (open, seek, play, a block read by the graph). The reads of FFmpeg block in
  `AVStreamReader::_read()` until the main thread has the data; `finish()` makes them fail at once, so always call
  it before joining a thread (the main thread would wait for a read that waits for it).
  A video has its decode thread, which fills a buffer of 16 frames; the main thread displays them with a timer
  (`Video::displayFrame()`): the next picture stays in the buffer until the clock of the video reaches its time
  (`Video::clockNow()`), and the ones that are late are dropped only when a later one is due too. The clock is
  what is heard of its sound (`AudioSource::getHeardClock()`) while some gets to the device, and the time that
  passed otherwise (no sound, none at this place of the file, a sound that ends first). The first picture after
  `play()` or a seek is displayed at once and starts the sound: the next ones wait until it's heard (0.2 s with
  the speakers of a display). The sound of a video never keeps the graph waiting
  (`VideoAudioSource::isReady()`), and the graph wakes the decode thread when it took a block (`wakeup()`). It also decodes the audio of the video: what it shares with the main thread (the audio source,
  the queue of audio packets) is used under `m_AudioLock`. A round of this thread decodes one picture, then
  the sound, and goes on without waiting while the buffer has room: pictures that take longer to decode than
  they last never fill it, and the sound must not wait for that. It reads packets in advance, 64 of each stream
  (`Video::PacketQueue`, which owns them), and no more once one stream has 512 or 64 MB wait: the other may
  have none in this part of the file. The audio source of a video takes its packets from there
  (`VideoAudioSource::buffer()`), in a packet of its own like any source.
  The graph is run by the queue thread (`Audio::processQueue()`), one block per round, and only when every source that
  plays has a block (`isReady()`): a source that doesn't play gives silence, and one that ends gives what it has
  left, which is rarely a block. Each node owns one block per channel (`m_Frames`): a round goes through the nodes
  in order (`Audio::m_Order`), each one gets the sum of what its inputs are wired to in its frames (`AudioNode::run()`)
  and works there (`process()`). A wire is two entries, in the list of the output it comes from and in the one of
  the input it goes to (`NodeLink::m_Wires`). Each time a wire or a node comes or goes, with the queue locked,
  `Audio::updateGraph()` computes which nodes are processed (`m_IsConnected`: a way to a source and a way to a
  target) and their order: a node after the ones it's fed by. In a loop one of them goes first and reads the block
  the other made at the round before: a feedback is a block late.
  swresample converts the samples to what the graph uses (float, the channels of the source node, sample rate of
  the output). The clock of a source (`getClock()`) is what is heard of its file now: each block the graph takes
  from a source is known in the file and in what the graph gave to the output (`m_AnchorPts`, `m_AnchorFrame`,
  `Audio::m_FramesQueued`), and `Audio::getHeardFrame()` tells which of these frames is heard, from what the
  callback of the device took, when, and the latency of the device. It moves with the time (counting what waits
  in the buffers moved by steps of 10 ms). A source that doesn't play is where it will go on from.
  The sound goes out through an `AudioOutput` (`AudioOutput.h`): the default device of the system, opened when the
  `target` node is created, which asks for its samples in a callback of one of its threads. It's the only code
  that knows the library behind, one file each (`AudioOutputCubeb.cpp`, `AudioOutputPortAudio.cpp`, chosen by
  `NIDIUM_AUDIO_BACKEND`); the rest of `src/AV` builds without either (`RingBuffer.h` is nidium's). Between the
  graph and the device, a ring buffer of interleaved samples: the queue thread writes a block while less than
  what the device asks for at once plus one block waits there (`Audio::canWriteFrame()`), so a round that comes a
  period late isn't a gap. A block is 1024 frames by default and the sample rate is the one of the device
  (`Audio.getContext(bufferSize, channels, sampleRate)` chooses otherwise). `Audio::getLatency()` is what waits
  there plus what the device says it takes (`AudioContext.latency`; 0.11 s with the speakers of a display, most of
  it the device), and is what the clock of a source subtracts. `AudioContext.underruns` counts the times the
  device got less than it asked for while a source played: tests can tell a gap without hearing it.
  On macOS cubeb plays with its backend in Rust (`AudioContext.backend` is `"cubeb/audiounit-rust"`), the one
  Firefox uses and the only one that is maintained: a repository of its own, fetched as a dependency, copied
  in the sources of cubeb and built by cargo with the crates its `Cargo.lock` names (downloaded when cmake
  configures; bindgen needs the libclang of Xcode), without the private APIs of CoreAudio. The older one in
  C++ is in the library too, and is the only one with `-DNIDIUM_CUBEB_RUST=OFF` (`"cubeb/audiounit"`; cubeb
  says it will remove it). The executable then has three Rust libraries, this one, the one of SpiderMonkey
  and the host of Stylo (`NIDIUM_STYLO`), each with its copy of the standard library: the linker warns about two
  duplicate symbols (`rust_eh_personality`, `EMPTY_PANIC`) and keeps one, which is fine as long as all are built
  by the same rustc.
  On Linux cubeb plays with its PulseAudio backend in C, patched (`patch/cubeb_pulse_latency.patch`): it
  asserted that the server never tells a negative latency, in a file that keeps its assertions in every build,
  and PipeWire tells one now and then (seen once, four minutes into a session, with a visualizer drawing; the
  process ended with `Assertion '!negative' failed`). The call fails instead, and the output gives the latency
  it was told last (`AudioOutputCubeb.cpp`), so that the clocks don't jump. Not reproduced on purpose: the
  patched build wasn't seen getting such an answer.
  The microphone (`AudioInput.h`, December 2026) is apart from the graph: `AudioInput` is the device (`AudioInputCubeb.cpp`,
  `AudioInputPortAudio.cpp`, and the ones of the tests, `test:…`, in `AudioInput.cpp`), `AudioCapture` cuts what it
  hears in blocks for the thread of the loop (a ring buffer, one message at a time), `Binding/JSAudioInput.cpp` is
  `Audio.openInput()`: found and opened by a worker, the permission of macOS asked in between (`AudioPermission.mm`).
  `AudioDevice::List()` asks the system, with a context of its own, and `Audio::setOutputDevice()` changes the output
  under a graph that plays.
  cubeb follows the default device when it changes (not tried), PortAudio doesn't. What the threads of `src/AV`
  share without a lock is atomic (the flags of a source, its clock). The tests of what is played
  (`tests/jsunittest/AV/Graph.js`) listen with a custom node, before a gain of 0: nothing is heard.
  The JS of the `custom` and `custom-source` nodes runs on the queue thread, in a context of its own
  (`JSAudioContext::createContext()`) that has the standard classes, `console` and `ctypes`: a node can ask a
  native library for its samples at each block (how `~/dev/nidium-demo/onde-vue` plays what a library decodes),
  `AV/Graph.js` has a test of it.
  After changing `src/AV`, also run its suites with the other output: `cmake --preset release -B build/portaudio
  -DNIDIUM_AUDIO_BACKEND=portaudio -DNIDIUM_SERVER=OFF -DNIDIUM_BIN_DIR=$PWD/bin-portaudio`.
  A source (a `source` node, a `Video`) does one seek at a time, in its decode thread: `position` set meanwhile
  is ignored, and its `seek` event tells when it's done (`SOURCE_EVENT_SEEK`). A `Video` then shows the picture
  that is on screen at the time asked (`Video::seekInternal()`: the file is read from the keyframe before, and
  the pictures before that one are decoded and left out; a time less than a second after what was decoded is
  reached from there), the last one for a time after it. Its sound is paused from the time a seek is asked
  until that picture is displayed: a source that plays and has no block keeps the whole graph waiting
  (`isReady()`), and every other sound with it. A `Video` that plays or is being opened is a root (`JSVideo::updateRoot()`); otherwise it's collected
  with its canvas when nothing refers to it. Durations are in seconds with their decimals (they were truncated)
- `src/Embed`: the JS of the frontend, ES modules: `preload.js` (the first module of an application), the DOM
  (`dom/`), and a few additions to the native classes (`additions/`)
- `src/libapenetwork` (C): event loop, timers, DNS, TLS. Everything, rendering included, is driven by its timers.
  `APE_loop_wakeup()` is its only thread safe function: it interrupts the wait of the loop (`EVFILT_USER` with kqueue, an
  eventfd with epoll), which then calls the wake up callbacks (`APE_loop_add_wakeup_callback()`, each one checks
  if it has something to do). `Messages::postMessage()` and the display link use it, so a message is
  delivered at once and an idle server doesn't wake up. Nothing has to poll with a short timer anymore.
  Timers are in a binary heap (`ape_timers_next.c`); the ones created or executed during `ape_timers_process()` wait in
  a list until it ends, so each runs at most once per call. A timer keeping its interval is scheduled from the time it
  should have run, not from the time it did. The loop sleeps with a timeout in nanoseconds.
  Sockets have `TCP_NODELAY`. A message written in several parts goes between `APE_socket_cork()` and
  `APE_socket_uncork()`: it's then one packet and one TLS record (up to 64 kB, more is sent directly).
- `docs`: the documentation, markdown only, published on www.nidium.org/docs (repository `nidium/website`, `docs/`:
  `npm run sync` there copies it). `docs/menu.json` is its menu: a new page has to be added to it.
  `docs/guide` has the guides, for who builds applications (and `internals`, `misc/contributing.md`: for who works on
  nidium). `docs/api` is the reference, one page per class: a member is `### name` (`### name()` for a method), its
  signature in a `ts` block, what it does, its parameters when there is more to say than their names and types.
  `docs/api/dom` has the classes of the DOM (`src/Embed/dom`): a page names the
  classes it's about (`classes:`), a small class is in a table of one (`htmlelements.md`, `event.md`). The guides explain
  and link there: no lists of members in them.
  After adding, renaming or removing something JS sees, change its page and run `tools/check_docs.py` (both products
  built): it fails when the reference and the engine differ.
  nidium-server is left out of `docs` for now, on purpose (the user found it confusing, 2026-12-17): nidium is
  the program that runs `.nml` files there, without "frontend" nor "server" products

`libnidiumcore` (Core, IO, Net, most of Binding) is used by both products, `libnidium` is the graphical part.
A file has to be listed in `src/CMakeLists.txt` to be built.

## SpiderMonkey

`tools/mozjs/fetch.sh` extracts the JS engine from the sources of Firefox ESR, `tools/mozjs/build.sh` builds it with `mach`.
`build.sh` first runs `tools/mozjs/icudata.sh`, which builds the data of ICU with the languages nidium keeps (see the
size of the executables, in Build): that takes the sources of the data (`intl/icu/source/data`, 100 MB) and the makefiles
of the tests of ICU, which its configure reads.
To update it: change `MOZJS_VERSION` and `MOZJS_SHA256` in `cmake/Dependencies.cmake`.

Rules for the code using it:

- Include `Binding/JSApi.h`, never `<jsapi.h>`.
- **Calls from C++ to JS go through `JSUtils::CallFunction*()`** (or need a `JSAutoEntry` on the stack). Once the outermost
  one returns, uncaught exceptions are reported and the jobs of the Promises are executed. The engine does neither by itself.
  The exception: a native that calls a function it was given before it returns (the `importer` of
  `tree.addSheet()`) calls `JS_CallFunctionValue()`, so that what the function throws is thrown by the native.
  Through `JSUtils`, such a call made from a job of a promise (after an `await`) is the outermost one: the
  exception was reported and the native failed without one.
- Objects have no private pointer: `JSUtils::GetPrivate()` uses the first reserved slot, so the slots of nidium are only
  accessible with `JSUtils::GetSlot()/SetSlot()` and are declared with `NIDIUM_JSCLASS_HAS_SLOTS(n)`.
- A `ClassMapper` deleted by the GC has a null `m_Instance`: check it in the destructors using the JS object. Destructors run
  during the GC: they can't use other JS objects, nor be postponed after it (their `JS::Heap` members would be dangling).
- A constructor that roots its object (a server that listens, a request already sent) sets `m_Instance` itself
  first: `AssociateObject()`, which runs after it, keeps that root (until 2026-12-15 it forgot it, `unroot()`
  then did nothing and every `WebSocket`, and every `HTTP` made with a callback, was kept for ever).
- `m_Instance` is a weak pointer (`JSInstancePtr`), the JS object owns the native one. It also reads as null between the
  time an incremental collection finds the object dead and the time its finalizer runs: native code reached without going
  through JS (a message, a callback of the loop) must check it. `fireJSEvent()` does. An object waiting for
  something calls `root()`, which avoids the question.
- JS objects move (compacting collections, nursery). A native object never keeps a `JSObject *` or a `JS::Value`: it uses a
  `JS::Heap` that it traces in `jsTrace()` (`NIDIUM_DECL_JSTRACER`, every class has the hook) or that is a root
  (`NidiumLocalContext::RootObjectUntilShutdown()`), and reads it with `get()` or a conversion, not `unbarrieredGet()`.
  The address of a JS object is never a key (the cache of prototypes uses the `JS::Realm`). `m_Instance` follows its
  object through `ClassMapper::JSObjectMoved()`; a class with a second copy of it overrides `jsObjectMoved()` (`JSCanvas`).
  The global of the current thread is `NidiumLocalContext::Get()->getMainGlobal()`.
- `JSAutoByteString` is UTF-8, like the `JS_ReportErrorUTF8()` arguments must be: the engine drops the error otherwise. Use
  `encodeLatin1()` for binary strings only, and `JSUtils::NewString()` for text coming from the system.
- A native returning `true` must not leave an exception pending: check the result of `JS_GetProperty()`, `JS::ToInt32()`, ...
- The contexts of the `Thread`s are children of the main one: `JSThread::StopAll()` must run before it's destroyed.
- A context belongs to a thread. Create it with `NidiumJS::CreateJSContext()`, move values with `JSTransferable` or
  `JSUtils::WriteStructuredClone()`. Even reading a `JS::Heap` of another thread is forbidden (`unbarrieredGet()`).
- Compile functions with `JSUtils::CompileFunction()`: the UTF-8 version of `JS::CompileFunction()` breaks non-ASCII text.
- The force-included `js-config.h` is generated by `build.sh` with defines missing from the one of mozilla. Without them
  nidium and SpiderMonkey disagree on the layout of some classes.
- `NidiumJS::maybeGC()` is called by the loop at each tick and starts a collection every 3s when some JS ran since the
  last one: the engine doesn't know the memory owned by the native objects (surfaces...), its heuristics alone would
  keep them for a long time. Collections of the main context are incremental: each call runs a slice of 2ms until it's
  done (also for the ones the engine starts); the other threads collect in one go. After 10s without any JS, one
  shrinking collection compacts the heap (it also discards the compiled code, so not while the application runs).
  The other collections keep the compiled code of the main realm (`setPreserveJitCode()` in
  `NidiumJS::CreateJSGlobal()`): without it the engine discards it, with what it learned of each script, at every
  collection that isn't started from JS, so every 3 seconds an application ran interpreted again until it was
  compiled again (a fifth of the processor of an application that changes its pages in a loop was the compiler;
  its pages came one and a half to four times sooner once the code was kept, on a Cortex-A72).
  `NIDIUM_NO_INCREMENTAL_GC=1` runs every collection in one go. Finalizers therefore run from the loop too, between
  two callbacks: one that makes a GL context current leaves it so, raw GL calls must select theirs first.
- Event listeners aren't roots: they are traced by their target (`ClassMapperWithEvents::traceEvents()`), so a target
  nobody references is collected with its listeners. One that waits for something calls `root()` until it's done.

Differences for the applications since SpiderMonkey 45: `--strict` forces the strict mode of the main script (it only enabled
more warnings), `window.quit()` is asynchronous, bound functions can't be given to a `Thread` or serialized, and the Mozilla
extensions of JS are gone (`for each`, array comprehensions, `toSource()`, ...). Native modules have to be ported and rebuilt.

After changing bindings, run the tests with the debug engine, it detects most of the misuses of the API (wrong thread, wrong
compartment, missing roots). `JS_GC_ZEAL` forces collections:

```sh
cmake --preset debug -DNIDIUM_SERVER_NO_FORK=ON && cmake --build --preset debug
JS_GC_ZEAL=2,200 ../../bin-debug/nidium-server unittests.js ...     # also 7,10 (nursery), 10,200 (incremental), 14,50 (compacting)
```

## Other dependencies

`cmake/{skia,angle}` replace the build systems of Skia and ANGLE (on Linux too): no GN, depot_tools nor third party
dependencies. They read the lists of files from the upstream `.gni`.

Versions (December 2026), declared in `cmake/Dependencies.cmake`. To update one, change its URL (a release, or the
archive of a commit on GitHub) and its `SHA256` there: cmake downloads and builds it again. Never use a branch or a tag
as URL of a GitHub archive, only a commit.

| | version | notes |
|---|---|---|
| OpenSSL | 4.1.1 | supported until 2027-11-23. The LTS is 3.5 (2030-04-08) and builds the same way. Without what TLS doesn't use (`no-quic`, `no-sm2`...) |
| c-ares | 1.34.9 | |
| zlib | 1.4 | SpiderMonkey has its own copy |
| LZ4 | 1.10.0 | only for the `"tcp-lz4"` sockets (libapenetwork had a copy of 1.7.1) |
| Yoga | v3.2.2 | built by `cmake/yoga` (upstream uses `-Werror`), with one patch (see below) |
| HarfBuzz | 13.1.0 | the commit Skia m159 uses. Only its `harfbuzz.cc`, compiled in `libskia.a` by `cmake/skia` |
| SDL | 3.4.22 | |
| FFmpeg | 9.1 | installed in `build/deps/ffmpeg/out`: its root has a `VERSION` file that `#include <version>` would pick. Only the decoders and demuxers of the lists of `cmake/Dependencies.cmake` |
| ANGLE | chromium/8154 | the branch of Chrome 159, like Skia (both from their GitHub mirrors, pinned to a commit). The translator (ESSL and GLSL outputs), and on macOS `libangle_metal.a`: GLES on Metal, for WebGL |
| Dawn | chromium/8154 | WebGPU (`NIDIUM_WEBGPU`), the branch of Chrome 159 too. No release, no archive, and no such branch on its GitHub mirror: `tools/dawn/fetch.sh` gets a commit from googlesource with git, and what its `DEPS` file names (abseil, the headers of SPIR-V and WebGPU, jinja2 for its generators, the IDL of the specification). Built by its own CMake files, Metal only, as one `libwebgpu_dawn.a` |
| llhttp | v9.5.0 | replaces http-parser, compiled in libnidiumcore |
| ada | 4.1.1 | the URL parser of the `URL` class (the two files of its release), compiled in libnidiumcore |
| leveldb, jsoncpp, libzip | 1.23, 1.9.8, 1.12.1 | leveldb and libzip are built with cmake |
| cubeb | a68c257 | the audio output of Firefox: no release, a commit of its master branch |
| cubeb-coreaudio-rs | 840f69c | the macOS backend of cubeb, in Rust: the commit cubeb has as a submodule (`git ls-tree <commit> src/` in cubeb gives it), to update with it |
| PortAudio | v19.7.0 | only with `-DNIDIUM_AUDIO_BACKEND=portaudio` (its last release, from 2021) |
| googletest | 1.17.0 | only with `NIDIUM_UNIT_TESTS` |
| libpng, libjpeg-turbo, libwebp | 1.6.59, 3.2.2, 1.6.0 | Linux only, static, for the codecs of Skia (CoreGraphics decodes on macOS) |

Not updated: rapidxml 1.13. libcoroutine, basekit and zita-resampler were removed with the coroutines of the audio
sources (swresample resamples). giflib, gperftools, jemalloc, breakpad and the Android SDK aren't dependencies
anymore (unused or dead recipes), libnotify is the one of the system, loaded when a notification is sent (Linux).

- OpenSSL is built with `no-deprecated` and nidium with `OPENSSL_NO_DEPRECATED`: only the current API compiles. The default
  key share of TLS 1.3 is now post-quantum (X25519MLKEM768, a ClientHello over 1 kB): a few old servers reset such
  connections, which gives "Disconnected" instead of a TLS error.
- SHA-1, HMAC and Base64 are the ones of OpenSSL (`Core::Utils`, WebSocket handshake).
- DNS (`ape_dns.c`) uses `ares_getaddrinfo()`, IPv4 only. A timer runs while queries are pending, so an unreachable resolver
  ends with an error after about 10s. `APE_socket_connect()` returns -1 when the resolution fails synchronously.
- llhttp is only called by `Net::HTTPParser` (see HTTP, in Architecture). It stays in error after a parse error
  (the connection is closed), and what it reports by pausing (the end of a message, an upgrade) leaves the rest
  of the data at `llhttp_get_error_pos()`.
- Yoga is patched (`patch/yoga_flex_freeze.patch`): when an item of a line was frozen at its minimum (or its
  maximum), the items after it were given what it left to work out their own share of the free space, with the
  free space of the whole line: the next one was frozen at its minimum too, the space that was missing came out
  as space to spare, and nothing shrank at all (a name with `flex-shrink: 20` before a search field with a
  `min-width`: the name came back whole and the field went out of its box). The share of each item is now worked
  out from the factors of the whole line. `Layout.js` has the case. Yoga still isn't the algorithm of CSS, which
  freezes items until none is left to freeze.
- Yoga 3 follows the W3C behaviors but for one errata (`Frontend::Context`): an out of flow child (`position: "relative"`
  or `"absolute"` in nidium) without `left` (or `top`) starts at the edge of its parent, not after its padding, as
  with the Yoga of 2017 (the framework of 2016 relied on it). Its size in percents is relative
  to the padding box of its parent, it was the content box with the old Yoga.
- SDL3 is built without its audio (`SDL_AUDIO=OFF`): window and events only. It doesn't enable text input by default: `UIInterface` calls `SDL_StartTextInput()`. Native handles come from the
  properties of the window (`SDL_PROP_WINDOW_COCOA_WINDOW_POINTER`...); nothing asks for them on Linux.
  Its video drivers are the ones whose headers were installed when it was built (X11, Wayland, KMS), loaded at
  run time.
- FFmpeg: `src/AV` uses `avcodec_send_packet()`/`avcodec_receive_frame()` and owns its `AVCodecContext`. At the end of a
  file the decoders are drained (`m_Draining`): any seek has to flush them before they accept packets again. A source
  reading through its own `AVIOContext` frees it with `freeIOContext()`, FFmpeg doesn't. Durations and metadata
  can differ from one FFmpeg version to another (`comment-eng`, start time of Ogg files): three tests have such values.
- A seek of `Video` can be asked while the decode thread fills the buffer of frames: frames have the serial of their seek
  (`m_SeekSerial`) and `display()` drops the old ones.
- Video frames aren't copied nor converted by the CPU: the frames of the pool (`Video::m_Frames`) refer to the buffers of
  the decoder, and `Graphics::VideoFrameImage()` makes a Skia YUV image of one (the GPU converts to RGB when it's
  drawn, with the matrix and the range of the frame: BT.601/709/2020, limited or full). On macOS, H.264/HEVC/VP9... are
  decoded by VideoToolbox (`hw_device_ctx`) and the two planes of the IOSurface of a frame are textures of Metal
  (`MetalContext::WrapIOSurface()`), or rectangle textures of OpenGL (`CGLTexImageIOSurface2D`), so a frame never
  leaves the GPU. `NIDIUM_NO_HW_DECODING=1` decodes with the CPU (several threads): its planes are uploaded as
  they are. A video of 10 bits is drawn the same way, with textures of 16 bits: the planes of VideoToolbox have
  the 10 bits in the high ones, and the planes the decoders of the CPU give (the samples in the low bits) are
  first made planes of 16 bits by swscale (`Video::convertFrame()`: a shift, 4K at 24 pictures per second was 6
  when they were converted to RGBA). Only what is left (alpha, palettes, RGB, 4:2:2 from the hardware...) is
  converted to RGBA by swscale. A frame given to swscale gets the transfer function and the primaries of its
  source first: it would convert HDR its own way otherwise.
- HDR (PQ: HDR10, and the base layer of Dolby Vision) is drawn for a display that isn't: the image of such a
  frame is drawn with a color filter (`Graphics::VideoFrameColorFilter()`, a runtime effect of Skia, so on the
  GPU) that brings what is brighter than the display back in its range with the curve of BT.2390 (white is
  203 nits; the brightest of the file is what it says, `MaxCLL` or its mastering display, 1000 nits otherwise),
  converts BT.2020 to BT.709 and encodes with a gamma of 2.4: what a video that isn't HDR has. Without it
  the picture is gray and pale. `tests/jsunittest/AV/colors-pq.mp4` checks its numbers.
- A frame of the pool is "used" (`m_FrameUsed`, under `m_FramesLock`) from the time the decode thread picks it until
  the main thread has drawn or dropped it. The buffer of frames is only read under this lock, a flush included.
  Each display timer gets its `TimerItem`: all are known until they fire, so none outlives the video.

## Skia

The sources are the `chrome/m159` branch with one patch (`patch/skia_tokenizer.patch`, see the text below). Include its
headers from its root (`"include/core/SkCanvas.h"`).

- `cmake/skia/config/include/config/SkUserConfig.h` replaces the file of the same name of Skia, for both Skia and nidium: an
  option that changes the public headers goes there, not in the `CMakeLists.txt` files.
- Ganesh is built with its OpenGL backend and its Metal one on macOS (`SK_METAL`), its Vulkan one on Linux (`SK_VULKAN`,
  with the Vulkan Memory Allocator): the same Skia API for all.
- `NIDIUM_METAL` (macOS only, and the default there) builds a frontend without
  any OpenGL context: `Graphics::MetalContext` (Objective-C++ behind a C++ header) owns the device, the queue and
  the layer of the window. The images of the window are IOSurfaces (2 or 3, 4 at most): each frame draws straight in
  one the window server doesn't use anymore (`SkiaContext::useNextWindowSurface()`), then gives it to the layer as
  its content (`UIInterface::present()`). Nothing waits for the display, as with OpenGL: the drawables of a
  `CAMetalLayer` aren't used, `nextDrawable` blocks the loop (2.5 ms per frame on average at 120 Hz). The last image
  stays the surface of the root canvas until the next frame, so the window can be read back (`readScreenPixel()`).
  The IOSurfaces of WebGL and of the video frames are wrapped as
  textures of Metal (`MetalContext::WrapIOSurface()`). `Context::getGLState()` and the `m_GLState` of the contexts
  are null in such a build, and nothing may call OpenGL.
  What the frame and the window ask `MetalContext` (the next image, what changed, present, read back) is the
  interface `Graphics::WindowRenderer`, for another backend to have it: what is there because the window isn't
  drawn with OpenGL is under `#ifdef NIDIUM_WINDOW_RENDERER`, what is about Metal, IOSurfaces or ANGLE on Metal
  (`ShaderLayer`) under `#ifdef NIDIUM_METAL`.
  OpenGL is what Linux has by default, so it must keep building and working on macOS too. After changing what draws, also
  build and run the frontend tests of the OpenGL one, next to the default build: `cmake --preset release -B build/gl
  -DNIDIUM_WEBGL_ANGLE=OFF -DNIDIUM_SERVER=OFF -DNIDIUM_BIN_DIR=$PWD/bin-gl` (everything on the OpenGL of the system,
  as on Linux: `NIDIUM_METAL` is then off by default), and the one with `-DNIDIUM_METAL=OFF` alone (Skia on OpenGL,
  WebGL through ANGLE). A build directory configured before Metal was the default keeps `NIDIUM_METAL=OFF`
  in its cache: `cmake --preset release -UNIDIUM_METAL`.
  The shader (or the deformed vertices) of a 2D canvas is then a `Graphics::ShaderLayer`: a GLES program run by ANGLE
  in its own context, which draws the texture of the Skia surface of the canvas (used as it is: an EGL image of the
  Metal texture, ANGLE is created on the device of Skia) in an IOSurface that the compositor draws as the image of
  the canvas (`Canvas2DContext::composeImage()`), like a WebGL canvas. Skia and ANGLE have each their queue of
  commands: Skia signals a shared event once the canvas is drawn (`MetalContext::SignalWhenDrawn()`) and ANGLE waits
  for it on the GPU (`ANGLEContext::waitEvent()`); the other way, `ANGLEContext::flush()` waits until the commands
  are scheduled. A canvas that wasn't drawn again (`SkSurface::generationID()`) needs neither, and one whose program
  didn't change either keeps its image. Vertices moved out of the canvas (`setVertexOffset()`) make the IOSurface
  bigger than the canvas, by steps of 64 pixels on the sides that need it: `composeImage()` then gives where the
  image starts (`Composed::origin`). Difference with OpenGL: `u_opacity` doesn't exist (Skia applies the opacity).
  The images of the window keep what was drawn in them: a frame only draws what changed (see the frames, in
  Architecture).
- `NIDIUM_VULKAN` (Linux only, off by default, with `-DNIDIUM_WEBGL_ANGLE=ON` or `-DNIDIUM_WEBGL=OFF`) builds a frontend that draws with Vulkan 1.1:
  for a GPU without OpenGL 3.2, and to draw only what changed. `Graphics::VulkanContext` is its `WindowRenderer`. Skia
  draws in an image of ours and `present()` copies what changed in it to the next image of the swapchain, which
  keeps what it had (`clipped` is false): an image of the swapchain can't be read once presented
  (`readScreenPixel()`), and getting one waits for the display. A window that isn't displayed gives nothing back, and
  Mesa on Wayland then waits in `vkQueuePresentKHR()` without end: nothing is presented to a window SDL says is hidden,
  nor before the display took the frame before (`VK_KHR_present_wait`, `canPresent()`); what wasn't presented is
  (`presentPending()`, asked at each tick), and after a second without an answer through a new swapchain (a compositor
  whose output is off drops frames without saying). Check a change there with a window hidden, minimized, and the
  display off (`wlopm --off`), on Wayland and X11. The copy costs the GPU when the whole window changes, and the
  processor for each of its rectangles where the driver makes a job of the GPU of each (v3dv: some 11 calls of the
  kernel and 3 mappings): over `kMaxCopies` (4) rectangles, what holds them all is copied as one. SDL
  loads the library and gives the functions, nothing links with it. Not there: the shaders and the
  vertices of a 2D canvas (`attachFragmentShader()` throws): `ShaderLayer` is for Metal.
  WebGL 1 and 2 are ANGLE there too (`NIDIUM_WEBGL_ANGLE`, the generated bindings), with its OpenGL backend on the
  OpenGL ES of the system, which `cmake/angle` builds on Linux (`libangle_gl.a`; it loads `libEGL.so.1` when a
  display is made, the "surfaceless" one of Mesa: no window, no X11 nor Wayland). What an IOSurface is on macOS is a
  `VulkanContext::SharedImage` here: an image of the device of the window exported as a dma-buf, in a layout of
  memory (a DRM modifier) both sides have, that ANGLE imports as an EGLImage and Skia as a texture (of the
  "external" kind: clamped, no mipmaps). ANGLE can't have it as its framebuffer 0, which is a pbuffer with the
  samples, the depth and the stencil: `ANGLEContext::resolve()` copies what was drawn to the image when it's shown,
  with the state of the application put back (the framebuffers, the scissor), for which the context has two
  extensions WebGL doesn't (`GL_OES_EGL_image`, `GL_ANGLE_framebuffer_blit`). Nothing waits: Vulkan reads after
  OpenGL ES drew because the kernel orders what is done with a dma-buf (implicit synchronization, checked with the
  V3D driver; a driver without it would need fences). Differences with macOS: a drawing buffer stops at what the GPU
  has (`ANGLEContext::MaxSize()`, 4096 on a small one), a stencil buffer comes with a depth buffer (Mesa has no
  config without), a uniform the driver optimizes out has no location, and `getContext()` is null on a device that
  can't export an image (llvmpipe: the WebGL tests need a GPU).
  After a change, run the frontend tests with the validation layers, synchronization included: they see what the
  tests don't (`VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation
  VK_LAYER_ENABLES=VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT`). Known there: an overlap reported
  in the textures Skia makes of the 10 bits videos (`VUID-vkCmdCopyBufferToImage-pRegions-00173`, llvmpipe).
  The tests that fail are the ones of the shaders of a canvas, and the ones after them that find what they left.
- Images are decoded by CoreGraphics on macOS (`Image::CreateFromEncoded`) and PNG are encoded by it
  (`cmake/skia/SkPngEncoder_CG.cpp`). On Linux Skia has the codecs of libpng, libjpeg-turbo and libwebp, which nidium builds
  (no GIF; `tests/jsunittest/ImageFormats.js` decodes one file of each), its fonts are the ones of fontconfig read by FreeType, and its OpenGL functions come from GLX.
- Text: `Graphics::Paragraph` is the rich text of Skia (skparagraph: styles, line breaking, bidi, fonts with fallback,
  placeholders, shaped by HarfBuzz), exposed to JS as `Paragraph` and `TextStyle` (`Binding/JSParagraph.cpp`,
  documented in `docs/api/paragraph.md`, tested by `tests/jsunittest/Paragraph.js`). `ctx.drawParagraph()` draws
  one, and `canvas.setMeasure(paragraph)` makes it the measure function of the Yoga node of a canvas, which must be a
  leaf: the height of a text is known during the layout, and its first baseline is the one of the canvas.
  The 2D context keeps its own text functions (`fillText()`, `measureText()`: one font, no shaping).
  - Offsets are UTF-16 code units, as in JS. Skia only gives the geometry of whole characters (grapheme clusters: an
    emoji made of several, a letter and its accent): a range that cuts one has no rectangle. `Paragraph::cluster()`
    gives the character of a code unit, `caret()` uses it, and `offsetAt()` (the offset at a point) gives a side
    of the character there: Skia answers with code units (between an emoji and its variation selector).
  - The lines Skia gives are wrong after a last line break (the empty line that follows has the range of the
    one before): use `Paragraph::lines()`, which `caret()` and the `lines()` of JS do.
  - A paragraph that was laid out, drawn or asked for something is built: what is added after is ignored until
    `begin()`. `layout(width)` does nothing for the width it already has, so call it before reading any geometry
    (the measure function may have laid it out for another width since).
  - On macOS the boundaries (lines, words, graphemes) come from CoreFoundation (`SK_UNICODE_APPLE_IMPLEMENTATION`)
    and only the bidi files of ICU are compiled, from the sources that come with SpiderMonkey: the SDK has no ICU
    headers, and the data of the ICU of SpiderMonkey has no break rules. The patch: Skia created a
    `CFStringTokenizer` for each paragraph, which loads these rules each time (20 us, three quarters of the layout
    of a short text); each thread now keeps one per kind of boundary.
  - The fonts are one `FontCollection` for all the paragraphs (`Paragraph::Fonts()`): the ones loaded with
    `document.loadFont()` first, by their name, then the ones of the system, which also give the characters a font
    doesn't have. A style that names no family gets "Helvetica Neue" on macOS: CoreText knows no "sans-serif", and
    without a default each character would get the font the system finds for it alone.
  - On Linux they come from the ICU of the system (`SkUnicodes::ICU`), which `cmake/skia/SkUnicode_icu_runtime_linux.cpp`
    loads when the first paragraph is made (`libicuuc.so`, or the library of a version, and the symbols with
    their suffix): the ICU of SpiderMonkey has no break iterators (it segments with ICU4X). The headers are the
    ones that come with SpiderMonkey, for the types only. Nothing is linked to the system's, so the two never mix.
- WebGL has two implementations, chosen when building (`NIDIUM_WEBGL_ANGLE`): see the WebGL section.
- With OpenGL, WebGL canvases have their own GL context, and Skia expects its own to be current whenever it's used, GC included.
  `GLContext::iface()` therefore wraps every GL function given to Skia to first switch the context. The list is in
  `GLInterfaceFunctions.inc`; `GLContext.cpp` doesn't compile if it doesn't match the one of Skia after an update.
- nidium's own GL calls use `NIDIUM_GL_CALL*`, which switches the context too. After changing the state of the main context,
  call `SkiaContext::resetGrBackendContext()`.
- Big paths are drawn by the CPU (0.2ms each) unless the surface supports multisampling, which needs ~40 bytes per pixel. Every
  element is a canvas, so it's only enabled for the ones that draw a lot of them, see `SkiaContext::updateMultisampling()`.
- The path of a canvas (`m_CurrentPath`) is in device pixels: points are transformed when they are added. Reset the matrix
  before using it.
- What `save()` must preserve goes in `_State`.
- A stroke (`stroke()`) is drawn with the transform of the time it's drawn, as in HTML: its width and its dashes
  (`setLineDash()`, `lineDashOffset`: a path effect of the paint of the strokes, saved with the state) are scaled
  by it, while the points keep the transform they were added with (`drawCurrentPath()` brings the path back to the
  units of the context). Before December 2026 the width only had the ratio of the display.
- `window.devicePixelRatio` is the ratio of the display (it was always 1): what a standard application sizes the
  bitmap of a `<canvas>` with.

OpenGL (compositor & WebGL):

- `Graphics/GLHeader.h` only declares the core profile. Set the attributes of the context after `SDL_Init()`, SDL ignores them before.
- Write the shaders in the GLSL of WebGL and compile them with `CanvasContext::TranslateAndCompileShader()`.
- ANGLE prefixes what a shader declares with `_u` (`uniform sampler2D texture` is valid in WebGL, `texture` is a function
  for OpenGL). Give the names to OpenGL through `ShaderMappedName()` and translate the ones it returns with
  `ShaderOriginalName()` (`Graphics/ShaderNames.h`), as `JSWebGLLegacy.cpp` does. A lookup with the plain name returns -1 silently.
- The translator only has the 1.50 core and later outputs. To update ANGLE: change the commit in `cmake/Dependencies.cmake`,
  and fix the lists of `cmake/angle/CMakeLists.txt` if CMake complains (they follow the `translator` target of `BUILD.gn`).
- What WebGL has but not the core profile is emulated in `JSWebGLLegacy.cpp` (luminance & alpha textures, some parameters).
- A canvas drawn with `preComposeOn()` (`Canvas2DContext::drawTexture()`) is sampled with the parameters of
  its texture: Skia leaves the sampler it last drew with on the unit, which wins over them, so it's unbound
  for the draw and put back after (Skia remembers what it bound). A 2D canvas with a shader has a
  transparent border (what its shader reads out of the canvas is nothing), a WebGL canvas is clamped to its
  edge (one that is stretched would fade along its sides). In the shader of a 2D canvas `gl_FragCoord` is
  relative to the canvas, from its bottom left corner, in pixels, as with Metal (`getCoopFragmentShader()`
  defines it; from 2017 to December 2026 it was the one of the window).
- The runner takes an exception that gets to the first frame of the stack for a failure, whether that
  frame catches it or not (`onExceptionUnwind` in `tests/testrunner.js`): in an async test, after an `await`,
  a `try`/`catch` goes in a function of its own.
- An asynchronous test that cleans up after a failed assertion must not call `next()` before it throws
  again: the runner then prints the test as a success and only logs the exception. Three tests of
  `CanvasPixels.js` did (`done(true)` there removes what is displayed and leaves the result to the
  exception), which hid the two bugs above on the OpenGL builds.

To update Skia: change the commit in `cmake/Dependencies.cmake`, fix the lists of `cmake/skia/CMakeLists.txt` if CMake complains, then
compare the rendering of a few apps, not only the tests.

## WebGPU (work in progress, December 2026)

`NIDIUM_WEBGPU` (macOS only, on by default there) adds WebGPU, with Dawn on Metal: the API of the
specification, canvases with a `webgpu` context, and three.js drawing with its WebGPU renderer (a test target).
`ROADMAP.md` has what is left.

- `__nidium__.gpu` is the `GPU` object (what `navigator.gpu` is on the web), and the classes and constants of
  the specification are globals (`GPUDevice`, `GPUBufferUsage`, `GPUValidationError`...). Only in the main
  context, not in the threads. The instance of Dawn is made the first time an adapter is asked.
- **The bindings are generated** when nidium is built, by `tools/webgpu/generate.py`, into
  `build/<preset>/src/gen/Binding/JSWebGPUGenerated.{h,cpp}`, from two files that come with Dawn:
  `third_party/gpuweb/webgpu.idl` (the interface of the specification: what JS sees) and `src/dawn/dawn.json`
  (the C API of Dawn, the file its own headers are generated from). `tools/webidl/idl.py` parses the Web IDL the
  specification uses, and stops on what it doesn't know. The two descriptions are paired by their names
  without case, spaces nor dashes (`canon()`) and by their types.
  - `tools/webgpu/rules.py` has everything that isn't deduced: what is written by hand (`CUSTOM`,
    `CUSTOM_MEMBERS`, `HANDWRITTEN`), what is left out and why (`IGNORED*`, `UNSUPPORTED*`: these throw), the
    names that differ (`MEMBER_PATHS`, `TYPES`). Something of the IDL without a pair and without a rule stops
    the generation with its name, and so does a rule nothing used: after an update of Dawn, the build says what
    changed. `NIDIUM_WEBGPU_NOTES=1` prints what was left out silently (limits Dawn doesn't have).
  - What is generated: `ToEnum()`/`FromEnum()` for each enum (the spellings of the IDL, sorted), a
    `From_<Dictionary>()` function per dictionary (it starts from the `_INIT` macro of Dawn, sets the defaults
    of the IDL, throws a `TypeError` that names the member), and a class per interface
    (`JSGPUBuffer : GPUObject<JSGPUBuffer, WGPUBuffer>`: the handle, the label, the natives).
  - `JSWebGPURuntime.h` is what the generated code and the code written by hand share: the conversions of Web
    IDL (`ToInt<T>()` with `[EnforceRange]` and `[Clamp]`, sequences from anything iterable, the dictionaries
    that are also lists like `GPUExtent3D`), `Scratch` (the memory of what a call converts, freed when it
    returns, and the roots of the objects it refers to), `GPUObject`.
  - `JSWebGPU.cpp` has what is written by hand: a method listed in `CUSTOM` is declared by the generator and
    implemented there (`JSGPUBuffer::JS_mapAsync()`). `JSWebGPUScript.h` is JS: the error classes and
    `GPUUncapturedErrorEvent`, which are plain classes of the specification with nothing native.
  - To add what the IDL has and the binding doesn't: remove its rule and see what the generator says; write it
    by hand only if it can't be deduced.
- Promises: a method that returns one gives Dawn a `Request` (the promise as a root) with a callback in
  `AllowProcessEvents` mode: Dawn only calls it from `wgpuInstanceProcessEvents()`, which a timer of 1 ms runs
  while a request waits (`Events`, under a `JSAutoEntry`: the reactions run when it returns), and never
  otherwise: an application that awaits nothing has no timer. What Dawn has to tell without a request (a
  device lost by `destroy()`, an error no scope caught) calls `Events::Kick()`.
- A device of Dawn belongs to the thread of the loop (it's built without `ImplicitDeviceSynchronization`).
  The finalizers of the classes run there. The only thing freed elsewhere is the ArrayBuffer of a mapped
  range (`getMappedRange()`: external memory, the one of the buffer, with a reference of it): its reference
  is given to the loop to release (`Buffer_ReleaseRange()`).
- Errors: what the conversions refuse throws a `TypeError` at once; what Dawn refuses (validation) goes to
  the error scopes, then to the `uncapturederror` event of the device, then to the console
  (`WebGPU: ...`). The label of an object is in the messages: set them.
- Canvases: `canvas.getContext("webgpu")` gives a `GPUCanvasContext` (`Binding/JSWebGPUCanvas.cpp`, written
  by hand; a `CanvasContext` of mode `CONTEXT_WEBGPU`), for the canvases of nidium and the `<canvas>` of the
  DOM, where `navigator.gpu` is the `GPU` object.
  - What a configured canvas shows is a `Graphics::GPUSwapChain`: two IOSurfaces, each imported in Dawn as
    shared texture memory (the device gets the `SharedTextureMemoryIOSurface` and `SharedFenceMTLSharedEvent`
    features of Dawn when it's asked for, without listing them: they have no name in WebGPU).
    `getCurrentTexture()` begins an access to the surface that isn't shown and gives its texture
    (`acquire()`), the same one until the frame. The frame (`composeImage()`) ends the access
    (`present()`), waits until Metal has scheduled its commands (`wgpuInstanceWaitAny()` on the fence, 500 ms
    at most; the instance has `TimedWaitAny` for this), destroys the texture and gives the surface to Skia as
    an image (`Graphics::IOSurfaceImage`, also what `ANGLEContext` shows its surface with): a texture of
    Metal, or a rectangle texture of OpenGL. Nothing is copied, and a canvas nothing was drawn in is the
    same image (`Composed::content`), so it costs no frame.
  - Formats: `bgra8unorm` (the preferred one), `rgba8unorm`, `rgba16float`; anything else is a `TypeError`.
    Alpha modes: `opaque` (the default: the alpha of the texture is read as one, with a view of Metal whose
    alpha is swizzled, or a color type of Skia without alpha with OpenGL; `kOpaque_SkAlphaType` alone isn't
    enough, Skia still blends) and `premultiplied`. `colorSpace` and `toneMapping` are kept and given back
    by `getConfiguration()`, nothing more.
  - With OpenGL, `CGLTexImageIOSurface2D()` refuses the surfaces whose bytes are RGBA, and Skia has no
    opaque type for 16 bits floats: these two are read by the CPU and given to Skia as a picture
    (`IOSurfaceImage::copy()`, once per image drawn). `bgra8unorm` is never copied.
  - A texture nothing was drawn in is cleared (the surface is zeroed by the CPU). A canvas that is
    configured and has no image yet tells the frame it has nothing to show (`Composed::empty`): it isn't
    a canvas to draw directly (`preComposeOn()`).
  - Size: the texture has the size of the bitmap of the canvas. A canvas of nidium gets its size from the
    layout, during the frame and after the `requestAnimationFrame()` callbacks: what was drawn before is
    presented and stays shown (`m_Previous`, stretched) until something is drawn at the new size. The
    `<canvas>` of the DOM has the size its `width` and `height` say, at once.
  - A device that is destroyed, a context that is configured again or dropped with a texture that waits:
    all tested (`canvas of a device that is destroyed`, `canvases that are dropped`).
- Pictures as textures: `queue.copyExternalImageToTexture()` (by hand in `JSWebGPU.cpp`) takes an `Image`,
  a canvas with a 2D or a WebGL context, or pixels as an `ImageData` has them (`{ data, width, height }`).
  The pixels are read by the CPU (`ReadExternalImage()`), written in a temporary texture, and copied by
  `wgpuQueueCopyTextureForBrowser()`, the function of Dawn Chrome uses: it converts to the format of the
  destination, flips (`flipY`) and premultiplies or not (`premultipliedAlpha`; an image and an `ImageData`
  aren't premultiplied, canvases are). As in the specification the destination needs the `COPY_DST` and
  `RENDER_ATTACHMENT` usages. In a standard application the source can be an `<img>`, a `<canvas>` or a
  `<video>` (`html.js` wraps the method, as it does for `drawImage()`); one that has no picture yet is an
  `InvalidStateError`. The `GPUQueue` object keeps its device for this (`QueueState`).
- three.js: `tests/dom/apps/three-scene` (in `tests/dom/run.sh targets`) is `three/webgpu` from npm, as
  published, in a `<canvas>`: 9 stages that read the window (planes, a lit sphere, a data texture, a
  `CanvasTexture` and a `TextureLoader`, an animation loop, a resize). Its renderer falls back to WebGL 2
  without saying so when something of WebGPU is missing: the `backend` stage checks which one it has.
  What it needed that the tests of nidium hadn't found: `img.width` without attribute is the width of
  the image.
- Tests: `tests/jsunittest/WebGPU.js` (frontend suite; what is drawn in textures is read back, and the
  canvases are read on the window). Its tests are async functions (`test()` there explains what the runner
  needs for that). `tests/dom/run.sh display` has the `<canvas>` and the elements as pictures. After a
  change, also run the suite with the two OpenGL builds (the IOSurface paths differ) and the debug engine
  with `JS_GC_ZEAL`.

## WebGL

WebGL has two implementations, chosen when building (`NIDIUM_WEBGL_ANGLE`, on by default on macOS and only
there). Both must keep building and working: Linux only has the second one, so build and test it too after
changing what they share (`Canvas3DContext`, the canvases; the `build/gl` directory of the Skia section).

- On: WebGL 1 and WebGL 2. A context is a context of ANGLE with the validation of WebGL, drawing with Metal
  (`Graphics::ANGLEContext`): OpenGL ES 2.0 for `"webgl"`, OpenGL ES 3.0 for `"webgl2"`. Its framebuffer 0 is an IOSurface (with what the context attributes ask for) that Skia composes
  as an image (`Canvas3DContext::composeImage()`: a texture of Metal, or a rectangle texture of its OpenGL
  context). The functions are the `GL_Xxx()` entry points of ANGLE, called through `GL_CALL()`
  (`Binding/JSWebGLCall.h`), which makes the context current (`useANGLE()`): the current context of ANGLE has
  nothing to do with the one of OpenGL. Shaders are given as they are: ANGLE does what WebGL has and OpenGL
  doesn't. **Its binding is generated from the IDL** (below).
- Off: WebGL 1 only (`"webgl2"` is null). A context of the OpenGL of the system, sharing its objects with the main one, drawn by `preComposeOn()`;
  shaders are translated by the translator of ANGLE (see OpenGL, in the Skia section). Its binding is the one
  of 2016, written by hand (`Binding/JSWebGLLegacy.{h,cpp}`): it's only fixed, what is new goes in the other.

The binding of the ANGLE implementation (`Binding/JSWebGL.{h,cpp}` and what is generated):

- `tools/webgl/generate.py` writes it when nidium is built, into `build/<preset>/src/gen/Binding`, from the IDL
  of Khronos (`tools/webgl/idl`: `webgl.idl`, `webgl2.idl`, and `extensions.idl`, the IDL of every extension of
  the registry in one file; `tools/webgl/update_idl.py` makes them from a checkout of the WebGL repository of
  Khronos, the one `tests/webgl/setup.sh` fetches) and from the headers of ANGLE (`entry_points_gles_*_autogen.h`:
  the functions it has, with their types). `tools/webidl/idl.py` parses the IDL, as for WebGPU.
  - For each method of the IDL a native (`WebGLContext::JS_<name>()`) that converts the arguments as Web IDL
    says (numbers wrap, a `GLfloat` list is a `Float32Array` or anything iterable, an object must be one of
    the right class: a `TypeError` otherwise), picks the overload (by the number of arguments, then by what one
    of them is), returns what the IDL says when the context is lost, checks the objects (`validate()`: of
    this context, not deleted), then calls OpenGL. When the method and a function of ANGLE have the same name,
    the same number of parameters and types that pair, the call is generated (`gl.clear()` is `GL_Clear()`);
    otherwise the native calls a method of `WebGLContext` written by hand in `JSWebGL.cpp`, which has the
    name of the one of the IDL and typed parameters (`void bindBuffer(JSContext *, GLenum, JSWebGLBuffer *)`):
    `rules.BY_HAND` lists them, with the reason.
  - `tools/webgl/rules.py` has everything that isn't deduced, as for WebGPU: what is by hand, the functions
    whose name differs (`GL_FUNCTIONS`), what a lost context returns (`LOST_RESULTS`), the extensions
    (`EXTENSIONS`: the ones nidium has, each with the extensions of ANGLE it needs; `UNSUPPORTED_EXTENSIONS`:
    the others, with why). Something of the IDL without a pair and without a rule stops the generation with
    its name, and so does a rule nothing used.
  - Also generated: the constants for C++ (`WGL::ARRAY_BUFFER`, `JSWebGLConstants.h`: what `JSWebGL.cpp`
    uses, never a number), the tables of constants and methods of the interface and of each extension, and
    `JSWebGLEntryPoints.h`, which declares the functions of the extensions of ANGLE that are called
    (`<angle_entry_points.h>` only has OpenGL ES 2.0 and a few others; `rules.GL_BY_HAND` names the ones the
    code written by hand calls).
  - `JSWebGLRuntime.h` is what the generated code and the code written by hand share: the conversions
    (`WebGL::Convert()`, `List<T>`, `Bytes`), and the dispatcher of the natives (`WebGL::Native<>`).
- Objects (`WebGLBuffer`, `WebGLProgram`...): a `WebGLObject` is a name of OpenGL, deleted with its JS object
  (in its finalizer) or by `deleteXxx()`. The context knows its objects (a list, and maps from the names: what
  OpenGL gives back, `getParameter(gl.CURRENT_PROGRAM)`, becomes the object again with `objectOf()`), and tells
  them when it goes first. As in WebGL an object that is bound or attached stays alive without a reference from
  JS: the context traces what is bound (buffers, textures by unit, the framebuffer, the program, the vertex
  array), a program its shaders, a framebuffer what is attached, a vertex array its buffers. These are **read
  back from OpenGL after each call that changes them** (`boundObject()`), not deduced from the arguments: a
  call OpenGL refused changes nothing. A program or a shader that is deleted while OpenGL uses it stays valid
  until it isn't used (`m_Zombies`, `sweepDeleted()`).
- Errors: the ones the binding makes itself (`generateError()`: an object of another context, a list of the
  wrong length...) are kept and given by `getError()` before the ones of OpenGL. A method that returns null on
  an error runs its call with `GL_TRY()` (`attempt()`): the errors OpenGL had are taken first, so the one of
  this call can be told apart. `NIDIUM_WEBGL_DEBUG=1` writes each error on stderr when it's made, with the
  method and what ANGLE says about it (`WebGL: drawArrays: INVALID_OPERATION : ...`): the first thing to try
  when something doesn't draw. It asks OpenGL for its errors after each call, so it's slow.
- Extensions: the context of ANGLE is made with none enabled (`EGL_EXTENSIONS_ENABLED_ANGLE` is false; a
  `ShaderLayer` keeps them all), so what an application didn't ask for with `getExtension()` isn't there, as
  WebGL says. An extension is supported when ANGLE has, or can enable, every extension it needs, and
  `getExtension()` enables them (`GL_RequestExtensionANGLE()`). Its object (`JSWebGLExtension`, the same one
  each time) has the constants and the methods of the IDL of the extension, generated like the ones of the
  context (`JSExt_<extension>_<method>`). What an extension adds to `getParameter()` is written by hand
  there, behind `extensionEnabled()`. Every extension of the registry that ANGLE has on Metal is
  there (38 for WebGL 1, 37 for WebGL 2), but the timer queries (`rules.UNSUPPORTED_EXTENSIONS` says why for each
  one left out). The IDL of an extension says which versions have it (`update_idl.py` writes both unless the
  registry says it's in the core of WebGL 2, or removed there); `"versions"` in its rule says otherwise, and
  `"gl2"` what it needs of ANGLE in a context of OpenGL ES 3 when that differs (what is core there).
  `WEBGL_multi_draw` reads each of its lists from an offset (`drawList()`), ANGLE draws.
- Pixels: `texImage2D()` and `texSubImage2D()` take a typed array, or a picture: an `Image`, a canvas with a 2D
  or a WebGL context, pixels as an `ImageData` has them (and in a standard application an `<img>`, a `<canvas>`
  or a `<video>`, wrapped in `html.js`). A picture is read by the CPU as RGBA and converted to the format and
  the type asked. `UNPACK_FLIP_Y_WEBGL` and `UNPACK_PREMULTIPLY_ALPHA_WEBGL` are done by the CPU on a copy,
  OpenGL doesn't have them. The sizes of the arrays are checked by ANGLE (its `Robust` functions, which take
  the size of the data).
- Context attributes (`getContext("webgl", { alpha, depth, stencil, antialias, premultipliedAlpha })`,
  `Canvas3DContext::Attributes`, read by `JSCanvas::JS_getContext()`): with the defaults of the web (no
  stencil buffer unless it's asked for), and `getContextAttributes()` gives what the buffer has. ANGLE
  has an EGL config for each combination of depth, stencil and samples (`ConfigFor()` in `ANGLEContext.cpp`).
  Without alpha the IOSurface is made with an RGB format: ANGLE then never writes its alpha, which stays one,
  but with antialiasing it forgets the alpha of the samples, so such a buffer is cleared once when it's made
  (`Canvas3DContext::createFBO()`). Without `premultipliedAlpha` the image given to Skia says its colors
  aren't multiplied (`IOSurfaceImage::get(..., straight)`), also when the canvas is the source of a texture
  or of WebGPU. The binding of 2016 ignores the attributes.
- `preserveDrawingBuffer` is true by default for a canvas of nidium (a buffer keeps what was drawn in it,
  as it always did) and false, the default of the web, for the `<canvas>` of the DOM (`html.js` gives it).
  False is two surfaces (`ANGLEContext::Attributes::preserve`): the one that is drawn in and the one that is
  shown. A frame that finds something was drawn (`Canvas3DContext::composeImage()`, `m_Drawn`) exchanges
  them (`ANGLEContext::present()`) and clears the one the application gets (`resetDrawingBuffer()`: color,
  depth and stencil, its state left as it is); one that finds nothing drawn only flushes, so that what was
  asked gets to the GPU (a sync object, a query). "Drawn" is what `rules.DRAWS` names (`clear()`, the draw
  calls, `blitFramebuffer()`) while the drawing buffer is the framebuffer (`WebGLContext::drew()`), not any
  call as for a buffer that is preserved: what only reads after a frame sees the empty buffer and the
  canvas keeps showing its picture, which the window can be drawn again from. Each surface has its depth,
  stencil and samples (ANGLE makes them per surface): twice the memory of a preserved buffer.
- The drawing buffer and the size of the canvas: another size is another buffer, empty, and nothing else
  of the context changes, the viewport included (it's set once, when the context is made), as WebGL says:
  the application calls `gl.viewport()`. The same size again changes nothing (`canvas.width = canvas.width`
  doesn't clear, unlike a 2D canvas). Only a canvas of nidium that follows its layout, which is resized by
  the layout and not by the application, gets its viewport set each time. A size the GPU can't have (more
  than 16384 on a side, or than 64 millions of pixels) gives a smaller buffer of the same proportions
  (`ClampDrawingBuffer()`; Metal aborts otherwise), and a canvas without size a buffer of 1 by 1:
  `drawingBufferWidth` and `drawingBufferHeight` tell.
- A vertex array keeps what was given to it (`WebGLVertexArrayState`): the buffer of each attribute, which
  stays its buffer once deleted while the array isn't bound (OpenGL keeps it too, under a name that is
  nobody's by then: `getVertexAttrib()` gives the object that is kept), its element buffer, and whether
  each attribute is normalized (ANGLE answers false for the types that can't be).
- Float textures: WebGL 1 only has formats without a size (`RGBA` with `FLOAT`), which ANGLE doesn't draw
  in. Once `OES_texture_float` is enabled, with the extensions of ANGLE for it, `texImage2D()` gives such a
  texture its sized format (`sizedFormat()`: `RGBA32F`, as Chrome does), so it can be attached to a
  framebuffer (`WEBGL_color_buffer_float`). An application can't give a sized format itself.
- Lost contexts (`WEBGL_lose_context`; nothing else loses one). `loseContext()` loses it at once: the
  objects become the ones of no context (`m_Context` is null: `validate()` refuses them, `isBuffer()` is
  false), nothing is bound, the objects of the other extensions are lost for good (`JSWebGLExtension::m_Lost`:
  `getExtension()` makes others once restored), and each native returns what the IDL says for a lost context
  (`rules.LOST_RESULTS`; `rules.WHEN_LOST` lists the methods that still run: `createXxx()` gives an object
  of no context). The context of OpenGL stays, and its picture. The canvas is told later, by messages of
  its handler (`WEBGLCONTEXTLOST_EVENT`, `JSCanvas::onMessage()`): `webglcontextlost`, whose
  `preventDefault()` makes the context restorable; `restoreContext()` then asks for
  `WEBGLCONTEXTRESTORED_EVENT`, where the context of ANGLE is replaced by a new one
  (`Canvas3DContext::recreateContext()`, `WebGLContext::setup()`: what a constructor does) before
  `webglcontextrestored` is fired. In a standard application the `<canvas>` gets them as
  `WebGLContextEvent` (`html.js` relays the ones of its surface).
- WebGL 2 is the same `WebGLContext` with `m_Version` 2, on a context of OpenGL ES 3.0. The generator makes
  two interfaces from the IDL, `WebGLRenderingContext` and `WebGL2RenderingContext` (the classes
  `JSWebGLRenderingContext` and `JSWebGL2RenderingContext`, `NIDIUM_WEBGL_CONTEXT_CLASS` in `JSWebGL.h`): a
  method of `WebGLRenderingContextBase` has one native for both (`JS_<name>`, `WebGL::Native`), the ones of
  the mixins of WebGL 2 have theirs (`JS2_<name>`, `WebGL::Native2`, which refuses a context of version 1). A
  method that WebGL 2 overloads again (`texImage2D`, `bufferData`, `readPixels`, `uniform1fv`...) has the
  overloads of its version, and what is written by hand is declared once per list of types. What is by hand
  for WebGL 2 is in `JSWebGL2.cpp` (buffers, framebuffers, the textures from a buffer or with an offset,
  uniforms, queries, samplers, sync objects, transform feedback, vertex arrays, `getParameter2()`,
  `getIndexedParameter()`); `JSWebGLInternal.h` is what the two files share.
  - What WebGL 2 says and OpenGL ES 3 doesn't is in the binding: a query result or the status of a sync object
    never changes in the turn of the loop that asked (`WebGL::Turn()`, a counter a timer of 0 ms moves: the
    result is read when a later turn asks); `MAX_CLIENT_WAIT_TIMEOUT_WEBGL` is 0, so `clientWaitSync()` never
    waits; a call that takes an array while a buffer is bound for the pixels (or the reverse) is an
    INVALID_OPERATION (`pixelBufferIs()`); `UNPACK_FLIP_Y_WEBGL` and `UNPACK_PREMULTIPLY_ALPHA_WEBGL` are
    refused for the uploads from a buffer and for the arrays of a 3D texture; what is skipped and taken of a
    row must be in the row (`unpackIsValid()`, `packIsValid()`); `DEPTH_STENCIL` is still a format of a
    renderbuffer (`DEPTH24_STENCIL8` for OpenGL, `m_DepthStencilRenderbuffers` remembers which);
    `PRIMITIVE_RESTART_FIXED_INDEX` is always on and can't be asked for, texture swizzles don't exist;
    `getFramebufferAttachmentParameter()` and `getInternalformatParameter()` check what they are asked
    themselves (ANGLE answers for anything).
  - A picture as a texture (`texImage2D(…, source)`, `texImage3D()`, `texSubImage3D()`) can be a part of it:
    `sourcePixels()` takes the rows `UNPACK_ROW_LENGTH`, `UNPACK_SKIP_*` and `UNPACK_IMAGE_HEIGHT` say, converts
    them, and OpenGL gets them with these parameters reset (`resetUnpack()`, `restoreUnpack()`).
  - The objects a transform feedback or a vertex array keeps are tracked like the others (read back from
    OpenGL after each call, `syncIndexedBuffer()`), and `getIndexedParameter()` gives the tracked object: a
    buffer that was deleted has no name anymore.
- A drawing buffer starts with a depth of one and a stencil of zero, as WebGL says, cleared when it's made
  (`Canvas3DContext::createFBO()`): the surface of ANGLE starts with zeros, and nothing passed the depth test
  until the application cleared.
- Kept from the binding of 2016: `gl.viewport()` is in the units of the canvas (points for a canvas of nidium
  that follows its layout, see `getPixelRatio()`), `gl.scissor()` in pixels.
- `getContext("webgl")` and `"experimental-webgl"` give WebGL 1, `"webgl2"` WebGL 2 (null without ANGLE: it
  gave a WebGL 1 context before, and what asks for it believes what it gets). A canvas has one context: asking
  for the other version then gives null. `docs/guide/graphics/webgl.md` is what an application has to know.
- Tests: `tests/webgl` (the conformance tests of Khronos, see Tests). After a change of the binding:
  `tests/webgl/run.sh` and `tests/webgl/run.sh --version 2`, which fail when a page passes less checks than
  `cts.expected` (`cts2.expected`) says; `--update` records what got better, and the file is committed with the
  change. 903 of the 940 pages of WebGL 1 and 1932 of the 2072 of WebGL 2 pass every check (`ROADMAP.md` has
  what the others miss); `CTS_VERSION=2` runs a page alone on a WebGL 2 context. A page alone, with what it prints:
  `CTS_PAGE=conformance/... CTS_VERBOSE=1 bin/nidium.app/Contents/MacOS/nidium tests/webgl/cts.nml`
  (with `NIDIUM_HIDDEN_WINDOW=1 NIDIUM_MUTE=1`).

## Applications (`src/Embed`)

Read from disk at run time (`embed://` is `src/Embed/`), no rebuild needed. An NML file gets the DOM of the web
(see the DOM section): `<layout>` is HTML, `document` a `Document`. The framework of 2016 (elements that were
canvases, NSS, components, `Elements`, `setAnimation()`) was removed on 2026-12-11. `<application dom="none">`
gives no DOM: the document of nidium, with `document.canvas`, a native `Canvas` that fills the window, for what
draws its canvases itself (the frontend tests, `tests/bench`). Examples: `~/dev/nidium-demo/` (`dom-showcase`,
`dom-form`, `onde`, `vue`, `vite-vue`: the hello world of Vite with Vue, TypeScript and single file components,
see its README; `kitchen/`, `hud/` and `showcase/` were made with the old framework and don't run
anymore).

- `preload.js` is a module (`NML::loadDefaultItems()`): it imports the DOM, then `__nidiumPreload()` (called with
  the attributes of `<application>`) installs the document. The scripts of `<assets>` run in their order:
  a classic one at once, before the layout exists; a module (`type="module"`) waits until the layout is in the
  document, as the deferred scripts of HTML (`NML::onAssetsBlockReady()`: `_onready()` makes the layout,
  `readyState` is "interactive", the modules run, then `_onloaded()` fires `DOMContentLoaded`, `ready` and
  `load`). A module that imports over HTTP or awaits at its top level ends later: nothing waits for it.
- An inline script can be a CDATA section (`<script type="module"><![CDATA[ ... ]]></script>`): what XML refuses
  (a `<` in the code) is allowed there. Otherwise the NML file doesn't parse.
- Classic scripts share one global scope: `const` at the top level of two scripts collide.
- **Vite** builds applications for nidium: `tools/vite-plugin-nidium` (see its README) writes `dist/index.nml`
  from the `index.html` Vite built (`html.js`: the scripts are the `<assets>`, the stylesheets and the body the
  `<layout>`, as XML), next to the modules. TypeScript, the single file components of Vue, JSX, CSS imported by a
  module and CommonJS packages work as they do for a browser. It sets `base: "./"`, `build.target: "esnext"`,
  `build.modulePreload: false`, and `hoistStatic: false` for `@vitejs/plugin-vue` (the compiler writes the static
  parts of templates as HTML for `innerHTML`, which nidium reads as XML). `OS`, `DB` and `VM` stay imports
  (`resolveId`, external), typed by `vite-plugin-nidium/client` (`client.d.ts`). `run: true` starts nidium after each
  build, again after each one of `vite build --watch`. The dev server of Vite (HMR) doesn't work yet. Tested by
  `node --test tools/vite-plugin-nidium/test` and the `react-todo` and `vue-sfc` targets of `tests/dom`.
- An application at rest draws nothing and runs no JS, but the loop still asks the system for its events
  (0.7% of a core on macOS, at each refresh; 0.45% on Linux, every 8 ms: `ROADMAP.md`). A `requestAnimationFrame()` loop that never stops, or a timer, still runs
  its JS and the layout each time (the window is only drawn again if something visible changed): stop them when
  there is nothing to animate.
- With native canvases (`dom="none"`): create the canvases added by scripts in the `ready` event of `window`.
  Nidium fires a `change` event on a canvas when a layout property changes: don't use this name for your own
  events. Mouse events go from the canvas under the mouse up to its parents, `e.target` is that first canvas,
  `e.layerX`/`e.layerY` are relative to it. `position: "relative"` takes a canvas out of the flow (placed by
  `left`/`top` in its parent), `"absolute"` is relative to the window. `getDimensions()` gives NaN after
  `bringToFront()` (or before the first layout), until the next frame. A canvas shader reads what was drawn on its
  canvas in `n_texture` and can output transparent pixels (premultiplied). Layout: the flexbox properties of Yoga,
  including `gap`/`rowGap`/`columnGap` (a number or `"10%"`), `justifyContent: "space-evenly"` and
  `alignContent` for wrapped lines.
- **Scrolling** is what the system says, read as it is. On macOS `UICocoaInterface` listens to the scrolls of
  the window before SDL (a local monitor of `NSEvent`: SDL keeps a tenth of the distance and nothing of the
  gestures) and gives `UIInterface::scrollWheel()` the distance in points (`scrollingDeltaX/Y`: the
  acceleration and the momentum of the system are these numbers; for a wheel, the point delta of the
  `CGEvent`), the phase of the gesture and whether it's its momentum. That makes two events: `kScroll_type`
  (what scrolls) and `kMouseWheel_Type` (the `mousewheel` of the canvases, the `wheel` of the DOM;
  `JSWindow::mouseWheel()`, which nothing called from 2017 to December 2026). `CanvasHandler::handleScroll()`
  scrolls the closest canvas, from the one under the mouse up, that can move that way
  (`canScrollBy()`: one at its end lets the one around it scroll), along the axis that moves the most. A
  gesture keeps the canvas it started on (`InputHandler::m_CurrentScrollHandler`) until its momentum ends:
  its events are applied at the start of the frame (`Context::scrollLatched()`), without the canvas under
  the mouse (which is only known once the canvases are drawn, a frame later), so they also go on with the
  mouse out of the window. Distances and positions are doubles: `scrollTop` is kept on a pixel of the
  display, what is left is added to the next scroll (`m_ScrollRestX/Y`). No bounce at the ends yet
  (`ROADMAP.md`). On Linux the distance is the notches of SDL (`getScrollWheelStep()`), without gestures.
  A finger on a touch screen scrolls too (`Interface/TouchScroll`, where the system only says where the fingers are:
  Linux): SDL makes mouse events of the first finger, which is what an application sees of a touch (a press, a drag);
  once the finger moved 10 points the gesture is started to ask the frame whether something scrolls that way under
  it (`InputHandler::getScrollGestures()` tells when it answered, an event being given to the canvases a frame or
  two after it's pushed). If nothing does it stays a drag. If something does, the press is let go without a click
  (`JSWindow::mouseClick(..., kMouse_Cancelled)`: a `mouseup` whose `cancelled` is set, `pointercancel` instead of
  `pointerup` and no `click` in the DOM), the mouse events of that finger stop, and the finger scrolls with the events
  of a gesture, then of its momentum (the speed of its last 100 ms, which fades by 0.998 a millisecond, until the
  end of what it scrolls). A finger that comes down on what still moves stops it and presses nothing.
  A finger isn't a pointer that stays where it was: its scrolls have no wheel event (`kMouseWheel_Type`, the
  `wheel` of the DOM: the web has none for a finger either, and each one hovers what is under it), and the
  presses and releases made of it say so (`kMouse_Touch`, `touch` on the event): after the release the DOM
  hovers nothing (`Display.leave()`, what the mouse leaving the window does). Only the first
  finger counts; a trackpad isn't one (`SDL_TOUCH_DEVICE_DIRECT`). A finger has no cursor either: the one of the
  mouse is hidden from the first event of a finger until a mouse moves (`UIInterface::pointedBy()`; a move that
  comes less than a second after a finger isn't one, the system moves its pointer where a finger is). The
  compositor has to give the touches: labwc turns them into a mouse when its `<touch mouseEmulation="yes">` says
  so, and nothing of this runs then.
  `window.scrollWheel(x, y, dx, dy, state, flags)` does what the system does, for tests
  (`tests/dom/display`), since a real wheel can't be driven.
- Colors of the native contexts are the ones of CSS (`SkiaContext::ParseColor()`): `#rgb`, `#rgba`, `#rrggbb`,
  `#rrggbbaa` (the alpha is last: 8 digits were read as `#aarrggbb` before December 2026), `rgb()` and `hsl()` with
  commas or spaces and an alpha that is a number or a percentage, the names, `transparent`. Not `oklch()`,
  `color-mix()`... which only the styles of the DOM read (`dom/cssvalues.js`).
- Mouse clicks can't be simulated from outside (events posted to the process are ignored, the ones posted at the HID level
  only work when the window is frontmost and move the real cursor): tests dispatch events.
- Typed text arrives in `window._ontextinput` (`e.val`), keys in the `keydown` event of `window` (`keyCode` 13, 8, 9, 27...).
  The `keyCode` is the one of the DOM, made from the key of SDL by `SDLKeycodeToDOMCode()`
  (`src/Interface/SDL_keycode_translate.h`), with `location` 1 and 2 for the left and right modifiers and 3 for
  the keypad. A key of SDL is either the character it types without a modifier or a key number with
  `SDLK_SCANCODE_MASK`: the two overlap once the mask is removed (Home is 'J', '9' is Caps Lock), so they aren't
  looked up together. ASCII punctuation that has no code of its own gives 0 ('$' is the code of Home, which an
  AZERTY keyboard types without shift), as do the keys that aren't listed.
  A text being composed (the accent of a dead key, an input method) comes in `window._ontextedit` (`e.val`, and
  `e.start`: its caret) until it's typed; an empty one ends it. `window.setTextInputArea(x, y, w, h)` tells the
  system where the caret is, for what it shows next to it.
- `<resizable>true</resizable>` in `<meta>` lets the user resize the window (the default is a fixed size), down to
  320 by 240 points, or to what `<minsize>900x600</minsize>` says: what the layout of the application needs (under
  it flex items shrink below their content). `minWidth` and `minHeight` in the Vite plugin. `<titlebar>hidden</titlebar>` (macOS; `titleBar: "hidden"` in the
  plugin) makes a window without title bar: the content view fills it (`NSWindowStyleMaskFullSizeContentView`, a
  title bar that is transparent and says nothing), and the three buttons of the system stay over what is drawn, where
  `<windowbuttons>x,y</windowbuttons>` says (`UICocoaInterface::applyTitleBar()` makes the title bar as high as it
  takes and puts them again after each resize: AppKit moves them back, and SDL resets the style of the window).
  Such a window is moved from what the application says: `canvas.windowDrag` (true, false, or null for what the
  parent says), which `app-region: drag | no-drag` sets in a standard application (`--nidium-app-region` for Stylo, which `ComputedDisplayStyle.cpp` reads; links and
  form controls are `no-drag` in the default stylesheet). Each frame lists the canvases that show with what they
  say (`Context::addDragRegion()`, only once a canvas said something), and the hit test of SDL
  (`SDL_SetWindowHitTest()` in `UIInterface::onNMLLoaded()`) asks `Context::isWindowDragAt()` at each press: SDL
  then lets AppKit move the window, and the press isn't one for the application. `window.dragsWindowAt(x, y)` is
  the same question, for tests. The root canvas
  follows, the layout is computed again and a frame is drawn at each step of the resize (with Metal, AppKit sends
  it with the new size of the window: sent before, it was stretched for a moment and boxes wobbled). A
  canvas created by hand (WebGL) has to be resized by the app (`canvas.width = ...`, then `gl.viewport(0, 0, w, h)`).
  While an edge is dragged SDL says 60 times a second that the window can be drawn (an "exposed" event its
  watchers get): a frame runs then if one is needed (`UIInterface::liveResizeUpdate()`), so what moves goes on
  moving whether the size changes or not (until 2026-12-13 a frame only ran at each change of size).
  `window.resizeByUser([w, h, w, h...])` gives the window these sizes one after the other as a drag of its edge
  does, for tests: at the next tick, the system tells each size (`UIInterface::windowResized()`), a frame is
  drawn from there, and nothing else runs between two steps (while an edge is dragged AppKit keeps the loop:
  no timer, no frame of the display). `window.setSize()` goes another way: the root canvas is resized by the
  call and the next frame is an ordinary one.
- `fontFamily` of the native contexts also accepts the fonts installed on the system ("Menlo", "Hiragino Sans").

## DOM (work in progress, December 2026)

Goal: run unmodified React 19 and Vue 3 (`react-dom`, the DOM runtime of Vue) on a standard DOM, which replaced the
elements of the framework of 2016 (where every node, text included, was a canvas). Plan: 1. tests and targets, 2. globals of
the window, 3. nodes, 4. events, 5. `querySelector` and markup, 6. styles (stylesheets, cascade, on the
flexbox of Yoga), 7. text and inline layout, 8. focus and text fields; then, not started and not to be started
without asking: geometry and observers, the other form controls (`<select>`, validation, submission). Steps 1 to
8 are done.
The framework of 2016 was removed on 2026-12-11: the DOM is what an NML file gets.
The DOM and CSS are **what React and Vue need, not the ones of a browser**: simple and fast come first, nothing
is added for compatibility with the pages of the web, and the web-platform-tests only catch regressions (their
count isn't a goal). Ask before adding what no target application uses.

- Standard applications to try by hand, both with the look of macOS (only CSS: `system-ui`, borders, shadows):
  `~/dev/nidium-demo/dom-showcase` (pages in a sidebar: text fields and a rich text editor, form controls, a
  long document that scrolls and is zoomed, elements animated at each frame, thousands of elements, what a
  box paints, `<canvas>` with a chart, bitmaps of several resolutions, WebGL and a shader, three.js on WebGPU (`three.js`: the package is in its `node_modules`, `npm install` there), a `<video>` with
  controls made of elements, drawn by canvases, and an `<audio>`; `app.js` has what the pages share, a slider, a switch and a segmented control made of elements)
  and `~/dev/nidium-demo/dom-form` (one window: the rich text editor and a form).
- `tests/dom` measures it (see its README): a subset of web-platform-tests with its own harness (`run.sh wpt`,
  compared to `wpt.expected`: a file that passes fewer tests fails the run, `--update` records progress), a todo
  application driven through 8 stages, written three times (`react-todo`: React with JSX and TypeScript, built by
  Vite; `vue-sfc`: single file components of Vue in TypeScript, built by Vite; `vue-todo`: Vue from npm without a
  build), and a three.js scene drawn with WebGPU (`run.sh targets`: the types of the Vite ones are checked and
  they are built first), a benchmark with the numbers of Chrome (`run.sh bench`).
  `setup.sh` fetches the tests and the npm packages (not in the repository; Vite, TypeScript and vue-tsc too).
- The code is in `src/Embed/dom` (ES modules). `dom/standard.js` replaces `document` by a `Document` (`install()`,
  before the scripts of `<assets>`), fills its `<body>` with the `<layout>` (`ready()`), then fires its events
  once the module scripts ran (`loaded()`). The functions of the document of nidium (`loadFont()`,
  `getFrameStats()`...) are copied on it.
- `dom/tree.js` has the nodes (`Node`, `Text`, `Element`, attributes, lists, what changes the tree), `dom/html.js`
  the classes of the HTML elements (reflected attributes, state of the form controls, `<template>`),
  `dom/document.js` `Document` and `DOMImplementation`, `dom/style.js` `CSSStyleDeclaration` (`element.style`,
  kept in the `style` attribute). The state of a node is behind symbols exported by `tree.js` (`symbols`), and the
  functions the other files need are in its `internals`. Children are a linked list; `childNodes`, `children` and
  the `getElementsBy...` lists are proxies filled when they are read, again once a version counter changed.
  Attributes are plain records (`{ns, prefix, local, name, value, owner, node}`), their `Attr` node only exists
  once a script asks for it. A class reacts to its attributes and to the tree by overriding `s_AttrChanged`,
  `s_Inserted`, `s_Removed`, `s_ChildrenChanged`, `s_Cloned`; what displays the document registers an observer
  on it (`s_Observer`: `inserted`, `removed`, `text`, `attribute`, `control`).
  A node is only created by the DOM (`construct()`, `createText()`...): the constructors throw otherwise.
- `src/Embed/dom/events.js` has `Event`, `EventTarget` and the dispatch: the path of an event is built by calling
  the `s_GetParent` method of each target, that nodes override. Every class of the web is finished with
  `finishInterface()` (enumerable members, `Symbol.toStringTag`). `dom/uievents.js` has the other event classes
  (`MouseEvent`, `KeyboardEvent`...), which only hold what their constructor is given. What a click does (a
  checkbox, a submit button, a label) is the `s_Activation` method of the element, with `s_PreActivation` and
  `s_CanceledActivation` for what changes before the listeners run; only a `MouseEvent` does it.
- `dom/selectors.js` parses selectors (cached by their text) and matches them from right to left; it's what
  `querySelector()`, `matches()` and `closest()` use (`dom/markup.js`) and what the stylesheets will. The states it
  can't know (`:hover`, `:focus`, `:checked`...) are asked to its `hooks`. A search (`search()`) looks at the name and
  the classes the last compound asks before anything else, keeps the place `:nth-child()` found for the last child, and
  the elements of the root it walked until the script ends (`elementsOf()`, dropped when `structureVersion()` changes:
  whatever adds, moves or removes a node has to change it). It's five times slower than the selectors of
  Stylo on the display nodes (5 us against 0.9 for 20 elements among 200, and twenty times more without a JIT):
  replacing it needs a native node for each element that isn't displayed too (`ROADMAP.md`). After a change there, compare with the version before on random trees: it's how this one was checked.
- There is no HTML parser, on purpose. `innerHTML`, `outerHTML` and `insertAdjacentHTML()` (`dom/markup.js`)
  read markup with the XML parser of nidium (`NML.parse()`, rapidxml, also what reads the `<layout>` of an
  application): it must be well formed (`<br/>`, quoted attributes with a value, `&amp;` `&lt;` `&gt;` `&quot;`
  `&apos;` `&#...;` only), a `SyntaxError` is thrown otherwise, and text made of spaces only between two tags
  is dropped. React and Vue create their nodes one by one: markup is for `v-html` and `dangerouslySetInnerHTML`.
  The compiler of Vue writes the static parts of a template as HTML strings (`<br>`, `<input disabled>`) given
  to `innerHTML`: build Vue applications with `compilerOptions: { hoistStatic: false }`. What is written
  (`innerHTML` read) is XML too. The `dom-web-spec` branch has what was removed in December 2026: the HTML
  parser of the specification, an XML parser in JS, `DOMParser` and `XMLSerializer`.
- Styles: nothing in JS parses CSS (`css.js`, the parser and the rule objects of the CSSOM, and
  `cssvalues.js`, the tables of properties, the colors and `calc()`, were removed on 2026-12-18: 3,500 lines).
  A sheet is its text. `dom/stylesheets.js` is what belongs to HTML: the default stylesheet, the sheets of
  `<style>` and `<link>` (`CSSStyleSheet`: `disabled`, `media`, `ownerNode`, `href`, `replaceSync()` for the
  ones a script makes; no `cssRules` nor `insertRule()`, on purpose), `document.styleSheets` and
  `adoptedStyleSheets`, `getComputedStyle()`, `matchMedia()` and `CSS.supports()`, which ask the display
  tree (`setDisplay()`). Its `DocumentStyles` is the observer of a document: it tells who displays it (its
  listener, the `Display`) what the document is told, and that the sheets changed. Each sheet has a version
  (`changed()`: its text, its media, `disabled`); `Display.sync()` keeps the ones the tree has that are still
  there in the same order (`givenSheets`: sheet, version, number), removes the others and adds the new ones
  where they are (`before`), with the file reader of `standard.js` as their importer (`hooks.read`: only the
  files of the application). `element.style` keeps declarations as written; a property that isn't declared
  under its name (`style.marginTop` after `margin: 1px`) is asked to `DisplayTree.declared()`, and so is the
  `font` of a 2D context (`fontOf()` in `html.js`). What `paint.js` and `display.js` read of computed values
  (lists, functions, `rgb()`) is a few functions at the top of `paint.js` (`values`): they are given colors
  as they are painted (`computed(name, pseudo, true)`), never another color space.
  The states (`:hover`, `:active`, `:focus`, `:focus-visible`, `:checked`, `:disabled`...) are told to the
  nodes by `display.js` (`states()`, `setState()`): whatever makes an element focused, hovered or checked
  without telling it is a wrong style.
  What a change costs, in a document of 15,000 elements (2026-12-18): the `style` attribute or a class of
  the element 0.4 to 0.5 ms; a sheet added, removed, disabled or changed 2 to 2.5 ms (as Chrome); a row added
  before 5,000 others when a rule uses `+`, `~` or `:nth-child()` 7 ms (every sibling after it is styled again,
  as Firefox does: `children_changed()`); a class an ancestor selector reads 8 ms. `docs/guide/dom/performance.md` has the table.
  Not there: pseudo-elements are only computed (`getComputedStyle(e, "::before")`), `@scope`, `@container`,
  animations and transitions are read and not applied, and a declaration is kept as written (`el.style.margin`
  isn't normalized).
- Display: nidium displays a document, `dom/display.js` is what belongs to HTML. Each node of the document
  has a node of a `DisplayTree` (`Display.nodeOf()`), which is told what the document is told (`inserted()`,
  `removed()`, `text()`, `attribute()`, `state()`: the `DocumentStyles` of the document relays). The tree
  computes the styles, makes the boxes and the texts, lays them out and paints them without any script.
  What is left in JS: the sheets given to the tree, the events of the mouse, what an element says of its
  box (`scrollTop`, `clientWidth`, `getComputedStyle()`), and what nidium doesn't draw yet, on a canvas
  given to the node as its box (`createBox()`, `node.setCanvas()`): a field, an image, a `<canvas>`, a
  control, the layers of a background, a box that scrolls and its bar. Changes are applied once per frame:
  `Display.flush()`, called by the `_onbeforelayout` hook of the window (`JSWindow::callBeforeLayout()`,
  after the `requestAnimationFrame()` callbacks, before the layout), gives the tree the sheets that changed
  and the states, then the tree styles (`styleFlush()`) and tells which of the elements that have a canvas
  of `display.js` got another style (`takeChanged()`, `stylesChanged()`). 1,000 elements moved at each frame
  cost 1.4 ms of JS, 5,000 cost 3.3 ms and a frame of 18 ms (`ROADMAP.md` has where it goes). `align-content`
  (`center`, `end`) on a block moves what it has when it's higher than it, as in CSS: it's how a `<button>`
  has its label in its middle (default stylesheet). This is the flexbox of
  Yoga, not the layout of CSS: a flex container is one; a block is a column; grids, floats and tables aren't
  laid out, `position: fixed` is `absolute`, no `z-index`, transforms.
  `<select>` only shows its value. The mouse events the canvases get become the ones of the DOM
  (`pointer*`, `mouse*`, `click`, `dblclick`, `contextmenu`, `wheel`), with `:hover` and `:active`. Clicks
  in a row (`detail`: a word, a line) are presses at the same place, 4 pixels at most from the one before.
  The cursor is the `cursor` of the element under the mouse (`Display.updateCursor()`, after the styles of
  what is hovered): `canvas.cursor` of the canvas that is there, which takes the names of CSS (`default`,
  `pointer`, `text`, `grab`, `grabbing`, `crosshair`, `col-resize`, `row-resize`..., `none`). A canvas
  without cursor has the one of its parent, so only the canvas under the mouse has one. On macOS a cursor is
  one of SDL (`UICocoaInterface::setSystemCursor()`): its view has a cursor rectangle, what is given to
  AppKit directly doesn't last.
  `tests/dom/run.sh display` checks all this by reading pixels and the geometry of the canvases.
- Scrolling: a box with `overflow: auto` or `scroll` is scrolled by its canvas (`scrollableX/Y`: what is out
  of the box isn't drawn), and so is the window when the document is higher than it. The wheel and the trackpad
  are native (see "Scrolling" in Applications); the `mousewheel` event of the canvases is the `wheel` of the DOM. `display.js` keeps the position in its limits after each
  layout (`clampScroll()`), fires `scroll` once per frame (on the element; on the document for the window),
  and shows a bar while it's scrolled (a canvas over the right side of the box, `showBar()`). The bar is
  used with the mouse (`barMouse()`, before anything else in `Display.mouse()`): it comes when the mouse is
  over the side where it is (`laneAt()`, from the place of the boxes: a bar that isn't shown gets no event),
  wider and on a track as long as the mouse stays, its thumb is dragged, a press above or under it scrolls
  by nearly what is seen. The document gets none of these events (no focus, no click), only the hover. The
  window tells when the mouse leaves it (`_onmouseleave`, `Display.leave()`): nothing is hovered anymore. Elements have
  `scrollTop`, `scrollLeft`, `scrollHeight`, `scrollWidth`, `clientHeight`, `clientWidth`, `scrollTo()` and
  `scrollBy()`: the sizes are the ones of the last layout (nothing forces one), and a position that is set is
  clamped after the next, so `scrollTop = scrollHeight` goes to the end of what was just added. A box that
  scrolls isn't the canvas of its text (its text has its own), and what it scrolls ends after its padding
  (`CanvasHandler::m_ContentHasEdges`). The wheel stops where the native code says what is scrolled ends
  (`CanvasHandler::scroll()`: the children of the canvas), which has to be what `contentOf()` finds: a canvas
  added over a box that isn't a part of what it has (its bar) is `position: "fixed"` for `setLayout()`, which
  is neither scrolled nor counted. A box with `position: fixed` in CSS is given as `absolute`. It's also where the absolutely positioned boxes it has are placed
  (`relative` for Yoga, even when it's `static` in CSS): its canvas scrolls and clips them anyway, and its bar
  is one of them. Not done: `scrollIntoView()`, `window.scrollY` and `scrollTo()`,
  smooth scrolling, a bar for what is scrolled sideways, `position: sticky`, the horizontal scrolling of a text that
  doesn't wrap (its canvas is as wide as its box), and the clip follows the box, not its round corners.
- Text is laid out by paragraphs (see Text in the Skia section). What a box has of text and inline boxes between
  two blocks is a run: one `Paragraph`, drawn by one canvas that Yoga measures with it. All of this is the
  display tree's (`Graphics/DisplayTree.cpp`). `collect()` goes through
  the children and writes what the paragraph is made of in a list (a text style to push, a pop, a string,
  the box of an atom); the paragraph is only built again when this list changed, so looking at a box again is
  cheap. White space is collapsed there, as `white-space` says, across the text nodes of the run.
  - A box that only has text is the canvas of its run: its paddings are added by Yoga. Otherwise a
    run has its own canvas, in the order of the document among the blocks.
  - An inline box without padding, border nor margin is a span: no canvas, a style pushed in the paragraph of
    the box it's in, through any number of spans. Its
    `text-decoration` goes to the text of its children, its `background-color` is the one of its text. The mouse
    finds it from the place of its characters (`tree.nodeAt()`), so `:hover` and the events of a link work. An inline
    box that has a block inside is displayed as a block (`collect()` takes back what it added).
  - The other inline boxes (`inline-block`, `inline-flex`, the controls, a span with a padding) are atoms: a
    placeholder in the paragraph, and their canvas next to the one of the text in a canvas for both (the one
    Yoga measures can't have children), placed out of the flow. A placeholder needs the size of its atom, which
    the layout gives: after the layout, the tree (`DisplayTree::place()`, and `Display.place()` from the
    `_onafterlayout` hook of the window for the boxes of `display.js`) gives the
    paragraph the sizes that changed and puts the atoms where the lines have them; when something moved it
    returns true and the layout is computed again (`Frontend::Context`, 4 times at most per frame). An atom
    doesn't break in lines.
  - `system-ui`, `-apple-system`, `ui-sans-serif` are the font of macOS (San Francisco, `.AppleSystemUIFont`
    for CoreText: it has no family that is listed) and `ui-monospace` its monospaced one; `sans-serif` stays
    Helvetica Neue. The form controls use `system-ui` by default.
  - The text properties that are applied: `font-family` (the whole list), `font-size`, `font-weight`,
    `font-style`, `color`, `line-height`, `letter-spacing`, `word-spacing`, `text-align` (`justify` too),
    `direction`, `white-space`, `text-transform`, `text-decoration-*` (but the thickness), `text-shadow`,
    `vertical-align` (`sub`, `super` and lengths on spans; `middle`, `top`, `bottom` on atoms),
    `text-overflow: ellipsis` (with `white-space: nowrap` and a hidden overflow) and `line-clamp`.
    `<br>` is a line feed. Not done: `text-indent`, `word-break`, `hyphens`, tabs, floats, `::first-line`.
- Who paints: a box whose paint is a color, borders, shadows, an outline and a text is painted by nidium
  (a `BoxContext` with the `BoxStyle` of its `DisplayStyle`, made by `ComputedDisplayStyle.cpp`), and so is
  the canvas of a run. `Display.paint()` is for the boxes of `display.js`: the layers of `background-image`,
  the fields, the images, the controls.
- Paint (`dom/paint.js`): what a box draws behind its content, parsed once per computed style (`paintOf()` in
  `display.js`) and drawn in this order: the shadows around it, its color, the layers of `background-image`
  (the last one first), the shadows inside it, its borders.
  - A layer is a tile (a `linear-gradient()`, a `radial-gradient()`, a `url()`) with its `background-size`
    (`cover`, `contain`, lengths, `auto`), `background-position`, `background-repeat` (repeated or not, on each
    axis), `background-origin` and `background-clip`, clipped to the round corners of the box
    (`ctx.roundRect()`, native). A gradient is made once per size of tile and kept on the layer; a radial one
    is a circle of radius 1 that is scaled when it's drawn, which gives the ellipses.
  - The background of the root element, or of the body, is the one of the window: its color and its layers
    are drawn by the viewport, at the size of the window (`Display.updateBackground()`).
  - `box-shadow`: any number of them, with spread, blur and `inset`. `ctx.boxShadow()` (native) draws one as
    CSS has it: around the box only (nothing under it, a transparent box stays so) or inside it only. The
    canvas of the box has a `coating` as wide as what its shadows and its outline need (`paint.reach`).
  - Borders that are the same on the four sides are one stroke. The others are drawn by `ctx.boxBorders()`
    (native): what is between the round shape of the box and the one of what is inside, each side with its
    color up to the diagonals of its corners (so borders of a box without size draw a triangle). Only
    `solid` : the other styles (`dashed`, `dotted`, `double`...) are drawn as it.
  - Images (`dom/images.js`): each URL is loaded once with the `Image` of nidium and shared by what uses it;
    a box that waits for one is painted again when it comes. `<img>` is a leaf box that has the size of its
    image, or the one its `width`/`height` attributes give (one of them alone, or one CSS size alone, keeps
    the proportions through `aspectRatio`), drawn where `object-fit` and `object-position` put it. It has
    `naturalWidth`, `naturalHeight`, `complete`, `currentSrc`, `decode()`, and fires `load` or `error`.
    `width` and `height` are the attributes, and the size of the image without them (not the one of its box).
    `new Image(width, height)` makes an `<img>`, as in HTML (`standard.js`): the `Image` class of nidium, which
    `images.js` loads the pictures with, isn't a global of a standard application.
  - Not done: `conic-gradient()`, gradients that repeat (drawn once), `background-attachment`, `border-image`,
    `srcset`/`<picture>`, `loading="lazy"`, one radius per corner, `filter`, `mask`, `clip-path`.
- `<canvas>` (`HTMLCanvasElement` in `dom/html.js`): `getContext("2d")`, `getContext("webgl")` and
  `getContext("webgpu")` (see the WebGPU section) give the
  contexts of nidium, of a canvas of nidium the element owns once one was asked (`s_Surface`): it's drawn
  whether the element is displayed or not, and `fitSurface()` in `display.js` puts it in the canvas of the
  box, inside its paddings and borders (the mouse there is on the element: `s_PartOf`, as for a bar).
  - As in HTML, `width` and `height` are the pixels of its bitmap (`canvas.setSurfaceSize()`, see Graphics),
    stretched to the box, whose size they are when CSS gives none (300 by 150 by default, the proportions are
    kept when CSS gives one size). A unit of the context is a pixel of the bitmap: for a sharp one on a
    display with a ratio of 2, the application makes it twice as big as its box and scales, as on the web.
    Setting `width` or `height` gives another bitmap, empty (the state of the context is kept, but the
    transform). With a WebGL context, only another size does, and the viewport stays what it was (see the
    WebGL section).
  - `autosize` (attribute, `autoSize` property: of nidium, read when the first context is asked) is what the
    canvases of the framework of 2016 did: the bitmap is the box, with the pixels of the display, a unit is a
    point (also for `gl.viewport()`), and it follows the size of the box: the element then gets a `resize`
    event, what was drawn has to be drawn again.
  - `ctx.canvas` is the element, a WebGL context has `drawingBufferWidth`/`Height`, and `drawImage()`,
    `createPattern()`, `texImage2D()` and `texSubImage2D()` take a `<canvas>` or an `<img>` (wrapped once on
    the prototypes of nidium, `wrapSources()`).
  - What the 2D context of nidium doesn't have of the one of HTML is added to its prototype
    (`completeContext2D()`): `font` (a font of CSS: its size, its first family, bold and italic set
    `fontSize`, `fontFamily` and `fontStyle`; the text is kept by nidium with the state, `fontText`),
    `resetTransform()` and `ellipse()`. The properties of the native classes can't be redefined (they are
    permanent): what the DOM changes has to have another name there. `setShader()` (`additions/Context.js`,
    loaded for standard applications too) puts a fragment shader over what a 2D context drew.
  - The surface is the only child of the canvas of the box, in its flow: out of the flow Yoga would place it
    in the closest parent that is positioned, which isn't its box.
  - Mouse events have `offsetX`/`offsetY` (from the inside of the borders of the target, `Display.fire()`).
  - `toDataURL()` gives the bitmap as a PNG (`canvas.toDataURL()` of nidium, native: `JSCanvas::Snapshot()`
    makes an image of what a 2D or a WebGL context has, the latter read by the CPU ; any other type asked
    is a PNG too, as HTML allows), and an `<img>` loads a `data:` URL: `images.js` gives the bytes to the
    `Image` of nidium (`image.src = arrayBuffer`). `drawImage()` takes a canvas with a WebGL context
    (`Snapshot()` again): its drawing buffer, so nothing after a frame unless it's preserved.
  - Not done: `toBlob()`, a JPEG from `toDataURL()`,
    `object-fit`, and in the 2D context: `getTransform()`, `Path2D`, `isPointInStroke()`,
    `createConicGradient()`, `filter`, the metrics of `measureText()` but `width`, a list of fonts (the first
    family is the font).
- `<video>` and `<audio>` (`dom/media.js`, the classes are made there for `html.js`): the media elements of HTML
  over the player of nidium. A `<video>` has a `Video` of nidium that draws on a canvas the element owns, whose
  bitmap has the size of the video (`setSurfaceSize()`); an `<audio>` has a `source` node of the audio graph. Their
  sound goes to one `target` node through a `gain` node per element (`volume`, `muted`).
  - What is there: `src`, `load()`, `play()` (a promise), `pause()`, `currentTime`, `duration`, `paused`, `ended`,
    `seeking`, `readyState`, `networkState`, `error` (`MediaError`), `volume`, `muted`, `loop`, `autoplay`,
    `buffered`/`seekable`/`played` (`TimeRanges`), `canPlayType()`, `videoWidth`/`videoHeight`, `poster`,
    `getVideoPlaybackQuality()` (the pictures shown and dropped, `Video.shownFrames`/`droppedFrames` of nidium:
    how tests tell that a video plays well), and the
    events (`loadstart`, `durationchange`, `resize`, `loadedmetadata`, `loadeddata`, `canplay`, `canplaythrough`,
    `play`, `playing`, `waiting`, `pause`, `timeupdate` every 250 ms, `seeking`, `seeked`, `ended`, `volumechange`,
    `error`, `abort`, `emptied`), fired later in the order of HTML (`later()`: a microtask). `new Audio(url)` makes
    an `<audio>` (`standard.js`; `Audio.getContext()` of nidium stays on it).
  - The state of an element is one record (`s_Media`). The events of the player of nidium are only what moves it
    (`ready`, `frame`, `seek`, `end`, `error`); the ones of the element come from what the element was asked. Seeks
    are given to nidium one at a time (`seek()`, `sought()`): the last time asked replaces the ones that wait.
    While it's paused `currentTime` is the time it was paused at or sent to, not the clock of nidium.
  - `display.js` draws what `media.pictureOf()` gives, as an `<img>` (`paintImage()`: `object-fit`, `contain` by
    default, `object-position`, round corners): the poster until it's played or sought, then the canvas of the
    video, at each `frame` event (`observer.frame()`: a repaint, nothing else). Its size is the one of the video
    (of its poster before, 300 by 150 without), as an `<img>` has the one of its image. `drawImage()`,
    `createPattern()` and `texImage2D()` take a `<video>` (`media.sourceOf()`).
  - An element that plays is kept (`active` in `media.js`) whether a script refers to it or not; one that is
    removed from its document is paused; the others are collected with their player.
  - Files are opened by their path, and only the ones under the directory of the application (`Core::Path`).
  - Not done: `controls` (an `<audio>` is never displayed, a `<video>` has no bar), `playbackRate` (setting
    another speed throws), `<source>` and `<track>`, `preload` (everything is opened at once), `progress` and
    what tells about the network, and a `<video>` whose file has no video stream fails.
- Focus (`dom/focus.js`): `focus()`, `blur()` and `document.activeElement`, the events (`blur`, `focusout`,
  `focus`, `focusin`), `:focus`, `:focus-within` and `:focus-visible` (after a key, and always for a text field).
  What can have it: form controls that aren't disabled, links with a `href`, anything with a `tabindex`. A press
  of the mouse gives it to the closest such parent (to nothing otherwise), the Tab key to the next one in the
  document (positive `tabindex` first), a label to its control, `autofocus` when the layout is ready. Enter and
  the space bar click what has it (buttons, checkboxes, links). `outline` is drawn around the box: its canvas
  has a `coating` as wide (`Display.around()`), and an inline box with an outline isn't a span anymore.
- Text fields (`dom/editing.js`): `<input>` of the text types and `<textarea>` are edited. The value and the
  selection are on the element (`selectionStart`, `setSelectionRange()`, `setRangeText()`, `select()` in
  `html.js`); editing changes them as the user does, through `html.internals.setText()` and never through the
  `value` property, which React replaces on the element to know what it wrote itself. Each change fires
  `beforeinput` (cancelable) and `input` with its `inputType`; `change` comes when the field loses the focus
  or on Enter, which also submits the form of an `<input>`.
  - The caret stops between grapheme clusters (`Intl.Segmenter`, also for the words): an emoji is deleted at
    once. Keys are the ones of macOS there (alt: words, cmd: lines and commands, the ctrl keys of Cocoa) and the
    ones of the others elsewhere (ctrl). Copy, cut and paste use `document.setPasteBuffer()`/`getPasteBuffer()`
    and fire `copy`, `cut`, `paste` (`ClipboardEvent`, text only). Undo keeps the value and the selection before
    each group of edits (typing in a row, until a space).
  - Composition (`window._ontextedit`): the text being composed is in the value, underlined, between
    `compositionstart` and `compositionend`; SDL ends it (an empty text) before it sends what was typed.
  - `display.js` draws a field from a `Paragraph` of its value (`Display.fieldOf()`: the placeholder when it's
    empty, a bullet per code unit for a password, so that offsets are the ones of the value), scrolled to its
    caret, with the selection and a caret that blinks (one timer, only while a field has the focus). What
    depends on the lines (up, down, the ends of a line, the place of the mouse) is asked to this paragraph
    through `editing.hooks`. A click puts the caret, the second selects the word, the third the line.
  - `textFormats` (of nidium, not of the web) is what a rich text editor needs of a field: a list of
    `{start, end, bold, italic, underline, strike, color, background, size}` (offsets in the value, the later
    ones win over the ones before) that the paragraph of the field is built with, so the caret, the selection
    and the mouse follow. The field stays a plain one: editing doesn't know the formats, who sets them moves
    them when the value changes (in its `input` listener). `~/dev/nidium-demo/dom-form/rich.js` is such an
    editor (and `dom-showcase/text.js`): a number per code unit for its look, and what was replaced found from the caret.
  - Tests give keys as nidium does: `window.fireEvent("keydown", { keyCode, shiftKey, metaKey... })`,
    `window.fireEvent("keypress", { char })`, `window._ontextedit({ val, start })`. One that copies or pastes
    replaces `document.setPasteBuffer` and `getPasteBuffer` first: they are the clipboard of who runs it.
  - Not done: `<select>`, `contenteditable`, the selection of the text of the page, `type="number"` as more
    than text, scrollbars, drag and drop of text, spell checking.
- What Vite and the routers ask of the window and of `<link>`, found with a Vue application that uses Pinia and
  Vue Router (`~/dev/nidium-demo/onde-vue`): `history` only keeps a state (`dom/window.js`: no pages, which is
  enough for `createMemoryHistory()`); `link.relList.supports()` answers ("stylesheet" only) instead of throwing;
  `link.href` is resolved; and a stylesheet `<link>` fires `load` (or `error`) once it's read, which the code of
  Vite waits for before a dynamic `import()` of a part that has styles.
- In a standard application the global object becomes a `Window` (`dom/window.js`: its prototype is replaced, it's
  the last target of the events of the document) and the events of nidium's window are fired again as DOM events:
  `ready` (also named `load`), keys on `document.activeElement`. An exception nobody caught is first given to the `_onuncaught(error, promise)` function of the
  global object (`JSUtils::ReportPendingException()`), which fires `error` or `unhandledrejection` on the
  window: it's only written on the console if no listener cancels the event.
- Natives for every context (`JSGlobal.cpp`, `JSWeb.cpp`): `queueMicrotask`, `structuredClone`, `atob`/`btoa`,
  `performance`, `self`, `URL`, `URLSearchParams`, `TextEncoder`, `TextDecoder` (UTF-8 only). The classes of
  `JSWeb.cpp` are JS over a few natives (`JSWebScript.h`), also registered in the threads.
  `JSGlobal::ThrowDOMException()` throws a `DOMException` when the class exists (frontend), a `TypeError` otherwise.
- npm packages: `import` reads `package.json` (`exports`, `module`, `main`) and looks in the `node_modules` of the
  parent directories; ES modules only (React, which is CommonJS, goes through Vite). `process.env.NODE_ENV` is
  `"development"` unless set.
- `requestAnimationFrame()` callbacks run in the order they were registered and get a time on the clock of
  `performance.now()`, which never goes back (`Context::callFrame()`): the display tells when its frame will be
  shown, a frame that isn't one of the display is told now, and a tick that waited goes on with the time it
  had (an edge of the window dragged for ten seconds was a time ten seconds in the past, and what adds up the
  time between frames stopped for as long: found with the turntable of Onde, which is drawn 60 times a second
  at most).

## TLS

Clients (`HTTP`, `WebSocket`, `Socket.connect("ssl")`, images, ...) verify the certificate and the name of the server, see
`ape_ssl_setup_client()`. The authorities are the ones of the system (`ca_files` in `ape_ssl.c`), or the file in the
`SSL_CERT_FILE` environment variable. The `rejectUnauthorized: false` option of a connection disables the verification.
The certificate of the tests server is self-signed, so its tests use this option.

A client keeps the sessions the servers give it and offers one at its next connection to the same name, which then
skips the certificates and their verification (what a handshake costs most: 10 ms and more of the main thread on a
small processor, for each picture of a page when each one has its connection). They're kept with the `SSL_CTX` of the
clients (`ape_ssl_sessions_t` in `ape_ssl.c`): 16 names, 8 sessions each, the name used the longest ago goes first.
Only a session of a connection that was verified is kept, and only such a connection is offered one: nothing is
resumed with `rejectUnauthorized: false`, nor to an address without a name. A session of TLS 1.3 is used once, but
the last one of a name, which stays until the server gives another (a burst of connections would find none
otherwise). The tests server can't check this (its certificate isn't verified); it was checked by hand against
public servers with `SSL_session_reused()`.

## arm64 macOS pitfalls

Already hit once, worth checking first when something behaves differently than on x86_64:

- `mach_absolute_time()` isn't in nanoseconds, use `clock_gettime_nsec_np(CLOCK_UPTIME_RAW)`
- `va_list` is a `char *`: never overload a variadic function with a `va_list` version (see `Context::vlogArgs`)
- variadic arguments are always on the stack: calling a variadic function through a non variadic prototype breaks

## What's next

`ROADMAP.md` has what is planned, what waits for a decision and what was put aside, by area (audio and video, DOM,
graphics, platforms, runtime). What is found and not done goes there, with its status, not here; what is done
is removed from it and described in this file.

Not there, because it describes what exists: Metal is the default on macOS since December 2026 (`NIDIUM_METAL`,
see the Skia section): Skia (Ganesh) for the window, ANGLE for WebGL and the shaders of the 2D canvases, and the
video frames as textures of Metal. `cmake/angle` builds libANGLE with its Metal backend as a static library
(`ANGLE_METAL`), with only the `EGL_Xxx()`/`GL_Xxx()` entry points (a static `glClear()` would replace the one of
the system for the whole executable). It's a choice made at build time: Linux stays a target, so the OpenGL path
must keep building and working.
