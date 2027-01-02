# Skia: Metal, Vulkan, OpenGL, text

The sources are the `chrome/m159` branch with patches (`patch/skia_*.patch`, see below). Include its
headers from its root (`"include/core/SkCanvas.h"`).

- `cmake/skia/config/include/config/SkUserConfig.h` replaces the file of the same name of Skia, for both Skia and nidium: an
  option that changes the public headers goes there, not in the `CMakeLists.txt` files.
- Ganesh is built with its OpenGL backend and its Metal one on macOS (`SK_METAL`), its Vulkan one on Linux (`SK_VULKAN`,
  with the Vulkan Memory Allocator): the same Skia API for all.

## Metal (`NIDIUM_METAL`)

`NIDIUM_METAL` (macOS only, and the default there) builds a frontend without
any OpenGL context: `Graphics::MetalContext` (Objective-C++ behind a C++ header) owns the device, the queue and
the layer of the window. The images of the window are IOSurfaces (2 or 3, 4 at most): each frame draws straight in
one the window server doesn't use anymore (`SkiaContext::useNextWindowSurface()`), then gives it to the layer as
its content (`UIInterface::present()`). Nothing waits for the display, as with OpenGL: the drawables of a
`CAMetalLayer` aren't used, `nextDrawable` blocks the loop (2.5 ms per frame on average at 120 Hz). The last image
stays the surface of the root canvas until the next frame, so the window can be read back (`readScreenPixel()`).

The IOSurfaces of WebGL and of the video frames are wrapped as
textures of Metal (`MetalContext::WrapIOSurface()`). `Context::getGLState()` and the `m_GLState` of the contexts
are null in such a build, and nothing may call OpenGL.

`MetalContext::Create(host, view)` adds its layer to |host|, the layer of the view of the window (the one
`SDL_Metal_CreateView()` makes, whose bounds and `contentsScale` are the size of the window), and asks |view|
(an `NSView`) whether the user resizes the window: nothing of SDL nor of AppKit is in it but under
`TARGET_OS_OSX`, for a view of UIKit. A Metal build has no OpenGL at all, as iOS: `GLContext.cpp` and `GLState.cpp`
aren't built, `NIDIUM_GL_CALL*` do nothing (an error in the log: nothing reaches them), the few direct calls are
under `#ifndef NIDIUM_METAL`, `GLHeader.h` gives the types and names of the headers of OpenGL ES of ANGLE, and the
executable doesn't link `OpenGL.framework` (`nm -u` lists no `gl` function: check after a change there). Vulkan has
no OpenGL context either, but still builds them.

What the frame and the window ask `MetalContext` (the next image, what changed, present, read back) is the
interface `Graphics::WindowRenderer`, for another backend to have it: what is there because the window isn't
drawn with OpenGL is under `#ifdef NIDIUM_WINDOW_RENDERER`, what is about Metal, IOSurfaces or ANGLE on Metal
(`ShaderLayer`) under `#ifdef NIDIUM_METAL`.

OpenGL is what Linux draws the window with by default, so it must keep building and working on macOS too. After changing what draws, also
build and run the frontend tests of the OpenGL one, next to the default build: `cmake --preset release -B build/gl
-DNIDIUM_METAL=OFF -DNIDIUM_SERVER=OFF -DNIDIUM_BIN_DIR=$PWD/bin-gl` (Skia on OpenGL, WebGL through ANGLE on Metal). A build directory configured before Metal was the default keeps `NIDIUM_METAL=OFF`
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
[graphics.md](graphics.md)).

Metal is the default on macOS since December 2026: Skia (Graphite, below) for the window, ANGLE for WebGL and the shaders of the 2D canvases, and the
video frames as textures of Metal. `cmake/angle` builds libANGLE with its Metal backend as a static library
(`ANGLE_METAL`), with only the `EGL_Xxx()`/`GL_Xxx()` entry points (a static `glClear()` would replace the one of
the system for the whole executable). It's a choice made at build time: Linux stays a target, so the OpenGL path
must keep building and working.

## Graphite (`NIDIUM_GRAPHITE`)

With Metal (macOS, iOS) Skia draws with Graphite, by default since 2026-12-25. `-DNIDIUM_GRAPHITE=OFF` gives Ganesh back,
which is also what OpenGL and Vulkan have: it must keep building and working. Next to the default build:
`cmake --preset release -B build/ganesh -DNIDIUM_GRAPHITE=OFF -DNIDIUM_SERVER=OFF -DNIDIUM_BIN_DIR=$PWD/bin-ganesh`.
The Skia of Graphite is another library (`out/Static-graphite`, with Ganesh too, which the linker drops).

