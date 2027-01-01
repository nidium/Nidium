# Build

What `CLAUDE.md` doesn't say about the build. Packages, releases and the CI are in [release.md](release.md), Linux
in [platforms.md](platforms.md), the versions of the dependencies in [dependencies.md](dependencies.md).

CMake only (3.25+, with Ninja): no other repository, no `PYTHONPATH`. `src/libapenetwork` is a git submodule.
On macOS this needs Xcode, `cmake`, `ninja`, `python3`, `git` and `rust` (and `llvm-ar`, of an LLVM, for iOS).

```sh
cmake --preset release            # build/release, also downloads and builds the dependencies (once, ~4 min on 18 cores)
cmake --build --preset release    # -> bin/nidium.app and bin/nidium-server
```

- Presets: `release` (RelWithDebInfo, `bin/`), `debug` (debug V8, `bin-debug/`), `server` (no frontend, so no
  graphical dependency), `sanitize` and `sanitize-frontend` (see [tests.md](tests.md)), `ios-sim` and `ios` (below). The
  builds are independent, all can be built at any time.
- Options: `NIDIUM_FRONTEND`, `NIDIUM_SERVER`, `NIDIUM_AUDIO`, `NIDIUM_AUDIO_BACKEND` (`cubeb`, the default, or `portaudio`; `audiounit` on iOS), `NIDIUM_CUBEB_RUST`, `NIDIUM_WEBGL`, `NIDIUM_DAWN` (macOS, to test what Windows draws with: `notes/skia.md`), `NIDIUM_WEBGPU`, `NIDIUM_METAL`, `NIDIUM_GRAPHITE` (on with Metal: [skia.md](skia.md)), `NIDIUM_VULKAN`, `NIDIUM_UI_CONSOLE`, `NIDIUM_EMBED`,
  `NIDIUM_GL_DEBUG`, `NIDIUM_SERVER_NO_FORK`, `NIDIUM_SANITIZE`, `NIDIUM_UNIT_TESTS`, `NIDIUM_DEPS_DIR`, `NIDIUM_BIN_DIR`, `NIDIUM_ICU_LOCALES`.
- The targets are in `src/CMakeLists.txt` (and `src/libapenetwork/CMakeLists.txt`, which also builds alone with the
  libraries of the system). `libnidiumcore` is built once per product (`nidiumcore-server`, `nidiumcore-frontend`):
  some of its files depend on `NIDIUM_PRODUCT_FRONTEND`.
- `src/Macros.h` is given to every file of both products (`-include`, `src/CMakeLists.txt`): it has `__FILENAME__`
  and the `ndm_log*` macros, and nothing of the window. It included `Interface/UIInterface.h` until 2026-12-30, so
  each of the 69 files of `nidiumcore-server` compiled the window of the frontend; what the files of the frontend
  needed of it was the declaration of `Frontend::Context` it carried along, which `Graphics/CanvasHandler.h` makes
  itself now. `ninja -t deps` says what a target compiles, and no file of the server reaches `Interface/` anymore.
- The dependencies are described in `cmake/Dependencies.cmake` with `nidium_dependency()` (`cmake/NidiumDependency.cmake`):
  an archive (URL + SHA-256) or a fetch command, patches, shell commands, and what nidium uses. They are downloaded and
  built **when cmake configures**, in `build/deps` (shared by all the presets, `NIDIUM_DEPS_DIR`), and used through the
  `dep::<name>` targets. Logs: `build/deps/.log/<name>.log`.
- The commands of a dependency are a shell script (`_nidium_dep_run()`), which exports `NIDIUM_DEPS_ENV` first:
  `CC` and `CXX` are the compilers cmake was given. A dependency that builds with its own configure has to be
  told them. FFmpeg is the one that does: its configure defaults to `gcc` and reads no `CC` of the environment,
  so it built with gcc on Linux while everything else built with clang, and stopped configuring at all on
  2026-12-29, when the gcc of this machine was removed to keep one compiler ("gcc is unable to create an
  executable file", `build/deps/.log/ffmpeg.log`, the real reason being `gcc: not found` in its
  `ffbuild/config.log`). It is given `--cc` and `--cxx` now, as the Windows build always named `clang-cl`.
  Nothing else asked for gcc: V8 is built with the clang of the system, which `tools/v8/build.sh` arranges as
  the directory GN expects (`build/deps/v8/out/clang`, symbolic links into `/usr/lib/llvm-19` on Linux), and the
  others are built by cmake with the compiler it was given. gcc came back on 2026-12-30 (`/usr/bin/c++` is the
  g++ 14.2 of Debian again), so a configure that doesn't name the compilers picks it over clang and
  `src/Binding/JSThread.cpp:208` stops the build: `new struct nidium_thread_msg{ nullptr, 0 }`, which the grammar
  of C++ doesn't allow in a new-type-id (a type may not be defined there) and which only clang takes.
