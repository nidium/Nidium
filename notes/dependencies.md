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
| zlib | 1.4 | for libzip, libpng, ANGLE and the HTTP client (gzip). V8 has its own copy |
| Yoga | d2023f77 | its master branch of 2026-12-25: no release since 3.2.1 has what it corrected. Built by `cmake/yoga` (upstream uses `-Werror`), with a patch (see below) |
| HarfBuzz | 13.1.0 | the commit Skia m159 uses. Only its `harfbuzz.cc`, compiled in `libskia.a` by `cmake/skia` |
| SDL | 3.4.22 | not on iOS |
| FFmpeg | 9.1 | installed in `build/deps/ffmpeg/out`: its root has a `VERSION` file that `#include <version>` would pick. Only the decoders and demuxers of the lists of `cmake/Dependencies.cmake` |
| ANGLE | chromium/8154 | the branch of Chrome 159, like Skia (both from their GitHub mirrors, pinned to a commit). The translator (ESSL and GLSL outputs), and libANGLE for WebGL: on Metal (`libangle_metal.a`), on Direct3D 11 (Windows), on the OpenGL ES of the system (Linux, with `patch/angle_linux_share.patch`: what to look at first when updating) |
| Dawn | chromium/8154 | WebGPU (`NIDIUM_WEBGPU`), the branch of Chrome 159 too. No release, no archive, and no such branch on its GitHub mirror: `tools/dawn/fetch.sh` gets a commit from googlesource with git, and what its `DEPS` file names (abseil, the headers of SPIR-V and WebGPU, jinja2 for its generators, the IDL of the specification). Built by its own CMake files, Metal only, as one `libwebgpu_dawn.a` |
| llhttp | v9.5.0 | replaces http-parser, compiled in libnidiumcore |
| brotli | 1.2.1 | the HTTP client. Only the decoder, compiled in libnidiumcore: 165 KB, 130 of them its dictionary |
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

`third-party/` is built with the code, not by cmake: `linenoise` (the REPL of nidium-server, `-i`), `setproctitle` and
`jnipp`. Its linenoise is a copy of 2016 with an addition of ours, compiled with `LINENOISE_INTERRUPTIBLE`
(`src/CMakeLists.txt`): a pipe, a mutex and a `poll()` let what another thread prints interrupt the prompt, and
`linenoiseInit()`, `linenoisePause()` and `linenoiseResume()` -- three of the six functions `Server/REPL.cpp` calls --
exist only in it. Upstream (antirez/linenoise) has none of that and is 2380 lines against our 1309 (checked 2026-12-29),
so updating the copy means writing the addition again, not replacing a file: the four warnings of issue 50 were in the
addition, not in the age of the copy, and a copy taken over as it is brings them back.

## Yoga, SDL

- Yoga keeps its old mistakes in a new configuration: each thing it corrected is an "errata" that has to be cleared, and percentages
  as `flex-basis` need the experimental `WebFlexBasis`. `CanvasHandler::LayoutConfig()`, the only configuration (the canvases of an application and
  the boxes of the DOM), takes all that CSS says: look at `YGErrata` and `YGExperimentalFeature` at each update.
- `patch/yoga_flex_items.patch`, what Yoga still does otherwise than CSS, for the items of a flex container:
  - `resolveMainSizes()`, "resolving flexible lengths": the space is shared from the bases, and again each time a minimum or a maximum stops
    some items. Yoga has two passes: a row of 300 with minimums of 140 and 90 gives 140, 90 and 80, and an item stopped by
    its own can leave its share to nobody.
  - A minimum wins over a smaller maximum.
  - An item that says its basis (`flex: 0 1 40px`) isn't smaller than its automatic minimum when nothing is flexed either
    (`minOfFlexBasis`). Only these are asked: the basis of the others is their content.
  - In a column as high as what it has, a basis in pixels is the height of the item, and one in percents its content, not its `height`.
