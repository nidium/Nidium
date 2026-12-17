---
title: File
description: "Reads and writes the files of the disk."
group: Files and data
products: [frontend, server]
---

# File

Most operations come in two forms: one that runs on another thread and calls back, and one that ends with `Sync`, which blocks the script and throws on error. The operations of a file run one after the other, in order.

```js
const file = new File("private://notes.json", { encoding: "utf8" });

file.openSync("w");
file.writeSync(JSON.stringify(notes));
file.closeSync();

File.read("private://notes.json", { encoding: "utf8" }, (error, text) => {
    if (!error) console.log(JSON.parse(text));
});
```

> With `encoding: "utf8"`, what is read is text and the text that is written is UTF-8. **Without it**, what is read is an `ArrayBuffer`, and a character above U+00FF is truncated when a string is written. `"utf-8"` isn't `"utf8"`: it's read one character per byte.

## Constructor

### new File()

```ts
new File(path: string, options?: { encoding?: "utf8" | string })
```

The file isn't opened: see `open()`. Throws for a path outside of the directory of the application (frontend) and for `http://`: use `File.read()` or a `Stream`.

- `path`: A path, or a location like `private://`, `user://` and `system://` (frontend)

## Properties

### filename

```ts
readonly filename: string
```

The full path on the disk.

### filesize

```ts
readonly filesize: number
```

The size in bytes, once the file is opened. 0 before.

## Methods

### open()

```ts
open(mode: "r" | "r+" | "w" | "w+" | "a" | "a+", callback: (error: string | null) => void): void
```

Opens the file.

- `mode`: The one of `fopen()`. A directory only opens with `"r"`, which is an error for a file that doesn't exist

### openSync()

```ts
openSync(mode: "r" | "r+" | "w" | "w+" | "a" | "a+"): void
```

Opens the file. Throws when it can't.

### read()

```ts
read(size: number, callback: (error: string | null, data: string | ArrayBuffer) => void): void
```

Reads from the current position.

- `size`: How many bytes, at most

### readSync()

```ts
readSync(size?: number): string | ArrayBuffer
```

Reads from the current position. Opens the file if needed.

- `size`: How many bytes, at most. Without it, the whole file

### write()

```ts
write(data: string | ArrayBuffer, callback?: (error: string | null, written: number) => void): void
```

Writes at the current position.

### writeSync()

```ts
writeSync(data: string | ArrayBuffer): void
```

Writes at the current position.

### seek()

```ts
seek(position: number, callback?: (error: string | null) => void): void
```

Moves the current position.

- `position`: In bytes, from the start of the file

### seekSync()

```ts
seekSync(position: number): void
```

Moves the current position.

### close()

```ts
close(): void
```

Closes the file, once the operations that wait are done.

### closeSync()

```ts
closeSync(): void
```

Closes the file.

### listFiles()

```ts
listFiles(callback: (error: string | null, entries: {
  name: string
  type: "file" | "dir" | "link" | "socket" | "unknown"
}[]) => void): void
```

Lists a directory. It's opened if needed.

### isDir()

```ts
isDir(): boolean
```

Whether it's a directory. Throws when the file isn't open.

### rm()

```ts
rm(): void
```

Deletes the file.

### rmrf()

```ts
rmrf(): void
```

Deletes a directory and **everything in it**.

## Static methods

### File.read()

```ts
read(location: string, callback: (error: string | null, data: ArrayBuffer) => void): void
read(location: string, options: { encoding?: "utf8" | string }, callback: (error: string | null, data: string | ArrayBuffer) => void): void
```

Reads a whole file, from any location (`http://` and `https://` included).

### File.readSync()

```ts
readSync(location: string, options?: { encoding?: "utf8" | string }): string | ArrayBuffer | null
```

Reads a whole file of the disk. `null` when it can't be read. Throws for `http://`.
