---
title: Files and storage
---

# Files and storage

This page explains how an application reads and writes files (`File`, `node:fs`), reads any location by packets
(`Stream`), stores data (`DB`, a LevelDB key-value store), and how paths and URL schemes (`file://`, `embed://`,
`user://`, `private://`, `system://`, `http://`...) are resolved. For loading code (`import`, `load()`), see
[Globals and threads](system.md).

- [Paths and schemes](#paths-and-schemes)
- [File](#file)
- [node:fs](#nodefs)
- [Stream](#stream)
- [DB](#db)
- [Choosing](#choosing)
- [Performance](#performance)
- [Pitfalls](#pitfalls)

## Paths and schemes

All the APIs that read a location (`File`, `File.read()`, `Stream`, `DB`, images, `load()`) resolve it this way.
`import` adds its own rules (it's relative to the importing file, finds packages, and isn't confined to the
application directory: see [Globals and threads](system.md#modules)).

| Location | What it is |
|---|---|
| `data/a.json` (relative) | relative to the directory of the NML file |
| `/abs/path`, `file:///abs/path` | an absolute path, only inside the directory of the NML file (see below) |
| `embed://x.js` | nidium's own files (`src/Embed/`: the DOM), read-only |
| `private://x` | the application's directory in the user's cache (below), created when first used |
| `user://x` | the user's home directory (`~/x`, `C:\Users\name\x` on Windows) |
| `system://etc/hosts` | the root of the disk (`/etc/hosts`). On Windows, the root of the drive nidium was started from, without its letter: `system://Windows/win.ini` |
| `http://...`, `https://...` | read only, asynchronously (`File.read()`, `Stream`, images, `import`) |

`private://` is `~/Library/Caches/nidium/<identifier>/` on macOS, `$XDG_CACHE_HOME/nidium/<identifier>/`
(`~/.cache/nidium/<identifier>/` by default) on Linux, and `%LOCALAPPDATA%\nidium\<identifier>\` on Windows, where `<identifier>` is the `<identifier>` in the `<meta>`
of the NML file with its dots turned into slashes: for `com.example.notes`, it's
`~/Library/Caches/nidium/com/example/notes/`. A macOS application made with `nidium build` uses
`~/Library/Application Support/<identifier>/` instead, dots kept. On iOS it's `Library/Caches/nidium/<identifier>/`
in the application's container, and the system may empty it: keep data you can't lose in `user://` (the
application's `Documents` directory). Always set an identifier: without one the directory is named `(null)` and is
shared by every application without one.

```xml
<application>
    <meta>
        <title>Notes</title>
        <identifier>com.example.notes</identifier>
    </meta>
    ...
</application>
```

Plain paths (relative, absolute, `file://`) are confined to the directory of the NML file: a path that goes outside
it (`..`, `/etc/hosts`) is invalid (`new File("..")` throws "FileIO : Invalid file path",
`File.readSync("/etc/hosts")` returns null). This is not a security boundary, since `user://` and `system://` reach
the whole disk. It only keeps an application's paths relative to it.

If an application is loaded over `http://` (an NML URL), that URL is its root: relative paths are fetched from the
server, and `file://` locations are refused.

On Windows, the paths nidium gives use slashes (`C:/Users/name/app/`), and it accepts both slashes and backslashes.

`__dirname` (with a trailing `/`) and `__filename` contain the location of the running script.

## File

`File` reads and writes files on disk, through the local schemes: plain paths, `file://`, `private://`, `user://`,
`system://`, `embed://` (read). `new File("http://...")` throws: use `File.read()` or a `Stream` for remote
locations.

### Whole-file helpers

```javascript
// Asynchronous, any scheme (http and https too)
File.read("data/config.json", { encoding: "utf8" }, (err, text) => {
    if (err) return console.log("failed", err);       // err is the string "Stream error"
    const config = JSON.parse(text);
});

File.read("https://example.org/logo.png", (err, buffer) => { /* an ArrayBuffer */ });

// Synchronous, local schemes only. Returns null (and logs) when the file can't be read
const text = File.readSync("data/config.json", { encoding: "utf8" });
const bytes = File.readSync("data/image.bin");       // an ArrayBuffer
```

- `File.read(location, [options], callback(err, data))`: `err` is null on success.
- `File.readSync(location, [options])`: throws "Can't open this file for sync read" for `http://`.
- `options.encoding`: with `"utf8"`, the data is a string decoded from UTF-8. Without it the data is an
  `ArrayBuffer`. With any other value, it's a string with one character per byte (Latin-1). **Only `"utf8"` decodes
  UTF-8**: `"utf-8"` produces mojibake (`"cafÃ©"`).

There is no `File.write()` helper: open a `File` (below).

### A File object

```javascript
new File(path [, { encoding: "utf8" }])
```

The object is created closed. Its methods come in two forms. The asynchronous methods run on worker threads, in
order for each file, and call a callback `(err, result)` on the main thread (`err` is null or a string: "Open
error", "read error", "write error", "Seek error"). The synchronous methods (`...Sync`) block the script and throw
on error. `rm()` and `rmrf()` are synchronous too, but report nothing: deleting a file that doesn't exist doesn't
throw.

```javascript
// Write a file synchronously
const f = new File("private://notes.json", { encoding: "utf8" });
f.openSync("w");
f.writeSync(JSON.stringify(notes));
f.closeSync();

// Append asynchronously
const log = new File("private://app.log", { encoding: "utf8" });
log.open("a", (err) => {
    if (err) return;
    log.write("started\n", (err, written) => log.close());
});
```

| Asynchronous | Synchronous | |
|---|---|---|
| `open(mode, cb(err))` | `openSync(mode)` | `mode` is a `fopen()` mode: `"r"`, `"r+"`, `"w"`, `"w+"`, `"a"`, `"a+"`. A directory opens in `"r"` only. `"r"` on a missing file is an error |
| `read(size, cb(err, data))` | `readSync([size])` | reads up to `size` bytes from the current position; `readSync()` without a size reads the whole file and opens it in `"r"` if needed |
| `write(data, cb(err, written))` | `writeSync(data)` | a string or an `ArrayBuffer` |
| `seek(position, cb(err))` | `seekSync(position)` | |
| `close()` | `closeSync()` | |
| `listFiles(cb(err, entries))` | | for a directory: `[{ name, type }]`, `type` is `"file"`, `"dir"`, `"link"`, `"socket"` or `"unknown"`; opens the directory if needed |
| | `isDir()` | throws if the file isn't open |
| | `rm()` | deletes the file (`unlink`) |
| | `rmrf()` | deletes a directory and everything in it |

At the end of the file, `read()` fails with `"read error"` and `readSync(size)` throws: use `filesize` to know when
to stop.

Properties: `filename` (the full path on disk) and `filesize` (the size once opened; 0 before).

The `encoding` option applies in both directions: with `"utf8"`, reads return strings and strings are written as
UTF-8. **Without it, a string is written as Latin-1**: each character becomes one byte and anything above U+00FF is
truncated (`"→"` is written as the byte `0x92`). Write text with `{ encoding: "utf8" }`, or write an `ArrayBuffer`
(`new TextEncoder().encode(text).buffer`).

The object stays alive while an operation is pending, so you don't need to keep a reference.

## node:fs

```javascript
import { readFile, writeFile, readdir } from "node:fs/promises";

const names = await readdir("/var/log");
const settings = JSON.parse(await readFile("/Users/ada/settings.json", "utf8"));

await writeFile("/Users/ada/copy.json", JSON.stringify(settings));
```

nidium has the [`fs`](../../api/node-fs.md) of Node.js, with the same names, arguments and errors: promises, callbacks and `Sync`
functions, streams, `stat`, `mkdir`, `rename`, `cp`, `rm`, `watch`... Its paths are the ones of the system, without the
confinement of the other APIs, and a relative path starts from `process.cwd()`, the directory of the application. It also takes
`private://`, `user://` and `system://`, for example `writeFile("private://settings.json", text)`, but not `embed://` nor `http://`.
[`node:path`](../../api/node-path.md) joins and splits paths.

Use it for the files of the user, for anything `File` doesn't do, and for npm packages that need it. Use `File` for
`embed://` and `http://`.

## Stream

A `Stream` reads any location (local schemes, `http://`, `https://`) by packets of a fixed size, without keeping
the data it has read. Use it for big files and downloads.

```javascript
const stream = new Stream("https://example.org/big.bin");
const size = 64 * 1024;
let done = false;

stream.onavailabledata = () => {
    while (!done) {
        let packet;
        try {
            packet = stream.getNextPacket();      // an ArrayBuffer, or null: wait for the next onavailabledata
        } catch (e) {                             // "Stream has ended"
            done = true;
            break;
        }
        if (!packet) return;
        consume(packet);
        if (packet.byteLength < size) done = true;   // the last packet is the only short one
    }
};
stream.onerror = (code) => console.log("stream error", code);
stream.start(size);
```

| | |
|---|---|
| `new Stream(location)` | throws "Failed to create stream" for an unknown scheme |
| `start([packetSize])` | starts reading, 4096 bytes per packet by default |
| `getNextPacket()` | returns the next packet as an `ArrayBuffer`, or `null` when not enough data has arrived yet; **throws** "Stream has ended" after the last packet |
| `seek(position)` | moves the reading position (HTTP uses range requests) |
| `stop()` | stops reading |
| `filesize` | the size, once known |
| `onavailabledata()` | data can be read |
| `onerror(code)` | open, read or seek error |

Once started, a stream stays alive until the end of the process.

Over HTTP, the body is kept in memory, except for packets you have already read. Without a `Content-Length`, nidium
reserves 1 GB of address space, which isn't actual memory use.

## DB

`DB` is a persistent, synchronous key-value store (LevelDB) for settings, caches and application state. It replaces
IndexedDB, and stores more than strings, unlike [`localStorage`](../../api/storage.md), which nidium also has.

```javascript
import DB from "DB";

const db = new DB("private://state");          // a directory; created if missing
db.set("settings", { theme: "dark", recent: ["a.txt", "b.txt"], updated: new Date() });
const settings = db.get("settings");           // a copy; undefined if the key doesn't exist
db.delete("settings");
db.close();
```

| | |
|---|---|
| `new DB(path)` | opens (or creates) the database directory. Throws "Failed to create DB" when it can't (a missing parent directory, a database already open in another process: LevelDB locks it) |
| `set(key, value)` | `key` must be a string; `value` is stored as a structured clone: objects, arrays, `Date`, `Map`, `Set`, `RegExp`, typed arrays, `ArrayBuffer`... Native objects and objects that contain a function aren't supported (a function alone is stored, as its source) |
| `get(key)` | returns a new copy of the value, or `undefined` |
| `delete(key)` | removes a key |
| `keys()` | returns the names of all the keys, sorted |
| `close()` | closes the database; using it afterwards throws |
| `drop()` | deletes the whole database |

`DB` is a module, not a global: `import DB from "DB"` (or `await import("DB")` in a classic script). Use a
`private://` path.

Writes are not synced to disk one by one (LevelDB's default): you can lose the last writes if the system crashes,
but not if only the process does. There are no transactions and no expiry.

## Choosing

| Need | Use |
|---|---|
| Settings, small state, a cache of objects | `DB` on `private://` |
| A library that expects it | [`localStorage`](../../api/storage.md) |
| A file the user chose or exported | `node:fs`, or `File` with `user://` or `system://` |
| Directories, dates, copies, changes | `node:fs` |
| Files that come with the application | relative paths, from the directory of the NML file |
| A large file, a download, media | `Stream` |
| Read a whole small file once | `File.read()` (async) or `File.readSync()` |

## Performance

- The asynchronous `File` methods, `File.read()` and the functions of `node:fs` (without `Sync`) run on worker threads (8 at most, shared by all
  of nidium), so the main thread (layout, rendering, JS) never waits for the disk. Each `File` object runs its
  operations one after the other; different files run in parallel.
- `...Sync` methods and `File.readSync()` block the main thread: fine at startup or for small files, not in an
  animation.
- `DB.get()`/`set()` are synchronous but fast. Most of the cost is the structured clone of the value, so store
  several small keys rather than one huge object you rewrite on each change.
- Reading without `encoding` (an `ArrayBuffer`) skips the UTF-8 decoding: do it when the data is binary.
- `Stream` keeps memory flat for any size; `File.read()` and the `HTTP` client keep the whole content.

## Pitfalls

- Only `encoding: "utf8"` decodes and encodes UTF-8. `"utf-8"` is Latin-1, and writing a string without encoding
  truncates every character above U+00FF.
- Set an `<identifier>` for the application, or `private://` is a directory named `(null)` shared with other
  applications.
- Plain paths can't leave the directory of the NML file: use `user://` or `system://` to reach other files.
- `File.open(mode)` without a callback throws: the asynchronous methods require their callback.
- `File.readSync()` returns null on a missing file, it doesn't throw; `openSync()`/`readSync()` on an object throw.
- `getNextPacket()` throws after the last packet. When the size is a multiple of the packet size, no short packet
  marks the end, so catch the exception.
- `File` refuses a plain path that is outside the directory of the application, `node:fs` accepts it.
- When you read a `File` object, you can't get more than the size the file had when it was opened: device files
  (`/dev/urandom`), pipes and files whose size the system reports as 0 (`/proc` on Linux) read as empty.
