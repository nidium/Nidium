---
title: Contributing
description: "Contributing to nidium"
---

# Contributing

>Warning: **nidium** is currently under heavy development and we are looking for contributors to join our efforts. The main goal of nidium is to enable developers to build cross platform applications with JavaScript.

Depending on your skills, you can help in several areas:

- If you know **C/C++** by porting nidium to a new platform, fixing bugs or, adding new features.
- If you know **JavaScript** help us to improve the [DOM](https://github.com/nidium/Nidium/tree/master/src/Embed/dom) for supporting more well-known JavaScript libraries. You can also build awesome applications or libraries unleashing the power of nidium.
- If you know **Python** you can contribute to our build & documentation system
-  Review & improve our [documentation](https://github.com/nidium/Nidium/tree/master/docs)
- Test nidium on your computer/devices and report bugs.
- Spread the word about nidium : social network, blog, etc.

If you are interested in contributing to nidium, open an issue on [GitHub](https://github.com/nidium/Nidium/issues) so we can help you and give you insights.

## Overview of nidium projects

- **nidium** : It enables you to build graphical software with JavaScript. It exposes various API including Canvas, WebGL, Audio, Timers, Sockets, Threading, Files, ...
- **libnidiumcore**: A library for V8 embedders with all the core features of nidium (Timers, Sockets, Threading, Files)
- **libapenetwork**: A fast cross-platform async network library. This library is used as the main event loop of nidium.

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

The main presets :

- `release` : Optimized build, the executables are in `bin/`.
- `debug` : Build nidium (and V8, with the checks of its API) in debug mode, the executables are in `bin-debug/`. When developing nidium, you should always use this preset as it will help you to catch errors sooner.
> Note : debug builds result in increased binary size and reduced performance.

To run the tests:

```bash
$ cd bin && ./nidium.app/Contents/MacOS/nidium ../tests/jsunittest/unittests.nml --frontend
$ tests/dom/run.sh interact      # the DOM, from the root: see tests/dom/README.md
```

The network tests need the server of `tests/tests-server` (see its README).

The other presets (`server`, `sanitize`, `sanitize-frontend`, `ios-sim`, `ios`) are listed in the `README.md` of the repository.


The build accepts various options (`cmake --preset debug -DNIDIUM_ASAN=ON`). The most useful ones are:

- `NIDIUM_ASAN` : Enable clang address sanitizer.
- `NIDIUM_UNIT_TESTS` : Build the C++ unit-tests.
- `NIDIUM_EMBED` : Package the JavaScript files of `src/Embed/` in the executable.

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
         <td>This documentation, in markdown: the guides and the reference of the JavaScript API (<code>tools/check_docs.py</code> checks that the reference and the engine agree)</td>
    </tr>
    <tr>
          <td><code>cmake/</code></td>
         <td>The third-party libraries and their versions (<code>Dependencies.cmake</code>), and the build files of the ones that are built with our own. The build files of nidium are <code>CMakeLists.txt</code> and <code>src/CMakeLists.txt</code>.</td>
    </tr>
    <tr>
          <td><code>patch/</code></td>
         <td>Patches for third-party libraries.</td>
    </tr>
    <tr>
          <td><code>resources/</code></td>
         <td>Icons, OS-specific resources.</td>
    </tr>
<tr>
        <td><code>src</code></td>
        <td><b>Nidium source code</b></td>
    </tr>
    <tr>
          <td><code>src/AV/</code></td>
         <td>Audio & Video framework</td>
    </tr>
    <tr>
          <td><code>src/Binding/</code></td>
         <td>JavaScript Bindings</td>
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
         <td>Code related to the applications (NML, Context, Application entrypoint for each OS)</td>
    </tr>
    <tr>
          <td><code>src/Graphics/</code></td>
         <td>What draws: canvases (2D, WebGL, WebGPU), images, text, the display tree, Skia on Metal (macOS) or OpenGL</td>
    </tr>
     <tr>
          <td><code>src/IO/</code></td>
         <td>Input/Output related code (File, Stream)</td>
    </tr>
    <tr>
          <td><code>src/Interface/</code></td>
         <td>Specific implementation for each OS : 
         <ul>
             <li>System :  System directories, Notifications, Language.</li>
             <li>Interface : Window creation/interaction, Menu, File picker, Input handler</li>
             </ul>
        </td>
    </tr>
    <tr>
          <td><code>src/Net/</code></td>
         <td>Implementation of HTTP and WebSocket protocol (client & server) </td>
    </tr>
    <tr>
          <td><code>src/libapenetwork/</code></td>
         <td>libapenetwork subrepo (event loop)</td>
    </tr>
    <tr>
          <td><code>tests/</code></td>
         <td><b>Nidium unit-tests</b></td>
    </tr>
    <tr>
          <td><code>tests/gunittest/</code></td>
         <td>Low-level tests in C++, based on the <a href="https://github.com/google/googletest">googletest</a> framework.</td>
    </tr>
    <tr>
          <td><code>tests/jsunittest/</code></td>
         <td>JavaScript unit-tests for nidium bindings.</td>
    </tr>
     <tr>
          <td><code>tests/tests-server/</code></td>
         <td>HTTP server used for network tests (Socket, HTTP, WebSocket). 
         There is no public server anymore, run your own : check the <a href="https://github.com/nidium/Nidium/blob/master/tests/tests-server/README.md">README.md</a> file in the directory.</td>
    </tr>
     <tr>
          <td><code>third-party/</code></td>
         <td>Third-party source code that is part of the repository.</td>
    </tr>
     <tr>
          <td><code>tools/</code></td>
         <td>Nidium Installer for each platform & various tools</td>
    </tr>
</table>

## Coding practices

- Nidium uses `C++20`, general usage of the standard library is allowed but :
    - Don't use C++ stream.
- In C++ code, use `nullptr` for pointers. In C code, use `NULL`.
- Forward-declare classes in your header files instead of including them whenever possible.
- Don't put an else right after a return. Delete the else, it's unnecessary and increases indentation level.
- For logging use [nidium logging system](../internals/logging.md).
- For JavaScript binding use [ClassMapper](../internals/classmapper.md).
- Rooting of JavaScript object/value can be tricky, make sure to read our [rooting guide](../internals/rooting.md).
- If you are adding a new feature, make sure to add unit-tests and documentation to your code.

## Coding Style

In general, follow the style of the surrounding code, and adhere to the following style guide.
Code will be read often, so structured, and readable code is welcome, as well as sensible naming of variables, classes, functions etc.

- No tabs. No whitespace at the end of a line.
- Indentation is 4 spaces
- Unix-style linebreaks (`\n`), not Windows-style (`\r\n`).
- 80 characters or less
- Use K&R style for control structure, class and function declaration.
- Pointer star go with the variable name not the type `Foo *foo = new Foo();`
- Use camelCase for variables, methods and functions :
    - `int myFunction();`
    - `ClassName::methodName();`
    - `int myVar = 0;`
- Use CamelCase for classes, member variable, static method, namespace
    - `ClassName::StaticMethod`
    - `namespace Nidium`
- Use uppercase for macros or define (e.g `MY_MACRO`). You can use lowercase for function like macro (e.g `ndm_log()`)
- Prefixes : 
    - `g_`=global `g_Global`
    - `m_`=member (variable) `m_VariableName`
    - `k` Used for constant inside enum e.g. `enum HTTPMethod { kHTTPMethod_get }`
- Namespace : nidium uses one namespace per directory in `src/`
    - `using` statements are not allowed in header files (We don't want to pollute the global scope of compilation units that use the header file.)
    - Don't indent code inside namespace

**Control structure style : **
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
**License block :**

The MIT license block goes at the top of each new file.

For C/C++/JavaScript :
```
/*
   Copyright 2026 Malloc SAS. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
```

For Python and Bash : 
```
# Copyright 2026 Malloc SAS. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.
```
