---
title: Modules
---

# Modules

nidium only runs ES modules (`import` / `export`). There is no `require()`, `module.exports` or CommonJS.

## Running a module

- **In an application**: a script in `<assets>` with `type="module"`, either a file or an inline script:

```html
<assets>
    <script type="module" src="main.js"></script>
    <script type="module">
        import { start } from "./lib/app.js";
        start();
    </script>
</assets>
```

- **In any script**: `import()` works in both modules and classic scripts, and returns a promise of the module.

```javascript
import("./lib/math.js").then((math) => console.log(math.add(1, 2)));
```

The module scripts in `<assets>` are deferred, as in HTML: the classic scripts run first, in order, then the
`<layout>` is added to the document, then the module scripts run in order, then `DOMContentLoaded` and the window's
`load` (`ready`) event are fired. A module script can find the elements of the layout. Modules on disk load
immediately, so each module script finishes before the next one starts, unless it uses top-level `await`. Modules
served over HTTP are fetched in parallel, and nothing waits for them: such a module may run after
`DOMContentLoaded`.

An inline script is the text of an XML element, so write `&lt;` for `<`, or put the script in a CDATA section
(`<script type="module"><![CDATA[ ... ]]></script>`).

## What can be imported

| Specifier | Module |
|---|---|
| `"./file.js"`, `"../file.js"` | a file, relative to the importing file |
| `"/file.js"`, `"http://..."`, `"embed://..."` | a location, as accepted by `load()` and `File` |
| `"DB"`, `"VM"` | a nidium module, see below |
| `"node:fs"`, `"fs"`... | a module of Node.js, see below |
| `"name"`, `"name/sub/path"`, `"@scope/name"` | a package, see below |
| `"./data.json"` | a JSON module: its content is the default export. `with { type: "json" }` does the same for any file |
| `"./libfoo.dylib"`, `"./libfoo.so"` | a shared library (macOS and Linux), see below |

If a file doesn't exist, nidium also tries the `.js`, `.mjs` and `.json` extensions. A directory is imported
through its `package.json` or its `index.js`. `import` isn't confined to the application directory.

nidium looks for a plain name:

1. in its own modules: `DB`, `VM`, and the ones of Node.js.
2. in the `modules` and `node_modules` directories next to the importing file, then in each parent directory.
3. in the directories listed in the `NIDIUM_MODULE_PATH` environment variable (separated by `:`, `;` on Windows).

The `package.json` of a package sets its entry: the `exports` field (a file, conditions, sub paths and `./dir/*`
patterns; the `nidium`, `browser`, `import`, `module` and `default` conditions are used, in that order), then
`module`, then `main`, then `index.js`. A package is an ES module: there is no `require` condition, and a CommonJS
file is read as a module, where `module`, `exports` and `require` don't exist.

## The modules of nidium

Import `DB` and `VM` by name. The default export is the module object, and each of its own properties,
methods included, is also a named export:

```javascript
import DB from "DB";
import VM, { run } from "VM";

console.log(run == VM.run);
```

## The modules of Node.js

nidium has these modules of Node.js, which work the same as there. The page of each says what is missing or differs, and a [`Thread`](../../api/thread.md) can't use them:

| Module | |
|---|---|
| [`node:fs`](../../api/node-fs.md), `node:fs/promises` | files and directories |
| [`node:path`](../../api/node-path.md), `node:path/posix`, `node:path/win32` | paths |
| [`node:os`](../../api/node-os.md) | the system |
| [`node:process`](../../api/process.md) | the process, also the global `process` |
| [`node:child_process`](../../api/node-child-process.md) | other programs |
| [`node:events`](../../api/node-events.md) | `EventEmitter` |
| [`node:buffer`](../../api/node-buffer.md), `node:string_decoder` | bytes and text |
| [`node:stream`](../../api/node-stream.md), `node:stream/promises` | streams |
| [`node:zlib`](../../api/node-zlib.md) | gzip and deflate, and brotli to decompress |

`import fs from "fs"` is the same as `import fs from "node:fs"`. A module is only loaded when something imports it. The other modules
of Node.js (`node:http`, `node:crypto`, `node:util`...) don't exist: use `fetch()` or [`HTTP`](../../api/http.md), and
[`crypto`](../../api/crypto.md).

nidium isn't Node.js: a package that needs `require()`, or a module that isn't in this table, doesn't run.

## Shared libraries

A [native module](../native/native-modules.md) linked into the application is imported by its name
(`import greeter from "greeter"`). If you build it as a shared library instead, import it by its path: a `.dylib`
on macOS, a `.so` on Linux (Windows can't load them yet). The object it registers is the default export, and the properties of that object are
named exports.

```javascript
import { hello } from "./libhello.dylib";     // what the library registered: a class named hello
new hello("hi");
```

It must be built against the same versions of nidium and V8 as the ones that run it. You don't need to build
anything to call an ordinary library: see [Write native code](../native/write-native-code.md).

## npm packages

Packages published as ES modules (Vue, three.js) are imported from `node_modules` as they are:

```javascript
import { createApp, h } from "vue";
import * as THREE from "three/webgpu";
```

A package that is only CommonJS (React, as npm publishes it) can't be imported: build the application with a
bundler that writes ES modules. With `tools/vite-plugin-nidium`, Vite builds a nidium application (an NML file and
its modules), and supports TypeScript, JSX and Vue single-file components: see its `README.md`.

Packages read `process.env.NODE_ENV` to choose between their development and production builds. It's
`"development"` unless the environment sets it.

## import.meta

| Property | Value |
|---|---|
| `import.meta.url` | the location of the module, `file:///path/to/module.js` for a file on disk |
| `import.meta.filename` | the same without the scheme for a file: `/path/to/module.js` |
| `import.meta.dirname` | the directory of the module |

The `__filename` and `__dirname` globals (the path and the directory of the script that reads them) are still
available, and `load(location)` still runs a classic script in the global scope, but prefer `import.meta` and
`import`.

## Limits

- Threads (`new Thread()`) can't import modules: `import()` is rejected there.
- A module is evaluated once per location: `./a.js` and a symbolic link to it are two modules.
- Scripts in the `<layout>` of an NML file don't run: put them in `<assets>`.
- Only [some of the modules of Node.js](#the-modules-of-nodejs) exist.
