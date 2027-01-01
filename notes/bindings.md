# Bindings and the JS engine

## Exposing a class (`src/Binding`)

`src/Binding`: everything exposed to JS. `NidiumJS` owns the runtime. A class is exposed with `ClassMapper<T>`
(`ClassMapperWithEvents<T>` for event targets): declare with `NIDIUM_DECL_JSCALL(foo)`, implement `JS_foo()`, list it with
`CLASSMAPPER_FN`.

A method that only needs its arguments is a typed native (`Binding/JSArgs.h`): declare it with C++ parameters
(`void JS_drawArrays(GLenum mode, GLint first, GLsizei count)`) and list it with `CLASSMAPPER_FN_TYPED(cls, drawArrays)`.
The arguments are converted from the types of the parameters: numbers, `bool`, `v8::Local<v8::String/Object/Value>`,
`Foo &` for a native object that must be given and `Foo *` when null is accepted ("Invalid argument" otherwise),
`std::optional<>` for the last arguments that can be left out, and `v8::Isolate *` first if needed. What it returns
is the result (an empty `v8::Local<>` is null for JS, or the failure of the call if the method threw).

The other natives (`bool JS_foo(v8::Isolate *cx, JSCallArgs &args)`) convert with `ConvertArgs(cx, args, required,
&a, &b...)`, also chosen by the type of each variable; what isn't given is left untouched. A static native of a
table that isn't a method of a class is listed as `JSNativeCall<fn>`.

`ListProperties()` and `ListMethods()` are installed on the **prototype** template
(`SetAccessorProperty()` and `Set()` on `tpl->PrototypeTemplate()`, `ClassMapper.h:235`), with
`v8::DontDelete` and nothing else -- so they are enumerable, but an instance owns none of them. That is what
browsers do with their host objects too, and it is worth knowing before answering a bug report about it:
`Object.keys()`, `Object.values()`, `Object.getOwnPropertyNames()` and `JSON.stringify()` all report what an
object owns, so every one of them comes back empty for a `File`, a `Canvas` or any other class of ours, while
`for...in` lists everything and reading a property by name works. Issue 87 is exactly that, measured again on
2026-12-31 and unchanged by the move to V8; the reference said nothing about it, and it says it now
(`docs/api/file.md`, under its properties).

A `v8::Local<v8::Object>` is the one to watch: null and undefined give an **empty handle**, not the null of JS
(`JSArgs.h`), so a native that asks one of them whether it is null (`obj->IsNull()`) dereferences nothing and
the process ends. `obj.IsEmpty()` is the question to ask -- `JSHTTP.cpp:104` is the shape -- or the parameter is
a `v8::Local<v8::Value>`, which is never empty. `window.openFileDialog(null, cb)`, which is how the reference
asks for every type, ended the process that way until 2026-12-30; `JSUtils::GetArrayLength()` and the helpers
beside it answer for an empty handle themselves, which is why `window.resizeByUser(null)` only threw.

## ES modules

ES modules are loaded by `JSModuleLoader` (the load hook of the engine, used by static imports and `import()`):
a module is known by the location `Core::Path` gives, files are read at once when their scheme allows it and through
the messages of their `Stream` otherwise (each file once, every import of it waits in its `Fetch`). The file given
to the server (whatever its extension), `preload.js` and the `<script type="module">` of `<assets>` are main modules
(`NidiumJS::LoadModule*()`); the errors nobody handles are reported like any unhandled rejection.

