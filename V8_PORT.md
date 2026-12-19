# From SpiderMonkey to V8: what it takes, step by step

Written on 2026-12-15, on the `v8` branch (from `master` at 307b0e6a): the survey of the code and the plan. What
is said of V8 was checked in the sources of its 15.9 branch unless a line says "to prove".

## Where it is (2026-12-16)

The measure on a small processor (step 1) was put off: the implementation is written first, the two engines are
compared after. Steps 2 to 6 are done, and of step 7 what makes the comparison possible: both products build
and pass their tests on V8 15.9.128 (a monolith built with the compiler of the system, pointer compression, no
sandbox), on macOS and on Linux, with everything the SpiderMonkey build has there.

`master` was merged on 2026-12-16 (at 44b69e19: the HTTP parser, client and server, whose bindings were
written again for V8). The numbers that follow are the ones before that merge, of a `master` that had 51
tests less in each product and 21 less in gtest; what was run again after it is said at the end of the list.

What passes, which is what `master` passes with SpiderMonkey at the commit this branch started from:

- macOS (`cmake --preset release`: audio and video, Stylo, WebGL 1 and 2 on ANGLE, WebGPU on Dawn):
  - the 152 server tests and 367 of the 369 frontend ones (the two that compare screenshots, known on
    `master`), also with `NIDIUM_V8_FLAGS="--gc-interval=300"`, and with `NIDIUM_VERIFY_REDRAW=1` (no
    mismatch); 8 of them are new (`JS/JS_ctypes.js`);
  - the gtest targets (124 and 67), and a frontend with its scripts in the executable (`NIDIUM_EMBED`);
  - `tests/dom/run.sh`: `interact` 61/61, `display` 209/211 on `display.js` and 207/209 with
    `NIDIUM_DISPLAY=stylo` (the two that fail are two checks of the scroll of a gesture, which fail the same
    way with SpiderMonkey on this machine), `targets` (React, Vue, the single file components, three.js on
    WebGPU), `wpt` (3 files better, none worse);
  - `tests/webgl/run.sh`: 903 of the 940 pages of WebGL 1 and 1932 of the 2072 of WebGL 2 pass every check,
    no page passes less than `cts.expected` and `cts2.expected` say (7 pass more in each, not looked at);
  - the two OpenGL builds, the one with everything on the OpenGL of the system, which has the WebGL binding
    of 2016 (`JSWebGLLegacy`), and the one with Skia on OpenGL and WebGL through ANGLE: 367 of the 369
    frontend tests each;
  - ASan and UBSan (`cmake --preset sanitize`): the server tests and the gtest targets, without a report;
  - the debug V8 (`cmake --preset debug`: the checks of its API, a handle without a scope, the wrong
    isolate...): the server tests, also with `--gc-interval=200`, `--stress-compaction`,
    `--stress-incremental-marking --verify-heap` and `--stress-scavenge=50`, and the frontend tests, also with
    `--stress-compaction`. Nothing aborts, the same tests pass.
- Linux (Ubuntu 26.04 arm64, clang 21, libstdc++; the frontend under Xvfb with the OpenGL of Mesa): the 152
  server tests, and 335 of the 343 frontend ones. The 8 are the ones `ROADMAP.md` has for Linux (the two
  screenshots, `WebGL points & lines`, five of the composition).
- After the merge of `master`: on macOS the 203 server tests, 418 of the 420 frontend ones (the two
  screenshots) and the gtest targets (145 and 67); on Linux the 203 server tests and 386 of the 394 frontend
  ones (the same 8); the two HTTP suites (56 and 25 tests) with the debug V8, also with `--gc-interval=200`
  and `--stress-compaction`. Not run again: the two OpenGL builds, the sanitizers, `tests/dom`, `tests/webgl`,
  the redraw check, and the other suites with the debug V8 (the merge only changed the HTTP code).

Not done: the thread sanitizer and the
sanitized frontend, `tests/dom` and the Vulkan build on Linux, Stylo on Linux (it wasn't tried there with
SpiderMonkey either). SpiderMonkey is still fetched and built, for the sources of ICU Skia compiles
(step 7), and nothing of it is linked. What is left of step 7 comes after the comparison, which decides.

For who takes this up:

- `CLAUDE.md` still describes `master`: its SpiderMonkey section and what it says of `JS::Heap`, `JSAutoEntry`
  or `JS_GC_ZEAL` aren't true here. This file is what is, with `Binding/JSApi.h` (the names the bindings use),
  `Binding/ClassMapper.h` (`JSCell`: the lifetime) and the table at the end. Everything else of `CLAUDE.md` holds.
- It builds as `CLAUDE.md` says (`cmake --preset release`...), V8 being one more dependency
  (`tools/v8/fetch.sh` and `build.sh`, in `build/deps/v8`: half a GB of sources fetched in two minutes, then
  six minutes of build on 18 cores, for the release one and again for the debug one).
  `NIDIUM_V8_FLAGS` gives flags to V8 (`--gc-interval=300`, `--stress-compaction`, `--jitless`).
- `src/libapenetwork` is at a commit of its own (the hooks of the loop, a `v8` branch there) that is in no
  remote yet, like this branch: a clone made elsewhere doesn't have them until both are pushed.
