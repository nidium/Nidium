---
title: Write native code
---

# Write native code

Your application can call functions written in C, C++, Rust or Swift, and those of the system libraries. You don't
have to write a binding or rebuild nidium: the `ctypes` global opens a shared library and lets JavaScript call its
functions.

- [Your first function](#your-first-function)
- [Giving it data](#giving-it-data)
- [In another language](#in-another-language)
- [Calling the system](#calling-the-system)
- [Where to put the library](#where-to-put-the-library)
- [When something is wrong](#when-something-is-wrong)
- [What it costs](#what-it-costs)
- [With or without ctypes](#with-or-without-ctypes)

Use it for things JavaScript can't do, or can't do fast enough: a codec, a database, some hardware, a system
feature, a computation on many numbers.

## Your first function

`hello.c`:

```c
int add(int a, int b)
{
    return a + b;
}
```

Build it as a shared library, next to the application's NML file:

```sh
cc -O2 -shared -fPIC -o libhello.dylib hello.c      # macOS
cc -O2 -shared -fPIC -o libhello.so hello.c         # Linux
cl /O2 /LD hello.c                                  # Windows: hello.dll
```

On Windows, only the functions declared with `__declspec(dllexport)` can be called.

Then open it, declare the function as it is in C, and call it:

```js
const lib = ctypes.open(`${process.cwd()}/libhello.dylib`);

const add = lib.declare(
    "add",                        // its name
    ctypes.default_abi,
    ctypes.int,                   // what it returns
    ctypes.int, ctypes.int        // its arguments
);

add(2, 3);      // 5
```

`process.cwd()` returns the application's directory, without a `/` at the end.

**The declaration has to be right**: nothing can check it against the library. A wrong declaration returns wrong
values, or crashes the application.

## Giving it data

A typed array is passed without a copy: the function reads and writes its memory. This function makes an image
brighter:

```c
#include <stdint.h>

void brighten(uint8_t *pixels, int size, int amount)
{
    for (int i = 0; i < size; i++) {
        if (i % 4 == 3) continue;                   // the alpha
        int value = pixels[i] + amount;
        pixels[i] = value > 255 ? 255 : value;
    }
}
```

```js
const brighten = lib.declare("brighten", ctypes.default_abi, ctypes.void_t,
                             ctypes.voidptr_t, ctypes.int, ctypes.int);

const image = ctx.getImageData(0, 0, canvas.width, canvas.height);
brighten(image.data, image.data.length, 40);
ctx.putImageData(image, 0, 0);
```

Always pass the size too: C doesn't know it, and writes past the end without any error.

[Types and memory](types-and-memory.md) covers texts, pointers and memory.

## In another language

Any language that can export a C function works. The JavaScript side stays the same.

**C++**: `extern "C"` keeps the function's name as it is. Catch the exceptions: an uncaught exception ends the
application.

```cpp
#include <numeric>

extern "C" double mean(const float *values, int count)
{
    return std::accumulate(values, values + count, 0.0) / count;
}
```

```sh
c++ -O2 -std=c++17 -shared -fPIC -o libstats.dylib stats.cpp
```

**Rust**: use a `cdylib` crate.

```rust
#[no_mangle]
pub extern "C" fn add(a: i32, b: i32) -> i32 {
    a + b
}
```

```sh
rustc -O --crate-type cdylib -o libhello.dylib lib.rs
```

With cargo, write `crate-type = ["cdylib"]` in the `[lib]` section of `Cargo.toml`.

**Swift**: `@_cdecl` gives a function its C name. JavaScript runs on the main thread, so AppKit can be used:

```swift
import AppKit

@_cdecl("set_badge")
public func setBadge(_ count: Int32) {
    NSApplication.shared.dockTile.badgeLabel = count > 0 ? String(count) : nil
}

@_cdecl("is_dark")
public func isDark() -> Bool {
    UserDefaults.standard.string(forKey: "AppleInterfaceStyle") == "Dark"
}
```

```sh
swiftc -O -emit-library -o libmac.dylib mac.swift
```

```js
const mac = ctypes.open(`${process.cwd()}/libmac.dylib`);
const isDark = mac.declare("is_dark", ctypes.default_abi, ctypes.bool);

document.documentElement.classList.toggle("dark", isDark());
```

## Calling the system

You can open the system libraries by name, with nothing to compile:

```js
import OS from "OS";

const libc = ctypes.open(OS.platform == "mac" ? "libSystem.dylib" : "libc.so.6");
const getpid = libc.declare("getpid", ctypes.default_abi, ctypes.int);

console.log(getpid());
```

On Windows, the functions of the system are in `kernel32.dll`, `user32.dll`... Those that take text exist in two versions:
declare the one whose name ends in `A`, which takes a `char *`.

```js
const kernel32 = ctypes.open("kernel32.dll");
const getpid = kernel32.declare("GetCurrentProcessId", ctypes.default_abi, ctypes.uint32_t);
```

## Where to put the library

Put it next to the NML file, and open it with its full path, built from `process.cwd()`. **A relative path isn't
enough**: it's relative to the directory nidium was started from, which is a different one when the user opens the
application.

With a name alone (`"libsqlite3.dylib"`), the library is looked up in the system (on Windows, next to `nidium.exe` too).

A library is made for one system and one processor. To support several of them, ship several files:

```js
const files = { mac: "libhello.dylib", windows: "hello.dll", linux: "libhello.so" };
const lib = ctypes.open(`${process.cwd()}/${files[OS.platform]}`);
```

On macOS, `cc -arch arm64 -arch x86_64` puts both processors in the same file.

With [Vite](../getting-started/vite.md), put the library in the project's `public` directory: Vite copies it next
to the NML file it writes.

## When something is wrong

| What you see | Why |
|---|---|
| `ctypes: couldn't open library …` | The file isn't there, or is for another processor. The message contains the system's error |
| `ctypes: … has no function named …` | The function has another name in the library. In C++ `extern "C"` is missing, in Rust `#[no_mangle]`, on Windows `__declspec(dllexport)`. `nm -gU lib.dylib` lists the names (`dumpbin /exports hello.dll` on Windows) |
| `ctypes: the argument 1 of f() is not a pointer` | For a pointer, pass a typed array, an `ArrayBuffer`, a `DataView`, `null`, or a pointer returned by a function. A string only works for a `char *` |
| `ctypes: f() takes 2 arguments` | Pass all of them, and no more |
| `ctypes: libffi isn't there` | On Linux: install your distribution's libffi package |
| A wrong number, or the application crashes | The declaration doesn't match the function, a size is wrong, or a pointer isn't valid anymore |

Numbers aren't checked: `2.5` passed as an `int` is 2, and a number too big for its type wraps, like a C cast.

For a crash, run nidium in a debugger: `lldb -- nidium.app/Contents/MacOS/nidium app/index.nml`, then `run`, and
`bt` once it stops. You get more details if the library was built with `-g`. Testing the library alone first, with
a small C program, avoids most crashes.

A library has all the rights of the application. Only open libraries you trust.

## What it costs

A call with numbers takes about 30 nanoseconds, one with a short text about 45 (the text is copied), one with a typed
array about 100 (measured on an Apple Silicon Mac, December 2026).

So calls are cheap, but not free: pass a whole array to a function, rather than its values one by one.

The call lasts as long as the function, and **the application waits**: no frame is drawn meanwhile. Work that takes
more than a few milliseconds should run on a thread of the library: see [Callbacks and
threads](callbacks-and-threads.md#long-work).

## With or without ctypes

`ctypes` calls functions whose arguments and result are numbers and pointers. Some functions need a small C
function that wraps them, or a native module: those that take or return a structure by value, call you back (a
function passed to C), or have a variable number of arguments (`printf`).

A [native module](native-modules.md) is built with nidium's headers. It can provide classes and events to
JavaScript, and it's linked into the application, which is the only way to have native code on iOS (there is no
`ctypes` there). But you write it in C++, and have to build it again for each version of nidium.

Start with `ctypes`: your library stays an ordinary library that other programs can use and that you can test
alone.

The [`ctypes` reference](../../api/ctypes.md) lists every type and every function.