**There is no `require()` and no CommonJS** (removed in December 2026): a CommonJS file is read as a module, where
`module` doesn't exist, and a CommonJS package of npm (React) goes through a bundler (Vite, see [applications.md](applications.md)). Plain names
are first the native modules of nidium (`JSModuleLoader::RegisterNative()`: `VM`, `DB`, and the ones of Node.js: [node.md](node.md)): the object a
module makes is the default export, and each of its own properties, the methods included, a named export
(`import VM, { run } from "VM"`, `loadNative()`). Then packages (`modules`, `node_modules`, `package.json`:
`exports` with the `nidium`, `browser`, `import`, `module` and `default` conditions, `module`, `main`), then the
directories of `NIDIUM_MODULE_PATH`. A shared library (`.dylib`, `.so`, `NIDIUM_JS_REGISTER_MODULE()`) is
imported by its path. A native module linked into the application (`Binding/NativeModule.h`:
`NIDIUM_JS_MODULE(name, register)`, built by `nidium_module()` with `NIDIUM_LINKED_MODULE`, 2026-12-18) registers its
name before `main()` (`JSModuleLoader::RegisterLinked()`, a registry made when it's first asked for, so the order of
the static initializers doesn't matter) and is imported by it, after nidium's own (`nidium:<name>`, `MakeLinked()`:
`register` fills a plain object, once per context: kept on the global under a private symbol (`v8::Private`, scripts can't reach it), so that `import` and
`nativeModule()` give the same object and a class is exposed once). A second module of a name is left out, and said on
the console; the name of `NIDIUM_JS_MODULE()` is checked against the one of `nidium_module()` (`NIDIUM_MODULE_NAME`,
a `static_assert`). Where nothing can be imported (a `Thread`, the thread of the
audio) the global `nativeModule(name)` gives the same (`DefineNativeModule()`, in the three kinds of context of the frontend;
nidium-server links no module and has none). A typed array is given to C with `JSUtils::WithTypedArray<T>()` (its
memory and its length, with no collection possible while the function has it; the error is thrown after). The
same source built as a shared library is the `NIDIUM_JS_REGISTER_MODULE()` of before. See
`docs/guide/native/native-modules.md`. `load()` still runs a classic script in the global scope. See
`docs/guide/system/modules.md`. Only the main context has a loader: `import()` is rejected in a `Thread`.

## V8

The engine is V8 (15.9, since 2026-12-19; SpiderMonkey before, see "Why V8" below), a
dependency like the others: `tools/v8/fetch.sh` gets a commit with git (the branch of Chrome 159, as Skia,
ANGLE and Dawn) and what its `DEPS` names of the other repositories, `tools/v8/build.sh` builds one static
library (`libv8_monolith.a`) with its own build files (GN) and the compiler and the C++ library of the system.
Variants: `release`, `debug` (the checks of its API, the verification of its heap), `ios` and `ios-sim` (below).
Pointer compression, no sandbox (nidium gives V8 its own memory as it is: a mapped buffer of WebGPU, a frame of
a video), Intl with the data of ICU in the library, no Rust (Temporal and ICU4X are off). `NIDIUM_V8_FLAGS`
gives flags to V8 (`--jitless`, `--gc-interval=300`, `--stress-compaction`...). To update it: the commit in
`cmake/Dependencies.cmake`, then what `build.sh` patches (see its comments).

On iOS (`ios`, `ios-sim`): jitless, built so (Ignition only: no Sparkplug, Maglev nor Turbofan, nothing made
executable), without WebAssembly, without pointer compression nor the cage of the C++ heap (each reserves
addresses that iOS refuses to an application without the entitlement of extended addressing: the process
stopped at its start). `BrowserEngineCore` is linked: from iOS 17.4 V8 calls its write protection of the code,
which it doesn't use without JIT. Its build needs `llvm-ar` (an LLVM: `brew install llvm`, or
`NIDIUM_LLVM_AR`), and the tools it builds for the Mac are linked by the linker of Xcode (`build.sh` patches the
toolchain that wants lld). No `ctypes` there (no libffi on iOS).

Without lite mode (`v8_enable_lite_mode = false`: V8's build turns it on for iOS without Blink; decided
2026-12-19). Measured on the iPhone 18 Pro Max that day: the JS benchmark of the comparison of the engines 372 ms
with it, 344 built without (336 with `--no-lite-mode` at run time); 20 s of MilkDrop at 120 fps either way, 14,914
collections of the young generation with it (it stays at 1 MB, 103 ms in all), 1,213 without (203 ms); the heap
after a full collection 8.7 MB either way, with up to 42 MB committed for a moment against 22. The executable has
the same size (54.96 MB stripped).

V8 is built with its symbols hidden but its API (`v8_expose_public_symbols`, as Electron): the executables export
`v8::` and `cppgc::`, which is then its API only ([release.md](release.md)). A native module loaded as a library
calls what it needs of V8 there; `hello-module` (a `JSHeap`, whose inline API calls exported functions of
`v8::internal`) is the check.


### Why V8 (decided 2026-12-15, measured against SpiderMonkey)

The reason was the speed of applications on small processors and on iOS, where neither engine has a JIT. On a
Cortex-A72, 56% of the time of a page of Onde was the engine (JS it compiled, its runtime, its collector), so what
another engine takes off it is what the port is worth.

On an iPhone 18 Pro Max (2026-12-19), SpiderMonkey 153 with its portable baseline interpreter against V8 15.9
jitless: the JS of an application (11 kinds of work: objects, closures, strings, JSON, regular expressions, sort,
Map, typed arrays, recursion, Proxy, a virtual DOM) 1075 to 1090 ms against 373 (2.9 times; objects 4.4 times,
closures 6.2, Proxy 5.3, JSON 1.5, strings 1.4); MilkDrop's engine, a frame median / p90 / max 3.5 / 13.2 / 21 ms
against 1.35 / 4.8 / 7.7, presets under 8.3 ms 45 of 59 against 59 of 59; Onde's heaviest preset 39 to 40 frames a
second against 77. A page of Onde costs about the same: most of it is the DOM, the styles and the layout, native
in both. On a Mac without JIT, 2462 ms against 635; with their JIT, 300 against 243.

Onde on a Mac with the JIT (2026-12-16, `tools/v8/onde`: `bench.py <engine> all` and `report.py`): V8 5 to 15%
ahead at the start (to the records on screen 369 against 337 ms), a third ahead on what Vue does for a page, the
same processor while music plays, peak memory 399 against 369 MB. The first visit of the page that imports
three.js kept the loop 92 ms against 42 (the page settled as soon for both). Without a JIT, three.js four times
faster on V8.
## The lifetime model

A native object is ordinary C++. Its JS object (the wrapper) is bound to a **cell**, a small object of the C++
heap of V8 (cppgc, `v8::Object::Wrappable`): the cell's `Trace()` calls the `jsTrace()` of the native object,
and its destructor deletes it (`Binding/ClassMapper.h`, `JSCell`). `m_Instance` (`JSInstancePtr`) is a weak
persistent to the cell, with the reference to the wrapper: it reads as null between the collection and the
destructor, so native code reached without going through JS (a message, a callback of the loop) checks it.
`root()` is a strong persistent to the cell. A native object deleted by hand empties its cell. At shutdown
cppgc runs every destructor.

The heap of cppgc is marked incrementally, on the thread of the isolate only
(`MarkingType::kIncremental`): with the default, `jsTrace()` ran on the marker threads, and the native objects
aren't written to be read by another thread.

- What JS is given of a canvas it didn't give itself (its parent, its siblings, its children, a canvas found by
  its id or its number, the target of a touch or a drag) is `JSCanvas::LiveObject()`: the weak `m_Instance` of its
  JSCanvas (`CanvasHandler::m_JsCanvas`), empty from the collection that found the object dead. `m_JsObj` (a
  `TracedReference`) still has the object until the C++ heap is swept, so giving it to JS gave a dead object: a
  crash after a natural collection (a forced `gc()` sweeps at once and hides it), until 2026-12-20
  (`Canvas.getParent() of a parent found dead` in Canvas.js).