- `patch/yoga_rounding.patch` (2026-12-29), the rounding to the pixel grid (`PixelGrid.cpp`). Yoga lays out only what changed, then rounds every node:
  1.4 ms for any change in a document of 43,000 elements, 2 to 3 when the memory is cold, 96% of it there. (Upstream only skips the children
  that belong to another tree, for who copies its nodes at each change.) Two parts:
  - A node whose children weren't laid out and whose origin is the one of the last time isn't gone through. `Node::markForRounding()` says what was laid
    out, up to the root: a mark on the node alone isn't enough, a child is laid out for its baseline while its parent is only measured, then the
    parent is answered from its cache. `hasNewLayout` can't tell: Yoga sets it for what comes from the cache too.
  - `position()` isn't rounded anymore, `roundedPosition()` is what `YGNodeLayoutGetLeft()` and `Top()` give, and the sizes are rounded from
    `rawDimension()`. Yoga rounded again what it had rounded, so a box could be a pixel away after a change elsewhere.
  The same change is 0.1 to 0.26 ms, with the styles. `tests/yoga/changes.cpp`: random trees that change against the same laid out from nothing, 99.7%
  the same (55% without the patch; what is left is in the caches of Yoga: sizes a fraction apart, that the rounding shows more often). To propose upstream.
- `patch/yoga_rounding_edges.patch` (2026-12-29), https://github.com/facebook/yoga/pull/2068 (open) on top of the one before: a node is placed from the edges its
  size is rounded from, less the one of its owner. A box at `bottom: 0` ended a pixel before its parent when that one is at a fraction of a pixel.
  Upstream leaves the texts as they were (they moved at each layout, rounded again); with the raw positions they follow too. To drop when it's merged.
- `patch/yoga_calc.patch` (2026-12-29), https://github.com/facebook/yoga/pull/2110 (open), what it changes in `yoga/`: a length of points and a percentage
  (`YGUnitCalc`, `YGNodeStyleSetWidthCalc()`...). One line isn't upstream's: `CalculateLayout.cpp`, where `yoga_flex_items.patch` asks if a basis is
  a percentage (`hasPercentage()`, not `isPercent()`); without it 557 trees of `compare.py --kind nested --auto-min --calc` differ from Chrome, 395 with it,
  377 with plain percentages. `ToLength()` (`ComputedDisplayStyle.cpp`) reads what Stylo computes, with the parser of the backgrounds
  (`BoxLength::Parse()`), the steps of a transition between the two units included. When a unit of Yoga is compared somewhere, `YGUnitCalc` counts as a size that is given.
- `patch/yoga_inside.patch` (2026-12-30), on top of the ones of the rounding: `YGNodeGetHasNewLayoutInside()`, the layout went through the children of a node, or
  rounding moved something in it, since it was set to false. `YGNodeGetHasNewLayout()` doesn't tell the first from an answer of the cache, and wasn't set at all by the second.
  What reads it: "The sections of the list" in `notes/graphics.md`.
- `patch/yoga_expression.patch` (2027-01-02), on top of `yoga_calc.patch`: `min()`, `max()` and `clamp()` with a percentage. A length of Yoga is two floats: with the percentage
  `YGCalcExpression`, the points are a number nidium gives the value of (`YGSetCalcExpressionFunc()`). The expressions are `MathLength` (`BoxLength.h`), in a
  table whose places are used again: who has a node with one keeps it (`DisplayLayouts::lengths()`, `CanvasHandler::setLayoutFrom()`).
- `patch/yoga_proportions.patch` (2027-01-02): `YGNodeSetKeepsProportions()`, for an image. Its measure function gives its natural size, or the side that follows the other, and
  Yoga does the rest (`algorithm/Proportions.h`): the limits that keep the proportions (the table of CSS 2.1 §10.4, in percents too), no stretching between `left` and
  `right`, the automatic minimum from the side it's stretched to, and a height that is only "definite" when nothing waited for the content: Yoga lays out a
  second time with an exact height what its content sized, and would give an image in a row the width of that height. Such a node can have children (the
  bitmap of a `<canvas>`), and is measured each time its parent is laid out: what it depends on isn't in the keys of the cache.
- `tests/yoga/compare.py` lays out random trees with one or more Yogas and with Chrome (its header says how): to run at
  each update. 2026-12-26, trees of 1,500 that differ from Chrome, with minimums of 0, then automatic ones: one line of items 217 and 217,
  nested boxes 450 and 400, ratios 98 and 394. What is left is in the roadmap.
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