Drawing on a canvas is the same with both. What isn't is behind `Graphics/SkiaGPU.h`: `SkiaGPU` (the context),
`SkiaTexture`, making a surface, wrapping a texture, submitting, reading pixels. `SkiaGPU.cpp` is the one of Ganesh
(the calls that were there), `GraphiteContext.cpp` the one of Graphite. Differences to know:

- A surface has its first row at the top, always. The one ANGLE reads for `ShaderLayer` is a copy, turned over:
  Graphite doesn't give the texture of its own surfaces.
- `makeImageSnapshot()` always copies: `ImageOfSurface()` (`SkSurfaces::AsImage()`) doesn't, for a surface nothing
  draws on while the image is used. Its `uniqueID()` stays the same: `generationID()` of the surface says it changed.
- Reading pixels is only asynchronous (`SkSurface::readPixels()` returns false, without a word): `ReadGPUPixels()`
  submits and waits.
- The pictures aren't kept as textures by Skia: `GraphiteImages` does (half of the budget of the caches, the ones used
  the longest ago go first). Without it a picture is uploaded each time it's drawn.
- `BackendTextures::MakeMetal()` keeps no reference: `MetalContext::ReleaseTexture()` once the image is made.
- Signal semaphores crash on Metal in m159: `MtlCommandBuffer::addSignalSemaphores()` gives the address of the
  function `GetMtlEvent` as the event, instead of calling it. `SignalWhenDrawn()` signals with its own commands, in
  the same queue.
- The Metal files of Graphite are built without ARC, the ones of Ganesh with it.
- The edges of the paths have 8 samples per pixel (`fInternalMultisampleCount`; 4 by default, which shows on icons: 5
  levels instead of 9). `fMinimumPathSizeForMSAA`, which has the CPU draw the small paths in an atlas, is smoother (42
  levels) but costs twice the time and 290 MB more when 500 paths change at each frame. The big paths are drawn by the GPU, so
  no surface becomes multisampled (`updateMultisampling()`); Ganesh drew them with the CPU, smoother (198 levels).
- A path that is one rectangle, round rectangle or circle is given to Skia as that shape (`SkiaContext::getPath()`): with a matrix that
  isn't the identity, `SkPathBuilder::addPath()` forgets what it was, and `arc()` always did. It's then drawn, clipped and blurred by a
  formula in a shader. Only `drawRRect()`, `drawOval()` and `drawRect()` have the formula of the blur: `drawPath()` draws the shape in a layer and blurs it.
  2026-12-25 (M5 Max), 60 shadows of a 2D canvas whose size changes: 6.95 to 0.87 ms of CPU a frame, 5.7 to 0.46 ms of GPU, 298 to 254 MB. 2,000 round
  rectangles take 0.3 ms more of GPU than as paths, with edges that aren't made of 8 samples (4 through Dawn). On Windows, 600 shadows go
  from no frame in 5 seconds to all of them.
- `ContextOptions::fUseDrawListLayer` (draws sorted by layers instead of by pipeline) changes nothing: 12 scenes on the Mac, 7 on Windows, within 5%
  either way (2026-12-25).
- `patch/skia_graphite_dependencies.patch`: a surface that was drawn in another one looked for its readers among all the
  surfaces each time it was drawn on again, also the readers of the frame before (`fMustFlushDependencies` was never
  reset). With 2,000 canvases painted again at each frame: 17 frames a second, 25 with the patch, 34 with Ganesh
  (what is left is Metal opening 2,000 render passes).
- `NIDIUM_GRAPHITE_LABELS=1` names the textures and the passes, for the debugger of Metal.

