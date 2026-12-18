---
title: Modules
---

# Modules

Nidium only runs ES modules (`import` / `export`). There is no `require()`, no `module.exports` and no CommonJS.

## Running a module

- **In an application**: a script of `<assets>` with `type="module"`, a file or an inline script:

```html
<assets>
    <script type="module" src="main.js"></script>
    <script type="module">
        import { start } from "./lib/app.js";
        start();
    </script>
</assets>
```

- **In any script**: `import()` works in modules and in the others, and returns a promise of the module.

```javascript
import("./lib/math.js").then((math) => console.log(math.add(1, 2)));
```

The module scripts of `<assets>` are deferred, as in HTML: the classic scripts run first, in order, then the
`<layout>` is put in the document, then the module scripts run in order, then `DOMContentLoaded` and the `load`
(`ready`) event of the window are fired. A module script finds the elements of the layout. The modules that are
files of the disk are loaded as soon as they are imported: a module script has run when the next one starts,
unless it uses a top-level `await`. Modules served over HTTP are fetched in parallel, and nothing waits for them:
such a module may run after `DOMContentLoaded`.

An inline script is the text of an XML element: write `&lt;` for `<`, or put the script in a CDATA section
(`<script type="module"><![CDATA[ ... ]]></script>`).

## What can be imported

| Specifier | Module |
|---|---|
| `"./file.js"`, `"../file.js"` | relative to the file that imports |
| `"/file.js"`, `"http://..."`, `"embed://..."` | a location, like the ones `load()` and `File` take |
| `"OS"`, `"DB"`, `"VM"` | a module of nidium, see below |
| `"name"`, `"name/sub/path"`, `"@scope/name"` | a package, see below |
| `"./data.json"` | a JSON module: its content is the default export. `with { type: "json" }` does the same for any file |
| `"./libfoo.dylib"`, `"./libfoo.so"` | a shared library, see below |

A file that doesn't exist is also tried with the `.js`, `.mjs` and `.json` extensions, and a directory is
imported through its `package.json` or its `index.js`. `import` is not confined to the directory of the
application.

A plain name is looked for:

1. in the modules of nidium: `OS`, `DB` and `VM`.
2. in the `modules` and `node_modules` directories of the directory of the importing file, then of its parents.
3. in the directories of the `NIDIUM_MODULE_PATH` environment variable (separated by `:`; it was
   `NIDIUM_REQUIRE_PATH` before December 2026).

The entry of a package is given by its `package.json`: the `exports` field (a file, conditions, sub paths and
`./dir/*` patterns; the `nidium`, `browser`, `import`, `module` and `default` conditions are used, in that order),
then `module`, then `main`, then `index.js`. A package is an ES module: there is no `require` condition, and a
CommonJS file is read as a module, where `module`, `exports` and `require` don't exist.

## The modules of nidium

`OS`, `DB` and `VM` are imported by their name. The object of the module is the default export, and each of its
own properties, methods included, is also a named export:

```javascript
import OS, { platform } from "OS";
import DB from "DB";
import VM from "VM";

console.log(platform == OS.platform);
```

## Shared libraries

A [native module](../native/native-modules.md) linked into the application is imported by its name
(`import greeter from "greeter"`). Built as a shared library instead, it's imported by its path: a `.dylib` on macOS,
a `.so` on Linux. What it registers is the default export, and its properties are named exports.

```javascript
import { hello } from "./libhello.dylib";     // what the library registered: a class named hello
new hello("hi");
```

It must be built against the version of nidium and of SpiderMonkey that runs it. To call an ordinary library, nothing has
to be built: see [Write native code](../native/write-native-code.md).

## npm packages

The packages published as ES modules (Vue, three.js) are imported from `node_modules` as they are:

```javascript
import { createApp, h } from "vue";
import * as THREE from "three/webgpu";
```

A package that is only CommonJS (React, as npm publishes it) can't be imported: build the application with a
bundler that writes ES modules. `tools/vite-plugin-nidium` makes Vite write an application of nidium (an NML file
and its modules), TypeScript, JSX and the single file components of Vue included: see its `README.md`.

`process.env.NODE_ENV`, that packages read to choose between their development and production builds, is
`"development"` unless the environment says otherwise.

## import.meta

| Property | Value |
|---|---|
| `import.meta.url` | location of the module, `file:///path/to/module.js` for a file of the disk |
| `import.meta.filename` | the same without scheme for a file: `/path/to/module.js` |
| `import.meta.dirname` | its directory |

The `__filename` and `__dirname` globals are still there (the path of the script that reads them, and its
directory), and `load(location)` still runs a classic script in the global scope: prefer `import.meta` and
`import`.

## Limits

- Threads (`new Thread()`) can't import modules: `import()` is rejected there.
- A module is evaluated once per location: `./a.js` and a symbolic link to it are two modules.
- The scripts of the `<layout>` of an NML file are not run: scripts go in `<assets>`.
- Node's built-in modules (`fs`, `path`, `http`...) don't exist: nidium has its own classes (`File`, `HTTP`,
  `Socket`).