- On Linux (the `ubuntu` machine of OrbStack, as `CLAUDE.md` says for `master`): the build directories are
  `~/nidium-v8-build/release` and `server`, the dependencies `~/nidium-v8-deps`, the executables `bin-linux/`.
- To compare with SpiderMonkey, a build of `master` is needed beside (another checkout: the two can't share
  a directory of dependencies). `tools/v8/onde` is how Onde was measured on both, see below.

How it was done, for what is left:

- `tools/v8/port.py <files>` rewrites the names and the types of SpiderMonkey as the ones of the binding
  (it says how many are left), then `cmake --build ... -- -k 0 > log; tools/v8/fixup.py log` applies what the
  errors of the compiler say, a few rounds, and the rest is by hand.
- A native keeps its shape and its table: `cx` is the isolate, `JSCallArgs` and `JSRval` are classes of nidium,
  `JS_FN`, `JSFunctionSpec` and `JSPropertySpec` are nidium's (`JSApi.h`). A static native that isn't one of a
  class goes in a table as `JSNativeCall<fn>`.
- `JSHeap<T>` is what `JS::Heap` was (a `TracedReference`, traced in `jsTrace()` with `x.trace(trc)`),
  `JSPersistent<T>` a root (a `Global`).

What turned out otherwise than planned:

- The heap of cppgc is made with incremental marking only (`MarkingType::kIncremental`): with the default,
  `jsTrace()` runs on the marker threads, and the native objects aren't made for that.
- Exceptions aren't looked at when the outermost entry ends. V8 gives what nobody caught to the message
  listener when the depth of calls is back to zero (`JSUtils::ReportUncaught()`, then `_onuncaught` or the
  console). A native that throws with no JS on the stack reports at once (`JSUtils::Throw()`), unless a
  `JSAutoCatch` is there: that class is what looking at the pending exception and clearing it was.
  `JSAutoReport` (a verbose `TryCatch`) is for a call whose exception must not go up to who called.
- An empty `Local` given as an argument crashes the engine, where a rooted value that was never set was
  undefined: `JSUtils::CallFunctionValue()` fills them.
- A native that keeps the JS object of another native alive (a node of a tree and its parent) can't trace
  `m_Instance`, which is a weak `Global`: a class that says so (`kTracedByOthers`) keeps a `JSHeap` of its
  own object, which its cell traces, and the others call `native->traceInstance(trc)` (`JSStyleNode`,
  `JSDisplayNode`). A canvas has `CanvasHandler::m_JsObj`, traced by its parent and by its context.
- Handles: the loop of libapenetwork got hooks around each turn (`ape->turn`), where a `HandleScope` is opened
  and closed, so a callback of the loop makes handles without a scope of its own.
- Modules: V8 links a graph in one call and can't wait for a file, so the loader fetches the whole graph
  first, then links and evaluates. `import.meta.native` is gone.
- `VM.run()` with a sandbox is a context whose global object has interceptors that ask the object of the user
  (what `vm` of Node does); with a scope, the code is evaluated by a function that has the scope in its chain.
- The tests runner used the `Debugger` of SpiderMonkey to know of the exceptions nobody caught: it sets
  `_onuncaught` now. A test that expects such an exception to be reported says so (`Tests.expectUncaught`).
- Collections: `maybeGC()` still runs every three seconds while JS runs (a memory pressure notification) and
  once when idle. Telling V8 the external memory instead is still to do.
- A class is a template of its isolate: `CreateObject()` gives nothing for a class that wasn't registered in the
  isolate that asks. The audio thread registers what its nodes make (`JSAudioNodeBuffers`), which the main
  context of SpiderMonkey did for it.
- The audio thread is an isolate that thread makes and enters for good, with one context: its natives open a
  `HandleScope` (`JS_AUDIO_THREAD_PROLOGUE()`). `AudioContext.run(fn)` gives its function as its source.
- The contents of an `ArrayBuffer` can't be taken from it: what kept them (the data of an audio source) keeps
  the backing store, and the buffer is detached.
- The data of a function is its name (`JSUtils::DefineFunction()`, the methods of a class): what tells which
  native runs (`NIDIUM_WEBGL_DEBUG`) reads it there, the engine has no "callee".
- WebGL: `JSWebGLRuntime.h` has its own enum of the element types (`WebGL::Scalar`), reads a small typed
  array that is in the heap of JS without making a buffer of it (`GetContents()`, 64 bytes), and converts to
  integers of 64 bits itself (`JSUtils::ToInt64()`: V8 has none; adding 2^64 to a small negative number rounds
  to 2^64, which 4 pages of the conformance tests found).
- WebGPU: a promise is its resolver (`JSUtils::NewPromise()`). V8 has no exception that waits to be looked at:
  what a callback of Dawn throws is caught by a `JSAutoCatch` around `wgpuInstanceProcessEvents()`, from which
  a request takes it to reject its promise (`TakeThrown()`), and a method that returns a promise catches what
  its conversions throw the same way (`ReturnRejected()`). A mapped range is a backing store with a deleter.
- V8 and Dawn both come with abseil, built with different options under the same names: the linker kept one
  function of each for both, and the baseline compiler of V8 crashed in a hash table. Dawn's is built in a
  namespace of its own (`absl::dawn_absl`, two lines of `options.h` changed by its recipe).