The pipelines are compiled by 4 threads (`GraphiteWorkers`, `NIDIUM_GRAPHITE_THREADS=<n>`, 0 for none).
`GraphitePipelines` describes the ones about any application needs (boxes, texts, pictures, gradients, shadows, paths, with and without
round clips: some 150) and Skia queues them on these threads when the context starts, behind what a frame waits for. `NIDIUM_NO_PRECOMPILE=1`: none.
What a frame waits for is compiled with a high priority, what is compiled ahead with a low one (`DeprioritizeThread()`, since
2026-12-26). It had the high one: Windows always runs that first, and 4 such threads took every core of a small machine while an
application started (held to one core, its first `Thread` answered after 2.7 s, 4 ms now; the CI's four cores failed a test of it).
`NIDIUM_GRAPHITE_PIPELINES=<file>` adds the ones a run needs to a file, and compiles the ones of the file when the
next run starts: what an application could ship besides. Only the same version of Skia
reads them. Ganesh has something close (`GrContextOptions::fPersistentCache` and `precompileShader()`, on the thread
of the context), which nidium doesn't use.

Measured 2026-12-25 (arm64, 120 Hz, the button of the first page of `mobile-kitchen`, whose box and blurred shadow
grow for 0.9 s), the first click with nothing in the shader cache of macOS:

| | worst frame | compiled during the click, by the thread that draws | textures made |
|---|---|---|---|
| Ganesh (4 runs) | 47 to 67 ms, 4 or 5 late | 126 to 138 ms | 70 to 72 |
| Graphite, no threads (3 runs) | 47 to 49 ms, 1 late | 42 to 44 ms | 11 to 15 |
| Graphite, 4 threads (4 runs) | 10 to 11 ms, none late | 0 | 11 to 15 |
| Graphite, 4 threads, precompiled (2 runs) | 10 ms, none late | 0 (nothing to compile) | 15 |

The next clicks make 30 to 55 textures with Ganesh (the blur of a shadow is a mask made for each size) and 0 to 4 with
Graphite, which computes it in the shader.

What the precompilation gives (2026-12-25, `dom-showcase`, frames over 25 ms added up, nothing in the caches): the page "Controls" 345 to 43 ms on Windows
(195 to 66 on the Mac), "Animation" 1,000 to 255 (430 to 370). Nothing measurable in the next runs, in memory or in CPU; the first one
takes some 7 s of CPU more, on the threads (Windows). 8 or 12 threads don't do better than 4. Left out: the blur of a
`backdrop-filter`, that Skia only describes with a hundred variants (130 ms, once).

- With `DrawTypeFlags::kAnalyticClip` it's the pipelines with a clip instead of the ones without, not both.
- `PrecompileMaskFilters::Blur()` brings every blur of an image (more than 200 pipelines); `kDropShadows` has the ones of shapes.
- A picture isn't dithered: it had its own pipelines for nothing.

Measured 2026-12-25 with `tests/bench/probe/run.py`, per frame, Ganesh then Graphite (4 threads), at 120 frames a second unless
said otherwise:

| | Mac (M5 Max): CPU ms | GPU ms | MB | iPhone 18 Pro Max: CPU ms | GPU ms | MB |
|---|---|---|---|---|---|---|
| 20 curves as large as the window | 4.7, 0.7 | 1.0, 0.2 | 646, 253 | 3.9, 1.3 | 3.8, 1.7 | 173, 106 |
| 500 gradients | 4.6, 2.4 | 0.3, 0.3 | 342, 352 | 5.0, 3.8 | 1.6, 1.6 | 234, 223 |
| 200 round clips | 1.7, 1.3 | 1.1, 0.2 | 341, 261 | 2.8, 2.4 | 4.2, 2.9 | 178, 100 |
| 500 small paths | 2.0, 2.3 | 0.6, 0.2 | 285, 255 | 4.0, 4.1 | 3.1, 1.8 | 176, 108 |
| 60 blurred shadows whose size changes | 8.2, 7.0 | 5.5, 5.5 | 304, 290 | 6.4, 4.1 (107, 110 a second) | 6.9, 7.3 | 130, 132 |
| text whose size changes | 0.6, 0.7 | 0.1, 0.1 | 266, 270 | 1.0, 1.5 (0, 8 late in 8 s) | 1.4, 0.5 | 122, 140 |
| 1,000 translucent discs that move | 2.7, 3.5 | 0.3, 0.3 | 358, 356 | | | |
| 2,000 surfaces painted again | 37.5, 39.5 (34, 26 a second) | 25, 27 | 540, 525 | | | |
| 1,000 elements that move, DOM | 4.7, 4.7 | 0.2, 0.3 | 426, 434 | 4.1, 4.1 | 0.8, 0.6 | 131, 142 |
| `kitchen`, effects | 1.8, 1.1 | 0.8, 0.8 | 594, 486 | 3.8, 2.2 | 3.4, 3.3 | 206, 164 |
| `minipouce-explore`, scrolled | 1.4, 1.4 | 0.2, 0.2 | 718, 724 | 2.2, 2.2 | 2.6, 1.6 | 323, 298 |
| video 4K, 60 frames a second | 4.7, 2.0 | 2.3, 0.8 | 776, 632 | | | |

A video of 480p or 1080p takes some 140 MB more on the Mac (408 instead of 270), 10 on the phone: not our objects
(`currentAllocatedSize`: 36 MB, 46 with Ganesh), what the driver keeps while something is drawn. Stripped, the executable
has 70.7 MB (71.2 with Ganesh), 51.1 on iOS (51.6).

Tests on the Mac, the same day: 582 of the 584 of the frontend (the two of `skdiff`), the redraws the same as the whole
window (`NIDIUM_VERIFY_REDRAW=1`), every suite of `tests/dom/run.sh` (`display` accepts 127 or 128 for a half) and of
`tests/webgl/run.sh`, none worse than what is expected.

Tests on the phone, the same day: `CanvasPixels`, `Display`, `Layout`, `Transform`, `Paragraph`, `ImageFormats`, `Box`, `BackgroundEffect`,
`Animate`, `WebGPU` and `AV/Video` pass. Not tried: a phone whose GPU is older, Intel Macs.

### Graphite through Dawn (`NIDIUM_DAWN`)

A build of macOS to test what Windows will draw with: Graphite on Dawn, and Dawn on Metal. Not for an application: a
translation more for each shader, and nothing gained on a Mac.

```sh
cmake --preset release -B build/dawn -DNIDIUM_DAWN=ON -DNIDIUM_SERVER=OFF -DNIDIUM_BIN_DIR=$PWD/bin-dawn
```

Skia is then another library (`out/Static-graphite-dawn`), built after Dawn, whose headers it uses.

- `Graphics/DawnDevice` (portable) makes the instance and the device, which aren't the ones of WebGPU: features Graphite
  uses when they're there, the ones of nidium, and `ImplicitDeviceSynchronization` because the threads that compile
  the pipelines use the device. What Skia sends isn't validated, unless `NIDIUM_DAWN_VALIDATION=1`: set it for the tests.
- `GraphiteContext::prepare()` and `start()` are what the two ways have in common.
- What is only for macOS is in `MetalContext`: an IOSurface is a texture through the shared texture memory of Dawn. Its
  access is taken once and never given back, which is enough with Metal; Direct3D will need it at each use. Who reads
  after waits until the commands of Dawn are scheduled (`WaitForCommandsToBeScheduled()`).
- A frame of a video is one texture of two planes, each read through its aspect (`Plane0Only`...), as with Direct3D: the
  format comes from the surface. An opaque canvas is a view whose alpha is one (`TextureComponentSwizzle`), and Skia can't
  copy from a view.
- WebGPU has 1 or 4 samples per pixel, not 8: paths have 5 levels at their edges instead of 9.

2026-12-25, with the validation and no error: 581 of 584 frontend tests (the two of `skdiff`, and "The edges of a path are
smoothed", which wants 8 samples), every suite of `tests/dom/run.sh` but `dev`, WebGL conformance as with Metal.

### Direct3D 11 (Windows, 2026-12-25)

`D3D11Context` is what `MetalContext` is on macOS: Graphite on Dawn, on a device of Direct3D 11 that ANGLE uses too.

- Skia draws in one texture that stays (BGRA), and only the regions that changed are copied to the images of the swap
  chain, which Dawn never sees. The chain is of the flip model, 3 images, one frame ahead at most; its waitable object is
  only asked, never waited for: a frame that can't be presented is at the next tick (`presentPending()`).
- What each image doesn't have yet is a `Damage` (`Graphics/Damage.h`), as with Metal and Vulkan; a texture of the system becomes one of Dawn
  in `DawnDevice::importTexture()`, as on macOS with `NIDIUM_DAWN`.
- While the processor draws (WARP, or the adapter of Microsoft when a driver is missing), a change of the adapters is looked at: the GPU is
  used when there is one (`HasGPU()`), a display that comes or goes isn't one. `NIDIUM_LOSE_GPU=<ms>` tests a device that is lost.
- `CreateSwapChainForHwnd()` fails (0x887a0022) in a session without a desktop (ssh): a hidden window needs the session of
  somebody who is logged in, by a scheduled task for instance.
- The window is made hidden and shown with its first image (`UIInterface::onFirstImage()`), which is held until the application
  is ready, 1 s at most (`holdTime()`; what a display without window system does for 10 s). 2026-12-25, `dom-showcase`: 94 ms after the
  window is made, 275 after the process starts. `NIDIUM_TRACE_FRAMES=1` tells it.
- Direct3D 12 (Dawn has both) was measured on 2026-12-25 with the scenes of a frame, offscreen, on the slowest GPU at hand (the one of a
  Ryzen 7950X3D): 21% faster for gradients, 11 for round rectangles, 10 to 15% slower for pictures and layers, the same for the
  rest, twice. Not worth it: ANGLE draws with Direct3D 11, and its textures would have to be shared between two devices.
- `SharedImageD3D11.cpp`: a texture Skia and ANGLE share. Its first row is the bottom of what GL drew, as with Metal.
- `NIDIUM_NO_OPENGL` is defined with Metal and with Direct3D: nothing may call OpenGL.
- The fonts come from DirectWrite, which gives any font for a name it doesn't have: the generic names are Segoe UI,
  Times New Roman and Consolas (`setFontType()`, `ComputedDisplayStyle`).
- `ShaderCache` keeps what Dawn compiled in `shaders/` of the cache directory (its `CachingInterface`; 64 MB at most,
  `NIDIUM_NO_SHADER_CACHE=1` without). 2026-12-25, at 360 Hz, the first opening of the page "Animation" of `dom-showcase`: about 900 ms
  of late frames in the first run, 190 in the next ones, which are its JS and its pictures. No gain from
  `d3d_skip_shader_optimizations`, nor from `GraphitePipelines` once the files are there: it's what makes the first run shorter.
- The driver of NVIDIA has about a hundred threads that sleep.
- **A device that is lost** (its driver is updated, or restarted because it hung): Windows signals an event, which wakes an
  application at rest (`D3D11Context::LostEvent()`), and `UIInterface::tick()` does the rest before anything of the application runs:
  - `D3D11Context::recover()`: another device and another swap chain. While the driver isn't there Windows gives the one of the
    processor: it's taken after 5 s only, and left when there is a GPU again (`IDXGIFactory1::IsCurrent()`).
  - `Frontend::Context::deviceLost()`: another context of Skia (`SkiaContext::ReplaceGrContext()`). The previous one is never destroyed,
    the images that are left refer to it; `patch/skia_lost_device.patch` has them draw nothing with the next one.
  - The 2D canvases: another surface, empty, with the state of their context (`CanvasSurface::recover()`), and `contextrestored`; the ones
    a `paint` listener draws get `contextlost`, as when their surface goes to another. The records, the boxes and the pictures need nothing.
  - WebGL: `webglcontextlost`, and `webglcontextrestored` without being asked when the first was canceled. Another display of ANGLE.
  - WebGPU: its device is another one, lost by itself (`device.lost`). When it isn't, its canvases share images with the new device.
  - Not kept: the shader of a 2D canvas (`attachShader()`), the picture of a video that is paused, an `Image` made of a canvas.
  - `SkiaContext::DeviceGeneration()` tells what is of another device: whatever keeps something of the GPU has to compare it.
  - `NIDIUM_LOSE_GPU=<ms>` signals the event without a loss: `tests/lost-gpu`. A real one was never seen.
- The contrast of the text is the one Windows has for text antialiased with grays (`TextSurfaceProps()`: 1 unless the user changed it), not the 0.5 of
  Skia: a surface text is drawn in has to be made with it. Measured 2026-12-25 against Edge, the same page (Segoe UI, 11 to 24 px), as the sum of the
  ink: black on white was 9 to 15% lighter, dark gray 3 to 5%, light text on a dark background the same. With it, everything is within 1.5%. The gamma of
  the system (1.8) isn't taken: black gets 4 to 8% too heavy, white 4 to 5% too light.
- The scale of a window that goes to another display (2026-12-25; a second display with another scale was never there to try it, only
  `NIDIUM_CHANGE_SCALE=<ms>:<scale>`, `tests/display-scale`). `WindowsUIInterface::followScale()` compares the one of the window with `m_Unit`, before a
  size in pixels becomes points, and `Context::pixelRatioChanged()` does the rest:
  - The canvases that follow their layout keep what they drew, scaled (`SkiaContext::setPixelRatio()`: record or surface, clips, saved matrices, current
    path), and paint again if they can. A bitmap of the DOM has a ratio of 1: nothing to do. WebGL and WebGPU get another buffer, as when resized.
  - Yoga rounds to the new pixels, everything is styled again (a line is a whole number of pixels), the DOM tells `resize` and the media queries.
- A scale that isn't a whole number (`CanvasHandler::HasFractionalPixels()`): the places and the sizes of the layout are kept as Yoga rounded them, on the
  pixels, as with any other scale: since 2026-12-29 half a point is a place with a ratio of 2 (`getDimensions()` rounded the places down and the sizes up
  to whole points, "temporary" since 2017, so what Yoga had made touch didn't). The coating of a box is then a multiple of 4 points, for
  the image it can be kept as to start on a pixel. Against Edge at 125%, the ink of the text is within 2%.

## Vulkan (`NIDIUM_VULKAN`)

`NIDIUM_VULKAN` (Linux only, off by default) builds a frontend that draws with Vulkan 1.1:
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

WebGL 1 and 2 are ANGLE there too (the generated bindings), with its OpenGL backend on the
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

## Images

Images are decoded by CoreGraphics on macOS (`Image::CreateFromEncoded`) and PNG are encoded by it
(`cmake/skia/SkPngEncoder_CG.cpp`). On Linux Skia has the codecs of libpng, libjpeg-turbo and libwebp, which nidium builds
(no GIF; `tests/jsunittest/ImageFormats.js` decodes one file of each), its fonts are the ones of fontconfig read by FreeType, and its OpenGL functions come from GLX.
The generic families of CSS (`monospace`, `serif`, `system-ui`...) are given to fontconfig as they are (its aliases
are the fonts the distribution prefers; Skia keeps them, `SkFontMgr_fontconfig::onMatchFamilyStyle()`), and the
fonts of macOS elsewhere: `Families()` in `ComputedDisplayStyle.cpp`, `genericFonts` in `dom/display.js`,
`contextFonts` in `dom/html.js`. `monospace` was "Menlo" on Linux, which fontconfig doesn't know (its default font, a
proportional one), until 2026-12-20; not seen on Linux since (no Linux machine on the Mac that day).

Pictures are lazy images (`SkImages::DeferredFromGenerator()`): Skia decodes one when it's first drawn, on the
thread that draws, then makes a texture of it. Since 2026-12-20 an `Image` loads on a worker first
(`JSImage::decodeThenLoad()`, a task of the `JSImage`, which is `Managed`; `load` comes after): the generator
is a `DecodeAheadGenerator` (`Image.cpp`) around the one of the platform, whose pixels decoded ahead wait
for the first draw, which copies them instead of decoding (`DecodedAhead`; nothing is kept once drawn, the
texture is in the cache of the GPU). What waits is bounded by the share of the decoded pictures of
`window.cacheBudget` (a quarter, 32 MB at most; 24 MB on a phone): over it the oldest goes and is decoded
when drawn, as before. Skia's own cache of decoded pictures (`SkBitmapCache`, which `readPixels()` with
`kAllow_CachingHint` would fill from a worker) isn't where they wait: as small, the pictures decoded since
pushed out the ones not drawn yet. Measured on the Mac (M-series, Metal, 12 JPEG of 2000 by 2000, each
drawn in its `load`): the main thread spent 213 ms on their first draws (18 ms each, the decode), 44 ms
after (2.6 ms each, a copy and the upload), and the 12 loaded in 62 ms instead of 220 (decoded in parallel).
A JPEG of the codecs of Skia (Linux) gives the GPU its planes of YUV instead of its pixels: it isn't
decoded ahead (`queryYUVAInfo()`), nor what is bigger than the share. Keeping every picture
decoded as long as its image lives wouldn't be bounded (gigabytes for a few dozen photos). Not seen on
Linux nor on the phone yet.

SVG (2026-12-20): `cmake/skia` builds the svg module of Skia, with skresources and `SkDOM`. Its XML parser
is on expat, which nidium doesn't have: `src/Graphics/SkXMLParser.cpp` is `SkXMLParser` on rapidxml (what
`SkDOM` derives from), linked with nidium, not in libskia. `Image::CreateFromEncoded()` takes what starts with
`<` for a document of SVG (`CreateFromSVG()`): it's rendered once in an `SkPicture` of the size the document
gives (`m_Picture`; its width and height, its viewBox, or 300 by 150), and `m_Image` is that picture as a lazy
image of this size, for what wants pixels (a pattern, a texture, `width`). `SkiaContext::drawImage()` draws
the picture, scaled to the rectangle asked (`DrawImagePicture()`): sharp at any size, and it counts as a path
for the record (`willDraw(NIDIUM_RECORD_COST_PATH)`), so an icon that doesn't change is kept in a texture.
In the DOM, an `<svg>` is a leaf drawn by `Display.paintVector()` (`dom/display.js`): its markup (its
attributes but `style` and `class`, which are about its box, a `color` attribute from its computed color for
`currentColor`, and what it has, serialized) is a `data:` URL given to `images.js`, so the same icon is one
image however many elements show it. What an `<svg>` has gets no box (`nodeOf()`), and a change in it draws
the `<svg>` again (`drawnBy()`). Not done: CSS rules on what an `<svg>` has (Stylo doesn't compute `fill`
nor `stroke` here), events on its shapes, `<image>` (no resource provider), fonts loaded by the document
(the font manager of nidium is given). Not built on Linux since (the lists of `cmake/skia` are the same).