- `JSImage`: a new `src` cancels what the one before was loading (`cancelLoad()`: its stream, its messages, the
  bytes not decoded yet); the stream whose last event came is released before the event is fired
  (`endStream()`), whose listener can set another `src`. An error unroots the Image.

## Rules for the code using V8

- Include `Binding/JSApi.h`, never `<v8.h>` alone: it has the names the bindings use (`JSCallArgs`, `JSRval`,
  `JSHeap`, `JSPersistent`, `JSAutoByteString`, `JS_FN`, `JSFunctionSpec`, `JSPropertySpec`).
- **Handles**: a `v8::Local` lives in a `HandleScope`. A native has the one of its call; a callback of the loop
  has the one of its turn (libapenetwork calls `ape->turn.begin` and `end` around what a turn runs, where
  nidium opens and closes a scope); a native that loops and makes handles at each step opens its own scope
  in the loop. An empty `Local` given to V8 crashes it (where SpiderMonkey had `undefined`): a `v8::Local<v8::Value>`
  that may be read before it's set is initialized with `v8::Undefined(cx)`, and `JSUtils::CallFunctionValue()`
  fills the arguments it's given empty.
- **The tasks of V8** (the steps and the end of a collection, `FinalizationRegistry`, the timeout of
  `Atomics.waitAsync()`, the memory reducer) are posted to a platform and run on the thread of the isolate when
  it's asked: at the end of each turn of the loop (`NidiumJS::RunPlatformTasks()`, then the jobs of the promises
  they settled, `JSAutoEntry::RunJobs()`). The platform V8 has is `LoopPlatform` (`Binding/LoopPlatform.*`, the
  default one of libplatform inside, given to `PumpMessageLoop()`): a task posted for an isolate that has a loop
  wakes it up (`APE_loop_wakeup()`, from any thread), a delayed one arms a timer at its time (`armDelayed()`). Before
  (2026-12-19), a task waited for something else to make the loop turn (up to the 1 s tick of an idle
  application), and the jobs of a promise a task settled waited for the next call into JS: a `waitAsync()` of an
  idle server never resolved. `JS_async.js` checks it. A `Thread` has no loop: its tasks run as before.
