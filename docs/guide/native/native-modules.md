---
title: Native modules
---

# Native modules

A native module is C++ code that provides functions and classes to JavaScript, like nidium's own modules (`DB`,
`VM`). It's compiled with nidium, for the same platform, **linked into the application**, and imported by name. On
a phone, this is how you ship native code with your application. iOS lets an application run only the code it was
signed with, so there is no `ctypes` there, and no library can be loaded. The same module can also be built as a
shared library on macOS and Linux.

Modules are linked when nidium is built, so you have to build nidium from its sources (see its `README.md`). A
downloaded nidium only loads modules [as shared libraries](#as-a-shared-library). Native modules were tried on
macOS and iOS (C++ modules, and one that wraps a Rust library), and on Linux (C++; a Rust one doesn't work there
yet). On Windows, a module can't be loaded as a shared library yet, and linking one into the application hasn't been
tried: use [`ctypes`](write-native-code.md) there.

- [A module](#a-module)
- [Building it into the application](#building-it-into-the-application)
- [Calling it](#calling-it)
- [Calling a library in Rust or C](#calling-a-library-in-rust-or-c)
- [With Vite and TypeScript](#with-vite-and-typescript)
- [On the threads of the audio and in a Thread](#on-the-threads-of-the-audio-and-in-a-thread)
- [Typed arrays](#typed-arrays)
- [As a shared library](#as-a-shared-library)
- [With or without a module](#with-or-without-a-module)

## A module

`greeter/greeter.cpp`:

```cpp
#include "Binding/NativeModule.h"
#include "Binding/JSUtils.h"

using namespace Nidium::Binding;

/* greet(name) : "Hello, name" */
static bool Greet(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> name = JSUtils::ToString(cx, args.get(0));

    if (name.IsEmpty()) {
        return false;
    }

    JSAutoByteString text(cx, name);
    std::string greeting = std::string("Hello, ") + (text.ptr() ? text.ptr() : "");
    v8::Local<v8::String> result = JSUtils::NewString(cx, greeting.c_str());

    if (result.IsEmpty()) {
        return false;
    }

    args.rval().setString(result);

    return true;
}

static const JSFunctionSpec functions[] = { JS_FN("greet", JSNativeCall<Greet>, 1, 0), JS_FS_END };

/* Called once in each context that imports the module, with the object it exports */
static bool Register(v8::Isolate *cx, v8::Local<v8::Object> exports)
{
    return JSUtils::DefineFunctions(cx, exports, functions);
}

NIDIUM_JS_MODULE("greeter", Register)
```

`NIDIUM_JS_MODULE(name, register)` names the module: the same name as in `CMakeLists.txt` below (the build stops
when they differ). `register` fills `exports` with the functions, values and classes JavaScript gets, once in each
context (the main one, a `Thread`, the audio thread). Classes are made with `ClassMapper`, like nidium's own. A
property can be imported by name only if its name is a valid identifier. The usual rules of native code in nidium
apply: the engine is V8, a `v8::Local` only lives in the `HandleScope` of the call (native code keeps a `JSHeap` it
traces, or a `JSPersistent`), strings are UTF-8, and a function that fails throws (`JSUtils::ReportError()`) and
returns `false`. A module can include nidium's core headers (`Binding/`, `Core/`, `IO/`, `Net/`), but not the
window's headers: on iOS it uses UIKit directly (`UIApplication.sharedApplication`).

`greeter/CMakeLists.txt`:

```cmake
nidium_module(greeter SOURCES greeter.cpp)
```

## Building it into the application

`NIDIUM_MODULES` lists the directories of the application's modules (separated by `;`):

```sh
cmake --preset ios -DNIDIUM_MODULES="$PWD/../myapp/greeter"
cmake --build --preset ios
```

Each one is built for the same target as nidium (iOS, the simulator, macOS, Linux), with nidium's headers and
options. It's linked whole into the application, and registers its name before the application starts. The
configure step lists them: `Native modules linked into nidium : nidium-module-greeter`.

`nidium_module(<name> SOURCES <files> [LIBRARIES <libraries>])`:

- `<name>` sets the name of the target, `nidium-module-<name>`. Use the name of the module.
- `SOURCES`: C, C++ or Objective-C++ files (`.mm`, for Apple's frameworks).
- `LIBRARIES`: the libraries the module calls: static libraries, frameworks (`"-framework Security"`), and the
  targets of `nidium_cargo_library()`.

An application built for iOS with `NIDIUM_APP` ([An application for iOS](../getting-started/ios.md)) needs none of
this: the modules in its `native/` directory are linked into it. You can start from `examples/native-module` in the
nidium repository: C++ code that calls a C function and a Rust one. `examples/box3d` is a larger one: it wraps a
whole library, the physics engine [Box3D](https://github.com/erincatto/box3d), which CMake downloads and builds with
the module. It has classes (`World`, `Body`, `Joint`), a callback, transforms written in a `Float32Array`, TypeScript
declarations, tests, and a demo drawn with WebGL. `examples/box2d` does the same with
[Box2D](https://github.com/erincatto/box2d): its demos are a car on a 2D canvas, and a page of the DOM whose elements fall.

The modules are linked into one executable: put what a module defines in a namespace without a name (or in one of its
own), because two classes with the same name in two modules would clash.

Native modules need CMake 3.27 or later. If two modules have the same name, the first one is kept and a message is
printed when the application starts.

## Calling it

```js
import greeter, { greet } from "greeter";

greet("you");            // "Hello, you"
greeter.greet("you");    // the same: what Register() filled is the default export
```

A native module is imported by its plain name, and comes before a package with the same name in `node_modules`, so
choose a name that none of your packages has. Importing a name that isn't linked fails
(`Cannot find the module "greeter"`); the error of `nativeModule("greeter")` lists the linked names.

## With Vite and TypeScript

Vite bundles everything an application imports. List your native modules in the options of [its
plugin](../getting-started/vite.md), so that they stay as imports for nidium:

```js
nidium({ nativeModules: ["greeter"] })
```

For TypeScript, declare the module's exports:

```ts
declare module "greeter" {
    export function greet(name: string): string;
}
declare function nativeModule(name: "greeter"): typeof import("greeter");
```

## Calling a library in Rust or C

The module is the link between JavaScript and the library: it declares its C functions and calls them.

```cpp
extern "C" int decoder_take(float *out, int max);
```

**Rust**: `nidium_cargo_library()` builds a crate as a static library for the target, whatever its `crate-type` (a
`cdylib` made for `ctypes` builds the same way). For iOS it uses the same rustup toolchain as the nidium build:
`rustup toolchain install <the version of rustc> --profile minimal --target aarch64-apple-ios --target aarch64-apple-ios-sim`,
which nidium's configure step asks for.

```cmake
nidium_cargo_library(decoder-rust
    MANIFEST ../decoder/Cargo.toml   # from this directory
    LIB decoder)                     # the name of the [lib] of the crate

nidium_module(decoder
    SOURCES decoder.cpp
    LIBRARIES decoder-rust "-framework Security")
```

Cargo runs at each build, and does nothing when nothing changed. It uses the crate's `Cargo.lock` as it is
(`--locked`). To list the other libraries it needs (the frameworks its crates use), run
`cargo rustc --lib --crate-type staticlib -- --print native-static-libs`. Some crates don't build for iOS (one that
reads the system's processes, for example): patch them with `[patch.crates-io]` in your `Cargo.toml`. The
application then contains the Rust standard library twice (nidium has one for its style engine): Apple's linker
keeps the first, and prints a warning (`duplicate symbol '_rust_eh_personality'`). On Linux the linker refuses it,
so `nidium_cargo_library()` stops there for now.

**C, C++, Objective-C**: link a static library (`LIBRARIES /path/to/libfoo.a`), or add its sources to the module's
`SOURCES`.

## On the threads of the audio and in a Thread

`import` only works in the main context. Elsewhere, `nativeModule(name)` returns the module's exports:

```js
const decoder = nativeModule("decoder");
```

An audio node that plays the samples of a library (a `custom-source`) runs its JavaScript on the audio thread, and
asks the library for each block from there:

```js
source.assignInit(function () {
    this.decoder = nativeModule("decoder");
    this.samples = new Float32Array(1024);
});
source.assignProcessor(function (frames) {
    const count = this.decoder.take(this.samples, 1024);
    // ...
});
```

`Register()` is then called on that thread, in that context: a function called from several threads has to be
thread-safe, like any native code. In each context, `nativeModule()` and `import` return the same object.

## Typed arrays

A typed array is passed to C without a copy: `JSUtils::WithTypedArray<T>()` calls a function with its memory and
its length (in elements), or throws when the value is something else. The function may not call the engine (nothing
may be collected while it has the pointer).

```cpp
extern "C" int decoder_take(float *out, int max);

/* take(out: Float32Array) : how many samples were written in |out| */
static bool Take(v8::Isolate *cx, JSCallArgs &args)
{
    return JSUtils::WithTypedArray<float>(cx, args.get(0), [&](float *out, size_t length) {
        args.rval().setInt32(decoder_take(out, static_cast<int>(length)));
    });
}
```

`T` is `float` (a `Float32Array`), `double`, `int32_t`, `uint32_t`, `int16_t`, `uint16_t`, `int8_t` or `uint8_t`.
Always pass the length of the array to the library, and never more: C writes past the end without any error.

## As a shared library

On macOS and Linux (not on Windows yet), the same module can be built as a shared library, which a nidium that wasn't
built with it imports by its path. `nidium_module()` has a target for it, `nidium-module-<name>-shared`, only built when
you ask for it. It writes the library next to the module's `CMakeLists.txt`:

```sh
cmake --preset release -DNIDIUM_MODULES="$PWD/../myapp/greeter"
cmake --build --preset release --target nidium-module-greeter-shared    # libgreeter.dylib, or libgreeter.so
```

```js
import { greet } from "./libgreeter.dylib";
```

Build it against the versions of nidium and V8 that will run it. With another build system, use their headers and
definitions, don't define `NIDIUM_LINKED_MODULE`, and don't link the libraries nidium already contains (on macOS:
`-undefined dynamic_lookup`). See
[Modules](../system/modules.md#shared-libraries).

## With or without a module

On the desktop, [`ctypes`](write-native-code.md) calls a library without anything to build: start with it. Use a
module for things `ctypes` can't do: iOS applications, classes and events, a library called on the audio thread
without the cost of `ctypes`, an application that ships its native code with it.
