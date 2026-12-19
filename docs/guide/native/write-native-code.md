---
title: Write native code
---

# Write native code

An application can call functions written in C, C++, Rust or Swift, and the ones of the libraries of the system. There
is no binding to write and nidium isn't rebuilt: `ctypes`, a global of nidium, opens a shared library and gives its
functions to JavaScript.

- [Your first function](#your-first-function)
- [Giving it data](#giving-it-data)
- [In another language](#in-another-language)
- [Calling the system](#calling-the-system)
- [Where to put the library](#where-to-put-the-library)
- [When something is wrong](#when-something-is-wrong)
- [What it costs](#what-it-costs)
- [With or without ctypes](#with-or-without-ctypes)

Use it for what JavaScript can't do, or not fast enough: a codec, a database, some hardware, a feature of the system, a
computation on many numbers.

## Your first function

`hello.c`:

```c
int add(int a, int b)
{
    return a + b;
}
```

Build it as a shared library, next to the NML file of the application:

```sh
cc -O2 -shared -fPIC -o libhello.dylib hello.c      # macOS
cc -O2 -shared -fPIC -o libhello.so hello.c         # Linux
```

Then open it, declare the function as it is in C, and call it:

```js
const lib = ctypes.open(`${process.cwd()}libhello.dylib`);

const add = lib.declare(
    "add",                        // its name
    ctypes.default_abi,
    ctypes.int,                   // what it returns
    ctypes.int, ctypes.int        // its arguments
);

add(2, 3);      // 5
```

`process.cwd()` is the directory of the application, with its last `/`.

That's all there is to it. **The declaration has to be right**: nothing can check it against the library. A wrong one
gives wrong values, or crashes the application.

## Giving it data

A typed array is given without a copy: the function reads and writes its memory. This one makes a picture brighter:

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

Give the size too, always: C doesn't know it, and writes past the end without a word.

Texts, pointers and memory are in [Types and memory](types-and-memory.md).

## In another language

Any language that can export a C function works. In JavaScript nothing changes.

**C++**: `extern "C"` keeps the name of the function as it is. Catch the exceptions: one that gets out ends the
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

**Rust**: a crate of the type `cdylib`.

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
const mac = ctypes.open(`${process.cwd()}libmac.dylib`);
const isDark = mac.declare("is_dark", ctypes.default_abi, ctypes.bool);

document.documentElement.classList.toggle("dark", isDark());
```

## Calling the system

The libraries of the system open by their name. Nothing to compile:

```js
import OS from "OS";

const libc = ctypes.open(OS.platform == "mac" ? "libSystem.dylib" : "libc.so.6");
const getpid = libc.declare("getpid", ctypes.default_abi, ctypes.int);

console.log(getpid());
```

Random bytes for a secret, as there is no `crypto.getRandomValues()`:

```js
// macOS. On Linux it's getrandom(bytes, size, 0), with one more argument and a ssize_t as result
const fill = libc.declare("arc4random_buf", ctypes.default_abi, ctypes.void_t, ctypes.voidptr_t, ctypes.size_t);

const bytes = new Uint8Array(16);
fill(bytes, bytes.length);
```

## Where to put the library

Next to the NML file, and open it with its whole path, made from `process.cwd()`. **A relative path isn't enough**: it's
relative to the directory nidium was started from, which is another one when the user opens the application.

A name alone (`"libsqlite3.dylib"`) is looked for in the system.

A library is made for one system and one processor. An application for several of them has several files:

```js
const file = OS.platform == "mac" ? "libhello.dylib" : "libhello.so";
const lib = ctypes.open(process.cwd() + file);
```

On macOS, `cc -arch arm64 -arch x86_64` puts both processors in the same file.

With [Vite](../getting-started/vite.md), put the library in the `public` directory of the project: Vite copies it next
to the NML file it writes.

## When something is wrong

| What you see | Why |
|---|---|
| `ctypes: couldn't open library …` | The file isn't there, or is for another processor. The message says what the system answered |
| `ctypes: … has no function named …` | Another name. In C++ `extern "C"` is missing, in Rust `#[no_mangle]`. `nm -gU lib.dylib` lists the names |
| `ctypes: the argument 1 of f() is not a pointer` | A pointer takes a typed array, an `ArrayBuffer`, a `DataView`, `null`, a pointer a function returned, and a string for a `char *` only |
| `ctypes: f() takes 2 arguments` | All of them have to be given, and no more |
| A wrong number, or the application crashes | The declaration isn't the one of the function, a size is wrong, or a pointer isn't valid anymore |

Numbers aren't checked: `2.5` given for an `int` is 2, and a number too big for its type wraps, as a cast of C does.

For a crash, run nidium in a debugger: `lldb -- nidium.app/Contents/MacOS/nidium app/index.nml`, then `run`, and `bt`
once it stopped. It says more when the library was built with `-g`. Testing the library alone first, with a small C
program, saves most of them.

A library has all the rights of the application. Only open the ones you trust.

## What it costs

A call with numbers takes about 30 nanoseconds, one with a short text about 45 (the text is copied), one with a typed
array about 100 (measured on an Apple Silicon Mac, December 2026).

So calls are cheap, but not free: give a whole array to a function, rather than its values one by one.

The call lasts as long as the function, and **the application waits**: no frame is drawn meanwhile. What takes more
than a few milliseconds goes to a thread of the library: see [Callbacks and
threads](callbacks-and-threads.md#long-work).

## With or without ctypes

`ctypes` calls functions whose arguments and result are numbers and pointers. A function that takes or returns a
structure by value, one that calls you back (a function given to C), or one with a variable number of arguments
(`printf`) needs a small C function of your own in front of it, or a native module.

A [native module](native-modules.md) is made with the headers of nidium: it can give classes and events to
JavaScript, and it's linked into the application, which is the only way to have native code on iOS (there is no
`ctypes` there). But it's C++ that has to be built again for each version of nidium.

Start with `ctypes`: your library stays an ordinary one, that other programs can use and that you can test alone.

Every type and every function is in the [reference of `ctypes`](../../api/ctypes.md).
