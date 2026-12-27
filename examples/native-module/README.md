# A native module

What an application copies to start a native module of its own: the module `greeter`, C++ that JavaScript calls
(`greeter.cpp`), which calls a function of C (`shout.c`) and one of Rust (`rust/`). How it works is in
[Native modules](../../docs/guide/native/native-modules.md).

```js
import { greet, words } from "greeter";

greet("Zoé");                 // "Hello, Zoé"
greet("Zoé", true);           // "HELLO, ZOé" (C)
words("one two three");       // 3 (Rust : macOS and iOS)
```

**In an application for iOS**: copy this directory to `native/greeter/` in the directory of the application, and
build it with `NIDIUM_APP` ([An application for iOS](../../docs/guide/getting-started/ios.md)): it's linked into it.

**In the frontend of the desktop**: `cmake --preset release -DNIDIUM_MODULES=$PWD/examples/native-module`.

Rename it: the name of `nidium_module()` in `CMakeLists.txt` and the one of `NIDIUM_JS_MODULE()` in `greeter.cpp`
are what JavaScript imports, and have to be the same. A crate of Rust is only linked on macOS and iOS: nidium can't
link a second library of Rust on Linux yet. Without Rust, remove `rust/` and what `CMakeLists.txt` says of it.

A larger one, a whole library with classes and a callback: [`examples/box3d`](../box3d/README.md),
and [`examples/box2d`](../box2d/README.md).

Tried on 2026-12-19: on macOS in the frontend, and on iOS in an application's `native/`.
