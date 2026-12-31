# Tests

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

Expected on macOS (2026-12-20): the 229 server tests pass, and 505 of the 507 frontend ones, with Metal as with OpenGL (see `NIDIUM_METAL` in [skia.md](skia.md)). Known frontend failures:

- `Canvas.fillRect` and `Canvas.left` are the only two visual tests (`Tests.registerVisual()`), and they were read
  as needing `skdiff` for years. They don't: `_reportTest(true)` passes a visual test as soon as its screenshot is
  taken, and `_runSkDiff()` only builds a report afterwards, when every test is done -- it never decides anything.
  What failed was `clear()`, which the runner calls before each visual test: `document.canvas.ctx` is null until
  somebody asks the root canvas for a context, and `clear()` read `.ctx` directly, so both died in PREPARING on
  every platform. `clear()` asks with `getContext("2d")` since `5d5939eb` (2026-12-29), and both
  pass: the report of `skdiff` -- which is built, and was all along -- then says both screenshots are the bits
  of the references (`gr/base/linux/`, 1x screenshots; `gr/base/darwin/` for macOS). What was wrong was only
  ever the reason written here and in `CLAUDE.md`, found on 2026-12-31 while reading why they failed. Add new graphical tests to `CanvasPixels.js`,
  which checks the color of some pixels, and layout tests to `Layout.js`, which checks the geometry computed by Yoga.
  The fix is of the runner and not of a platform, so the count of every platform below goes up by these two; only
  Linux was re-measured (651 of 653 there, the two left being the 4 samples and, new on that machine, an emoji
  font that isn't installed).

A test says what the engine does, not what the machine it runs on has. Two of them asked for the machine until
2026-12-31, and both were read as "expected failures" of a platform for years:

- "Paragraph characters" wanted a caret of exactly 30 in a paragraph whose `lineHeight` is 30. A line is as high
  as its highest text ([skia.md](skia.md)), so a machine with no emoji font at all gives a taller line for a
  family of three and a caret to match. It takes the height from `lines()` now, which is what its message says
  ("A caret is as high as its line") and holds wherever the fonts come from.
- "The edges of a path are smoothed" wanted 9 levels of alpha, which is 8 samples per pixel. Skia asks for
  `NIDIUM_SKIA_MSAA_SAMPLES` and takes what the driver allows, and 4 is all that Windows and an OpenGL with no
  GPU under it give, for 5 levels. It asks for more than the two levels of an edge that isn't smoothed now; the
  samples per pixel are of the backend and belong in a test of the backend.

`tests/yoga/compare.py` compares the Yoga of `build/deps` with Chrome on random trees (macOS, with Chrome installed; nidium isn't needed).

The tests of `JS/JS_modules.js` need the `/http/module-*.js` routes of the tests server, and the PUT and DELETE ones of
`HTTP/HTTPClient.js` its `/http/method` route: restart (or rebuild the Docker
image of) one started before they were added.

`NIDIUM_MUTE=1` makes the audio output silent (the graph runs as usual, the samples that go out are zeros): what runs
tests or applications nobody listens to sets it, as `tests/dom/run.sh` does.
`NIDIUM_HIDDEN_WINDOW=1` never shows the window (nor, on macOS, a dialog: what `System::alert()` says goes to stderr), and on macOS the application has no icon and doesn't come to the
front (`UIInterface::createWindow()`): everything else runs as usual, frames are drawn at each refresh and the
window can be read back (`getScreenData()`), so the tests that read pixels pass with it. For test runs on a
desktop somebody uses: `tests/webgl/run.sh` starts hundreds of them.

`tests/webgl` runs the WebGL conformance tests of Khronos against the WebGL of nidium (see its README):
`setup.sh` fetches them, `run.sh` runs the 940 pages of WebGL 1, each in its own hidden nidium, and compares
with `cts.expected` as `tests/dom/run.sh wpt` does with `wpt.expected`; `run.sh --version 2` runs the 2072
pages of WebGL 2 on a WebGL 2 context and compares with `cts2.expected`.

`Modules/Modules_libHello.js` (not in the list of suites) loads a native module, `tests/jsunittest/Modules/hello.cpp`,
built by `cmake --build --preset release --target hello-module`: it only loads if the executable exports what
a module uses (see the size of the executables, in [release.md](release.md)). `Modules/Modules_linked.js` imports the
same module linked into the frontend instead (`cmake --preset release -DNIDIUM_MODULES=$PWD/tests/jsunittest/Modules`,
then `-DNIDIUM_MODULES=` to go back): by its name, and with `nativeModule()`.

C++ tests (gtest, `tests/gunittest` and `src/libapenetwork/tests`) are built by `-DNIDIUM_UNIT_TESTS=ON`:
`libnidiumcore-unittests` (149 tests, 150 on Windows) and `network-unittests` (100 tests; 99 on Linux and 91 on Windows, which lack what some need) in the directory of the executables, all pass on macOS, Linux and Windows.
Two runs of the suites at once (server and frontend) listen on the same ports: tests of sockets and servers then fail.

## On Windows (2026-12-25)

The frontend needs the session of somebody who is logged in, even with a hidden window (`notes/skia.md`): over ssh, a scheduled task
with `-LogonType Interactive` runs it. 640 of 643. Failing: the two of `skdiff`, and one for the 4 samples
per pixel ("The edges of a path are smoothed"). DOM: styles 71112 and interact 118, all pass; react-todo and vue-sfc
8 of 8; display 692 of 696 (2026-12-26): the size of the fonts, and a ratio of 1. The network tests need `--tests-server <address of the machine that has it>`.

## On iOS

The frontend's suites run in the simulator, reading the checkout (`xcrun simctl launch --console
<device> org.nidium.app $PWD/tests/jsunittest/unittests.nml --frontend [--file=AV/Video.js]`, with
`SIMCTL_CHILD_NIDIUM_MUTE=1`). On 2026-12-18 on macmax (no tests server): 366 of 430. Failing: the network
(HTTP, sockets, WebSocket, `Image.src`: the tests server), what iOS doesn't have (`process.setOwner`, ctypes), the
two of `skdiff`, and to look at: the WebGL and WebGPU ones (a WebGL canvas reads black, no vendor name: maybe the
simulator's Metal), `Canvas without surface`, `setSurfaceSize`, `Paragraph lines`, `Window.safeAreaInsets`. The
audio and video suites pass (VideoToolbox doesn't start in the simulator: FFmpeg decodes in software). A test that
reads pixels takes `window.devicePixelRatio` (3 on an iPhone), not a guess between 1 and 2.

On the iPhone 18 Pro Max (2026-12-19; the suites copied in the container of the application, `Documents/tests`,
launched by `devicectl` with `tests/jsunittest/unittests.nml --frontend --file=AV/...`): every suite of `AV/` passes
but the test of ctypes. VideoToolbox decodes H.264 and HEVC (10 bits and HDR included); VP9 has no decoder there
and FFmpeg decodes it. The test of a seek where the file has no sound timed out once, at the first launch.
The microphone's suite only opens the devices of the tests (`test:tone`...): the real one was tried by hand.

The whole frontend's suite on the phone (2026-12-19): 421 of 430 at first, with the tests server on macmax
(`tests/tests-server` in a venv, `--port 18888 --ssl-port 18443`: minipouce uses 8443 there; the phone reaches it
on the local network, which the application has to declare, `NSLocalNetworkUsageDescription`; the Studio is only
reached over Tailscale). What failed was mostly the tests: a window of 440 points (canvases placed up to 620), a
ratio of 3 (`isPointInPath()` in pixels of the display, a part of a WebGL buffer of 4 pixels), a safe area that
isn't 0 on a phone, a baseline compared exactly with a `Float32Array`; and Dawn's vendor (`notes/webgpu.md`).
Then 427 of 430: ctypes, and the two of `skdiff`. On V8 (2026-12-19), where iOS has no `ctypes` (its tests
aren't registered there, `JS_ctypes.js` checks it's absent only on iOS): 433 tests, every one that doesn't use the
network passes but the two of `skdiff`; the 39 of the network failed at first (the Local Network permission of
the application was off), then 431 of 433: the two of `skdiff`. A test that is late and ends after the next one began stops the runner ("Tests are
overlapping"): a network test without its server did that.

## Sanitizers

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

## Writing tests for the runner

- The runner takes an exception that gets to the first frame of the stack for a failure, whether that
  frame catches it or not (`onExceptionUnwind` in `tests/testrunner.js`): in an async test, after an `await`,
  a `try`/`catch` goes in a function of its own.
- An asynchronous test that cleans up after a failed assertion must not call `next()` before it throws
  again: the runner then prints the test as a success and only logs the exception. Three tests of
  `CanvasPixels.js` did (`done(true)` there removes what is displayed and leaves the result to the
  exception), which hid two bugs of the OpenGL builds (the sampler and the `gl_FragCoord` of a canvas drawn with
  `preComposeOn()`, see OpenGL in [skia.md](skia.md)).

## A GPU that is lost (Windows)

`NIDIUM_LOSE_GPU=2500 bin\nidium.exe tests/lost-gpu/index.nml` (in the session of somebody logged in) ends with 0 when everything is drawn
again: boxes, text, a picture, a backdrop, 2D canvases, WebGL, WebGPU. `rest.nml` is an application at rest, that only the loss wakes. On
the other platforms nothing is lost, and it fails.

## A display with another scale (Windows)

`NIDIUM_CHANGE_SCALE=2000:1.25 bin\nidium.exe tests/display-scale/index.nml` (in the session of somebody logged in): as if the window went to a
display with that scale. Reads the pixels before and after; passes with 1.25, 1.5, 1.75 and 2. Fails elsewhere, where the scale doesn't change.

`nidium tests/title-bar/index.nml` (macOS and Windows): a window without title bar, its size, the room its buttons leave and their colors;
with `NIDIUM_CHANGE_SCALE=10:1.5` too on Windows. Ends with 0 when all is as expected.
