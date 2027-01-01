---
title: File
description: "Reads and writes files on disk."
group: Files and data
---

# File

Most operations come in two forms: one runs on another thread and calls back, and the other, whose name ends with `Sync`, blocks the script and throws on error. Operations on the same file run one after the other, in order.

```js
const file = new File("private://notes.json", { encoding: "utf8" });

file.openSync("w");
file.writeSync(JSON.stringify(notes));
file.closeSync();

File.read("private://notes.json", { encoding: "utf8" }, (error, text) => {
    if (!error) console.log(JSON.parse(text));
});
```

> With `encoding: "utf8"`, you read strings, and strings are written as UTF-8. **Without it**, you read an `ArrayBuffer`, and writing a string truncates the characters above U+00FF. `"utf-8"` isn't the same as `"utf8"`: the file is read one character per byte.

## Constructor

### new File()

```ts
new File(path: string, options?: { encoding?: "utf8" | string })
```

Doesn't open the file: see `open()`. Throws for a path outside the application's directory, and for `http://`. For a URL, use `File.read()` or a `Stream`.

- `path`: A path, or a location like `private://`, `user://` and `system://`

## Properties

> Like every native class of nidium, and like `File` in a browser, these are accessors on
> `File.prototype` rather than properties of the object itself. `Object.keys()`,
> `Object.values()`, `Object.getOwnPropertyNames()` and `JSON.stringify()` only report what an
> object owns, so they all come back empty. Read them by name, or walk them with `for...in`,
> which goes up the prototype chain.
>
> ```js
> Object.keys(file);         // []
> JSON.stringify(file);      // "{}"
> file.filename;             // "/Users/ada/notes.json"
> for (const key in file) {} // "filesize", "filename", and the methods
> ```

### filename

```ts
readonly filename: string
```

The full path on disk.

### filesize

```ts
readonly filesize: number
```

The size in bytes, or 0 before the file is opened.

## Methods

### open()

```ts
open(mode: "r" | "r+" | "w" | "w+" | "a" | "a+", callback: (error: string | null) => void): void
```

Opens the file.

- `mode`: The same modes as `fopen()`. A directory only opens with `"r"`, and `"r"` fails if the file doesn't exist

### openSync()

```ts
openSync(mode: "r" | "r+" | "w" | "w+" | "a" | "a+"): void
```

Opens the file. Throws if it can't be opened.

### read()

```ts
read(size: number, callback: (error: string | null, data: string | ArrayBuffer) => void): void
```

Reads from the current position.

- `size`: The maximum number of bytes

### readSync()

```ts
readSync(size?: number): string | ArrayBuffer
```

Reads from the current position. Opens the file if needed.

- `size`: The maximum number of bytes. Without it, the whole file

### write()

```ts
write(data: string | ArrayBuffer, callback: (error: string | null, written: number) => void): void
```

Writes at the current position.

### writeSync()

```ts
writeSync(data: string | ArrayBuffer): void
```

Writes at the current position.

### seek()

```ts
seek(position: number, callback: (error: string | null) => void): void
```

Moves the current position.

- `position`: The position in bytes, from the start of the file

### seekSync()

```ts
seekSync(position: number): void
```

Moves the current position.

### close()

```ts
close(): void
```

Closes the file, once the pending operations are done.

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

Lists the entries of a directory, which is opened if needed.

### isDir()

```ts
isDir(): boolean
```

Returns true for a directory. Throws if the file isn't open.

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

Reads a whole file from disk. Returns `null` if it can't be read. Throws for `http://`.