- **Calls from C++ to JS go through `JSUtils::CallFunction*()`** (or need a `JSAutoEntry` on the stack): once the
  outermost one returns, the jobs of the promises run (`PerformMicrotaskCheckpoint()`). An exception nobody
  caught goes to the message listener when the depth of calls is back to zero (`JSUtils::ReportUncaught()`,
  then `_onuncaught` or the console). A native that calls a function it was given before it returns (the
  `importer` of `tree.addSheet()`) calls it with `v8::Function::Call()`, so that what it throws is thrown by
  the native.
- **Exceptions**: a native throws (`JSUtils::ReportError()`, `JSGlobal::ThrowDOMException()`) and returns false;
  a call into JS gives an empty `MaybeLocal` when it threw. There is no exception that waits to be looked at:
  what is thrown while nothing would catch it (no native called by a trampoline, no `JSAutoCatch`, no JS on
  the stack) is reported at once (`JSUtils::Throw()`). The trampolines (`JSNativeCall`, `ClassMapper`) open a
  `JSNativeScope`: what a native they call throws goes to its caller, also with no JS under it (a native given
  to `promise.then()` rejects), and in debug builds a native that returns false without throwing (JS would get
  `undefined`, silently) stops the process. A `JSAutoCatch` is a `TryCatch` (what checking the pending
  exception and clearing it was). A native that returns a promise
  catches what its conversions throw with a `JSAutoCatch` and rejects with it (`JSAudio_ReturnRejected()`,
  `ReturnRejected()` of WebGPU).
- **What C++ keeps of JS**: a native object never keeps a `v8::Local`. A `JSHeap<T>` (a `TracedReference`) that it
  visits in `jsTrace()` (`x.trace(trc)`), or a `JSPersistent<T>` (a `Global`: a root). Nothing to do when an object
  moves. The address of a JS object is never a key (`GetIdentityHash()`, or a handle).