- `ctypes` is `Binding/JSCTypes.cpp` (see its header for what is there). An array is a typed array with
  `address()`, an integer of 64 bits a number, and a number that doesn't fit its type wraps where js-ctypes
  threw. It links the libffi of the system.
- Native objects are freed with their cell, in any order, where SpiderMonkey let a finalizer read an object
  that was already finalized more often than not. The WebGL binding of 2016 did: a resource deleted its object
  of OpenGL through a pointer to its context. The context knows its resources now, and the first to go tells
  the others (`WebGLResource::release()`). Anything that keeps a plain pointer to another native object is to
  look at the same way.
- Sanitizers: V8 isn't instrumented and has the containers of the same C++ library, so the annotations of a
  `std::vector` are sometimes made and sometimes not, which ASan reports in code that is all V8's: a sanitized
  build doesn't check them (`__asan_default_options()` in `NidiumJS.cpp`). On Linux, where ASan detects the use
  of a stack after a return by default, `detect_stack_use_after_return=0` will be needed too: the collector
  scans the stack for handles, and wouldn't find the ones ASan moved to its own (not tried).
- The server loads CoreFoundation now (the time zones of V8's abseil), which sets a variable of the
  environment before `main()`: `third-party/setproctitle` took any string of the environment for a part of its
  area, on the stack or not, and cleared what was between (found with ASan, whose heap is above the stack).
- V8 on Linux, with the clang and the libstdc++ of the distribution: `tools/v8/build.sh` makes a directory laid
  out as the clang of Chromium (the runtime library where the build files look for it, `clang` and `clang++`
  going through `cc.sh`, which the assembly files don't otherwise), adds an include libstdc++ needs to one
  header, and `cc.sh` drops the relocations only lld reads (CREL).
- `tools/v8/fixup.py` fixed what the compiler said in a generated file, which the next build from nothing wrote
  again: it leaves what is under a build directory alone.

Differences an application can see, so far: a function inside a cloned object throws (the function itself is
still cloned, for `Thread`); the text of error messages and of `error.stack`; `DebuggerCompartment` and the
`debugger` option of `VM.run()` are gone; `--strict` is a prefix of the script.

## The two engines without JIT, on an iPhone (2026-12-19)

`master` (`21cb5c9c`, SpiderMonkey 153 and its portable baseline interpreter, which keeps the inline caches)
against this branch (`68c9d0c2`, V8 15.9 jitless : Ignition only, `tools/v8/build.sh ios`), the same application
on an iPhone 18 Pro Max, one after the other, each run twice or more (the numbers moved by 1 to 2%):

| | SpiderMonkey | V8 |
|---|---|---|
| JS of an application, 11 kinds of work (objects, closures, strings, JSON, regular expressions, sort, Map, typed arrays, recursion, Proxy, a virtual DOM) | 1075 to 1090 ms | **373 ms** (2.9 times) |
| MilkDrop's engine alone, 59 presets: a frame, median / p90 / max | 3.5 / 13.2 / 21 ms | **1.35 / 4.8 / 7.7 ms** |
| the same: presets under 8.3 ms (120 frames a second) | 45 of 59 | **59 of 59** |
| the same: loading a preset (parse, compile its equations, translate its shaders), median | 5.4 ms | **1.6 ms** |
| Onde (`--probe --bench`): a page shown, 8 pages | 11 to 77 ms (378 in all) | 13 to 77 ms (315 in all) |
| Onde: the heaviest preset of its run ("Pixies Party") | 39 to 40 frames a second | **77** |
| Onde: lists, flings, the screens of the deck | 114 to 120 | 114 to 120 |

The kinds of work alone, V8 against SpiderMonkey: objects 4.4 times, closures 6.2, recursion 2.4, Proxy 5.3,
a virtual DOM 4.0, typed arrays 2.6, sort 3.2, regular expressions 2.5, JSON 1.5, Map 1.3, strings 1.4. A page of
Onde costs about the same : most of it is the DOM, the styles and the layout, which are native in both.

On a Mac (M-series), without JIT, SpiderMonkey has no portable baseline interpreter (only its interpreter): 2462 ms
and 7.49 ms (the MilkDrop median) against 635 and 2.65. With their JIT the two are close: 300 against 243 ms, 0.18
against 0.22 ms.

What V8 on iOS takes (`tools/v8/build.sh ios`, `ios-sim`): jitless, no WebAssembly, no pointer compression and no
cage for the C++ heap (each reserves addresses iOS refuses to an application without the entitlement of extended
addressing: the process stops at its start), `BrowserEngineCore` linked (V8 calls its write protection of the code
from iOS 17.4, which it doesn't use without JIT), `llvm-ar` of an LLVM (Xcode has none) and the linker of Xcode for
the tools of the host. No `ctypes` there (no libffi on iOS; SpiderMonkey has none there either). The executable:
80.7 MB against 78.2.

## What there is to port

Counted in `src`, `tests/gunittest` and `tools` (libapenetwork has no JS):

| | |
|---|---:|
| Files that name the engine | 106 |
| Uses of its API (`JS::...`, `JS_...`), 294 different names | 4,598 |
| `src/Binding`, by hand | 44,330 lines |
| Generated bindings (WebGL, WebGPU), from 2,040 lines of generators | 20,158 lines |
| Files outside `src/Binding` that use the API (canvases, NML, the two contexts, the server) | 21 |
| Classes exposed with `ClassMapper` | 67 |
| Natives by hand (`NIDIUM_DECL_JSCALL`) / typed (`CLASSMAPPER_FN_TYPED`) / getters and setters | 290 / 120 / 184 |
| `JS::Rooted*` / `JS::Handle*` / `JS::CallArgs` | 1,157 / 739 / 415 |
| `JS::Heap<>` members, traced by `jsTrace()` (23 files; `JSWebGL.h` has 24 of the 80) | 80 |
| JS of nidium (`src/Embed`) / of the tests | 26,733 / 15,026 lines |

Most of it is mechanical: a rooted value becomes a `v8::Local`, a native keeps its body. Six things aren't, and
they are what the plan is ordered around:

1. **Who owns what.** Today the JS object owns the native one, the native one traces the JS values it keeps
   (`jsTrace()`), and a finalizer deletes it during the collection. Listeners, the tree of `StyleNode` and of
   `DisplayNode`, what a WebGL context has bound: all of it relies on tracing, cycles included. V8 only traces
   C++ through its second heap, cppgc. See "The lifetime model" below: it's the decision everything else waits for.
2. **Modules.** SpiderMonkey asks for each import when it wants it and waits (`LoadRequestedModules()`, a
   payload to finish later), which is what `JSModuleLoader` is built on. V8 links a graph in one call whose
   callback must answer at once (`Module::InstantiateModule()`): the loader has to fetch the whole graph itself
   (`GetModuleRequests()` of each module compiled), then link. `Fetch`, the registry and the resolution of
   names stay; the 300 lines around the hooks are written again.
3. **`ctypes`** is SpiderMonkey's, V8 has no FFI. It's a documented global (`docs/apps/native/system.md`), the
   audio thread has it, `AV/Graph.js` tests it, and `onde-vue` plays Spotify through it.
4. **The `Debugger` object** is SpiderMonkey's too (`JSDebugger.cpp`, `VM`, `Thread`). `tests/testrunner.js`
   uses it to get the stack of asynchronous failures: no test runs before that is replaced.
5. **Structured clones.** V8's serializer refuses anything callable before its delegate is asked
   (`value-serializer.cc`): a function inside a message can't become its source on the way, as
   `writeStructuredCloneOp()` does now. And `DB` stores clones (`JSDB.cpp`): what SpiderMonkey wrote, V8 can't read.
6. **Building V8.** GN, a pinned clang, its own libc++, some seventy entries in `DEPS`. Everything else here is built
   without GN.

## Why: speed on low end devices

The reason for the move (2026-12-15) is how applications run on a small processor, a Cortex-A72 being the one
that is measured. What is known there, on a page of Onde that is new (percent of the samples of `perf`): 29.6 in JS the engine compiled (12.6 of it the DOM of nidium, 7.9 Vue and the
application), 13.8 in the rest of the engine (objects, strings, properties, calls), 12.6 in its collector. So
56% of that time is what another engine changes, and the port is worth what V8 takes off it. That number isn't
known, and it can be before anything is ported: step 1 starts with it.

What V8 has that matters there: a baseline compiler made to cost nearly nothing (Sparkplug) and a cheap
optimizing one (Maglev) before the expensive one, where what was measured on that processor was a fifth of its
time spent compiling; a cache of the compiled code of a script that can be kept on disk, and a snapshot of a heap, for the
first visit after a start; pointers of 4 bytes in the heap, on a machine with small caches; marking and sweeping
on the other cores.

### Onde on both engines, on a Mac (2026-12-16)

The first numbers, and not the ones that decide: this Mac is much faster than the processor
the port is for, and most of what was timed there waits for the display. `~/dev/nidium-demo/onde-vue` as built
by Vite, the same files for both, window hidden, not heard, a state that starts from nothing (`--probe
--fresh`); SpiderMonkey is the `touch` branch (what this one started from, plus the HTTP parser). Its own check
(`check.sh`, 92 checks, a track played through librespot from the audio thread) passes on V8.

| | SpiderMonkey | V8 |
|---|---:|---:|
| Process start to the first script of the application, ms (median of 8) | 68 | 59 |
| ... to Vue mounted (262 kB of modules read, compiled and run: 92 and 87 ms of it) | 160 | 145 |
| ... to the first frame drawn | 219 | 206 |
| ... to the records on screen (the library came from Spotify) | 369 | 337 |
| The same four without a JIT (`NIDIUM_NO_JIT=1`) | 69, 159, 253, 374 | 57, 144, 210, 364 |
| Peak memory after the start, MB | 399 | 369 |
| `router.push()` of a page seen before, until Vue is done, ms | 4 to 6 | 2 to 4 |
| ... until the loop is free again | 12 to 26 | 11 to 14 |
| The same two, the first visit of the keepers (the page that costs most) | 56, 90 | 44, 84 |
| A track playing, the records: processor in 12 s, s (60 frames a second for both) | 1.47 | 1.45 |
| A track playing, the turntable of three.js on WebGPU: the same | 3.29 | 3.25 |
| three.js drawing the turntable on a GPU that does nothing (`bench/`), ms a frame | 0.066 | 0.062 |
| ... paced as a display does, a frame every 8 ms | 0.47 | 0.40 |
| ... without a JIT | 2.48 | 0.64 |

V8 is ahead everywhere it's the engine that is timed, by 5 to 15% at the start and by a third on what Vue
does for a page; what a frame costs while music plays is the same, the JS being little of it. One thing went the
other way: the first visit of the page that imports three.js (823 kB) keeps the loop 92 ms where SpiderMonkey
keeps it 42 and pays 83 in a frame after, the page being settled as soon for both (173 and 181 ms). Without a
JIT V8 is four times faster on three.js: its interpreter against the one SpiderMonkey has left once its
baseline interpreter is off too.

How: `tools/v8/onde/bench.py <sm|v8> all` runs the application on a build (its header says what it needs: the
demo built, a build of each engine, a login of Spotify), `bench.py <engine> load 4 NIDIUM_NO_JIT=1` the starts
without a JIT, and `report.py` prints the two side by side. The page times are the ones `nav.js` prints
(`router.push()` to the page and back to the records, the first visit apart from the next ones); the processor
of the 12 seconds is `ps` sampled between two marks `busy.js` prints. The three.js lines are the benchmark of
the demo (`onde-vue/bench`: its scene with a GPU that does nothing, made one file by rolldown and run by
`nidium-server`, three times each). The engines can't read what the other stored with `DB` (structured
clones): the application starts from nothing in these runs (`--fresh`), and a state kept by one is dropped by
the other.

## What else it would bring, what it would cost

Brings: Android and iOS (the roadmap has both waiting on the engine; V8 has an interpreter-only mode, `--jitless`,
that is meant to be used); DevTools on a running application (the inspector, over the WebSocket server nidium
has); calls from compiled JS straight to C functions (`v8::CFunction`), which is what the typed natives already
describe; a startup snapshot that could hold the DOM; pointers of 4 bytes in the JS heap; the same Chrome
milestone as Skia, ANGLE and Dawn.

Costs: `ctypes` and `Debugger`; a release branch that is only fixed for a few weeks where the ESR is for a
year, with an API that changes at each; a build that is longer (all the dependencies take 4 minutes today) and harder to keep
free of Chromium's toolchain; and the port itself.

Not known, to measure in step 1: the size (SpiderMonkey is 32 of the 74 MB of the frontend, 13 of them the data
of ICU, which V8 also wants), what a call of a native costs (a frame of the DOM makes thousands), and the DOM
benchmark with and without compilers.

## Decisions to take first

Each with what I'd do. The first three are tried in step 1 before anything is committed to.

- **Version**: 15.9 (`refs/branch-heads/15.9`, Chrome 159), pinned to a commit, as the others.
- **Build**: V8's own GN files, driven by `tools/v8/fetch.sh` and `build.sh`, as SpiderMonkey is built by `mach`
  and Dawn by its CMake. No depot_tools: the commit and the entries of `DEPS` that are needed, fetched with git
  as `tools/dawn/fetch.sh` does. `gn` becomes a tool to install (or is built by `fetch.sh`: it's small). A
  `cmake/v8` like `cmake/skia` isn't realistic: V8 builds Torque to generate sources, then `mksnapshot` to
  generate its builtins.
- **Arguments** (to prove with the clang of Xcode and of Ubuntu): `v8_monolithic`, `is_component_build=false`,
  `v8_use_external_startup_data=false`, `use_custom_libcxx=false` (with V8's libc++ its `std::` types aren't
  ours and nothing links), `clang_use_chrome_plugins=false`, `treat_warnings_as_errors=false`,
  `v8_enable_temporal_support=false` (on by default, and it pulls a Rust library),
  `v8_generate_external_defines_header=true` (what `js-config.h` is today: both sides must agree on the layout),
  ICU with its data in the library.
- **No sandbox** (`v8_enable_sandbox=false`, pointer compression kept): with it an `ArrayBuffer` can't refer to
  memory outside of V8's cage, so `getMappedRange()` of WebGPU and every other buffer that isn't copied today
  would have to be.
- **The lifetime model**: the "cell" below.
- **`ctypes`** (decided 2026-12-15): a part of it written again over libffi, as a class of nidium with the same
  names. What the tests, the documentation and `onde-vue` use, and nothing more until something asks:
  `ctypes.open()`, `library.declare()` and `close()`, `default_abi`, the types `void_t`, `int`, `int32_t`,
  `uint8_t`, `size_t`, `double`, `voidptr_t`, `char.ptr`, `type.array(n)` with its elements and `address()`, a
  typed array given where a pointer is expected, and `readString()` and `isNull()` of a pointer. Not
  `StructType`, callbacks, 64 bits integers as objects, nor the other ABIs. In the main context and on the
  audio thread, as now.
- **One engine.** No layer that hides both: the two models of handles differ too much, and it would be a
  third API to maintain. `master` and this worktree build side by side, which is enough to compare.
- **`JSWebGLLegacy`** isn't ported at first. The generated binding replaced it wherever WebGL is ANGLE: macOS,
  and Linux with `NIDIUM_VULKAN`, which is what a GPU without OpenGL 3.2 has WebGL with. It's only compiled with
  `NIDIUM_WEBGL_ANGLE=OFF`: the default Linux build (Skia on the OpenGL of the system, where cmake refuses
  ANGLE: what ANGLE draws there is shared through Vulkan), and the `build/gl` configuration of macOS that
  stands for it. On this branch those two build with `-DNIDIUM_WEBGL=OFF` until step 7, where the file is
  either ported (2,609 lines by hand, mechanical) or gone, by what the comparison of the two paths on desktop
  Linux says.

### The lifetime model

V8 15.9 has one way to trace C++: a `CppHeap` given to the isolate when it's made, wrappers bound with
`v8::Object::Wrap()` to an object that derives from `v8::Object::Wrappable`, and `v8::TracedReference<>` for
what C++ keeps of JS, visited in `Trace(cppgc::Visitor *)`.

Making every native class a cppgc object would mean no `new` nor `delete` for 67 classes, several of which are
also `Messages` or `Managed`, are deleted by their owner, or are pointed to by C code. Instead:

- Each native object gets a **cell**: a small `Wrappable` the wrapper is bound to. Its `Trace()` calls the
  `jsTrace()` of the native object, its destructor deletes it. The native classes stay ordinary C++.
- `JS::Heap<T>` becomes `v8::TracedReference<T>`, `jsTrace(JSTracer *)` becomes `jsTrace(cppgc::Visitor *)`:
  the 29 files that trace keep their logic, line for line.
- `m_Instance` (`JSInstancePtr`) is a weak persistent to the cell, which cppgc clears as soon as the cell is
  found dead, plus the reference to the wrapper: it reads as null between the collection and the destructor,
  which is exactly what it does today and what the code reached from the loop already checks.
- `root()` is a strong persistent to the cell. A native object deleted by hand empties its cell.
- At shutdown cppgc runs every destructor, as `JS_DestroyContext()` does (weak handles of V8 wouldn't).

To prove: that a `TracedReference` can live in memory that isn't cppgc's as long as a cppgc object visits it
(the write barrier I read marks the JS object without asking where the slot is; cppgc's own young generation,
off by default, would need to know). If it can't, the fallback is what Node does: weak `v8::Global` handles
with callbacks, and every JS value a native object keeps moved to an internal field of its wrapper. That one
has no tracing code at all, but the collections of children (`StyleNode`, `DisplayNode`, listeners) become JS
arrays, and it's a redesign of those classes rather than a port.

## Steps

Each step ends on something that runs. Sizes are relative: S a day or two of the pace of this project, M several, L
the big ones.

### 0. On `master`, before and whatever is decided (S)

Engine independent, and each one makes the port smaller:

- `tests/testrunner.js` without `DebuggerCompartment`: the stack of an error is on the error.
- `dom/platform.js` reads `error.fileName`, `lineNumber`, `columnNumber`, which only SpiderMonkey has.
- More natives as typed natives: they don't name the engine at all.
- The modules loader walks the graph itself (works with SpiderMonkey too: load before linking).
- The WebGL comparison on desktop Linux that decides for `JSWebGLLegacy`.

### 1. Is it faster on a small processor, can it be built, does the model hold (M, thrown away)

**First, a day, with no V8 to build**: the JS of nidium on the Cortex-A72 under both engines. One script that
imports the DOM of `src/Embed/dom` without a display (tree, events, selectors, cascade with the rules matched in
JS, the few natives it asks for as stubs), mounts the Vue todo of `tests/dom/apps` on it and runs its stages in a
loop, with the computed style of each element read. Run there by `nidium-server` and by a `node` whose V8 is
recent (the binary of nodejs.org, not the package of the system): the first rounds (nothing compiled) and the
hundredth, the time in collections, the memory, and the same without compilers (`NIDIUM_NO_JIT=1`, `--jitless`).
It's not the V8 of the port nor its flags, but it tells whether the 56% above can shrink by a little or by a
lot. If V8 isn't clearly ahead there, stop: nothing below can make up for it.

Then the spike:

- V8 15.9 as a static library on macOS arm64 with Xcode, and on Linux arm64 in a machine of OrbStack that has
  the system of the device (the `ubuntu` one builds for a newer glibc than an older system has). Build time,
  size of a stripped executable that links it.
- A host of a few hundred lines on libapenetwork: V8's foreground tasks run by the loop (`APE_loop_wakeup()`
  from its task runner, delayed tasks as timers), a context, `console.log`.
- `ClassMapper` in small, with the cell: a class with listeners that refer to their target (collected?), a tree
  of nodes that trace each other, `root()`, an object deleted by hand, a message that reaches an object the
  collector found dead. Under `--stress-incremental-marking --gc-interval=...` and a debug V8.
- A module graph fetched asynchronously, then linked; a dynamic `import()`.
- A second isolate on a thread, a value sent across, `TerminateExecution()`.
- Numbers on the Cortex-A72 against the `nidium-server` of `master`: a native called a million times (by hand, typed,
  and as a `CFunction`: the calls from compiled code are in the 13.8% above), the script of the first day with
  this V8 and its flags, `onde-vue/bench`.

Stop here if the build needs Chromium's toolchain, if the model leaks or crashes under stress, or if the
numbers on the small processor say there is little to gain.

### 2. V8 as a dependency (M)

`nidium_dependency(v8 ...)` in `cmake/Dependencies.cmake`, the `debug` variant (DCHECKs, as the debug
SpiderMonkey), `dep::v8`, the defines header forced in what uses the engine. Skia takes its ICU files (the bidi
sources on macOS, the headers on Linux) from `third_party/icu` of V8 instead of SpiderMonkey's tree; with a
whole ICU in the process, Skia could later use it for the boundaries too. SpiderMonkey stays fetched until
step 7, nothing links both.

### 3. The core of the binding (L)

Nothing compiles until this is done, so it's done against the `server` preset, which has no graphical dependency.

- `JSApi.h`: the headers of V8, `JSAutoByteString` over `String::Utf8Value`.
- `NidiumJS`: platform, isolate with its `CppHeap`, context, stack limit. `JSAutoEntry` becomes the one place
  that opens a `HandleScope` and enters the context, and when the outermost one closes: report what a
  `TryCatch` holds, run the microtasks (`MicrotasksPolicy::kExplicit`), as today. The loop runs under a
  `SealHandleScope` in debug: a handle made outside of an entry aborts instead of leaking.
- Errors: `reportError()` from a `v8::Message`; unhandled rejections from `SetPromiseRejectCallback()`, with the
  list `promiseRejectionTracker()` keeps now; `_onuncaught` unchanged.
- Collections: `maybeGC()` exists because the engine doesn't know what the native objects weigh. Tell V8
  (`ExternalMemoryAccounter` from the surfaces, the buffers) and let its own incremental marking run from the
  loop's tasks; keep one full collection when the application has been idle. The three second timer should go.
- `ClassMapper`: a `FunctionTemplate` per class and per isolate (kept where the cache of prototypes is), methods
  and accessors on its prototype with a `Signature` (V8 then refuses a wrong `this` itself), the cell,
  `GetInstance()` by the type the cell says. The trampolines keep `NIDIUM_PROFILE_NATIVE()`.
- The natives by hand keep their shape, `bool JS_name(cx, args)` with `false` meaning "I threw": `args` becomes
  a small class of nidium over `FunctionCallbackInfo` (`args[i]`, `length()`, `rval()`, `thisv()`), `cx` the
  isolate. Their bodies then only change where they touch values, and most of that is a script:
  `JS::RootedObject x(cx, y)` to a `Local`, `JS_ReportErrorUTF8()` to a function of nidium with the same
  arguments, `JS_GetProperty()`/`JS_SetProperty()` to helpers of `JSUtils` with the same order.
- `JSArgs.h`: the conversions and the typed natives on `Local<Value>`. Same types, same errors.
- `JSUtils`: strings, `CallFunction*()`, `CompileFunction()` with a scope (`ScriptCompiler::CompileFunction()`
  takes context extensions, which is that), `JSObjectBuilder`, clones over `ValueSerializer` with a delegate for
  the additions of the frontend (`ImageData`), `JSTransferable`.
- `ClassMapperWithEvents`, `JSEvents`: listeners as traced references of their target.

Runs: `nidium-server` with `console`, timers and `load()`; `tests/gunittest/jsutils.cpp`.

### 4. The server (L)

Class by class, each with its suite of `tests/jsunittest`: `JSGlobal`, `JSConsole`, `JSProcess`, `JSOS`, `JSFile`,
`JSFS`, `JSStream`, `JSSocket`, `JSHTTP`, `JSHTTPServer`, the WebSockets, `JSWeb`, `JSDB`, `JSStyleNode`, `JSDebug`,
`JSNFS`, the REPL, `dir2nvfs`. Then the three that aren't class by class:

- `JSModuleLoader` on V8's modules: native modules (`OS`, `VM`, `DB`) and JSON as synthetic modules,
  `import.meta` from `SetHostInitializeImportMetaObjectCallback()`, `import()` from
  `SetHostImportModuleDynamicallyCallback()`.
- `JSThread`: an isolate per thread, stopped with `TerminateExecution()`; the function of a `Thread` is sent as
  its source (`Function::FunctionProtoToString()`), outside of the clone. A function anywhere else in a
  message now throws `DataCloneError`, as on the web: a change for applications, to document.
- `JSVM`: a second context of the same isolate for a sandbox. A script run with a scope becomes a function
  compiled with that scope, where `var` no longer lands on the scope object: to check against `VM.js`.

Runs: the server tests (144 on `master` today), the gtest ones (124 and 67), the sanitizers, and the debug V8 with its stress flags,
which replace `JS_GC_ZEAL`.

### 5. The frontend (L)

- `JSWindow` as the global: a context made from its template; `dom/window.js` replaces the prototype of the
  global object, to check with V8's global proxy.
- Canvases, the 2D context, `JSImage`, `JSParagraph`, `JSBoxStyle`, `JSDisplay`, `JSDocument`, `JSStylo`, NML,
  the two `Context`, and the 21 files of `src/Graphics`, `src/Frontend`, `src/Net` that touch a JS type.
- Audio and video: the context of the audio thread is an isolate of that thread.
- WebGL and WebGPU: the templates of `tools/webgl/generate.py` and `tools/webgpu/generate.py`, their two runtime
  headers, then what is by hand (`JSWebGL.cpp`, `JSWebGL2.cpp`, `JSWebGPU.cpp`, `JSWebGPUCanvas.cpp`). Not
  `JSWebGLLegacy.cpp`: the OpenGL builds have no WebGL until step 7. Typed
  arrays: `ArrayBufferView::GetContents()` gives the bytes without making a buffer of a small array; no pointer
  into one is kept across something that allocates. Promises of WebGPU: a `Global` of the resolver per request.
- The JS of `src/Embed` against another engine: the text of error messages and the format of `error.stack`
  (four places print it; `trace` of `dom/platform.js` drops its first line, which is a frame for SpiderMonkey
  and the message for V8), and whatever the suites find.

Runs: the frontend tests (358 of 360 on `master` today) with Metal and with the two OpenGL builds (without
their WebGL tests), `tests/dom` (`wpt`, `display` on
both displays, `interact`, `targets`), `tests/webgl` for both versions, `NIDIUM_VERIFY_REDRAW=1`. `wpt.expected`
and the two `cts` files may move by what the engines differ on: each difference is read, not recorded.

### 6. What V8 doesn't have (M)

Done:

- `ctypes` over libffi (`Binding/JSCTypes.cpp`), the part listed in the decisions and the other types of C
  that are numbers. `JS/JS_ctypes.js` and the test of the audio thread in `AV/Graph.js` are its tests;
  `onde-vue` wasn't run on it.
- `DB` and `Debug.serialize()` write V8's format: its header (a version, which V8 reads back from older ones),
  the value, and a last byte that tells a value from a function. What SpiderMonkey wrote isn't read: `get()`
  throws ("Unable to read internal data"), as for any value that isn't one. No tool exports an old
  database: no application is released.
- The environment variables: `NIDIUM_NO_JIT` is `--jitless`, `NIDIUM_NO_INCREMENTAL_GC` is
  `--no-incremental-marking`, and `NIDIUM_V8_FLAGS` gives any flag (the server tests pass with the first
  two). `--strict` is a prefix of the main script. `NIDIUM_JS_PERF` (Linux) is still the option of the
  SpiderMonkey build: `--perf-prof` is to try in step 7.
- `Debugger`, `DebuggerCompartment` and the `debugger` option of `VM` are gone. The inspector comes after.
- Native modules (`NIDIUM_JS_REGISTER_MODULE()`: the isolate and the object of the exports): tried with a
  class in a shared library built with the flags of nidium, imported by its path. The executable exports
  every symbol of V8, its internals included (`-rdynamic` on a library that isn't built with hidden
  visibility): what a module needs, and something to look at when the size is measured.

### 7. Linux, packages, and SpiderMonkey out (M)

Done: the Linux build of both products (see "Where it is"), `JSWebGLLegacy` ported (to compare with the
generated binding on Linux before it's removed), `NIDIUM_EMBED`, the documentation of `ctypes`.

Left, once it's decided: the Vulkan build and the Cortex-A72; `tools/package.py`; remove `tools/mozjs`,
`cbindgen` and the note about three Rust libraries (libffi stays, for `ctypes`). Skia compiles the bidi files
of ICU from the sources that come with SpiderMonkey, and loads the ICU of the system on Linux for the
boundaries: V8 has a whole ICU in its library, with its data, which Skia could use on both instead
(`SkUnicodes::ICU`), and the patch of the tokenizer of CoreFoundation would go. `NIDIUM_JS_PERF` becomes
`--perf-prof`. `BINARY_SIZE.md` measured again. The SpiderMonkey section of `CLAUDE.md` written again as the
rules of V8 (scopes, no handle outside of an entry, an inner `HandleScope` in a native that loops, traced
references, what a destructor may touch), and the rest of `docs/apps`.

Then compare, on the Cortex-A72 first and on the Mac: the pages of Onde as they were measured there,
`tests/dom/run.sh bench`, `tests/bench`, the memory of `dom-showcase`, the time to start. That's where
"move" is decided.

### 8. After, only if it stays

What is for the small processors first: typed natives and the generated WebGL as `CFunction`s, the compiled
code of the scripts kept on disk, a startup snapshot with the DOM in it. Then the inspector, Android, iOS.

## Rules that change for who writes bindings

| Today | With V8 |
|---|---|
| `JS::Rooted` on the stack, any number | `v8::Local` in a `HandleScope`; a loop makes its own scope |
| A native returning true leaves no exception | A native throws and returns; a call into JS gives an empty `MaybeLocal` when it threw |
| `JS::Heap` traced in `jsTrace()`, objects move | `TracedReference` visited in `jsTrace()`; nothing to do when an object moves (`jsObjectMoved()` goes) |
| The address of an object is never a key | Same: `GetIdentityHash()` or a handle |
| Destructors run during the collection | They run when cppgc sweeps, on the thread of the isolate: still no JS, no other native object |
| A context per thread, children of the main one | An isolate per thread, independent |
| Jobs of promises run when the outermost `JSAutoEntry` ends | Same, by `PerformMicrotaskCheckpoint()` |
| Debug engine and `JS_GC_ZEAL` | Debug V8 and `--stress-*`, `--gc-interval`, `--verify-heap` |
