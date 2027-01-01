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

- `Canvas.fillRect` and `Canvas.left` compare screenshots with `skdiff`, which isn't built (the references are also 1x
  screenshots). Add new graphical tests to `CanvasPixels.js`, which checks the color of some pixels, and layout tests to
  `Layout.js`, which checks the geometry computed by Yoga.

`tests/yoga/compare.py` compares the Yoga of `build/deps` with Chrome on random trees (macOS, with Chrome installed; nidium isn't needed).

The tests of `JS/JS_modules.js` need the `/http/module-*.js` routes of the tests server, and the PUT and DELETE ones of
`HTTP/HTTPClient.js` its `/http/method` route: restart (or rebuild the Docker
image of) one started before they were added.

`NIDIUM_MUTE=1` makes the audio output silent (the graph runs as usual, the samples that go out are zeros): what runs
tests or applications nobody listens to sets it, as `tests/dom/run.sh` does.
`NIDIUM_HIDDEN_WINDOW=1` never shows the window (nor a dialog, on the three platforms since 2026-12-30: what
`System::alert()` says goes to stderr, which it now does whether or not a dialog follows), and on macOS the application has no icon and doesn't come to the
front (`UIInterface::createWindow()`): everything else runs as usual, frames are drawn at each refresh and the
window can be read back (`getScreenData()`), so the tests that read pixels pass with it. For test runs on a
desktop somebody uses: `tests/webgl/run.sh` starts hundreds of them. `tests/dom/run.sh` sets it itself, and for the
DOM it isn't a convenience but what makes the suites repeatable (see its README): the mouse of whoever is at the
desk lands on the window otherwise, and the suites drive a mouse of their own. `NIDIUM_HIDDEN_WINDOW=0` to watch
them anyway.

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

## What has to be installed

None of this is in the repository, and a suite that needs it fails without saying so (done on Debian 13,
2026-12-29):

- **The tests server**, for the network suites of `jsunittest` and nothing else. Its README has both ways; without
  Docker:

  ```sh
  cd tests/tests-server
  python3 -m venv .venv && .venv/bin/pip install -r requirements.txt   # autobahn, pyOpenSSL, service-identity, Twisted
  .venv/bin/python server.py --ssl                                     # 8888, and 8443 with the certificate beside it
  ```

  `.venv` is ignored by git. The 39 tests of HTTP, the sockets and `Image.src` fail without it.

- **`tests/dom/setup.sh`**, once, for `run.sh wpt`, `targets` and `dev`. It does two unrelated things: a sparse
  `git clone` of web-platform-tests at a pinned commit into `tests/dom/wpt/` (218 MB, a minute or two; without it
  every file of `wpt` reports `Failed to open`), then `npm ci` in `tests/dom/apps/` for React, Vue, three.js and
  the Vite toolchain. All four targets need that second half, not only the two a `vite.config.ts` has built for
  them: `vue-todo` imports `vue` and `three-scene` imports `three/webgpu` from `node_modules`, so they fail to load
  without it.

  The script is `set -e` and the `npm ci` is its last line, so where git is there but npm isn't (a `node` on its own
  isn't enough, `npx` comes with npm) run everything but that line and `wpt` runs; `targets` and `dev` can't.

  Debian 13 puts npm in neither `nodejs` nor `node`: either the `npm` package (9.2.0, which `node_modules` and
  `npx --no-install` are all that is asked of) or `node-corepack`, whose `corepack enable npm --install-directory
  <somewhere on PATH>` writes an `npm` and an `npx` that fetch one. Corepack takes the newest npm, which asks for
  node 22 and says so on every call against the 20 of the distribution; `npm ci` and `npx --no-install` do their
  work through the warning (2026-12-29).

- Where glvnd has **more than one EGL**, the frontend needs `__EGL_VENDOR_LIBRARY_FILENAMES` pointed at one of them
  for anything that draws with WebGL to pass (Linux in [platforms.md](platforms.md) says which and why).
  `tests/dom/run.sh` doesn't set it, and without it the suites that read the window back say nothing about EGL:
  every pixel comes out white, so `display` gave 26 of its checks as failures with colors like `255,255,255,
  expected 30,60,200`, and `interact` the same, which reads exactly like a regression in what paints. With it,
  `display` is 815 of 815 on this machine and `interact` passes. Export it before `run.sh`, as for the other
  suites. White is also what two frames of a comparison come back as: `will-change` asks whether a texture and
  a straight draw give the same pixels, and blank frames answer yes, so a run without the variable can make
  that part look right while nothing is drawn at all (2026-12-31).

- The 26 of `display` that failed until 2026-12-31 were the environment, not the engine: 24 compared the pixels
  of a texture with the pixels of a straight draw, which the software rasteriser of Mesa doesn't reproduce
  exactly (`notes/graphics.md`, "What is kept as a texture"), and the suite now probes for that and says on the
  line of its result how many it didn't make. The other 2 asked `getBoundingClientRect()` for a `left` of
  120.5px, which the layout puts on the grid of the pixels of the display: 120.5 at a ratio of 2, 121 at a ratio
  of 1, so they only held on a display of 2 and the check now reads the grid.

## What the suites give on Debian 13 (2026-12-29)

With the window hidden, the EGL of Mesa named, and the packages of `tests/dom/apps` installed: `display` 815/815
with 24 comparisons of a texture not made (the bullets above say why; this said 789/815, and 726/726 before the
EGL was named),
`styles` 75200/75200, `interact` 155/155, `reload` 1/1, `wpt` 22041/36677 over 1121 files (`better=0 worse=0`),
`targets` 8/8, 8/8, 8/8 and 9/9, and the frontend of `jsunittest` 654 of 657 (2026-12-30).

Those 3 are a font and the rasterizer, and they say which in the exception they throw: `Canvas2D font of another
system` asks for Consolas, which Linux doesn't have; `The edges of a path are smoothed` counts 5 levels of grey
where it wants more; and `Paragraph characters` gets a caret 31.08 high where the line is 30. The two visual tests
that need `skdiff` pass since the visual tests take their canvas through `getContext()`, which is what the 5 of an
earlier count were: those two, and these three.

The debug build gives the same numbers (2026-12-30, `notes/bindings.md` for the run): frontend 654 of 657 with
these three and the same assertions, server 316/316, `reload` 1/1. Its only output of its own is
`[INFO:UIInterface] (SDLUIInterface.cpp:261) OpenGL version : 4.5 (Core Profile) Mesa 25.0.7-2+deb13u1`, which a
Debug build prints because it raises the level of the logger to `APE_LOG_DEBUG` (`src/Core/Context.cpp:40`);
`NIDIUM_VERBOSITY=0` puts it back to the one of a release, which the runner wants -- its summary is placed with
carriage returns and a line printed into it garbles the box. `NIDIUM_GL_DEBUG`, on by default there, logged no
`GLError`: it reads `GL_SAMPLER_BINDING` (`src/Binding/JSCanvas2DContext.cpp:1570`), which needs GL 3.3 where
SDL asks for 3.2 core, and Mesa grants 4.5.

`dev` is 10 of 12, though not quite "every run": one run of 2026-12-30 gave 11, with only "the
server starts again" left, and the next gave 10 again, so one of the two comes and goes. Both: "the script of a component: only it starts again" leaves the counter at
the 7 it had instead of the 1 the changed `ref()` gives it, so the script of the component wasn't run again, and
"the server starts again" never sees the page load again after `vite.config.ts` changes, with
`The server is being restarted or closed` and a `main.ts` answered with HTML in the log. Vite is the 8.4.2 the
lockfile pins and node 20.19 is inside its `engines`, so neither is a version that drifted. Not looked into further,
and not known on macOS.

Two runs of the network suites at once take each other's ports: the sockets and the WebSockets bind fixed ones, so
a second `jsunittest` on the same machine fails 14 to 17 tests that pass alone, whatever `--tests-server-port` says.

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