- **A `JSHeap` is set once its object has its cell**, or with nothing allocated in between: `CreateObject(cx, native)` first, then
  `native->m_X = object`; in a `Constructor()`, last. Until then nothing traces it, and a full collection frees it (reading it is then a crash:
  `DisplayTree.root`, one start in a few with `--gc-interval=2000`, until 2026-12-24. The first object of its kind is what
  allocates in the old generation, a loop that makes the same one again never showed it).
- **A class with a `JSHeap` and no `jsTrace()` has a bug**, not a missing feature: the reference is never visited,
  so a collection takes its node, and `reset()` then hits one that isn't in use (`node->is_in_use()`, which only a
  Debug V8 checks). `JSWindow` was one -- `m_DraggedFiles`, the files that are over the window while they are
  dragged, from `dragBegin()` to `dragEnd()`. It was never seen because a drag of the Finder lasts a moment and
  macOS was the only platform that had one; a drop made from a test (`window.dropFiles()`) under
  `--gc-interval=200` aborts on it every time (2026-12-31). Worth asking of a class that has one: `git grep -n
  "JSHeap" -- src/Binding` against the classes that declare `jsTrace`.
- A native object that keeps the JS object of another one alive (a node of a tree and its parent) can't trace
  `m_Instance`, which is weak: a class that says so (`kTracedByOthers`) keeps a `JSHeap` of its own object,
  which its cell traces, and the others call `native->traceInstance(trc)` (`JSDisplayNode`). A canvas has
  `CanvasHandler::m_JsObj`, traced by its parent and by its context.
- **A link between native objects needs a barrier**: V8 marks while JS runs and doesn't trace again a cell it
  traced, so a child linked to an already traced parent, with no other reference, would be collected while the
  tree still has it (SpiderMonkey marked what was reachable when it started, V8 needs to be told). Setting a
  `JSHeap` tells it; a plain C++ link calls `nativeLinked()` on the object whose `jsTrace()` follows it (a Steele
  barrier on its cell: `JSCanvas` add and insert, `JSDisplayNode` on both ends). `Canvas.js` checks it under
  `--stress-incremental-marking`.
- A cell is wrapped with nidium's tag (`JSCell::kTag`): `Unwrap()` gives null for an object a module wrapped
  with another tag (where V8 compresses its pointers: not on iOS, where only the internal field tells).
- **Destructors** run when cppgc sweeps, on the thread of the isolate, in any order: they use no JS and no other
  native object (one that keeps a plain pointer to another native object is told when that one goes, as
  the objects of WebGL and their context).
- A constructor that roots its object (a server that listens, a request already sent) sets `m_Instance` itself
  first: `AssociateObject()`, which runs after it, keeps that root.
- **Strings** for the engine are UTF-8: `JSAutoByteString` is UTF-8 (`encodeLatin1()` for binary strings only),
  `JSUtils::NewString()` for text coming from the system.
- **Threads**: an isolate per thread, independent (a `Thread`, the thread of the audio: an isolate the thread
  makes and enters for good, whose natives open a `HandleScope`, `JS_AUDIO_THREAD_PROLOGUE()`). Make one with
  `NidiumJS::CreateJSContext()`, move values with `JSTransferable` or `JSUtils::WriteStructuredClone()`. A
  class is a template of its isolate: an object is made from a class that was registered in the isolate that
  asks (the audio thread registers what its nodes make, `JSAudioNodeBuffers`).
- The contents of an `ArrayBuffer` can't be taken from it: what keeps them keeps the backing store, and the
  buffer is detached. A mapped range of WebGPU is a backing store with a deleter.
- V8 is told what the pixels of the contexts of the canvases (2D: what has a surface, not a recording; WebGL:
  the drawing buffer; WebGPU: its two textures) and of the images weigh (`v8::ExternalMemoryAccounter`,
  `CanvasContext::setPixelBytes()`, `JSImage::countPixels()`): it collects them when they weigh, as it collects
  anything. The limits of its heap are made from the memory of the device (`ConfigureDefaults()`).
