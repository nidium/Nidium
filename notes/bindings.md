# Bindings and the JS engine

## Exposing a class (`src/Binding`)

`src/Binding`: everything exposed to JS. `NidiumJS` owns the runtime. A class is exposed with `ClassMapper<T>`
(`ClassMapperWithEvents<T>` for event targets): declare with `NIDIUM_DECL_JSCALL(foo)`, implement `JS_foo()`, list it with
`CLASSMAPPER_FN`.

A method that only needs its arguments is a typed native (`Binding/JSArgs.h`): declare it with C++ parameters
(`void JS_drawArrays(GLenum mode, GLint first, GLsizei count)`) and list it with `CLASSMAPPER_FN_TYPED(cls, drawArrays)`.
The arguments are converted from the types of the parameters: numbers, `bool`, `JS::HandleString/Object/Value`,
`Foo &` for a native object that must be given and `Foo *` when null is accepted ("Invalid argument" otherwise),
`std::optional<>` for the last arguments that can be left out, and `JSContext *` first if needed. What it returns
is the result (a null `JSObject *`/`JSString *` with a pending exception fails the call).

The other natives convert with `ConvertArgs(cx, args, required, &a, &b...)`, also chosen by the type of each
variable (a `JS::Rooted` for strings, objects and values); what isn't given is left untouched.

## ES modules

ES modules are loaded by `JSModuleLoader` (the load hook of the engine, used by static imports and `import()`):
a module is known by the location `Core::Path` gives, files are read at once when their scheme allows it and through
the messages of their `Stream` otherwise (each file once, every import of it waits in its `Fetch`). The file given
to the server (whatever its extension), `preload.js` and the `<script type="module">` of `<assets>` are main modules
(`NidiumJS::LoadModule*()`); the errors nobody handles are reported like any unhandled rejection.

