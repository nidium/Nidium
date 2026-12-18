# Roadmap

What is planned, what waits for a decision and what was put aside, by area. `CLAUDE.md` and `notes/` describe what exists;
this file is what doesn't yet.

How to use it:

- Add an item where it belongs, with what it is, why it matters and, when known, where it is in the code and how
  big it is. Remove it when it's done (what was done goes in the note of its area, `notes/`, and in the commit).
- Each item has a status:
  - **next**: agreed, to do when its turn comes
  - **later**: worth doing, nothing decided
  - **to decide**: needs a choice first, the question is in the item
  - **on hold**: decided not to do for now, with the date
- "Now" at the top is the short list of what is being worked on or comes first. Keep it short.

## Now

**WebGPU, with Dawn** (started 2026-12-10). `notes/webgpu.md` has what is done: Dawn as a
dependency, the API generated from the IDL of the specification, canvases with a `webgpu` context, pictures as
textures, and three.js with its WebGPU renderer as a test target and a page of the showcase. What is left:

1. **Hardening** (next): the tests with the sanitizers (`sanitize-frontend`: Dawn isn't instrumented, the
   binding and the swap chain are), and the API reference (`docs/`): what nidium has that the specification
   doesn't say (`__nidium__.gpu`, the formats of a canvas, what isn't supported).
2. What is listed under "WebGPU, not done" in Graphics, when an application needs it.

**WebGL, from its IDL** (started 2026-12-11). `notes/webgl.md` has what is done: with ANGLE, the
bindings of WebGL 1 and WebGL 2 are generated from the IDL of Khronos, and their conformance tests measure them
(`tests/webgl`: 903 of the 940 pages of WebGL 1 pass every check, 360 did with the binding written by hand;
1932 of the 2072 pages of WebGL 2). What is left, in order:

1. **The OpenGL of the system** (decided 2026-12-11: ANGLE there too; Linux builds since 2026-12-11, see
   Platforms). Without ANGLE (`NIDIUM_WEBGL_ANGLE=OFF`: Linux, and the `build/gl` directory) WebGL is still
   the binding of 2016 (`JSWebGLLegacy.cpp`: WebGL 1 only, 205 pages of the conformance tests pass, with
   crashes). ANGLE also draws with OpenGL and with Vulkan, which `cmake/angle` doesn't build: with one of
   them Linux gets the generated bindings, and the old binding and the emulation of what the core profile
   lacks are removed (the translator of the shaders stays: the compositor and the shaders of the 2D
   canvases of the OpenGL path use it). Before removing the old binding, benchmark both on Linux (the
   user wants the performance kept; on macOS the new one is faster). Not started without a Linux to run it on: the
   binding itself doesn't change, what is new is all specific to Linux (the display of ANGLE on EGL or GLX,
   and a drawing buffer Skia can draw, which on macOS is an IOSurface: a dma-buf, or a texture of a context
   that shares with the one of ANGLE), and the old binding is the only WebGL Linux has until that runs.
   ANGLE on the OpenGL of macOS wouldn't tell: another display, another way to share, the driver of Apple.