- The nodes of the display tree, the canvases (boxes) and the texts are told too (`Graphics/NodeMemory.h`): 0.9, 2.6 and 7 KB,
  where the JS object is small. Without it V8 kept hundreds of MB of dropped elements (replacing 500 fields, buttons and
  texts at each frame: a peak of 850 MB instead of 1000, and a third of the small allocations, 2026-12-23). They are counted
  when made and deleted, and told at the start of a frame or by `createElement()` and `createText()` after 1 MB: telling V8
  can start a collection, so never where native code holds a node.
- `NidiumJS::maybeGC()` is called by the loop: while JS runs, a memory pressure notification every 10 seconds,
  for what V8 isn't told about (the buffers and textures of WebGL and WebGPU, sockets: an `HTTP` object closes its
  connection when it's collected, which a test of `HTTPClient.js` checks within 20 s), and one more after 10 s
  without JS. That notification is the only way of the API to start a collection, and it's one that reduces
  the memory: it was every 3 s, 7 of them in 20 s of MilkDrop, 1 now (2026-12-19). `gc()` (a warning of the
  system on iOS) is a low memory notification, several collections at once.
- Event listeners aren't roots: they are traced by their target (`ClassMapperWithEvents::traceEvents()`), so a
  target nobody references is collected with its listeners. One that waits for something calls `root()`.
- Modules: V8 links a graph in one call and can't wait for a file, so the loader fetches the whole graph first,
  then links and evaluates.

## Differences for the applications

Since SpiderMonkey: a function inside a cloned object throws (the function itself is still cloned, for a
`Thread`); the text of the error messages and of `error.stack`; `DebuggerCompartment` and the `debugger` option of
`VM.run()` are gone; `--strict` is a prefix of the script; `ctypes` is a subset over libffi (an array is a typed
array with `address()`, an integer of 64 bits a number, a number that doesn't fit its type wraps), none on iOS.

## The debug V8 and its stress flags

After changing bindings, run the tests with the debug V8, which checks the use of its API (a handle without a
scope, the wrong isolate, the wrong thread) and verifies its heap, and force collections with its flags:

```sh
cmake --preset debug -DNIDIUM_SERVER_NO_FORK=ON && cmake --build --preset debug
NIDIUM_V8_FLAGS="--gc-interval=200" ../../bin-debug/nidium-server unittests.js ...
# also --stress-compaction, --stress-incremental-marking --verify-heap, --stress-scavenge=50
```

The preset names no compiler: on Linux everything is built with clang (`tools/ci/linux-env.sh` exports
`CC=clang CXX=clang++`), and a configure without them in the environment takes the `cc` and `c++` of the system,
gcc again since 2026-12-30 (`notes/build.md`) -- `src/Binding/JSThread.cpp:208` then doesn't compile. Give them
to the preset: `-DCMAKE_C_COMPILER=/usr/bin/clang -DCMAKE_CXX_COMPILER=/usr/bin/clang++`.

Run on Debian 13 (x86_64, clang 19, Mesa 25.0.7) on 2026-12-30, the first one written down on Linux and the
first anywhere with its counts: `Display` 23/23 on its own and under each flag above, the server 316/316 plain
and with `--gc-interval=200`, the frontend 654 of 657 (the three of `notes/tests.md`, the same assertions as the
release build) and `tests/dom/run.sh reload` 1/1. Nothing aborted: no `Assertion ... failed`, no "a native
returned false without throwing" (`src/Binding/JSApi.h:585`, which only a Debug build compiles), no fatal error
of V8. `--stress-incremental-marking --verify-heap` takes 68 s where the suite takes 12; the whole set is five
minutes. Building it is the cost: V8 again, an hour of its own on 40 cores (`build/deps/v8/out/debug`, 1.18 GB
for `libv8_monolith.a`, mostly the `*-tq-csa.cc` of Torque at 272 MB of compiler each), then three minutes for
the rest and 46 seconds for nidium.
