---
title: fs
description: "Lists directories by their system path."
group: Files and data
---

# fs

To read and write files, see [`File`](file.md). Its `listFiles()` method also returns the type of each entry.

## Methods

### readDir()

```ts
readDir(path: string, callback: (entry: { name: string }) => void): void
```

Calls a function for each entry of a directory, except `.` and `..`. You aren't notified when it ends, or if the directory doesn't exist.

- `path`: A system path, relative to the current directory of the process

```js
fs.readDir("/var/log", (entry) => console.log(entry.name));
```
