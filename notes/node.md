# The modules of Node.js (`node:fs`, `node:path`, `node:process`...)

Since 2026-12-27 (asked by the user: `os`, `process`, `path`, `child_process`, `events` and `fs`, working "the same as in node",
without libuv). `docs/api/node-*.md` and `docs/api/process.md` are what applications are told.

## What there is

`fs`, `fs/promises`, `path`, `path/posix`, `path/win32`, `os`, `process`, `child_process`, `events`, and what they need: `buffer`,
`string_decoder`, `stream`, `stream/promises`. `zlib` since 2026-12-28. With `node:` or without; `process` is also the global. The names, the arguments, the errors
(`code`, `errno`, `syscall`, `path`, the text) are the ones of Node.js 26.

There is still no `require()` for applications (`tests/jsunittest/Node/modules.js` checks it): the files of `src/Binding/node` are wrapped in a
function whose parameter has that name, given to them only.

## How it's made

| | |
|---|---|
| `src/Core/Files.*`, `ChildProcess.*`, `FileWatcher.*`, `System.*` | the system, for macOS, iOS, Linux and Windows. No JS; an error is `-errno`, on Windows too |
| `src/Core/Compressor.*` | gzip, deflate and the decoder of brotli, for `zlib`. No JS |
| `src/Binding/JSNode.*` | the natives over them, one object per main context: a table of operations for files, and small functions |
| `src/Binding/node/*.js` | the modules. `bootstrap.js` loads them, has the queue of `nextTick()` and gives what comes from the threads |
| `readable-stream` (`cmake/Dependencies.cmake`) | `stream`: the package Node.js makes of its own streams |
| `tools/embed_node.py` | compresses all of them into `NodeModules.h` when they change: a change there needs a build (not like `src/Embed`) |

- A function of `fs` is written once (`work` in `fs.js`): it returns a `call()`, or a generator that yields some. `runSync()`, `run()` (callback) and
  `promised()` run it. So the three forms can't differ.
- An asynchronous operation is a `NodeTask`, with its `Work`, on the threads of the tasks (`Core::Managed`), each on its own: they run in parallel. What it
  finds comes back as a message.
- `child_process`: `posix_spawn()` or `fork()`/`exec()` as the options ask, a thread reads each pipe. On Windows `CreateProcessW()`, with the
  quoting and the look-up in `PATH` of libuv written again.
- `watch()`: FSEvents for a directory of macOS, kqueue for a file there and for iOS (FSEvents gives what was done to a file before, as a "rename"),
  inotify on Linux (one per directory when it's recursive, made in JS), `ReadDirectoryChangesW()` on Windows.
- `process.nextTick()`: `JSNode::RunJobs()` runs the ticks, then the jobs of the promises, until there are none, when the outermost call to JS
  returns. JS writes a byte (`flag`) when there are some, so a turn without any costs a test.
- `process.env` is a `Proxy` without a trap to read: npm packages look at `NODE_ENV` all the time (15 ns a read, 2026-12-27).
- `path.js` is the file of Node.js, with its licence (`LICENSE_nidiumcore`). The rest was written for nidium.

## What isn't as in Node.js, on purpose

- `process.versions.node` isn't defined, and `Buffer` isn't a global: packages look at them to know if they run in Node.js, then ask for the rest.
- `process.cwd()` is the directory of the application. It lost its final `/` that day; what in our JS makes the base of the URLs reads
  `process._location`.
- `fork()` and IPC throw (`ERR_FEATURE_UNAVAILABLE_ON_PLATFORM`): there is no Node.js to run.
- The `stdio` of a child can't be the stream of another: ours are read by a thread, the other would get a pipe we read too.
- No `beforeExit`: nidium ends when its window closes. `exit` is told by `process.exit()` and by `UIInterface::quit()` (Cocoa has its own).
- No `glob()`, `matchesGlob()`, `openAsBlob()`; the listeners of an `EventTarget` aren't counted; not in a `Thread`.
- `fs` also takes `private://`, `user://` and `system://` (`kOurSchemes`): they are places of the disk. The server has none.
- The global `fs` and its `readDir()` are gone.
- `zlib` has no compression with brotli nor zstd (nothing for them is linked) and no zip archives (experimental in Node.js, since 26.8): what
  isn't there isn't exported, so that a package that looks finds out. `gzip(null, callback)` throws, Node.js never calls back.

## zlib

`Core/Compressor` has the state of zlib or of the decoder of brotli, made with the first bytes. For JS it's an `ArrayBuffer` whose memory is
the object (`JSNodeNatives::compressor()`): it's freed with it, or when the thread that works for it is done, without a table to keep. zlib.js
never gives it (`#compressor`): writing in it would be writing in the object. `HTTPDecoder` is apart: it's as lenient as browsers are, this
one as Node.js is.

- What takes a callback is one step in a thread, for all the data. A stream does one step per `chunkSize` of what comes out, as Node.js.
- `deflateParams()` refuses to have no room for its output, though there is nothing to write after the flush: it gets some, and it's an error if it
  uses it.
- Compared with Node.js 26.12 by running one script in both (2026-12-28, not kept): 1200 damaged files, cut ones, what follows
  the end, dictionaries, flushes: the same results and errors. The sizes differ by a few bytes: Node.js has the zlib of Chromium.
- 21.6 MB of JS (macOS, arm64, 2026-12-28; Node.js in brackets): `gzipSync()` 281 ms (172), `gunzipSync()` 21 (16), a stream of
  `createGunzip()` 45 (26), 5000 small `gzip()` 17 (42).

## Measured (macOS, arm64, 2026-12-27)

What `process` got takes 1 ms when nidium starts (`events` and the errors are loaded with it). The others are loaded when they're imported: `child_process`, which needs
`fs` and `stream`, 0.8 ms.

## Tests

`tests/jsunittest/Node/*.js`, on both products. To compare with Node.js, its own tests (`test/parallel`, v26.12.1) were run with a small module that
gave them `require`, `common` and `assert` (not kept). What still failed then was looked at
one by one: `fork`, `util.inspect()`, mocks of the inside of Node.js, limits of 2 GB, deprecation warnings. Its tests of `process` weren't run
(they send signals, abort, change users): only ours cover it.
