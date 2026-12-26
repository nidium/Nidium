# Dependencies

`cmake/{skia,angle}` replace the build systems of Skia and ANGLE (on Linux too): no GN, depot_tools nor third party
dependencies. They read the lists of files from the upstream `.gni`. On iOS each dependency is built for it, in a directory of its own
(see "iOS" in [build.md](build.md)): Skia without OpenGL (`GrGLMakeNativeInterface_none.cpp`), ANGLE with its sources for
iOS, V8 with `tools/v8/build.sh ios` (or `ios-sim`).

Versions (December 2026), declared in `cmake/Dependencies.cmake`. To update one, change its URL (a release, or the
archive of a commit on GitHub) and its `SHA256` there: cmake downloads and builds it again. Never use a branch or a tag
as URL of a GitHub archive, only a commit.

| | version | notes |
|---|---|---|
| OpenSSL | 4.1.1 | TLS and `crypto.subtle`. Supported until 2027-11-23. The LTS is 3.5 (2030-04-08) and builds the same way. Without what TLS doesn't use (`no-quic`, `no-sm2`...) |
| c-ares | 1.34.9 | Linux only: macOS, iOS and Windows resolve names with the system (`notes/network.md`) |
| libffi | 3.8.3 | Windows only (x64), for `ctypes`: macOS and Linux have theirs. Built by `cmake/ffi`, not by its `configure` |
| zlib | 1.4 | V8 has its own copy |
| LZ4 | 1.10.0 | only for the `"tcp-lz4"` sockets (libapenetwork had a copy of 1.7.1) |
| Yoga | v3.2.2 | built by `cmake/yoga` (upstream uses `-Werror`), with three patches (see below) |
| HarfBuzz | 13.1.0 | the commit Skia m159 uses. Only its `harfbuzz.cc`, compiled in `libskia.a` by `cmake/skia` |
| SDL | 3.4.22 | not on iOS |
| FFmpeg | 9.1 | installed in `build/deps/ffmpeg/out`: its root has a `VERSION` file that `#include <version>` would pick. Only the decoders and demuxers of the lists of `cmake/Dependencies.cmake` |
| ANGLE | chromium/8154 | the branch of Chrome 159, like Skia (both from their GitHub mirrors, pinned to a commit). The translator (ESSL and GLSL outputs), and on macOS `libangle_metal.a`: GLES on Metal, for WebGL |
| Dawn | chromium/8154 | WebGPU (`NIDIUM_WEBGPU`), the branch of Chrome 159 too. No release, no archive, and no such branch on its GitHub mirror: `tools/dawn/fetch.sh` gets a commit from googlesource with git, and what its `DEPS` file names (abseil, the headers of SPIR-V and WebGPU, jinja2 for its generators, the IDL of the specification). Built by its own CMake files, Metal only, as one `libwebgpu_dawn.a` |
| llhttp | v9.5.0 | replaces http-parser, compiled in libnidiumcore |
| ada | 4.1.1 | the URL parser of the `URL` class (the two files of its release), compiled in libnidiumcore |
| leveldb, jsoncpp, libzip | 1.23, 1.9.8, 1.12.1 | leveldb and libzip are built with cmake |
| Stylo | 1660a7f | the style engine of Servo, patched (`patch/stylo_*.patch`); built in `tools/stylo-host` by cargo, see [stylo.md](stylo.md) |
| cubeb | a68c257 | the audio output of Firefox: no release, a commit of its master branch. Not on iOS (`AV/AudioUnit.mm` there) |
| cubeb-coreaudio-rs | 840f69c | the macOS backend of cubeb, in Rust: the commit cubeb has as a submodule (`git ls-tree <commit> src/` in cubeb gives it), to update with it |
| webrtc-audio-processing | 2.1 | the audio processing of WebRTC (AEC3, noise suppression, AGC2) for `openInput()`, from PulseAudio's project (gitlab.freedesktop.org/pulseaudio/webrtc-audio-processing: WebRTC's sources, without the rest). Built by `cmake/webrtc-audio-processing`, whose lists are the ones of its `meson.build` files (no Meson); its output was checked against its Meson build (the same results, 2026-12-19). To update: the lists again, from its `meson.build` files |
| abseil | 20240722.0 | the release webrtc-audio-processing 2.1 asks for: only the 11 files it links, compiled in its library. Its namespace is `absl::lts_20240722`: V8's copy is `absl::`, so the two never meet |
| PortAudio | v19.7.0 | only with `-DNIDIUM_AUDIO_BACKEND=portaudio` (its last release, from 2021) |
| GNU make | 4.4.1 | only on Windows, to build FFmpeg |
| googletest | 1.17.0 | only with `NIDIUM_UNIT_TESTS` |
| libpng, libjpeg-turbo, libwebp | 1.6.59, 3.2.2, 1.6.0 | Linux only, static, for the codecs of Skia (CoreGraphics decodes on macOS) |

