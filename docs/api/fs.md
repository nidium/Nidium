---
title: fs
description: "Lists directories, by their path on the system."
group: Files and data
products: [frontend, server]
---

# fs

To read and write, see [`File`](file.md), whose `listFiles()` also tells the type of what it finds.

## Methods

### readDir()

```ts
readDir(path: string, callback: (entry: { name: string }) => void): void
```

Calls a function for each entry of a directory, `.` and `..` excepted. Nothing tells when it ends, nor that the directory doesn't exist.

- `path`: A path of the system, relative to the current directory of the process

```js
fs.readDir("/var/log", (entry) => console.log(entry.name));
```