- Changing the compiler changes `NIDIUM_DEPS_ENV`, so every dependency is built again -- the stamps hash it. It
  costs about three minutes, not an hour: the ones cmake builds keep the compiler of their own cache and do
  nothing, and `tools/v8/build.sh` unsets `CC` and `CXX` before it reads `clang -print-resource-dir`, so its
  `args.gn` is the same and its ninja has "no work to do" (2026-12-30). What really builds again are the ones
  with their own configure (OpenSSL, FFmpeg) and the small cmake ones.
- A dependency is fetched again when its description or one of its patches changes, and built again when its commands,
  a dependency or a watched file (`cmake/skia`, `cmake/angle`, `cmake/yoga`, `tools/v8`) changes: the stamps in
  `build/deps/.stamp` are hashes of all that, and ninja reruns cmake when one of these files changes. To force a
  dependency: delete its `.stamp/<name>.build` (or `.fetch`) and rerun `cmake --preset ...`.
- The stamps have the paths of the sources (the scripts of `tools/`): another checkout (a git worktree)
  configured with the same `NIDIUM_DEPS_DIR` fetches V8 again there, which removes what was built for
  the first one. Give a second checkout its own directory (the default), or build other commits in place.
- The frontend finds `src/Embed` relatively to its bundle (`<root>/<dir>/nidium.app`), so the executables must be in a
  directory of the root of the sources, unless `NIDIUM_EMBED` is used: `src/Embed` is then an image in the
  executable (packed by `tools/dir2nvfs.py`, which writes it as a C array: nothing built for the machine that
  builds runs, as a build for iOS needs), which runs from anywhere. A script read from it keeps its URL as a name
  (`embed://preload.js`, `Assets::Item::download()`), so that its `import "./dom/index.js"` is looked for in
  the image. Checked on Linux (2026-12-11: the DOM tests give the same results and `default.nml` starts), not on
  macOS.
- `-DNIDIUM_SERVER_NO_FORK=ON` runs the JS in the main process. Use it to debug: otherwise a crashed worker is restarted
  (with a delay up to 16s), and `lldb` with `follow-fork-mode` ends up with hundreds of processes.
- `build/<preset>/compile_commands.json` is generated for the editors.

## Windows (2026-12-25)

The frontend, and never nidium-server (it forks). Windows 11, x64: Visual Studio Build Tools with their clang, the SDK, CMake, Ninja,
Python, Git, Rust, NASM, and a Perl of Windows for OpenSSL (the one of MSYS2 `ucrt64`, or Strawberry). In the environment of `vcvars64.bat`:

```sh
cmake --preset windows
cmake --build --preset windows    # -> bin/nidium.exe, bin/libnidiumcore-unittests.exe, bin/network-unittests.exe
```

- nidium is built with `clang` and `clang++`, whose options are the ones of the other systems, and not with `clang-cl`; V8 and OpenSSL
  use `clang-cl`. They make the same objects, with the headers and the C++ library of Microsoft.
- The C library is linked statically everywhere (`/MT`): a dependency that isn't doesn't link.
- The shell commands of the dependencies run in the `sh` of Git, whose tools aren't in the PATH (`NidiumDependency.cmake`). An option
  that starts with `/` is a path for that shell: `nmake -nologo`, or `MSYS_NO_PATHCONV=1` before the command. It also has a `link`
  that isn't the linker, which Rust would take: `CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_LINKER=lld-link`.
- FFmpeg is built by its `configure` with `clang-cl`. It needs a make, which Git doesn't have: GNU make is built first, from its sources
  (`gnu-make`), so there is nothing to install. Its `install` isn't used (a command too long for this make): the files are copied. Its
  Makefile only builds the decoders of Direct3D 11 when their older variants (`h264_d3d11va`...) are enabled too.