Not updated: rapidxml 1.13 (without patch since 2026-12-26: a `<script>` or a `<template>` is XML as the others). libcoroutine, basekit and zita-resampler were removed with the coroutines of the audio
sources (swresample resamples). giflib, gperftools, jemalloc, breakpad and the Android SDK aren't dependencies
anymore (unused or dead recipes), libnotify is the one of the system, loaded when a notification is sent (Linux).

## Yoga, SDL

- `patch/yoga_flex_lengths.patch`: the sizes of the items of a line are worked out as CSS says (`resolveMainSizes()`, "resolving
  flexible lengths": the space is shared from the bases, and again each time a minimum or a maximum stops
  some items). Yoga had two passes, from bases that already had their minimum: `flex: 1` on three items with other
  minimums made three widths, and an item stopped by its own could leave its share to nobody. With it, a minimum wins
  over a smaller maximum, and a lone item with a factor under 1 only takes that part of the space. 2026-12-24: of
  1,500 random rows and columns (factors, bases, minimums, maximums, margins, gaps, wrapping), 321 were different from
  Chrome, none is now. `Layout.js` has some.
- `patch/yoga_flex_basis_percent.patch`: a `flex-basis` in percents (`flex: 1` gives `0%`) is the size of what the
  item has while its container's main size isn't definite (Yoga's sizing mode isn't `StretchFit`), as in CSS, and
  is worked out again at each pass (Yoga keeps a basis from a pass to the next). Yoga took the percentage of the
  space available: `flex: 1` on an item of a column as high as what it has (a label in a row) gave it 0
  (2026-12-20, found by an agent that built an application).
- `patch/yoga_aspect_ratio_definite.patch`: an `aspectRatio` only gives the cross size of a flex item when its style
  doesn't: a `<canvas>` (its bitmap gives the ratio, `DisplayTree.cpp`) of `width: 100%; flex: 1` in a column was
  its flexed height times the ratio wide, out of the column. `Layout.js` has both cases.
- Yoga 3 follows the W3C behaviors but for one errata (`Frontend::Context`): an out of flow child (`position: "relative"`
  or `"absolute"` in nidium) without `left` (or `top`) starts at the edge of its parent, not after its padding, as
  with the Yoga of 2017 (the framework of 2016 relied on it). Its size in percents is relative
  to the padding box of its parent, it was the content box with the old Yoga.
- `patch/sdl_windows_hit_test.patch` (Windows only): with a hit test (`canvas.windowDrag`), SDL answers that all that isn't dragged is the
  content, the frame included: no edge could resize the window. Windows is asked first.
- `patch/sdl_windows_no_title.patch` (Windows only): a window that has the property `nidium.NoTitle` has nothing over its client area,
  in the sizes SDL works out (`<titlebar>hidden</titlebar>`, `notes/applications.md`).
- `patch/webrtc_clang_windows.patch`: the fields of the vectors of Microsoft's compiler, that clang doesn't have.
- `patch/skia_lost_device.patch`: a GPU that is lost ([skia.md](skia.md)). Skia warns when `makeImageSnapshot()` and `AsImage()` are used on one
  surface: a picture of a surface is `ImageOfSurface()` or `CopyOfSurface()` (`SkiaGPU.h`), never `makeImageSnapshot()`.
- The headers of an archive get the date they are unpacked (`NidiumDependency.cmake`): with the ones of the archive, what was built with
  another patch wasn't built again (two versions of rapidxml in one executable, 2026-12-26).
- SDL3 is built without its audio (`SDL_AUDIO=OFF`): window and events only. It doesn't enable text input by default: `SDLUIInterface` calls `SDL_StartTextInput()` (when a field gets the focus where the keyboard is on the screen). Native handles come from the
  properties of the window (`SDL_PROP_WINDOW_COCOA_WINDOW_POINTER`...); nothing asks for them on Linux.
  Its video drivers are the ones whose headers were installed when it was built (X11, Wayland, KMS), loaded at
  run time.
