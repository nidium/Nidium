# Tools: style, benchmark, tracing, profiling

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
  apart: it's how the JS and the bindings of an application are told apart. The GC has two rows (a slice of a major
  GC, a collection of the nursery: `JS::SetGCSliceCallback()`, `AddGCNurseryCollectionCallback()`), not counted
  in the JS that was running. Without the variable it's the test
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
