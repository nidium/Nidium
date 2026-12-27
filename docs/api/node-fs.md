---
title: "node:fs"
description: "Reads, writes, lists and watches files, as in Node.js"
group: Node.js modules
---

# node:fs

Files and directories, with the functions, the arguments and the errors of [the `fs` of Node.js](https://nodejs.org/api/fs.html), whose documentation applies.

```js
import fs from "node:fs";
import { readFile, writeFile, mkdir } from "node:fs/promises";

await mkdir("/tmp/notes/2026", { recursive: true });
await writeFile("/tmp/notes/2026/a.txt", "hello");
console.log(await readFile("/tmp/notes/2026/a.txt", "utf8"));

if (!fs.existsSync("/tmp/other")) {
    fs.mkdirSync("/tmp/other");
}
```

It takes any path the user has access to. A relative path starts from `process.cwd()`, the application's directory. It also takes the locations of nidium that are on the disk, `user://`, `private://` and `system://`: see [Paths and schemes](../guide/system/files.md#paths-and-schemes).

Most functions exist in three forms: `fs.stat(path, callback)`, `fs.statSync(path)`, and `stat(path)` of `node:fs/promises` (or `fs.promises`), which returns a promise. The first and the last work on another thread and never block the interface.

An error has a `code` to test:

```js
try {
    fs.readFileSync("/not/there");
} catch (error) {
    console.log(error.code);       // ENOENT
    console.log(error.message);    // ENOENT: no such file or directory, open '/not/there'
}
```

## What there is

| | |
|---|---|
| Whole files | `readFile`, `writeFile`, `appendFile`, `copyFile`, `cp`, `truncate`, `rename`, `unlink`, `rm` |
| Directories | `mkdir`, `mkdtemp`, `readdir`, `opendir`, `rmdir` |
| Information | `stat`, `lstat`, `fstat`, `statfs`, `access`, `exists` |
| Rights and dates | `chmod`, `fchmod`, `lchmod`, `chown`, `fchown`, `lchown`, `utimes`, `futimes`, `lutimes` |
| Links | `link`, `symlink`, `readlink`, `realpath` |
| Descriptors | `open`, `close`, `read`, `readv`, `write`, `writev`, `ftruncate`, `fsync`, `fdatasync` |
| Streams | `createReadStream`, `createWriteStream` |
| Changes | `watch`, `watchFile`, `unwatchFile` |
| Classes and values | `Dir`, `Dirent`, `Stats`, `ReadStream`, `WriteStream` (`FileReadStream` and `FileWriteStream` are their old names), `constants`, `promises` |

In `node:fs/promises`, `open()` returns a `FileHandle`, with `read()`, `write()`, `readFile()`, `writeFile()`, `appendFile()`, `readLines()`, `stat()`, `truncate()`, `sync()`, `createReadStream()`, `createWriteStream()` and `close()`. `watch()` returns an async iterator.

```js
import { createReadStream, createWriteStream } from "node:fs";
import { pipeline } from "node:stream/promises";

await pipeline(createReadStream("/tmp/a"), createWriteStream("/tmp/b"));
```

## Watching

```js
const watcher = fs.watch("/tmp/notes", { recursive: true }, (type, name) => {
    console.log(type, name);       // "rename" (it appeared or it's gone) or "change"
});

watcher.close();
```

As in Node.js, one change can give several events, and what they are depends on the system.

## What differs from Node.js

- `glob()`, `openAsBlob()`, `mkdtempDisposable()`, `Utf8Stream` and the `readableWebStream()` of a `FileHandle` don't exist.
- An iPhone or an iPad only gives an application access to its own files, and `watch()` there can't be recursive, nor say which file of a directory changed (the name is `null`).
- Not available in a [`Thread`](thread.md).