- The macros of `windows.h` have the names of ours (`MOUSE_EVENT`, `near`, `far`, `ERROR_TIMEOUT`...): `Core/Port.h` removes them.
- An executable needs `nidium_windows_executable()` (its manifest: UTF-8; binary files; an 8 MB stack).
- No debug build: V8 and the others would need the debug C library.

## Native modules linked into the application

`NIDIUM_MODULES` (a list of directories, `cmake/NidiumModule.cmake`, 2026-12-18): each has a `CMakeLists.txt` that
calls `nidium_module(<name> SOURCES ... LIBRARIES ...)`, a static library compiled with the headers, definitions
and options of `nidiumcore-frontend` (`$<COMPILE_ONLY:...>`) and `NIDIUM_LINKED_MODULE`, linked into the executable
of the frontend (the application on iOS) with `$<LINK_LIBRARY:WHOLE_ARCHIVE,...>`: nothing refers to a module, and
its registration would be left out. `nidium_cargo_library(<name> MANIFEST LIB)` builds a crate of Rust as a static
library of the target (`cargo rustc --crate-type staticlib`, whatever the crate says; for iOS with the environment
of the dependencies: the toolchain of rustup, `IPHONEOS_DEPLOYMENT_TARGET`, the compilers of `.toolchain`), at each
build (cargo does nothing when nothing changed; `--locked` when the crate has a `Cargo.lock`; its `MANIFEST` from the
directory of the module; the environment of the dependencies on the desktop too, with `MACOSX_DEPLOYMENT_TARGET`). A
second library of Rust brings its standard library again: the linker of Apple keeps the first and warns
(`duplicate symbol '_rust_eh_personality'`); the ones of Linux would refuse it, so `nidium_cargo_library()` stops the
configure there (what Stylo's build does, `objcopy --keep-global-symbol`, would have to be done for it too). Needs
CMake 3.27 (`$<COMPILE_ONLY>`). The names of the modules are for the plugin of Vite too (`nativeModules`), which
otherwise bundles what is imported.
`nidium_module()` also makes `nidium-module-<name>-shared` (2026-12-28; not on iOS nor Windows): the module as a shared
library, only built when asked for, next to its `CMakeLists.txt`, with `-Os`, without dead code, local symbols nor debug map (`-Wl,-S`: `-g` leaves 65 KB of it).
Box3D is built with `-Os -flto` on Apple's platforms: `libbox3d.dylib` goes from 686 KB (`-O2`, not stripped) to 495, at
the same speed (5000 boxes that never sleep, one worker: 3.2 ms a step; `-Oz`: 414 KB, but 5.0 ms). Not tried on Linux.
An application for iOS (2026-12-19): `-DNIDIUM_APP=<dir>` (and `NIDIUM_APP_NML`, `index.nml` by default) makes the
bundle that application. The configure reads its NML (`<identifier>`, which has to be one of a bundle: it's
`CFBundleIdentifier`, and the one of the entitlements; `<title>`, `CFBundleName` and `CFBundleDisplayName`) and adds
its `native/*/CMakeLists.txt` to `NIDIUM_MODULES`. Before the signature the build copies the directory into the bundle
(`app/`, without `native/`), compiles its `icon.png` with `actool` (an asset catalog of one image of 1024 points, made
in the build directory; what it adds to `Info.plist`, `CFBundleIcons`, is merged in with PlistBuddy), and copies the
privacy manifest (`resources/ios/PrivacyInfo.xcprivacy`, or the application's). `Info.plist` says which NML to open
(`NidiumApplication`), which `main.mm` opens when it isn't given one. `ITSAppUsesNonExemptEncryption` is false (TLS
only), and a signature with an identity of distribution leaves `get-task-allow` out. Tried in the simulator with
`dom-showcase` (2026-12-19): installed as `org.nidium.showcase`, it opens by itself, with its name and its icon on the
home screen. The reasons of the privacy manifest are the APIs the executable calls (`nm -u`): `stat` and its family,
`mach_absolute_time`. A failed load shows why on the screen on iOS (`UIInterface::applicationFailed()`) instead of
ending the process.
Not for nidium-server (its core is another build). Tried: the `hello` of the tests on macOS
(`tests/jsunittest/Modules`, `Modules/Modules_linked.js`), and onde's player (librespot, Rust, 0.8) on an iPhone,
and `examples/box3d` (Box3D, C, fetched by the module's `CMakeLists.txt`: a commit and its SHA-256) on macOS, with the
sanitizers and on Linux (2026-12-27), and on an iPhone 18 Pro Max (three.js on WebGPU, 55 cans at 120 frames a second). Its own tests: `nidium examples/box3d/test.nml` (15, ends with 1 when one fails).
`examples/box2d` (Box2D, the same way; 2026-12-28) is its twin: macOS, with the sanitizers and on Linux; its tests:
`nidium examples/box2d/test.nml` (19). The two are linked together too: that's why what a module defines is in a
namespace without a name, `JSWorld` was in both.
Two things met there: a build of its own needs its `NIDIUM_BIN_DIR` at the root of the repository (`bin-<something>`),
the frontend reads `src/Embed` next to it, and without it an application only gets a `document` with nothing in it
(`getElementById is not a function`); and the release is `RelWithDebInfo`, in which a library may turn its assertions on
(Box3D does): they'd end the process for what a script gave.

## iOS

`cmake --preset ios-sim` (the simulator, arm64) and `cmake --preset ios` (devices) cross-compile everything for iOS
18 (`CMAKE_SYSTEM_NAME=iOS`), the dependencies included, each target in its own directories (`build/ios-sim`,
`build/deps-ios-sim`, `bin-ios-sim/`; the same with `ios`): `bin-ios-sim/nidium.app`, `bin-ios/nidium.app`. The
application, how it's signed and run: "iOS" in [platforms.md](platforms.md).

- Only the frontend (`NIDIUM_SERVER=OFF`), with Metal, `NIDIUM_EMBED` (an application of iOS has its files in it),
  V8 without JIT (below) and the audio of `AV/AudioUnit.mm` (`audiounit`, see [av.md](av.md)); no SDL (the window
  is the one of UIKit), no ctypes (`NIDIUM_CTYPES` isn't defined: nothing loads a library there, and there is no
  libffi), and the native modules are linked into the application (`NIDIUM_MODULES`). The configure says so when an option asks for another.
- The compiler of the dependencies is a script in `<deps>/.toolchain` (`cc`, `c++`) that gives the target
  (`arm64-apple-ios18.0[-simulator]`) and the SDK to the clang of Xcode: autoconf, make, CMake and the cc crate of
  Rust use it, and nothing is put in `CFLAGS`, which what a build makes for itself (a tool of ICU, the build
  scripts of Rust, `HOST_CC`) would get too. `IPHONEOS_DEPLOYMENT_TARGET` is only given to the builds of Rust:
  with it in the environment, the clang of Xcode builds for iOS whatever it builds. The CMake ones are given
  `CMAKE_SYSTEM_NAME=iOS`, the SDK and `CMAKE_SYSTEM_PROCESSOR` (Skia adds its x86 sources without it); the
  autoconf ones `--host`; OpenSSL its `ios64-xcrun` / `iossimulator-arm64-xcrun` targets, FFmpeg
  `--enable-cross-compile`.
- Rust: Homebrew's has no standard library for iOS. `brew install rustup`, then `rustup toolchain install <the
  version of the rustc of the PATH> --profile minimal --target aarch64-apple-ios --target aarch64-apple-ios-sim`
  (the configure says it when it's missing); the bin directory of that toolchain is put first in the `PATH` of the
  dependencies (`NIDIUM_DEPS_PATH`, which only the keys of iOS have).
- V8: `tools/v8/build.sh ios` (`ios-sim` for the simulator), its own build files with `target_os = "ios"`: without
  JIT, without WebAssembly, without pointer compression nor the cage of its C++ heap (see
  [bindings.md](bindings.md)). It needs the `llvm-ar` of an LLVM, and the tools it runs on the Mac (`mksnapshot`,
  `torque`) are linked by the linker of Xcode.
- `NIDIUM_EMBED` packs `src/Embed` with `tools/dir2nvfs.py`, which builds nothing.
- The iOS part of `src/CMakeLists.txt` returns before the end of the file: a source added to the executable after it isn't
  in the one of iOS. `SkXMLParser.cpp` was missed so: no iOS build linked from the SVG (2026-12-20) to 2026-12-24. The CI doesn't
  build iOS.