## Text (`Graphics::Paragraph`)

Text: `Graphics::Paragraph` is the rich text of Skia (skparagraph: styles, line breaking, bidi, fonts with fallback,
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
  and only the bidi files of ICU are compiled, from the sources that come with V8 (with a suffix on their names,
  V8 has a whole ICU of its own): the SDK has no ICU headers. The patch: Skia created a
  `CFStringTokenizer` for each paragraph, which loads these rules each time (20 us, three quarters of the layout
  of a short text); each thread now keeps one per kind of boundary.
- The fonts are one `FontCollection` for all the paragraphs (`Paragraph::Fonts()`): the ones of the application first
  (`FontFaces`, below), by their name, then the ones of the system, which also give the characters a font doesn't have. A style that names no family gets "Helvetica Neue" on macOS: CoreText knows no "sans-serif", and
  without a default each character would get the font the system finds for it alone.
- `patch/skia_emoji.patch`: on macOS and iOS (no ICU) Skia took whole blocks for emoji (U+2600 to U+27BF...), and only
  asked Apple Color Emoji for what the font lacks among them: ★ ☆ ✓ were boxes. The two tables are now the ones of
  Unicode 17 (`\p{Emoji}`, `\p{Emoji_Component}`, printed by a script of a few lines for node), as with ICU on Linux.
- `patch/skia_line_height.patch`: without a `line-height`, the ascent, the descent and the gap of each font are rounded, as in a browser
  ([dom-display.md](dom-display.md)). `TextStyle::getFontMetrics()` gives the same ones.
- `patch/skia_word_breaking.patch`: what is done with a word longer than its line, `ParagraphStyle::setWordBreaking()`.
  Skia fills the line and breaks it anywhere (`kFill`, which a line that may end with an ellipsis still does);
  the display tree asks for what CSS says (`kOverflow`, `kBreakWord`, `kBreakAll`), a `Paragraph` of JS has
  `kBreakWord`, and `wrap: false` is `kNone`. In a text from right to left, a line that is too long goes out on the left.
- On Linux they come from the ICU of the system (`SkUnicodes::ICU`), which `cmake/skia/SkUnicode_icu_runtime_linux.cpp`
  loads when the first paragraph is made (`libicuuc.so`, or the library of a version, and the symbols with
  their suffix). The headers are the ones that come with V8, for the types only. Nothing is linked to the system's, so the two never mix.

### The fonts of the application (`Graphics::FontFaces`, 2026-12-26)

The fonts of `document.loadFont()` and the `@font-face` rules of the stylesheets. Stylo parses the rules
(`Doc::font_faces()` in the host, told again only when the sheets or the device changed), `DisplayTree::styleFlush()` gives
them to `FontFaces::declare()`, before the texts are made. A rule that is still there keeps its font.

- **Nothing is loaded before a text needs it.** `Paragraph::addText()` gives its text to `need()`, while a face was
  never asked for: for each character, the first family that has it, in the order of the list. A file of the application is
  read there, before the paragraph is built: no text is laid out without it, even one that is measured at once. The others are
  taken by `loadFonts()` of `dom/display.js` after the layout (`tree.takeFonts()`, like the pictures): a `data:` URL is decoded and the
  same frame is laid out again, what is on a server is fetched. `tree.fontLoaded()` gives the bytes: the
  paragraphs that name the family are made again. A source that isn't a font is followed by the next one of `src`.
- **Parts.** The faces with the same weights, style and width are one font in parts (`partsOf()`, the last declared
  first, the matching of CSS in `distance()`). Skia takes one typeface per family: `patch/skia_font_faces.patch` adds
  `FontFaceSource`, asked before the font managers, which gives several. A glyph out of the `unicode-range` of its face is
  one the font doesn't have (`sortOutGlyphs()`), and a part that has nothing of the text isn't shaped with (a CJK font
  is a hundred of them). When all there is are parts, the default font is tried before a font for each character.
- **Variable fonts.** `instance()` clones the typeface at the weight that is asked, within its rule, kept by weight (not the
  `FontArguments` of a `TextStyle`: the range is the one of the face). Also `slnt` for an oblique face and `ital`. A font of the
  system between two of its named weights (450) is cloned too (`SystemWeight()`). `opsz` is left at its default.
- A 2D context has one font: the part that has the "A" (`find()`), at the weight 400.
- WOFF2: read by CoreText, and by FreeType when it was built with brotli. DirectWrite doesn't (`ROADMAP.md`).
- Measured (M5 Max, 2,000 new texts of 9 words, made and laid out): 31 ms with Inter in 7 parts of which one is loaded, 24 with
  Helvetica Neue, 21 with a font without `unicode-range`.
- The tests: `tests/dom/display/display.js`, with fonts whose widths tell the weight and the face (`fonts/make.py`).

A name the system doesn't have gives the default font of CoreText, Helvetica. For a monospaced one of another system
(`IsMonospaceName()`: Consolas, DejaVu Sans Mono, Fira Code) `setFontType()` takes Menlo, so that columns stay
aligned; fontconfig finds one of the same kind by itself.

## Paths, strokes, state

- With Ganesh, big paths are drawn by the CPU (0.2ms each) unless the surface supports multisampling, which needs ~40 bytes per pixel. Every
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

## OpenGL (the compositor)

- The window asks for **OpenGL 3.2 core** (`SDLUIInterface::setGLContextAttribute()`) and the driver answers with the
  best context compatible with that: asking for 3.2 gives 4.5 core (Mesa 25, measured 2026-12-31). 3.2 is the floor
  because core profiles don't exist below it, because the lowest core output of the translator is GLSL 1.50, and
  because it's enough: with the context forced down to it (`MESA_GL_VERSION_OVERRIDE=3.2
  MESA_GLSL_VERSION_OVERRIDE=150`) the frontend tests give the same 648 of 653 as a 4.5 one, while 3.1, 3.0 and 2.1
  are refused by EGL (`EGL_BAD_MATCH`). Asking for more would gain nothing (the driver already gives its best) and
  can't work on macOS, where SDL only knows the legacy and the 3.2 core profiles of Cocoa and fails when the context
  it made reports less than was asked for. `SDL_GL_GetAttribute()` answers with what SDL has stored (2.1 until
  something sets it), never with what the driver can do, which is what sank #46 in 2017 (issue 45).
- When no such context can be made, `logGLContextFailure()` asks for one with no attribute at all, only to log what
  the driver does give -- "2.1" : the machine is too old ; "4.5 (Compatibility Profile)" : it has the version but
  not as core (`MESA_GLSL_VERSION_OVERRIDE=140` gives that) -- and the user is told `its window needs OpenGL 3.2
  core, which this driver doesn't give` (`m_WindowFailure`, which `onNMLLoaded()` hands to `applicationFailed()`,
  the alert of the platform). The reason is what the dialog says ; what the driver gives is only in the log, so a
  run from a terminal is what shows both.
