---
title: "node:path"
description: "Joins, splits and resolves paths, as in Node.js"
group: Node.js modules
---

# node:path

The functions of [the `path` of Node.js](https://nodejs.org/api/path.html), whose documentation applies.

```js
import path from "node:path";

path.join("/a", "../b", "c.txt");              // /b/c.txt
path.basename("/b/c.txt", ".txt");             // c
path.relative("/data/a/b", "/data/c");         // ../../c
```

`basename()`, `dirname()`, `extname()`, `format()`, `parse()`, `isAbsolute()`, `join()`, `normalize()`, `relative()`, `resolve()`, `toNamespacedPath()`, and the values `sep` and `delimiter`.

They follow the rules of the system the application runs on. `path.posix` (or `node:path/posix`) and `path.win32` (or `node:path/win32`) are the ones of a given system, wherever it runs.

`matchesGlob()` doesn't exist.
