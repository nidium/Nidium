# Modules

Nidium runs ES modules (`import` / `export`) next to the CommonJS modules of `require()`.

## Running a module

- **Server**: a file whose name ends with `.mjs` is a module: `nidium-server main.mjs`.
- **Frontend**: a script of `<assets>` with `type="module"`, a file or an inline script:

```html
<assets>
    <script type="module" src="main.js"></script>
    <script type="module">
        import { start } from "./lib/app.js";
        start();
    </script>
</assets>
```

- **Anywhere**: `import()` works in every script, modules or not, and returns a promise of the module.

```javascript
import("./lib/math.js").then((math) => console.log(math.add(1, 2)));
```

The modules of an application that are files of the disk are loaded as soon as they are imported: a module
script has run when the next script of `<assets>` starts, unless it uses a top-level `await`. Modules served over
HTTP are fetched in parallel, the scripts that follow don't wait for them.

## What can be imported

| Specifier | Module |
|---|---|
| `"./file.js"`, `"../file.js"` | relative to the file that imports |
| `"/file.js"`, `"http://..."`, `"embed://..."` | a location, like the ones `load()` and `File` take |
| `"name"`, `"name/sub/path"`, `"@scope/name"` | a package, see below |
| `"./data.json"` | a JSON module: its content is the default export. `with { type: "json" }` does the same for any file |

A file that doesn't exist is also tried with the `.js` and `.mjs` extensions, and a directory is imported through its
`package.json` or its `index.js`. Like `require()`, `import` is not confined to the directory of the application.

A plain name is looked for:

1. in what `require()` knows without a path: the native modules of nidium and the libraries of the framework
   (`embed://lib/`). Their exports are the default export: `import Elements from "Elements"`.
2. in the `modules` and `node_modules` directories of the directory of the importing file, then of its parents.
3. in the directories of the `NIDIUM_REQUIRE_PATH` environment variable.

The entry of a package is given by its `package.json`: the `exports` field (a file, conditions, sub paths and
`./dir/*` patterns; the `nidium`, `browser`, `import`, `module` and `default` conditions are used, in that order),
then `module`, then `main`, then `index.js`.

## CommonJS packages

Many packages of npm are still CommonJS files (`module.exports = ...`): React is. They can be imported: the file is
run by `require()`, what it exports is the default export, and each of its properties is a named export.

```javascript
import React, { useState } from "react";
import { createRoot } from "react-dom/client";
```

A file of a package (a path with `node_modules` or `modules`) is taken as CommonJS when its name ends with `.cjs`,
when its `package.json` has `"type": "commonjs"`, or, when the package says nothing, when it has no `import` nor
`export` statement and uses `module.exports`, `exports.` or `require()`. The named exports are the properties the
object has once the file ran: one added later is only reachable through the default export.

`require()` finds the same packages: it looks in the `modules` and `node_modules` of the directory of the script,
then of each parent directory, and reads `exports` with the `nidium`, `browser`, `require` and `default` conditions,
then `main`, then `index.js`. `require("/path/to/file.js")` is first relative to the directory of the application,
then the path of a file of the system.

`process.env.NODE_ENV`, that these packages read to choose between their development and production builds, is
`"development"` in the frontend unless the environment says otherwise.

## import.meta

| Property | Value |
|---|---|
| `import.meta.url` | location of the module, `file:///path/to/module.js` for a file of the disk |
| `import.meta.filename` | the same without scheme for a file: `/path/to/module.js` |
| `import.meta.dirname` | its directory |

## Limits

- Threads (`new Thread()`) can't import modules: `import()` is rejected there.
- A module is evaluated once per location: `./a.js` and a symbolic link to it are two modules.
- The scripts of the `<layout>` of an NML file are not modules.