- A driver that gives a 3.2 core context and then answers with a GLSL below 1.50 is told the same, by
  `initShaderLang()` : the translator has no output it could read. One that answers with no version at all is not
  (it can't be, since the context was asked for 3.2 core) : 1.50 is written, as before. Neither can be reached with
  the overrides of Mesa, which won't give a core profile of 3.2 or more while GLSL is below 1.50 -- the context
  fails first, which is `MESA_GLSL_VERSION_OVERRIDE=140` above.
- With OpenGL, ANGLE has its own context of the driver on Linux ([webgl.md](webgl.md)), and Skia expects its own to be current whenever it's used, GC included.
  `GLContext::iface()` therefore wraps every GL function given to Skia to first switch the context. The list is in
  `GLInterfaceFunctions.inc`; `GLContext.cpp` doesn't compile if it doesn't match the one of Skia after an update.
- nidium's own GL calls use `NIDIUM_GL_CALL*`, which switches the context too. After changing the state of the main context,
  call `SkiaContext::resetGrBackendContext()`. `GLState` does when it makes its vertex array and buffers (a canvas with a
  shader or vertices that move) and when it moves vertices: Skia drew nothing more in that turn
  until 2026-12-20 (`CanvasPixels.js`, "changed the GL state").
- `Graphics/GLHeader.h` declares the core profile on macOS (`OpenGL/gl3.h`), and OpenGL ES 3 with Metal; on Linux its
  `GL/gl.h` and `GL/glext.h` declare the legacy entry points too, so a call a core context doesn't have (`glBegin()`)
  compiles there and fails at run time (`GL/glcorearb.h` would catch it, untried). Set the attributes of the context
  after `SDL_Init()`, SDL ignores them before.
- Write the shaders in the GLSL of WebGL and compile them with `CanvasContext::TranslateAndCompileShader()`.
- ANGLE prefixes what a shader declares with `_u` (`uniform sampler2D texture` is valid in WebGL, `texture` is a function
  for OpenGL). Give the names to OpenGL through `ShaderMappedName()` and translate the ones it returns with
  `ShaderOriginalName()` (`Graphics/ShaderNames.h`). A lookup with the plain name returns -1 silently.
- The translator only has the 1.50 core and later outputs. To update ANGLE: change the commit in `cmake/Dependencies.cmake`,
  and fix the lists of `cmake/angle/CMakeLists.txt` if CMake complains (they follow the `translator` target of `BUILD.gn`).
- A canvas drawn with `preComposeOn()` (`Canvas2DContext::drawTexture()`) is sampled with the parameters of
  its texture: Skia leaves the sampler it last drew with on the unit, which wins over them, so it's unbound
  for the draw and put back after (Skia remembers what it bound). A 2D canvas with a shader has a
  transparent border (what its shader reads out of the canvas is nothing). In the shader of a 2D canvas `gl_FragCoord` is
  relative to the canvas, from its bottom left corner, in pixels, as with Metal (`getCoopFragmentShader()`
  defines it; from 2017 to December 2026 it was the one of the window).

## Updating Skia

To update Skia: change the commit in `cmake/Dependencies.cmake`, fix the lists of `cmake/skia/CMakeLists.txt` if CMake complains, then
compare the rendering of a few apps, not only the tests.