**There is no `require()` and no CommonJS** (removed in December 2026): a CommonJS file is read as a module, where
`module` doesn't exist, and a CommonJS package of npm (React) goes through a bundler (Vite, see [applications.md](applications.md)). Plain names
are first the native modules of nidium (`JSModuleLoader::RegisterNative()`: `OS`, `VM`, `DB`): the object a
module makes is the default export, and each of its own properties, the methods included, a named export
(`import OS, { platform } from "OS"`, `loadNative()`). Then packages (`modules`, `node_modules`, `package.json`:
`exports` with the `nidium`, `browser`, `import`, `module` and `default` conditions, `module`, `main`), then the
directories of `NIDIUM_MODULE_PATH`. A shared library (`.dylib`, `.so`, `NIDIUM_JS_REGISTER_MODULE()`) is
imported by its path. A native module linked into the application (`Binding/NativeModule.h`:
`NIDIUM_JS_MODULE(name, register)`, built by `nidium_module()` with `NIDIUM_LINKED_MODULE`, 2026-12-18) registers its
name before `main()` (`JSModuleLoader::RegisterLinked()`, a registry made when it's first asked for, so the order of
the static initializers doesn't matter) and is imported by it, after nidium's own (`nidium:<name>`, `MakeLinked()`:
`register` fills a plain object, once per context: kept on the global, `__nidiumLinkedModules`, so that `import` and
`nativeModule()` give the same object and a class is exposed once). A second module of a name is left out, and said on
the console; the name of `NIDIUM_JS_MODULE()` is checked against the one of `nidium_module()` (`NIDIUM_MODULE_NAME`,
a `static_assert`). Where nothing can be imported (a `Thread`, the thread of the
audio) the global `nativeModule(name)` gives the same (`DefineNativeModule()`, in the three kinds of context of the frontend;
nidium-server links no module and has none). A typed array is given to C with `JSUtils::WithTypedArray<T>()` (its
memory and its length, with no collection possible while the function has it; the error is thrown after). The
same source built as a shared library is the `NIDIUM_JS_REGISTER_MODULE()` of before. See
`docs/guide/native/native-modules.md`. `load()` still runs a classic script in the global scope. See
`docs/guide/system/modules.md`. Only the main context has a loader: `import()` is rejected in a `Thread`.

## SpiderMonkey

`tools/mozjs/fetch.sh` extracts the JS engine from the sources of Firefox ESR, `tools/mozjs/build.sh` builds it with `mach`.
`build.sh` first runs `tools/mozjs/icudata.sh`, which builds the data of ICU with the languages nidium keeps (see the
size of the executables, in [release.md](release.md)): that takes the sources of the data (`intl/icu/source/data`, 100 MB) and the makefiles
of the tests of ICU, which its configure reads.
To update it: change `MOZJS_VERSION` and `MOZJS_SHA256` in `cmake/Dependencies.cmake`.

## Rules for the code using SpiderMonkey

- Include `Binding/JSApi.h`, never `<jsapi.h>`.
- **Calls from C++ to JS go through `JSUtils::CallFunction*()`** (or need a `JSAutoEntry` on the stack). Once the outermost
  one returns, uncaught exceptions are reported and the jobs of the Promises are executed. The engine does neither by itself.
  The exception: a native that calls a function it was given before it returns (the `importer` of
  `tree.addSheet()`) calls `JS_CallFunctionValue()`, so that what the function throws is thrown by the native.
  Through `JSUtils`, such a call made from a job of a promise (after an `await`) is the outermost one: the
  exception was reported and the native failed without one.
- Objects have no private pointer: `JSUtils::GetPrivate()` uses the first reserved slot, so the slots of nidium are only
  accessible with `JSUtils::GetSlot()/SetSlot()` and are declared with `NIDIUM_JSCLASS_HAS_SLOTS(n)`.
- A `ClassMapper` deleted by the GC has a null `m_Instance`: check it in the destructors using the JS object. Destructors run
  during the GC: they can't use other JS objects, nor be postponed after it (their `JS::Heap` members would be dangling).
- A constructor that roots its object (a server that listens, a request already sent) sets `m_Instance` itself
  first: `AssociateObject()`, which runs after it, keeps that root (until 2026-12-15 it forgot it, `unroot()`
  then did nothing and every `WebSocket`, and every `HTTP` made with a callback, was kept for ever).
- `m_Instance` is a weak pointer (`JSInstancePtr`), the JS object owns the native one. It also reads as null between the
  time an incremental collection finds the object dead and the time its finalizer runs: native code reached without going
  through JS (a message, a callback of the loop) must check it. `fireJSEvent()` does. An object waiting for
  something calls `root()`, which avoids the question.
- JS objects move (compacting collections, nursery). A native object never keeps a `JSObject *` or a `JS::Value`: it uses a
  `JS::Heap` that it traces in `jsTrace()` (`NIDIUM_DECL_JSTRACER`, every class has the hook) or that is a root
  (`NidiumLocalContext::RootObjectUntilShutdown()`), and reads it with `get()` or a conversion, not `unbarrieredGet()`.
  The address of a JS object is never a key (the cache of prototypes uses the `JS::Realm`). `m_Instance` follows its
  object through `ClassMapper::JSObjectMoved()`; a class with a second copy of it overrides `jsObjectMoved()` (`JSCanvas`).
  The global of the current thread is `NidiumLocalContext::Get()->getMainGlobal()`.
- `JSAutoByteString` is UTF-8, like the `JS_ReportErrorUTF8()` arguments must be: the engine drops the error otherwise. Use
  `encodeLatin1()` for binary strings only, and `JSUtils::NewString()` for text coming from the system.
- A native returning `true` must not leave an exception pending: check the result of `JS_GetProperty()`, `JS::ToInt32()`, ...
- The contexts of the `Thread`s are children of the main one: `JSThread::StopAll()` must run before it's destroyed.
- A context belongs to a thread. Create it with `NidiumJS::CreateJSContext()`, move values with `JSTransferable` or
  `JSUtils::WriteStructuredClone()`. Even reading a `JS::Heap` of another thread is forbidden (`unbarrieredGet()`).
- Compile functions with `JSUtils::CompileFunction()`: the UTF-8 version of `JS::CompileFunction()` breaks non-ASCII text.
- The force-included `js-config.h` is generated by `build.sh` with defines missing from the one of mozilla. Without them
  nidium and SpiderMonkey disagree on the layout of some classes.
- `NidiumJS::maybeGC()` is called by the loop at each tick and starts a collection every 3s when some JS ran since the
  last one: the engine doesn't know the memory owned by the native objects (surfaces...), its heuristics alone would
  keep them for a long time. Collections of the main context are incremental: each call runs a slice of 2ms until it's
  done (also for the ones the engine starts); the other threads collect in one go. After 10s without any JS, one
  shrinking collection compacts the heap (it also discards the compiled code, so not while the application runs).
  The other collections keep the compiled code of the main realm (`setPreserveJitCode()` in
  `NidiumJS::CreateJSGlobal()`): without it the engine discards it, with what it learned of each script, at every
  collection that isn't started from JS, so every 3 seconds an application ran interpreted again until it was
  compiled again (a fifth of the processor of an application that changes its pages in a loop was the compiler;
  its pages came one and a half to four times sooner once the code was kept, on a Cortex-A72).
  `NIDIUM_NO_INCREMENTAL_GC=1` runs every collection in one go. Finalizers therefore run from the loop too, between
  two callbacks: one that makes a GL context current leaves it so, raw GL calls must select theirs first.
- Event listeners aren't roots: they are traced by their target (`ClassMapperWithEvents::traceEvents()`), so a target
  nobody references is collected with its listeners. One that waits for something calls `root()` until it's done.

## Differences for the applications since SpiderMonkey 45

Differences for the applications since SpiderMonkey 45: `--strict` forces the strict mode of the main script (it only enabled
more warnings), `window.quit()` is asynchronous, bound functions can't be given to a `Thread` or serialized, and the Mozilla
extensions of JS are gone (`for each`, array comprehensions, `toSource()`, ...). Native modules have to be ported and rebuilt.

## The debug engine and `JS_GC_ZEAL`

After changing bindings, run the tests with the debug engine, it detects most of the misuses of the API (wrong thread, wrong
compartment, missing roots). `JS_GC_ZEAL` forces collections:

```sh
cmake --preset debug -DNIDIUM_SERVER_NO_FORK=ON && cmake --build --preset debug
JS_GC_ZEAL=2,200 ../../bin-debug/nidium-server unittests.js ...     # also 7,10 (nursery), 10,200 (incremental), 14,50 (compacting)
```
