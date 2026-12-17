---
title: Files and storage
---

# Files and storage

How an application reads and writes files (`File`, `fs`), reads any location by packets (`Stream`), stores data
(`DB`, a LevelDB key-value store), and how paths and URL schemes (`file://`, `embed://`, `user://`, `private://`,
`system://`, `http://`...) are resolved in the frontend and in the server. Loading code (`import`, `load()`) is in
[Globals and threads](system.md).

- [Paths and schemes](#paths-and-schemes)
- [File](#file)
- [fs.readDir](#fsreaddir)
- [Stream](#stream)
- [DB](#db)
- [Choosing](#choosing)
- [Performance](#performance)
- [Pitfalls](#pitfalls)

## Paths and schemes

The APIs that read a location (`File`, `File.read()`, `Stream`, `DB`, images, `load()`) resolve it this way.
`import` has rules of its own on top (relative to the importing file, packages, and not
confined to the application's directory: see [Globals and threads](system.md#modules)).

| Location | Frontend | Server |
|---|---|---|
| `data/a.json` (relative) | relative to the directory of the NML file | relative to the current directory of the process |
| `/abs/path`, `file:///abs/path` | only inside the directory of the NML file (see below) | any file |
| `embed://x.js` | the files of nidium (`src/Embed/`: the DOM), read-only | not available |
| `private://x` | a directory of the application in the user's cache (below), created when first used | not available |
| `user://x` | the home directory of the user (`~/x`) | not available |
| `system://etc/hosts` | the root of the disk (`/etc/hosts`) | not available |
| `http://...`, `https://...` | read only, asynchronously (`File.read()`, `Stream`, images, `import`) | same |

`private://` is `~/Library/Caches/nidium/<identifier>/` on macOS and `$XDG_CACHE_HOME/nidium/<identifier>/`
(`~/.cache/nidium/<identifier>/` by default) on Linux, where `<identifier>` is the `<identifier>` of the `<meta>`
of the NML file with its dots turned into slashes: `com.example.notes` gives
`~/Library/Caches/nidium/com/example/notes/`. Always give your application an identifier: without one the
directory is named `(null)` and is shared by every application without one.

```xml
<application>
    <meta>
        <title>Notes</title>
        <identifier>com.example.notes</identifier>
    </meta>
    ...
</application>
```

In the frontend, plain paths (relative, absolute, `file://`) are confined to the directory of the NML file: a path
that goes outside it (`..`, `/etc/hosts`) is invalid (`new File("..")` throws "FileIO : Invalid file path",
`File.readSync("/etc/hosts")` returns null). This is not a security boundary: `user://` and `system://` reach the
whole disk. It only keeps the paths of an application relative to it.

In the server, the root is `/` and the current directory is the one `nidium-server` was started from: every path
of the system can be used directly, and the frontend schemes (`private://`, `user://`, `system://`, `embed://`)
don't exist there. `private://x` is then read as a relative path `private:/x`, which usually fails.

An application loaded over `http://` (an NML URL) has that URL as its root: relative paths are fetched from the
server, and `file://` locations are refused.

`__dirname` (with a trailing `/`) and `__filename` give the location of the running script.

## File

`File` reads and writes files of the disk, through the local schemes: plain paths, `file://`, and in the
frontend `private://`, `user://`, `system://`, `embed://` (read). `new File("http://...")` throws: use
`File.read()` or a `Stream` for remote locations.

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
- `options.encoding`: `"utf8"` gives a string decoded from UTF-8. Without it the data is an `ArrayBuffer`.
  Any other value gives a string with one character per byte (Latin-1). **Only `"utf8"` decodes UTF-8**:
  `"utf-8"` gives mojibake (`"cafÃ©"`).

There is no `File.write()` helper: open a `File` (below).

### A File object

```javascript
new File(path [, { encoding: "utf8" }])
```

The object is created closed. Its methods come in two forms: asynchronous ones, run on worker threads, one after
the other in order for each file, with a callback `(err, result)` called on the main thread (`err` is null or a
string: "Open error", "read error", "write error", "Seek error"); and synchronous ones (`...Sync`) that block the
script and throw on error.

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
| `open(mode, cb(err))` | `openSync(mode)` | `mode` is the one of `fopen()`: `"r"`, `"r+"`, `"w"`, `"w+"`, `"a"`, `"a+"`. A directory opens in `"r"` only. `"r"` on a missing file is an error |
| `read(size, cb(err, data))` | `readSync([size])` | reads up to `size` bytes from the current position; `readSync()` without size reads the whole file and opens it in `"r"` if needed |
| `write(data, cb(err, written))` | `writeSync(data)` | a string or an `ArrayBuffer` |
| `seek(position, cb(err))` | `seekSync(position)` | |
| `close()` | `closeSync()` | |
| `listFiles(cb(err, entries))` | | for a directory: `[{ name, type }]`, `type` is `"file"`, `"dir"`, `"link"`, `"socket"` or `"unknown"`; opens the directory if needed |
| | `isDir()` | throws if the file isn't open |
| | `rm()` | deletes the file (`unlink`) |
| | `rmrf()` | deletes a directory and everything in it |

Properties: `filename` (the full path on disk) and `filesize` (the size once opened; 0 before).

The `encoding` option changes both directions: with `"utf8"`, reads give strings and strings are written as UTF-8.
**Without it, a string is written as Latin-1**: each character becomes one byte and anything above U+00FF is
truncated (`"→"` is written as the byte `0x92`). Write text with `{ encoding: "utf8" }`, or write an
`ArrayBuffer` (`new TextEncoder().encode(text).buffer`).

The callbacks keep the object alive while an operation is pending; you don't need to keep a reference.

## fs.readDir

```javascript
fs.readDir("/var/log", (entry) => console.log(entry.name));
```

Lists a directory on a worker thread and calls the callback once per entry (`{ name }`, without `.` and `..`).
There is no call at the end and no error: a missing directory just gives no entry. The path is a raw path of the
system, relative to the current directory of the process, without schemes nor the confinement of the frontend.
Prefer `new File(dir).listFiles()`, which resolves paths like the rest, gives the types and calls once.

## Stream

A `Stream` reads any location (local schemes, `http://`, `https://`) by packets of a fixed size, without keeping
what was read: the right tool for big files and downloads.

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
| `getNextPacket()` | the next packet as an `ArrayBuffer`; `null` when not enough data arrived yet; **throws** "Stream has ended" after the last packet |
| `seek(position)` | moves the reading position (HTTP uses range requests) |
| `stop()` | stops reading |
| `filesize` | the size, once known |
| `onavailabledata()` | data can be read |
| `onerror(code)` | open, read or seek error |

A stream that was started stays alive until the end of the process.

Over HTTP the body is kept in memory that never moves; without `Content-Length`, 1 GB of address space is
reserved (not memory used), and a stream read by packets discards what was read.

## DB

A persistent key-value store (LevelDB), synchronous, for settings, caches and application state. It replaces
`localStorage` and IndexedDB.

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
| `set(key, value)` | `key` must be a string; `value` is stored as a structured clone: objects, arrays, `Date`, `Map`, `Set`, `RegExp`, typed arrays, `ArrayBuffer`... not functions nor native objects |
| `get(key)` | a new copy of the value, or `undefined` |
| `delete(key)` | removes a key |
| `close()` | closes it; using it after throws |
| `drop()` | deletes the whole database |

`DB` is not a global: it's a module, `import DB from "DB"` (or `await import("DB")` in a classic script). In the frontend use a `private://`
path; in the server, a plain path (`new DB("data/state")`, its parent directory must exist).

Writes are not synced to the disk one by one (LevelDB's default): a crash of the system can lose the last writes,
not a crash of the process. There is no iteration over the keys, no transactions and no expiry: keep an index
value yourself if you need to list entries.

## Choosing

| Need | Use |
|---|---|
| Settings, small state, a cache of objects | `DB` on `private://` |
| A file the user chose or exported | `File` with `user://` or an absolute path (`system://` in the frontend) |
| Files that come with the application | relative paths (frontend: next to the NML file) |
| A large file, a download, media | `Stream` |
| Read a whole small file once | `File.read()` (async) or `File.readSync()` |

## Performance

- The asynchronous `File` methods, `File.read()` and `fs.readDir` run on worker threads (8 at most, shared by
  nidium): the main thread (layout, rendering, JS) never waits for the disk. Each `File` object runs its
  operations one after the other; different files run in parallel.
- `...Sync` methods and `File.readSync()` block the main thread: fine at startup or for small files, not in an
  animation or a request handler.
- `DB.get()`/`set()` are synchronous but fast; the cost is the structured clone of the
  value, so store several small keys rather than one huge object you rewrite on each change.
- Reading without `encoding` (an `ArrayBuffer`) skips the UTF-8 decoding: do it when the data is binary.
- `Stream` keeps memory flat for any size; `File.read()` and the `HTTP` client keep the whole content.

## Pitfalls

- Only `encoding: "utf8"` decodes and encodes UTF-8. `"utf-8"` is Latin-1, and writing a string without encoding
  truncates every character above U+00FF.
- Give the application an `<identifier>`, or `private://` is a directory named `(null)` shared with other
  applications.
- `private://`, `user://`, `system://` and `embed://` don't exist in the server.
- In the frontend, plain paths can't leave the directory of the NML file: use `user://` or `system://` to reach
  other files.
- `File.open(mode)` without a callback throws: the asynchronous methods require their callback.
- `File.readSync()` returns null on a missing file, it doesn't throw; `openSync()`/`readSync()` on an object
  throw.
- `getNextPacket()` throws after the last packet; when the size is a multiple of the packet size there is no
  short packet to tell you, so catch it.
- `fs.readDir` uses raw system paths relative to the process, not the paths of the application.
- A read of a `File` object is limited to the size the file had when it was opened: device files
  (`/dev/urandom`), pipes and files whose size the system reports as 0 (`/proc` on Linux) read as empty.
