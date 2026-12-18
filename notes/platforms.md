# Platforms: Linux, arm64 macOS

## Building on Linux

Linux (Ubuntu 26.04 arm64, clang 21): the packages are `build-essential clang lld llvm libclang-dev cmake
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

## The Linux of a release

The Linux of a release has to run on other distributions than the one that built it (2026-12-18). What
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

## x86_64

x86_64 (2026-12-18) was built and run in a container of OrbStack, emulated (`docker run --platform
linux/amd64 ubuntu:26.04`, the sources mounted read only, the build and the dependencies in a volume; `nasm`
is needed for FFmpeg, `xxd` for `NIDIUM_EMBED`): 20 minutes for everything on 18 cores. What is the
container's and not nidium's: GNU tar extracts nothing under the emulation (`openat2` isn't there:
`libarchive-tools`, and `bsdtar` as `tar` first in the `PATH`); the tests run as root, where
`process.setOwner(1000, 1000)` of `Process/process.js` really changes the user, so every test after it that
writes a file fails (errno 13: 1 of the server ones, 9 of the frontend ones); no sound server (19 tests of
`AV`); `gdb` can't trace an emulated process (a `SIGSEGV` handler in a library given to `LD_PRELOAD`, with
`backtrace_symbols_fd()`, then `llvm-symbolizer`, is what found the crash below). With that: the 189 server
tests, `tests/dom/run.sh interact`, and the frontend tests as on arm64.

## What is specific to Linux

What is specific to Linux (`src/Interface/linux`, `src/Frontend/app/linux`):

- Nothing calls X11 or GLX directly: the window, the events and the cursors are the ones of SDL, and Skia gets
  the OpenGL functions from `SDL_GL_GetProcAddress()` (`SDLUIInterface::getGLProcAddress()`, which
  `GLContext::createInterface()` asks), so the same executable
  runs with X11 (GLX) and Wayland (EGL). The names of EGL Skia asks for (`eglQueryString`) are only
  looked up when the context is one of EGL (`SDL_EGL_GetCurrentDisplay()`): GLX makes a function that does
  nothing for any name it's asked, whose result is what a register had (null on arm64, a pointer Skia read
  on x86_64: every start crashed there). SDL is asked for X11 first, then Wayland (`SDL_HINT_VIDEO_DRIVER`
  in `SDLUIInterface::createWindow()`): X11 is what the tests run with, `SDL_VIDEODRIVER=wayland` forces the
  other (checked in a headless weston only). The window has one pixel per point (no
  `SDL_WINDOW_HIGH_PIXEL_DENSITY` and a pixel ratio of 1): a compositor that scales enlarges it.
- GTK (dialogs, the console window) is initialized with `gtk_init_check()` after the window exists; without a
  display for it `System::initSystemUI()` returns false and an alert is written to stderr.
- `main()` sets the locale of the user but keeps `LC_NUMERIC` to "C", and GTK is told not to set it
  (`gtk_disable_setlocale()`): with a decimal comma (fr_FR, de_DE...) `strtod()` and `printf()` would read
  and write "0,5", and no `rgba()` color nor length would parse. `OS.language` is a BCP 47 tag made from
  `LC_MESSAGES` ("fr_FR.UTF-8" gives "fr-FR").

## Platforms that are gone

The code dates from 2016-2018. In December 2026 it was ported to arm64 macOS / Python 3, then to SpiderMonkey 153 and
Skia m159, and built again on Linux (Ubuntu 26.04, arm64 and x86_64). Intel macs weren't tested since.
Android isn't supported anymore: SpiderMonkey 153 wasn't ported to it, and its sources were removed (git has them, before
December 2026). The Windows code of libapenetwork, which never built, was removed too.

## arm64 macOS pitfalls

Already hit once, worth checking first when something behaves differently than on x86_64:

- `mach_absolute_time()` isn't in nanoseconds, use `clock_gettime_nsec_np(CLOCK_UPTIME_RAW)`
- `va_list` is a `char *`: never overload a variadic function with a `va_list` version (see `Context::vlogArgs`)
- variadic arguments are always on the stack: calling a variadic function through a non variadic prototype breaks
