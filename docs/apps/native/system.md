# System: globals, modules, threads

What every script has, in the frontend and in the server: the language level, timers and the web globals
(`URL`, `TextEncoder`, `structuredClone`...), `console`, `process`, the `OS`, `VM` and `DB` modules, `Thread`
(JavaScript on another thread), modules (`import`, npm packages), and what the garbage collector does
that an application can see. Files are in [files.md](files.md), the network in [network.md](network.md).

- [The language](#the-language)
- [Timers and tasks](#timers-and-tasks)
- [Web globals](#web-globals)
- [console](#console)
- [Script location and loading](#script-location-and-loading)
- [process](#process)
- [OS](#os)
- [Modules](#modules)
- [Thread](#thread)
- [VM](#vm)
- [Native code: ctypes](#native-code-ctypes)
- [Errors](#errors)
- [Garbage collection](#garbage-collection)
- [Pitfalls](#pitfalls)

## The language

The engine is SpiderMonkey 153 ESR (the one of Firefox 153 ESR): current JavaScript, with what Firefox ships by
default. Checked to work: classes with private fields and static blocks, `using` and `DisposableStack`, top-level
`await` in modules, `Temporal`, iterator helpers, the new `Set` methods, `Promise.withResolvers()`/`Promise.try()`,
`Array.fromAsync()`, `Object.groupBy()`, `RegExp.escape()`, `Uint8Array.fromBase64()`, `Float16Array`,
`Math.sumPrecise()`, `Error.isError()`, `Intl` with full locale data (`Intl.Segmenter`, number and date formats),
`WeakRef`, `FinalizationRegistry`, `WebAssembly`. Not there: decorators (a syntax error), `SharedArrayBuffer`.

Differences for code written for nidium before 2026 (SpiderMonkey 45): the Mozilla extensions are gone
(`for each`, array comprehensions, `toSource()`...), there is no `require()` (see [Modules](#modules)), the file
given to the server is a module and so always strict (`--strict`/`-s` now makes the classic scripts strict too, the
ones `load()` runs; it used to only add warnings), bound functions can't be given to a `Thread`, and native
modules must be rebuilt.

## Timers and tasks

| | |
|---|---|
| `setTimeout(fn, ms, ...args)` | returns a number. **At least 8 ms**: `setTimeout(fn, 0)` runs after about 8 ms |
| `setInterval(fn, ms, ...args)` | at least 8 ms. An interval keeps its rhythm: the next run is scheduled from when it should have run, so it doesn't drift |
| `clearTimeout(id)`, `clearInterval(id)` | the same function; ignores what isn't a timer id |
| `setImmediate(fn, ...args)` | runs `fn` at the next turn of the loop. Returns `null`: it can't be cancelled (`clearImmediate` exists but has nothing to clear) |
| `queueMicrotask(fn)` | runs `fn` when the current script or callback finishes, like a promise reaction |
| `requestAnimationFrame(fn)` | frontend only, see [window.md](window.md) |

All timers run on the event loop of the main thread. The loop sleeps between them: an application with nothing
scheduled uses no CPU. In the frontend, every timer that runs makes the frame logic run (layout, then drawing
only if something visible changed): stop timers you don't need (see [performance.md](../performance.md)).

Promise reactions and microtasks run after each callback that nidium makes into JS (a timer, an event, a socket
callback), before the next one.

## Web globals

Native and available in both products (inside a `Thread`, only `URL`, `URLSearchParams`, `TextEncoder` and
`TextDecoder`):

| | Notes |
|---|---|
| `URL`, `URLSearchParams` | the WHATWG URL parser (ada): `new URL(url, base)`, `URL.parse()`, `URL.canParse()`, `searchParams`, `toJSON()` |
| `TextEncoder` | UTF-8: `encode()`, `encodeInto()` |
| `TextDecoder` | **UTF-8 only**: another label (`"latin1"`, `"utf-16le"`) throws a `RangeError`. `fatal`, `ignoreBOM`, `decode(bytes, { stream: true })` |
| `structuredClone(value)` | deep copy (objects, arrays, `Map`, `Set`, `Date`, `RegExp`, typed arrays, `ArrayBuffer`...). What can't be cloned (a function, a native object) throws a `DataCloneError` `DOMException` in the frontend, a `TypeError` in the server |
| `atob()`, `btoa()` | base64 of binary strings (one byte per character). `btoa("→")` throws (`InvalidCharacterError` in the frontend, a `TypeError` in the server). For text, go through `TextEncoder`, or `Uint8Array.prototype.toBase64()` |
| `performance.now()`, `performance.timeOrigin` | milliseconds with decimals, since the start of the process; the clock `requestAnimationFrame()` times use |
| `global`, `self` (and `window` in the frontend) | the global object |

Not there: `fetch`, `XMLHttpRequest`, `Blob`, `FormData`, `Headers`, `crypto` (no `crypto.getRandomValues()` nor
`randomUUID()`: see [ctypes](#native-code-ctypes) for random bytes of the system), `localStorage`, `Worker`,
`Buffer`, `EventSource`. See
[from-the-browser.md](../from-the-browser.md) for what replaces them. Every application of the frontend, with
`<application dom="none">` too, has more: `Event`, `CustomEvent`, `EventTarget`, `AbortController`, `DOMException`,
`MessageChannel`, `navigator`, `requestIdleCallback()`, `reportError()`. Standard applications (every NML file
but the ones with `dom="none"`) add what needs a document: `location`, `matchMedia()`, `getComputedStyle()`, the
classes of the nodes... (see [the DOM](../dom/README.md)).

`Debug.serialize(value)` gives the structured clone of a value as an `ArrayBuffer`, and
`Debug.unserialize(buffer)` reads it back: a binary format to save values to a file.

## console

`console.log()`, `console.info()`, `console.warn()` and `console.error()` are the same function: they convert
each argument with `String()`, join them with spaces and write the line. **Everything goes to stdout**, errors
included, and objects print as `[object Object]`: log `JSON.stringify(value)`. `console.write(text)` writes
without a line feed. In the frontend `console.show()`, `console.hide()` and `console.clear()` act on the console
window of nidium, when it was built with it.

There is no formatting with `%s`. The server has nothing else. The frontend adds simple versions of the rest of
the console of the web: `debug()`, `dir()` and `table()` (which log their arguments as `log()` does), `trace()`
(with the stack), `assert()`, `count()`/`countReset()`, `time()`/`timeLog()`/`timeEnd()`, and `group()`/`groupEnd()`
(which don't indent).

## Script location and loading

- In a module, `import.meta.url` is its location as a URL, `import.meta.filename` its path and
  `import.meta.dirname` its directory: prefer them.
- `__filename`: the absolute path of the script that reads it, classic or module; `__dirname`: its directory,
  with a trailing `/` (`import.meta.dirname` has none). In code without a file (`VM.run()`, `new Function()`,
  `eval()`) `__dirname` is `undefined` and `__filename` is the name the engine gives that code.
- `load(location)`: runs another script synchronously in the global scope, as a classic script (like a
  `<script>`). Local schemes only (`embed://`, files): `load("http://...")` throws. Prefer modules.

## process

| | |
|---|---|
| `process.argv` | the arguments. In the server: the script, then what follows it (`nidium-server app.js --port 8080` gives `["app.js", "--port", "8080"]`); the options of `nidium-server` itself are not included |
| `process.env` | the environment when the process started (a plain object: changing it changes nothing for the system). `process.env.NODE_ENV` is `"development"` in the frontend unless the environment sets it, undefined in the server |
| `process.workerId` | in the server, the number of the worker (1, 2...); 0 in the frontend |
| `process.cwd()` | the current directory, with a trailing `/` |
| `process.exit([code])` | ends the process at once, with this code (0 by default). Nothing after it runs, no event is fired |
| `process.shutdown()` | stops the event loop: the server worker then ends (with the code 1) |
| `process.setSignalHandler(fn)` | server: called on SIGINT, SIGTERM or SIGQUIT. Return `false` to keep running; anything else lets the process end |
| `process.getOwner()` | `{ uid, gid, user, group }` |
| `process.setOwner(user [, group])` | changes the user (and group) of the process, by name or id: drop root privileges after binding a port below 1024 |

## OS

```javascript
import OS from "OS";        // or: import { platform, language } from "OS"
OS.platform;    // "mac" or "linux"
OS.language;    // frontend only: the language of the user, a BCP 47 tag ("en-US", "fr-FR")
```

`OS` is a module, not a global. In the server `OS.language` is undefined (read `process.env.LANG`).

## Modules

nidium only has ES modules: there is no `require()`, no `module.exports`, no CommonJS. The details are in
`docs/en/guide/javascript/modules.md`; in short:

- **Where**: in the server, the file given to `nidium-server` is a module, whatever its extension (`.js` or
  `.mjs`). In the frontend, `<script type="module" src="main.js">` in `<assets>` (deferred: it runs once the
  layout is in the document). `import()` works in any script and returns a promise. `import.meta.url`,
  `import.meta.filename`, `import.meta.dirname`. JSON modules (`import data from "./x.json"`). Top-level `await`.
- **The modules of nidium** are imported by their name: `import OS from "OS"`, `import DB from "DB"`,
  `import VM from "VM"`. The object is the default export, and each of its own properties, methods included, is
  also a named export: `import OS, { platform } from "OS"`.
- **Specifiers**: `./x.js` and `../x.js` are relative to the importing file; `/x.js`, `http://...`,
  `embed://...` are locations; a missing extension tries `.js`, `.mjs` and `.json`; a directory goes
  through its `package.json` or `index.js`.
- **Plain names** (`"vue"`, `"@scope/pkg/sub"`): first the modules of nidium (`"DB"`, `"OS"`, `"VM"`), then the
  `modules` and `node_modules` directories of the importing file's directory and of each parent, then the
  directories of the `NIDIUM_MODULE_PATH` environment variable (separated by `:`). `package.json` is read:
  `exports` (with the conditions `nidium`, `browser`, `import`, `module`, `default`), then `module`, then `main`,
  then `index.js`.
- **npm packages**: the ones published as ES modules (Vue, three.js) are imported as they are: `npm install` in
  the application's directory and import. A CommonJS file is read as a module, where `module` and `require`
  don't exist: a package that is only CommonJS (React) goes through a bundler, Vite with `vite-plugin-nidium`
  ([../vite.md](../vite.md)).
- Each location is evaluated once. `import` isn't confined to the application directory.

```javascript
// main.js (server) or a <script type="module"> (frontend)
import { parse } from "./lib/parser.js";
import config from "./config.json" with { type: "json" };
import DB from "DB";

const db = new DB("data/cache");
```

A shared library made with `NIDIUM_JS_REGISTER_MODULE()` (a `.dylib` on macOS, a `.so` on Linux) is imported by its
path: `import { hello } from "./libhello.dylib"`, or `await import(...)`. What it registers is the default export, and
its properties are named exports. It must be built against this version of nidium and of its JavaScript engine.

## Thread

Runs a function on another thread, in its own JavaScript context. For CPU work (parsing, compression,
computation) that would block the event loop.

```javascript
const worker = new Thread(function (items, factor) {
    let total = 0;
    for (const item of items) {
        total += item.weight * factor;
        if (total > 1e6) send({ progress: total });     // a message to the main thread
    }
    return total;                                        // the result, given to "complete"
});

worker.onmessage = (ev) => console.log("progress", ev.data.progress);
worker.oncomplete = (ev) => console.log("result", ev.data);
worker.start(bigArray, 2);                               // the arguments of the function
```

- The function is turned into source text and compiled again in the thread: **it has no access to its closure**
  nor to the globals of the main context. Everything it needs comes through the arguments. A bound function or a
  native function can't be given (`new Thread()` throws).
- The arguments of `start()`, what `send()` sends and the returned value are copied with the structured clone
  (like `structuredClone()`): plain data, `Map`, `Set`, `Date`, typed arrays, `ArrayBuffer`s (copied, not
  transferred).
- Events: `message` (each `send(data)`; `ev.data`) and `complete` (when the function returns; `ev.data` is its
  result, `null` if it threw). Use `onmessage`/`oncomplete` or `addEventListener()`.
- Inside the thread: the language, `send()`, `console`, `URL`, `URLSearchParams`, `TextEncoder`, `TextDecoder`.
  **No timers, no `import()` (rejected), no files, no network, no DOM, no canvas.** The function runs
  to its end; it can't wait for anything.
- Communication is one way after `start()`: the main thread can't send messages to a running thread. To give it
  new work, start another `Thread`.
- `start()` can be called once per object. There is no way to stop a running thread from JS; all are stopped
  when the process ends. An exception in the thread is written on the console with its location.
- Each thread creates a JavaScript context: starting a thread that does nothing and getting its `complete` event
  takes about 1.5 ms (measured on an M-series Mac), plus the cost of copying the arguments and the result. Use
  threads for work that takes longer than that, and batch the data (one big argument is cheaper than many
  messages).

## VM

Runs code from a string, in the current global, in a given scope, or in a separate global (a sandbox).

```javascript
import VM from "VM";

VM.run("1 + 2");                                           // 3
VM.run("x * 2", { scope: { x: 21 } });                     // 42: names resolve in the object first
const sandbox = { x: 1 };
VM.run("var y = x + 1; x = 10", { sandbox });              // runs in a new global made of sandbox
sandbox.x;                                                  // 10
sandbox.y;                                                  // 2
```

`VM.run(code, options)`: `code` is a string (or a `Stream`); `options`: `scope` (an object whose properties are
visible as variables, the globals stay visible), `sandbox` (an object that becomes the global of a new
compartment: the globals of the application aren't visible, and what the code declares lands on the object),
`filename` and `lineOffset` (for the messages and stack traces), `debugger` (sandbox only). Returns the value of
the last expression. A sandbox isolates names, not resources: it's not a security boundary for hostile code.

## Native code: ctypes

`ctypes` is a global: an application can open a shared library and call its C functions.

```javascript
import OS from "OS";

const libc = ctypes.open(OS.platform == "mac" ? "libSystem.dylib" : "libc.so.6");
const getpid = libc.declare("getpid", ctypes.default_abi, ctypes.int32_t);
getpid();
```

`declare(name, ctypes.default_abi, returnType, ...argumentTypes)` gives a function. A wrong declaration crashes
the process. A function keeps its library open as long as it exists; after `library.close()` the functions that
were declared throw.

| | |
|---|---|
| numbers | `bool`, `char`, `short`, `int`, `long`, `long_long` and their `unsigned_` versions, `int8_t` to `uint64_t`, `size_t`, `ssize_t`, `intptr_t`, `uintptr_t`, `float`, `double`. A number that doesn't fit its type wraps, as a cast of C does. The integers of 64 bits are numbers too: exact up to 2^53 |
| `void_t` | what a function that returns nothing returns |
| `voidptr_t`, `type.ptr` | a pointer. One that is returned is an object: `isNull()`, `readString()` (the UTF-8 text it points to, up to its zero), and it can be given back to a function as it is |
| `type.array(n)` | `new (ctypes.int32_t.array(16))()` is a typed array of 16 elements, with `address()` |

What can be given for a pointer: a pointer a function returned, `null`, a typed array, an `ArrayBuffer` or a
`DataView` (the address of its bytes: the function reads and writes them in place), and a string for a pointer
to `char` (its UTF-8 text with a zero after it, which only lasts for the call).

The names are the ones of js-ctypes, the FFI of old Firefox extensions, of which this is a part: there is no
`StructType` (lay a structure out in an `ArrayBuffer` with a `DataView`), no callback (a C function can't call
JavaScript back), no function with a variable number of arguments (`printf`), and one ABI.

Random bytes for secrets, since there is no `crypto.getRandomValues()` (reading `/dev/urandom` with `File`
doesn't work, see [files.md](files.md#pitfalls)):

```javascript
// macOS; on Linux, getrandom(buf, size, 0) of libc.so.6 does the same
const libc = ctypes.open("libSystem.dylib");
const fill = libc.declare("arc4random_buf", ctypes.default_abi, ctypes.void_t, ctypes.voidptr_t, ctypes.size_t);
const bytes = new Uint8Array(16);
fill(bytes, bytes.length);
```

## Errors

An exception nobody catches, in a script or a callback, is written on the console with its file, line and stack,
and the application goes on: the other callbacks keep running. A rejected promise nobody handles is reported the
same way. A syntax error in the main script is reported and the process keeps running (the server doesn't exit).
In a standard frontend application these first become `error` and `unhandledrejection` events of `window`
(see [the DOM](../dom/README.md)).

## Garbage collection

What an application can see of the collector:

- nidium starts a collection every 3 seconds when some JavaScript ran since the last one: the engine doesn't know
  the memory held by native objects (surfaces, images, buffers), so this releases them in time.
- In the main thread, collections are incremental: slices of 2 ms, one per turn of the loop, so a collection
  doesn't freeze a frame. Threads collect in one go. `NIDIUM_NO_INCREMENTAL_GC=1` makes every collection
  non-incremental (to compare).
- After 10 seconds without any JavaScript, one shrinking collection compacts the heap and drops compiled code: the
  first calls after a long idle period are a little slower.
- Objects that wait for something keep themselves alive (a socket, an HTTP request, a timer, a playing video, a
  thread...). Event listeners don't keep their target alive: an object nobody references is collected with its
  listeners, which is what you want.
- `WeakRef` and `FinalizationRegistry` work; their callbacks run from the loop.

Allocation patterns matter as usual: a frame or a request handler that allocates many objects makes the
collector work more. Reuse arrays and objects in hot paths.

## Pitfalls

- `setTimeout(fn, 0)` waits about 8 ms: use `queueMicrotask()` or a resolved promise to run "right after", and
  `setImmediate()` for the next turn of the loop.
- `console.error()` writes on stdout, and objects print as `[object Object]`.
- `TextDecoder` is UTF-8 only.
- `OS`, `DB` and `VM` are modules (`import OS from "OS"`), not globals.
- There is no `require()`: a script written for CommonJS (or a package that is only CommonJS) has to be bundled.
- A `Thread` function can't use its closure, timers, `import()` or the network, and can't receive messages after
  `start()`.
- No `crypto.getRandomValues()`: don't use `Math.random()` for secrets; get bytes from the system with
  `ctypes`.
- `process.exit()` ends the process immediately, without running anything else (no pending writes are awaited):
  close files and finish responses first.
