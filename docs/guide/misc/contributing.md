---
title: Contributing
description: "Contributing to nidium"
---

# Contributing

>Warning: nidium is under heavy development. Its goal is to let developers build cross-platform applications with JavaScript, and contributions are welcome.

There are several ways to help:

- With **C/C++**: port nidium to a new platform, fix bugs or add features.
- With **JavaScript**: improve the [DOM](https://github.com/nidium/Nidium/tree/master/src/Embed/dom) so that it supports more of the well-known JavaScript libraries, or build applications and libraries for nidium.
- With **Python**: work on the build and documentation tools.
- Review and improve the [documentation](https://github.com/nidium/Nidium/tree/master/docs).
- Test nidium on your computer and devices, and report bugs.
- Tell others about nidium, on social networks or on a blog.

If you want to contribute, open an issue on [GitHub](https://github.com/nidium/Nidium/issues) so that we can help you get started.

## Overview of nidium projects

- **nidium**: Runs graphical applications written in JavaScript. Its APIs include Canvas, WebGL, Audio, Timers, Sockets, Threading, Files...
- **libnidiumcore**: A library for V8 embedders with all of nidium's core features (Timers, Sockets, Threading,
  Files)
- **libapenetwork**: A fast cross-platform async network library. nidium uses it as its main event loop.

## Building nidium

To build nidium you need about 4GB of disk space. A build from scratch takes from 5 minutes to an hour, depending on the speed of your computer.

See the [building guide](building.md) for the dependencies of each system.

```bash
$ git clone --recursive https://github.com/nidium/Nidium.git
$ cd Nidium
$ cmake --preset debug
$ cmake --build --preset debug
$ ./bin-debug/nidium.app/Contents/MacOS/nidium
```

The main presets:

- `release`: Optimized build. The executables are in `bin/`.
- `debug`: Builds nidium (and V8, with its API checks) in debug mode. The executables are in `bin-debug/`. Always use this preset when you work on nidium: it helps you catch errors sooner.
> Note: debug builds are bigger and slower.

To run the tests:

```bash
$ cd bin && ./nidium.app/Contents/MacOS/nidium ../tests/jsunittest/unittests.nml --frontend
$ tests/dom/run.sh interact      # the DOM, from the root: see tests/dom/README.md
```

The network tests need the server in `tests/tests-server` (see its README).

The other presets (`server`, `sanitize`, `sanitize-frontend`, `ios-sim`, `ios`) are listed in the repository's `README.md`.


You can pass options to the build (`cmake --preset debug -DNIDIUM_ASAN=ON`). The most useful options are:

- `NIDIUM_ASAN`: Enables clang's address sanitizer.
- `NIDIUM_UNIT_TESTS`: Builds the C++ unit tests.
- `NIDIUM_EMBED`: Packs the JavaScript files of `src/Embed/` into the executable.

## nidium directory structure
<table>
    <tr>
        <td>Directory</td>
        <td>Usage</td>
    </tr>
    <tr>
          <td><code>bin/</code></td>
         <td>nidium executable</td>
    </tr>
    <tr>
          <td><code>build/</code></td>
         <td>Build directories (one for each preset) and third-party libraries (<code>build/deps/</code>), downloaded and built by cmake when it configures the build.</td>
    </tr>
    <tr>
          <td><code>docs/</code></td>
         <td>This documentation, in markdown: the guides and the JavaScript API reference (<code>tools/check_docs.py</code> checks that the reference and the engine agree)</td>
    </tr>
    <tr>
          <td><code>cmake/</code></td>
         <td>The third-party libraries and their versions (<code>Dependencies.cmake</code>), and build files for those that are built with ours. nidium's own build files are <code>CMakeLists.txt</code> and <code>src/CMakeLists.txt</code>.</td>
    </tr>
    <tr>
          <td><code>patch/</code></td>
         <td>Patches for third-party libraries.</td>
    </tr>
    <tr>
          <td><code>resources/</code></td>
         <td>Icons and OS-specific resources.</td>
    </tr>
<tr>
        <td><code>src</code></td>
        <td><b>nidium source code</b></td>
    </tr>
    <tr>
          <td><code>src/AV/</code></td>
         <td>Audio and video framework</td>
    </tr>
    <tr>
          <td><code>src/Binding/</code></td>
         <td>JavaScript bindings</td>
    </tr>
    <tr>
          <td><code>src/Core/</code></td>
         <td>Various base helpers (Path, Args, DB, SharedMessages, TaskManager, Context)</td>
    </tr>
    <tr>
          <td><code>src/Embed/</code></td>
         <td>JavaScript files bundled with nidium: the standard DOM (<code>dom/</code>, ES modules) and additions to native JS classes.</td>
    </tr>
    <tr>
          <td><code>src/Frontend/</code></td>
         <td>Application code (NML, Context, application entry point for each OS)</td>
    </tr>
    <tr>
          <td><code>src/Graphics/</code></td>
         <td>Drawing code: canvases (2D, WebGL, WebGPU), images, text, the display tree, Skia on Metal (macOS), Direct3D (Windows) or OpenGL</td>
    </tr>
     <tr>
          <td><code>src/IO/</code></td>
         <td>Input/output code (File, Stream)</td>
    </tr>
    <tr>
          <td><code>src/Interface/</code></td>
         <td>Specific implementation for each OS:
         <ul>
             <li>System: System directories, Notifications, Language.</li>
             <li>Interface: Window creation and interaction, Menu, File picker, Input handler</li>
             </ul>
        </td>
    </tr>
    <tr>
          <td><code>src/Net/</code></td>
         <td>Implementation of the HTTP and WebSocket protocols (client and server)</td>
    </tr>
    <tr>
          <td><code>src/libapenetwork/</code></td>
         <td>libapenetwork subrepo (event loop)</td>
    </tr>
    <tr>
          <td><code>tests/</code></td>
         <td><b>nidium unit tests</b></td>
    </tr>
    <tr>
          <td><code>tests/gunittest/</code></td>
         <td>Low-level tests in C++, based on the <a href="https://github.com/google/googletest">googletest</a> framework.</td>
    </tr>
    <tr>
          <td><code>tests/jsunittest/</code></td>
         <td>JavaScript unit tests for the nidium bindings.</td>
    </tr>
     <tr>
          <td><code>tests/tests-server/</code></td>
         <td>HTTP server used for network tests (Socket, HTTP, WebSocket). 
         There is no public server, so run your own: see the <a href="https://github.com/nidium/Nidium/blob/master/tests/tests-server/README.md">README.md</a> file in the directory.</td>
    </tr>
     <tr>
          <td><code>third-party/</code></td>
         <td>Third-party source code that is part of the repository.</td>
    </tr>
     <tr>
          <td><code>tools/</code></td>
         <td>nidium installer for each platform, and various tools</td>
    </tr>
</table>

## Coding practices

- nidium uses `C++20`. You can use the standard library, with one exception:
    - Don't use C++ streams.
- In C++ code, use `nullptr` for pointers. In C code, use `NULL`.
- Forward-declare classes in your header files instead of including them whenever possible.
- Don't put an `else` right after a return: it's unnecessary and adds a level of indentation.
- For logging, use the [nidium logging system](../internals/logging.md).
- For JavaScript bindings, use [ClassMapper](../internals/classmapper.md).
- Rooting JavaScript objects and values can be tricky: read the [rooting guide](../internals/rooting.md) first.
- If you add a new feature, add unit tests and documentation too.

## Coding Style

Follow the style of the surrounding code, and the rules below. Code is read often, so keep it structured and
readable, and choose sensible names for variables, classes and functions.

- No tabs. No whitespace at the end of a line.
- Indentation is 4 spaces.
- Unix-style linebreaks (`\n`), not Windows-style (`\r\n`).
- Lines are 80 characters or less.
- Use K&R style for control structures, and for class and function declarations.
- The pointer star goes with the variable name, not the type: `Foo *foo = new Foo();`
- Use camelCase for variables, methods and functions:
    - `int myFunction();`
    - `ClassName::methodName();`
    - `int myVar = 0;`
- Use CamelCase for classes, member variables, static methods and namespaces:
    - `ClassName::StaticMethod`
    - `namespace Nidium`
- Use uppercase for macros and defines (e.g. `MY_MACRO`). You can use lowercase for function-like macros (e.g.
  `ndm_log()`).
- Prefixes:
    - `g_` for globals: `g_Global`
    - `m_` for member variables: `m_VariableName`
    - `k` for constants inside an enum: `enum HTTPMethod { kHTTPMethod_get }`
- Namespaces: nidium uses one namespace per directory in `src/`.
    - `using` statements are not allowed in header files, because they would pollute the global scope of the files that include them.
    - Don't indent code inside a namespace.

**Control structure style:**
```
if (...) {
} else if (...) {
} else {
}

// Short conditional statements may be written on one line if this enhances readability.
if (...) x = z;

// Use curly braces when the statement is on its own line
if (...) {
    x = z;
}

while (...) {
}

for (...; ...; ...) {
}

switch (...) {
  case 1: {
    // When you need to declare a variable in a switch, put the block in braces
    int var;
    break;
  }
  case 2:
    ...
    break;
  default:
    break;
}
```
**Class, Namespace, Function:**
```
namespace Nidium {

class MyClass : public A
{
public:
    MyClass(int var, int anotherVar)
        : m_Var(var), m_Var2(anotherVar)
    {
       ...
    }

    // Tiny constructors and destructors can be written on a single line.
    MyClass() { }

    // Tiny functions can be written in a single line.
    int myFunction() { return m_Var; }

    static int StaticMethod()
    {
        ...
    }
    
private:
    // Member variable are prefixed with m_
    int m_Var;
    int m_Var2 = 0; // Variable should be initialised when declared
};

} // namespace Nidium
```
**License block:**

The MIT license block goes at the top of each new file.

For C/C++/JavaScript:
```
/*
   Copyright 2026 Malloc SAS. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
```

For Python and Bash:
```
# Copyright 2026 Malloc SAS. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.
```