2. **What the conformance tests still miss** (when something needs it; `tests/webgl/cts.expected` and
   `cts2.expected` have the pages). Pictures: the pixels of a `<video>` as a texture (colors that differ,
   and three pages that wait for one), SVG images (out of scope), pictures with a color profile, 16 bits or
   10 bits per channel, the orientation of EXIF, and an image whose alpha is almost zero (it's decoded
   with its colors multiplied). The DOM: `new ImageData()`, the origin of pictures (doesn't apply),
   `clientHeight` before the first layout, workers and reloads. Shaders: `__` in a name, sources that
   aren't ASCII (2 pages throw in the harness). WebGL 2 only: a 2D canvas higher than 16384 pixels as the
   source of a 3D texture, and a framebuffer whose texture has a base level over its last one, which ANGLE
   finds complete (`immutable-tex-render-feedback`).
3. **Not there at all**: the timer queries (`EXT_disjoint_timer_query`, and `_webgl2`), `OVR_multiview2`
   (ANGLE doesn't have it on Metal), `drawingBufferStorage()`, a JPEG from `toDataURL()`, `toBlob()`, and
   the tests of dEQP (`deqp/`, not run).

The audio and video review ended on 2026-12-10 (see below for what it left).

## Audio and video

State in December 2026: cubeb output (Rust backend on macOS), a clock of what is heard, pictures displayed on
it, exact seeks, 8 and 10 bits pictures drawn from the GPU, HDR (PQ) drawn for a display that isn't. Lip sync was
checked by ear on a film. `notes/av.md` has the details.

### Playing

- **Video over HTTP** (on hold, 2026-12-10). A video is opened by FFmpeg from its path (`Video::open()`), not
  through a `Stream` as the audio sources are (`AVStreamReader`): a `<video>` can't play a URL. The biggest gap
  for an application. Moderate. To do with it: a source that reads a stream and has nothing to give keeps the
  whole graph waiting (`isReady()`), so a stream that stalls stops every other sound; only the sound of a video
  doesn't.
- **Pictures chosen for each refresh of the display** (later). They are displayed by a timer of the loop, in
  milliseconds (`Video::displayFrame()`): the count is right, but 24 pictures per second on a display of 60 or
  120 Hz aren't evenly spaced. The frame loop would ask each video for the picture of the time the frame is
  displayed at (`requestAnimationFrame()` callbacks already get that time). Small to moderate. Only worth it if
  judder is seen.
- **Faster seeks** (later). A seek decodes every picture from the keyframe before (0.6 s for 4K at 60 pictures
  per second with a keyframe every 4 s): the ones nothing refers to could be skipped (`skip_frame`). Small.
- **Times counted from the start of the file** (later). Times are the timestamps of the file: one that starts at
  10 s (`start_time`) has its first picture at 10 s. Small, but every position (seek, clock, `currentTime`,
  duration) has to agree.
- **A sound that starts after the pictures** (later). In such a file the pictures wait for it. Small.

### Tracks

- **Choice of the audio track** (later). The first one is played; a film often has several languages. Needs a
  list of tracks in the API (`audioTracks` on the media elements) and a switch that keeps the position. Small
  to moderate.
- **Subtitles** (to decide: wanted?). Text tracks in the file (SubRip, ASS...) and `<track>` files (WebVTT),
  timed on the clock of the video and drawn over it. The paragraphs of Skia do the text. A feature of its own,
  moderate to large.

### Media elements (`src/Embed/dom/media.js`)

All later, each one small and independent:

- `playbackRate` (setting another speed throws). Needs the sound resampled, or dropped, at other speeds.
- `controls`: an `<audio>` is never displayed, a `<video>` has no bar.
- `<source>` (several files, the first that plays) and `preload` (everything is opened at once).
- `progress` and what tells about the network: with video over HTTP.
- A `<video>` whose file has no video stream fails.

### Pictures and colors

- **HDR on a display that is HDR** (to decide: wanted?). HDR is always converted for a display that isn't,
  because the surfaces of the window have no color space. Doing it means giving them one (and extended range on
  macOS), which touches the whole compositor, not only the video. Large.
- **HLG** (later). Not converted (PQ is, `Graphics::VideoFrameColorFilter()`). Small: another curve in the same
  filter.
- **BT.2020 that isn't HDR** (later). The matrix is applied, the colors aren't converted to BT.709. Small.
- **Metadata per scene** (later). Dolby Vision and HDR10+ say how to map each scene; only the static values of
  HDR10 are used (the base layer of a Dolby Vision file plays). Large for Dolby Vision, moderate for HDR10+.

### Robustness

- **The callback of the device takes a mutex** (later). It signals the queue thread with a mutex and a
  condition (`NIDIUM_PTHREAD_SIGNAL` in `Audio::OutputCallback()`), which a real-time thread shouldn't do. Small.
- **A change of output device** (later). cubeb follows the default device when it changes; never tried
  (headphones plugged in, a display turned off). PortAudio doesn't. To try before anything is written.
- **One gap nobody explained** (later). "Video : the sound of a video with few pictures has no gap" counted one
  underrun in 2 runs of the whole frontend suite on the OpenGL build (`build/gl`), then none in 10 runs with a
  trace. If it comes back: what the queue thread was doing when the callback got nothing.
- **`"reverb"` nodes do nothing** (later). `AudioNodeReverb::process()` is empty: write it or remove the node.

### Build

- **Linux** (with the Linux build, see Platforms). Nothing of this was built there: hardware decoding (VAAPI
  instead of VideoToolbox, with its own textures), and the backend of cubeb that is maintained there, in Rust
  too (cubeb-pulse-rs, see `cmake/Dependencies.cmake`); its C backends (PulseAudio, ALSA) otherwise.
- **The private APIs of CoreAudio** are off in the Rust backend of cubeb (`NO_PRIVATE_APIS_IN_COREAUDIO`): what
  they bring wasn't looked at.
- **Dependencies shared by two checkouts** (idea). The keys of the stamps of `nidium_dependency()` have the
  paths of the sources, so two checkouts can't share a `NIDIUM_DEPS_DIR` (see `notes/build.md`). Keys
  without the path of the checkout would let a git worktree build with the dependencies of the first one;
  changing them builds everything again once.

### API of nidium

- A `Video` made before its canvas is laid out draws with the size of the file (4K: a corner of the picture);
  the `<video>` element sizes its own canvas and isn't concerned.
- The audio node of a video (`video.getAudioNode()`) has no `position`.

## DOM

Goal and scope are in `notes/dom.md`: what React and Vue need, not a browser.

- **One engine for the styles and the display: Stylo, native, without the DOM** (decided by the user, 2026-12-17: one
  implementation, as much native code as possible, and none of it knowing the DOM, so that an application without it
  has all of it). Done: Stylo styles and nidium displays every document, on macOS and Linux (in a virtual machine
  only), and the engines in JS are gone (`cascade.js`, the boxes and texts of `display.js`, `display-native.js`,
  `JSStylo.cpp`; 2026-12-17). What is still JS, in the order it's to go:
  - What `display.js` draws on a canvas given to a node (`setCanvas()`): the bar of a box that scrolls, the layers of
    a background (`paint.js`), images, then the text fields and the controls. Each becomes a part of the display tree:
    an application without the DOM has none of them today.
  - `selectors.js`, which answers `querySelector()` and `matches()` of the DOM: the display nodes answer them through
    Stylo since 2026-12-17 (`node.querySelectorAll()`...), and the DOM is to ask them. For that every element needs
    its native node (today only the ones in the document have one), a fragment and a document that isn't displayed
    too. Measured on 200 elements: `querySelectorAll(".sel")` takes 5.3 us in JS and 0.8 us through Stylo, 95 us and
    0.9 us where there is no JIT; `div:nth-child(2n+1)` 10.8 and 4.0 us, 210 and 4.1 without JIT. `matches()`,
    `closest()` and `querySelector()` take the same either way with the JIT (0.05 us), and eight to fifteen times
    less through Stylo without it.
  - What `paint.js` still reads of computed values (the lists of `background-*`, the gradients, the shadows): a few
    functions that split a value and read an `rgb()`, which go with the canvases of `display.js` when nidium
    paints what they do.
  - The nodes of the DOM themselves (`tree.js`, `style.js`): what is left to JS is most of the time of a document where
    there is no JIT (5,000 elements moved: 66 ms of script a frame, the display tree alone takes 2).
  - Elements that all move at each frame cost more than in Chrome: 1,000 of them 45% of a core at 60 Hz, 34% in
    Chrome (every process counted); 5,000 take 18 ms a frame. Through a display tree alone it's the same (44%), so
    it's the native part, not the DOM. Measured for 5,000 nodes (2026-12-17, a frame of 14.8 ms): Stylo 2.7 ms;
    giving the styles to the nodes 5.4 ms (per node: the values read as text 0.43 us, the `DisplayStyle` made of
    the one before 0.27, the structs compared 0.13, `setStyle()` 0.11, the style of before released 0.09, its
    values copied 0.07); the boxes 1.7 ms; the layout, the composition and the window 2.7 ms; the script 1.7 ms.
    Nothing dominates: what would cut the second one is values that come typed (a struct the host fills, instead
    of text written by Stylo and read back), and a length that goes to the Yoga node of the box without a new
    `DisplayStyle` (what `display.js` did for an element that moved). One element that moves among 1,000 is the
    other way: 8.5% of a core, 22% in Chrome.
  - A node added before others is slow when a rule uses `+`, `~` or `:nth-child()`: every sibling after it is
    styled again with what it has (7 ms for 5,000 rows, 0.2 ms in Chrome). It's what Firefox does too
    (`children_changed()` in the host follows its flags); Chrome only looks at what a rule can be about.
  - A stylesheet that comes, goes or changes walks the document to find what its rules are about (2 to 2.5 ms for
    15,000 elements, as in Chrome): fine for a component that mounts, not for a sheet written at each frame.
- **An application at rest still wakes up** (found 2026-12-17). Nothing is drawn and no JavaScript runs, but the
  loop asks the system for its events: at each refresh of the display on macOS (0.7% of a core of an Apple Silicon
  Mac, where Electron is at 0.0%), every 8 ms on Linux (0.45% of a core in the virtual machine, 126 context
  switches a second; GTK was asked every 4 ms on top of it until 2026-12-18, it's now asked less and less often
  while it has nothing to do). On a board that runs on a battery it's what keeps the processor from sleeping.
  What it takes on Linux: the connection of the display in the loop (the file descriptor of X11 or Wayland, which
  SDL has), so that it only wakes for an event, the timer staying as a slow fallback (Xlib reads events ahead
  while it waits for an answer: the descriptor alone doesn't tell them all). On macOS the events come from the
  run loop of the main thread, which the loop of nidium isn't: the display link could stop when nothing was
  drawn for a while, but something still has to tell that an event waits.
- **What Stylo doesn't do that the engine in JS did**: `revert-layer` that comes out of a `var()` (a TODO in Stylo), the
  styles of `::grammar-error` and `::spelling-error`. Behind preferences of Stylo that are off: `@container`, `@scope`.
- **Geometry and observers** (on hold: not to be started without asking). `getBoundingClientRect()`,
  `ResizeObserver`, `IntersectionObserver`... What an application does without: `offsetX`/`offsetY` of the event on
  a sheet laid over what is pressed, and `clientWidth`/`clientHeight`.
- **What a frame costs when little changes** (found, not looked into). Measured on a quad core Cortex-A72 at 60 Hz,
  in the page of a list of an application, a frame being 8 ms when nothing changes: `scrollTop` set from a script
  40 ms (a finger that scrolls the same box: 60 frames a second), `top` of one row 16 ms, the text of one row 8 ms,
  one empty `div` added 13 ms, one of ten `span` 15 ms, a row of the list cloned and added 28 ms. The script is
  under 2 ms of each. A list that
  creates its rows while it scrolls can't keep up there; one that moves the same rows and changes their text can.
- **A box scrolls further under a finger or a wheel than from a script** (found, read in the code, not reproduced
  alone). The canvas of a box that scrolls stops a wheel or a finger at its content height, which counts what
  overflows a child (`CanvasHandler::layerize()`: a descendant positioned under the end of its parent, an empty one
  included); `display.js` works out `scrollHeight`, the limits of `scrollTop` and what it brings back after a layout
  from `contentOf()`, which counts the boxes of the children only. Where the two differ, a finger goes past what
  `scrollHeight` says and the next layout brings it back. Seen in a list of an application that left empty rows
  under its last one: `scrollTop` at 694 where 42 was the most, back to 42, and again. To decide: which of the two
  is right (a browser counts what overflows, but not an empty box), then one of them asks the other.
- **The other form controls** (on hold: not to be started without asking). `<select>` (it only shows its value),
  validation, submission.
- **Text that overflows its line box is cut** (later). A line height smaller than the glyphs (the `h1` of the
  template of `create-vite`: 36px of text in a line of 26px inherited from `:root`) shows the glyphs in a browser,
  where they overflow the box; nidium draws the text in the canvas of its box, which clips them. The canvas of
  a run of text would need a `coating` as tall as its glyphs (`Display.around()` does it for outlines).
- **The pictures of a document are never forgotten** (later). `dom/images.js` keeps every picture it loaded
  (decoded) for as long as the application runs: one that shows hundreds of covers, one after the other,
  only grows (Onde, a music player: 600 MB after its whole library went by). The ones that nothing shows
  anymore could go, the ones used the longest ago first, under a number of pixels.
- **A line of a flex container whose items freeze one another** (later). Yoga finds the items their minimum
  or maximum stops in one pass, then shares what is left in another: CSS does it in a loop, until no item is
  left to freeze. `patch/yoga_flex_freeze.patch` fixed the case where nothing shrank at all; an item that
  is frozen and pushes another one past its limit, which should give what it can't take to a third, still
  comes out differently from a browser. Not checked: whether a later Yoga has it.
- **SVG** (to decide: out of scope until an application needs it). Neither `<svg>` nor SVG images (`<img src="x.svg">`,
  `url(x.svg)`): the icons of most templates and component libraries are SVG.
- **The demos of the framework of 2016** (to decide: port or drop). `~/dev/nidium-demo/kitchen`, `hud`,
  `showcase`, `kitchen-loop` and the `index.nml` at its root used the elements, NSS and `require()` removed on
  2026-12-11: they don't run anymore. Not in a repository.
- What each part doesn't do yet is listed with it in `notes/dom.md` and `notes/dom-display.md` ("Not done": layout, scrolling, text, paint,
  `<canvas>`, text fields).

## Input

- **The bounce at the ends of what scrolls** (next: the user asked for it after the rest, 2026-12-11). Scrolling
  is the one of the system but for the rubber band: at an end a canvas stops dead (`CanvasHandler::scroll()`
  clamps). AppKit doesn't send it, `NSScrollView` does it: past the end the distance is resisted while the
  fingers are down, the momentum is absorbed, and a spring brings the content back when the gesture ends.
  The phases it needs are there (`InputEvent::ScrollFlags`, the state of the event). Moderate: the
  position past the end has to be allowed and drawn (`m_AllowNegativeScroll` exists), and animated by frames.
- **Cancelling `wheel` doesn't stop the scroll** (later). The two are separate events, and a gesture that goes
  on is scrolled before its `wheel` event is fired. A page that scrolls with a zoom or a list of its own under
  the mouse does both.
- **Scrolling on Linux** (later). SDL gives notches, 64 points each, without gestures nor momentum: Wayland
  has pixel distances and a stop event, libinput the fingers. Nothing was tried on a real display.
- **Touch screens** (2026-12-14: a finger scrolls, with momentum, `Interface/TouchScroll`; tried with fingers made by
  uinput on a Raspberry Pi, X11 and Wayland, not with a hand). Left: something that is dragged in what scrolls the same way is scrolled instead (what
  `touch-action` is for on the web); the touch events of the DOM and of the canvases (`touchstart`..., the code of
  2017 is still there, unused), several fingers (a pinch); the keyboard of the screen, which comes when nidium
  starts on Wayland instead of when a field has the focus (`SDL_StartTextInput()` in `createWindow()`); the bounce
  at the ends.

## Graphics

- **What a frame of three.js on WebGPU costs** (measured 2026-12-13, nothing decided). The turntable of Onde
  (`~/dev/nidium-demo/onde-vue`, 35 objects, two passes) at the 120 frames of the display, with
  `NIDIUM_NATIVE_PROFILE`: 3.8 ms of the main thread a frame for the whole page, of which 1.9 ms of JS in the
  frame callbacks (three.js is about 1 ms of it: the same JS takes 0.1 ms when frames follow each other
  without a pause, in SpiderMonkey as in V8 and JavaScriptCore, `onde-vue/bench`), 0.6 ms in the natives of
  WebGPU, 0.24 ms in the ones of the 2D canvases, and 1 ms in the frame itself. In the natives of WebGPU:
  `queue.submit()` is half (150 us each, two a frame: Dawn encodes for Metal there), then `writeBuffer()`
  (8 us), `beginRenderPass()` (25 us), `getCurrentTexture()` and `createView()` (13 and 9 us, a JS object
  each); what is called for each object costs less than a microsecond (`setBindGroup()`, `draw()`...), and
  the validation of Dawn 4 % of it all. In the frame itself: Skia that flushes (0.3 ms), and the WebGL canvas
  of the page that waits until its commands are scheduled (`ANGLEContext::present()`, 0.26 ms, each frame it
  drew). Nothing stands out to fix in the binding; what could be looked at is that wait, and why a frame
  that comes every 8 ms costs ten times what it does in a loop.

- **Metal, not tested** (later): a window resized or moved to another display by the user (only resized by the
  application), HDR and wide color displays (the IOSurfaces have no color space, as the OpenGL framebuffer), a
  Mac with two GPUs.
- **Linux keeps a path** (decided). Metal is a choice made at build time: the OpenGL path (Skia on OpenGL, WebGL
  on the OpenGL of the system) must keep building and working. A Vulkan one could replace it there, and Graphite
  could then replace Ganesh.
- **Vulkan on Linux** (2026-12-14, `NIDIUM_VULKAN`, off by default). 2D, the DOM and the window work (X11, Wayland),
  and WebGL 1 and 2 with ANGLE on the OpenGL ES of the system (`NIDIUM_WEBGL_ANGLE`, what was drawn is shared as a
  dma-buf). Left: the shaders of a 2D canvas (a `ShaderLayer` for it: the surface of the canvas would have to be a
  shared image), the conformance tests of WebGL (`tests/webgl`, not run there), ANGLE with the OpenGL build
  (sharing with an OpenGL context instead of Vulkan), fences for a driver without implicit synchronization, drawing
  straight in the images of the swapchain when the whole window changes (the copy then costs more than the
  drawing), and being the default.
- **WebGPU on Linux** (later). Dawn is built with its Metal backend only, and `NIDIUM_WEBGPU` is refused out of
  macOS. Dawn has a Vulkan backend; what a canvas draws would be given to Skia as a dma-buf or a Vulkan image
  instead of an IOSurface. To do with the Linux build.
- **Skia on Dawn** (later, an idea). Graphite, the new backend of Skia, draws with Dawn: 2D, WebGL (ANGLE has no
  Dawn backend, so through textures shared as now) and WebGPU would then be one device and one queue, with
  nothing to synchronize. Ganesh has no Dawn backend. A big change: Graphite replaces Ganesh everywhere.
- **WebGPU, not done** (later):
  - External textures (`importExternalTexture()`, a video as a texture without a copy: Dawn has them, the
    binding throws). A `<video>` is a source of `copyExternalImageToTexture()`, which copies.
  - A canvas with a `webgpu` context as the source of `copyExternalImageToTexture()` (throws), of
    `drawImage()` or of `texImage2D()`: its texture belongs to its device.
  - `copyExternalImageToTexture()` reads the pixels of its source with the CPU, then Dawn copies them: an
    image or a canvas could be given as a texture (the IOSurface of a WebGL canvas, the texture of Skia with
    Metal). Fine for textures loaded once; a canvas copied at each frame pays for it.
  - Color: the `colorSpace` and the `toneMapping` of a canvas are only kept (`display-p3`, `extended`), and
    `copyExternalImageToTexture()` ignores its `colorSpace`. The window has no color space either (see
    "Metal, not tested").
  - The memory of buffers and textures isn't told to the collector: one that is dropped without
    `destroy()` lives until the next collection, which nidium starts every 3 s when JS ran. Enough so far.
  - A device lost by the system (the GPU is removed, the driver fails): `device.lost` is told, but nothing
    was tried, and the canvases of such a device show their last image.
  - The compatibility mode (`featureLevel: "compatibility"`, which Metal doesn't need), `compilationHints`,
    workers (the API is only in the main context).
- **Partial redraw with OpenGL** (later). The window is always drawn entirely: `EGL_EXT_buffer_age` would tell
  what the back buffer has, on Linux.

## Platforms

- **A window without title bar is macOS only** (later). `<titlebar>hidden</titlebar>` and `<windowbuttons>`
  are ignored on Linux, where the window keeps the title bar of the system: the regions an application
  drags its window from are there (`canvas.windowDrag`, the hit test of SDL), what is missing is a window
  without decorations and buttons of its own to draw. On macOS, not tried by a script: the place of the
  buttons after a resize or the full screen, and the two presses that zoom (they are AppKit's).

- **Linux** (in progress, 2026-12-11). Both products build and run on Ubuntu 26.04 arm64 (an OrbStack
  machine, see `notes/platforms.md`): the 197 server tests pass, and 394 of the 404 frontend ones (2026-12-17) under
  Xvfb with the OpenGL of Mesa (llvmpipe). Left:
  - The frontend failures but the two known ones: `WebGL points & lines` (an INVALID_VALUE of the core
    profile), `WebGL contexts` (an edge of a resized canvas), `WebGL names of the shader variables` (a
    uniform not found), and four tests of the composition (`Canvas composition`, `Frames are drawn when
    what is displayed changes`, `Window drawn again where it changed`, the two `Canvas without surface`
    ones): the bottom of the window is magenta instead of white, and every frame is drawn when nothing
    changed. These come from the three WebGL ones, which leave their canvas in the window when they fail:
    without the tests of WebGL and of the shaders they pass (2026-12-14).
  - `tests/dom/run.sh display`: 191 of 196 (2026-12-17). The fonts differ (Menlo, the height of a line), a hover
    event and a pixel of a bitmap to look at. The other suites of `tests/dom` pass as on macOS, but three-scene (no
    WebGPU there).
  - Not tried: a real desktop (only Xvfb, and Wayland in a headless weston: a window manager, a GPU
    driver, an input method), the sound (cubeb with PulseAudio or ALSA), video decoding by the hardware
    (VAAPI is disabled), a notification that a desktop shows (libnotify is loaded and called, without a
    daemon to answer). GIF images aren't decoded (Skia's decoder is wuffs, not built; CoreGraphics does
    it on macOS).
  - Found by the review of 2026-12-11 and not fixed (the ones that stopped it from being used were: every
    exit crashed, `window.quit()` did nothing, Wayland and a missing display crashed at startup, the
    colors broke with a decimal comma, the keys, `NIDIUM_EMBED`):
    - HiDPI: the pixel ratio is 1 and the window has no `SDL_WINDOW_HIGH_PIXEL_DENSITY`
      (`SDL_GetWindowPixelDensity()` would tell; a Wayland compositor that scales enlarges the window).
    - Wayland is only used when there's no X server: make it the default once it ran on a real desktop
      (title bar: SDL needs libdecor for GNOME).
    - The console window (`UIX11Console`): once shown then hidden, the logs don't go back to stdout
      (`hide()` keeps `m_IsOpen`), `clear()` is empty, and the handler of `delete-event` returns nothing
      where GTK reads a boolean.
    - An emoji that the font of the text has (😀 in DejaVu Sans) is drawn with it, in black and white,
      instead of with the color font.
    - `alert()` and the file dialog block the loop (`gtk_dialog_run`): an NML that fails to load waits
      for a click, also under a test harness. The file dialog ignores its flags.
    - Not implemented: `openURLInBrowser()`, the tray and the menu of the system, the color of the
      title bar, files dropped on the window, an icon for the window, a `.desktop` file and a MIME type
      for `.nml`.
    - Ctrl+R always reloads the application, which never gets the key (all platforms).
    - No pacing by the display: an 8 ms timer and the vsync of the swap. A second timer runs GTK every
      4 ms (250 wake-ups a second when idle).
    - The text of a 2D canvas is fully hinted and the one of the DOM slightly.
    - What SDL can do depends on the headers installed when it's built (Wayland, KMS, fcitx...): give
      it a fixed configuration.
    - Dead code: `src/Frontend/app/linux/CrashReporter.c` and the breakpad blocks of `main.cpp` (built
      by nothing), `UIX11Interface::m_Mainjs`, a `m_Console` that shadows the one of `UIInterface`.
    - `System::execute()` leaks its result.
- **Keys** (later, all platforms). `keydown` only knows the key without its modifiers: `event.key` is
  "/" for "?" (the character comes with `keypress`), and the punctuation of a layout that isn't the
  American one has no `keyCode` (0) nor `code`. SDL gives the scancode too (`event->key.scancode`), which
  is what `code` should be made from.
- **iOS** (later; nothing written but `NIDIUM_NO_JIT`). The engine can't compile to machine code there. The first
  thing to know is whether it's fast enough for the applications without its compilers.
- **Android** (on hold). Its sources were removed, and SpiderMonkey 153 has to be ported to it first.
- **Intel macs** (later). Not tested since the port.
- **Packages and releases** (next: the secrets, then a first tag). The builds, the tests, the packages and
  the distributions ran on GitHub (2026-12-18: 31 minutes for Linux and 48 for macOS without a cache, 6
  for Linux with one). Never run at all: a signature with a Developer ID, a notarization
  (`tools/package.py --sign --notarize`: only the hardened runtime and the entitlements were tried, with
  ad hoc signatures), and the job that drafts a release: the five `MACOS_*` secrets aren't set. Not
  looked at: the `.dmg` a runner makes (the Finder step of `create-dmg`, the layout of its window). The
  CI doesn't run the suites that need the tests server. Only the frontend is built and released: nidium-server isn't.
- **The Linux of a release** (to decide: how old). It's built on Ubuntu 22.04 (`tools/ci/linux-env.sh`), so
  it needs glibc 2.35: Ubuntu 22.04, Debian 12, Fedora 36, RHEL 10 and what came after them. RHEL 9 and
  its clones (glibc 2.34: three symbols short, `hypot()`, `hypotf()` and the `_dl_find_object()` of the
  unwinder), Debian 11 and Ubuntu 20.04 don't run it. Reaching them means building on one of them (the
  images of manylinux 2.28 are AlmaLinux 8), with compilers to find there: not tried. Left besides: arm64
  isn't built by the CI (GitHub has runners for it), the package is an installer that asks questions
  (`.run`, which needs xdg-utils) and not an archive, and what was packaged only ran in containers.
  The line breaks of the text are still the ICU of the system, loaded (any version): a system without
  it gets a message and no window. The engine has ICU4X for its own segmenter, and Skia a `SkUnicode`
  made of it: that would be the last library a desktop may not have.
- **The identifier of the bundle** (to decide, before the first signed release: it can't change after).
  `resources/osx/Info.plist` says `com.nidium.www`, a domain that isn't the project's anymore.
- **nidium on npm** (to decide: the names, and when). What it takes: a package per platform with the
  executable (`@nidium/darwin-arm64`, `@nidium/linux-x64`, each with its `os` and `cpu`), optional
  dependencies of a `nidium` package whose `bin` starts the one that was installed, published by the
  release job (npm takes the identity of the workflow: no token to keep). The releases only have
  installers (`.dmg`, `.run`): a plain archive of `nidium.app` and of the executable of Linux is needed
  first, and the `.dmg` in an archive loses nothing (the application inside is signed, macOS asks Apple
  for its ticket).
- **The size of the executables** (later; 57 MB for the frontend of macOS, 27 MB for the server, stripped).
  What is left is engines: SpiderMonkey 17 MB (3.6 of them its ICU data), FFmpeg 8 MB (the decoders of
  the files of the web: a build that plays less would list less), Stylo 6 MB, the Rust of SpiderMonkey
  4.4 MB (it has the segmentation data of ICU4X, the dictionaries and the models of Thai, Chinese,
  Japanese..., not measured apart), Skia 4.4 MB, Dawn 4.2 MB, OpenSSL 3 MB. Link time optimization of
  nidium's own code alone (ThinLTO) makes it 0.45 MB bigger: what would count is the whole program, so
  SpiderMonkey, Skia and Dawn built for it too (not tried, and the links would take minutes). Not tried
  either: `-Os` for what isn't hot, and on Linux the dependencies built with a section per function
  (nidium's code is: the linker only drops whole files of the others). The debug symbols of a release aren't kept
  anywhere (a `.dSYM` and its Linux counterpart, as artifacts of the tag).

## Building applications (Vite)

`tools/vite-plugin-nidium` builds a Vite application (TypeScript, Vue, React) into an NML file (`notes/applications.md`).

- **The dev server of Vite, with hot module replacement** (later; the user asked for the build first,
  2026-12-11). Nidium would load the modules from the server over HTTP (`index.html` read as NML from there, or
  an NML file that points to it), and run the client of Vite: a `WebSocket` to the server, `import()` of the
  modules that changed with a query (`?t=...`), and the `<style>` elements it replaces. The loader keeps a
  module once per location: a new URL is a new module, which is what HMR needs. Until then `vite build --watch`
  with `run: true` starts nidium again after each build.
- **Types of the API of nidium for TypeScript** (later). The DOM has the types of `lib.dom.d.ts`, but what
  nidium adds (`Canvas`, `File`, `Thread`, `OS`, `document.loadFont()`, `setShader()`, `__nidium__.gpu`...) has
  none: the signatures of `docs/api` describe it in TypeScript, a `.d.ts` could be made of them, given by the plugin
  (`vite-plugin-nidium/client`).
- **The plugin on npm** (to decide: published, and under which name). It is installed from the checkout of
  nidium (`npm install --save-dev /path/to/tools/vite-plugin-nidium`).

## Runtime and network

- **IPv6** (later). The DNS resolution only asks for IPv4 addresses.
- **Native modules** (later). `module_kreator.py` (NidiumTools) still generates gyp/konstructor files: there is
  no CMake way to build a module.
- **An application served over HTTP** (later): not tried since the framework of 2016, which failed to
  `require()` its libraries there, was removed. Its scripts and module scripts did run.
- **Compressed HTTP bodies** (later). The client sends no `Accept-Encoding` and decodes nothing: a server that
  compresses anyway gives bytes. zlib is a dependency already (gzip, deflate); brotli and zstd aren't.
- **An HTTPS server** (later). `HTTPServer` and `WebSocketServer` have no TLS (a `wss://` URL given to
  `WebSocketServer` listens in clear): libapenetwork has most of the server side (`ape_ssl_init_ctx()` with a
  certificate and a key, connections accepted with the context of their server), nothing makes that context
  nor gives it to a server, and it was never run. Until then a reverse proxy.
- **`Set-Cookie` of a response, for the HTTP client** (later). The headers JS gets are one string per name, the
  values of a header sent several times joined with `", "`, which can't be split again for cookies (their dates
  have commas). An array for this one, as `getSetCookie()` of fetch, and maybe a cookie jar.
- **Bodies as they come** (later). `HTTPServer` gives a request to `onrequest` once it's whole, in memory
  (`maxBodySize`, 64 MB by default), and the client takes the body of a request as one value: no upload of a
  file by parts, no progress of what is sent.
- **A failed `listen()` closes its socket twice** (later; found by the review of 2026-12-15). `APE_socket_listen()`
  closes the descriptor when `bind()` or `listen()` fails and leaves the socket as it was: `HTTPServer::stop()`
  (a port that is taken, `new HTTPServer()` throws) then destroys it, which closes the same number again,
  another thread's file if one was opened meanwhile. `Socket.listen()` leaks the socket instead. To fix in
  libapenetwork (the socket marked closed, or left to its owner), with its two callers.
- **A timeout that counts what is sent** (later). The timeout of the HTTP client is the time without anything
  received: a request whose body takes longer to send than that fails while it's still going out (15 seconds
  by default; `timeout: 0` for such an upload). libapenetwork doesn't tell when a write went out (`on_drain`
  is never called), which is also why `HTTPServer` polls a client that doesn't read.
- **Clients that are slow on purpose** (later). The timeout of `HTTPServer` is about silence: a client that
  sends a byte every few seconds keeps its connection as long as it wants, and nothing limits how many
  connections a server has. A deadline for the headers of a request, and a number of connections.
- **`onrequest` that is asynchronous** (to decide). An `async` handler that throws after its first `await`
  rejects a promise nobody looks at: the response stays open until the client leaves. The promise it returns
  could be followed, and answered 500 when it's rejected and nothing was sent.
- **`fetch()`** (later; `docs/guide/getting-started/from-the-browser.md` says there is none). The client has what it needs now
  (methods, redirections, bodies of any type, a callback that gets the errors): a `fetch()` in JS over `HTTP`,
  with `Response`, `Headers` and `AbortSignal`, without streams.
- **The gtest files that aren't built** (later): `tests/gunittest/httpserver.cpp`, `jshttp.cpp`, `filestream.cpp`,
  `jsprocess.cpp`, `jswebsocket.cpp`, `jswebsocketclient.cpp` are from 2016 and not in its `CMakeLists.txt`. To
  port or to remove.
- **The body of an HTTP error is delivered as content** (later). `HTTPStream` gives the body of a 404 like any
  other (`getStatusCode()` tells): a missing `<script src>` of an application served over HTTP is executed as a
  script.
- **REPL** (later). It uses `sem_init()`, not implemented by macOS: the prompt can be printed before the result.
- **`FinalizationRegistry`** (later). Its callbacks don't run, the hook isn't implemented.
- **ES modules in threads** (later). Only the main context has a loader: `import()` is rejected in a `Thread`.
- **jsoncpp** (later). `Json::Reader` is deprecated upstream, `Json::CharReaderBuilder` replaces it.
- **Continuous integration** (on hold: none for now).
