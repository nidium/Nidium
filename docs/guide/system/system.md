---
title: Globals and threads
---

# Globals and threads

This page covers what is available to every script: the language level, timers and the web globals (`URL`,
`TextEncoder`, `structuredClone`...), `console`, `process`, the `OS`, `VM` and `DB` modules, `Thread` (JavaScript
on another thread), modules (`import`, npm packages), and the effects of the garbage collector that an application
can see. For files, see [Files and storage](files.md); for the network, see [Network](network.md).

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
- [Native code](#native-code)
- [Errors](#errors)
- [Garbage collection](#garbage-collection)
- [Pitfalls](#pitfalls)

## The language

The engine is V8 15.9 (as in Chrome 159), so you can write current JavaScript. These features were checked to work:
classes with private fields and static blocks, `using` and `DisposableStack`, top-level `await` in modules,
iterator helpers, the new `Set` methods, `Promise.withResolvers()`/`Promise.try()`, `Array.fromAsync()`,
`Object.groupBy()`, `RegExp.escape()`, `Uint8Array.fromBase64()`, `Float16Array`, `Math.sumPrecise()`,
`Error.isError()`, the `v` flag of regular expressions, `Intl` (`Intl.Segmenter`, number and date formats),
`WeakRef`, `FinalizationRegistry`, `SharedArrayBuffer`, and `WebAssembly` on macOS, Windows and Linux. Not supported:
`Temporal`, decorators (a syntax error), and `WebAssembly` on iOS (it would need to generate machine code).

`Intl` includes data for about 45 languages, the same set as Chromium on iOS (among them Arabic, Chinese, Czech,
Danish, Dutch, English, Finnish, French, German, Greek, Hebrew, Hindi, Indonesian, Italian, Japanese, Korean,
Norwegian, Polish, Portuguese, Russian, Spanish, Swedish, Thai, Turkish, Ukrainian and Vietnamese). Other languages
fall back to the system's language. `Intl.Segmenter` has no Chinese dictionary, so it treats each character as a
word.

If you are upgrading code written for an older version of nidium:

- The non-standard extensions of the old engine are gone (`for each`, array comprehensions, `toSource()`...).
- There is no `require()` (see [Modules](#modules)).
- Modules are always strict.
- A function inside an object passed to a `Thread` throws (a function on its own still works).
- Error messages and `error.stack` use V8's text.
- Native modules must be rebuilt against V8.

## Timers and tasks

| | |
|---|---|
| `setTimeout(fn, ms, ...args)` | returns a number. As in browsers, there is no minimum delay until the fifth nested timer (a timer set by a timer), then at least 4 ms |
| `setInterval(fn, ms, ...args)` | at least 1 ms, then 4 ms from its fifth run. An interval doesn't drift: each run is scheduled from the time the previous one was due |
| `clearTimeout(id)`, `clearInterval(id)` | the same function; ignores anything that isn't a timer id |
| `setImmediate(fn, ...args)` | runs `fn` at the next turn of the loop. Returns `null`: it can't be cancelled (`clearImmediate` exists but has nothing to clear) |
| `queueMicrotask(fn)` | runs `fn` when the current script or callback finishes, like a promise reaction |
| `requestAnimationFrame(fn)` | runs `fn` at the next frame, see [Window and input](../graphics/window.md) |

All timers run on the event loop of the main thread. The loop sleeps between them, so an application with nothing
scheduled uses no CPU. Every timer that runs also triggers the frame logic (layout, then drawing only if something
visible changed), so stop timers you don't need (see [Performance](../concepts/performance.md)).

Promise reactions and microtasks run after each callback from nidium into JS (a timer, an event, a socket
callback), before the next one.

## Web globals

These are native, and available everywhere (inside a `Thread`, only `URL`, `URLSearchParams`, `TextEncoder`,
`TextDecoder` and `crypto`):

| | Notes |
|---|---|
| `URL`, `URLSearchParams` | the WHATWG URL parser (ada): `new URL(url, base)`, `URL.parse()`, `URL.canParse()`, `searchParams`, `toJSON()` |
| `TextEncoder` | UTF-8: `encode()`, `encodeInto()` |
| `TextDecoder` | **UTF-8 only**: another label (`"latin1"`, `"utf-16le"`) throws a `RangeError`. `fatal`, `ignoreBOM`, `decode(bytes, { stream: true })` |
| `crypto` | Web Crypto: `getRandomValues()`, `randomUUID()`, and `crypto.subtle` with SHA, HMAC, AES (GCM, CBC, CTR, KW), RSA, ECDSA and ECDH, Ed25519, X25519, PBKDF2 and HKDF ([Crypto](../../api/crypto.md)) |
| `structuredClone(value)` | deep copy (objects, arrays, `Map`, `Set`, `Date`, `RegExp`, typed arrays, `ArrayBuffer`...). Values that can't be cloned (a function, a native object) throw a `DataCloneError` |
| `atob()`, `btoa()` | base64 of binary strings (one byte per character). `btoa("→")` throws (`InvalidCharacterError`). For text, go through `TextEncoder`, or `Uint8Array.prototype.toBase64()` |
| `performance.now()`, `performance.timeOrigin` | milliseconds with decimals, since the start of the process. `requestAnimationFrame()` times use the same clock |
| `global`, `self`, `window` | the global object |

nidium also has `fetch()`, `Headers`, `Request` and `Response`. Not supported: `XMLHttpRequest`, `Blob`,
`FormData`, `localStorage`, `Worker`, `Buffer`, `EventSource`. See [Coming from the
browser](../getting-started/from-the-browser.md) for their replacements. Every application, including with
`<application dom="none">`, also has `Event`, `CustomEvent`, `EventTarget`, `AbortController`, `DOMException`,
`MessageChannel`, `navigator`, `requestIdleCallback()`, `reportError()`. Standard applications (every NML file
without `dom="none"`) add the globals that need a document: `location`, `matchMedia()`, `getComputedStyle()`, the
node classes... (see [the DOM](../dom/overview.md)).

`Debug.serialize(value)` returns the structured clone of a value as an `ArrayBuffer`, and
`Debug.unserialize(buffer)` reads it back. You can use this binary format to save values to a file.

## console

`console.log()`, `console.info()`, `console.warn()` and `console.error()` are the same function: they convert each
argument with `String()`, join them with spaces and write the line. **Everything goes to stdout**, errors included,
and objects print as `[object Object]`, so log `JSON.stringify(value)`. `console.write(text)` writes without a line
feed. `console.show()`, `console.hide()` and `console.clear()` act on nidium's console window, in builds that
include it.

Formatting with `%s` isn't supported. The other methods of the web console have simple versions: `debug()`, `dir()`
and `table()` (which log their arguments as `log()` does), `trace()` (with the stack), `assert()`,
`count()`/`countReset()`, `time()`/`timeLog()`/`timeEnd()`, and `group()`/`groupEnd()` (which don't indent).

## Script location and loading

- In a module, prefer `import.meta.url` (its location as a URL), `import.meta.filename` (its path) and
  `import.meta.dirname` (its directory).
- `__filename`: the absolute path of the script that reads it, classic or module; `__dirname`: the directory of
  that script, with a trailing `/` (`import.meta.dirname` has none). In code without a file (`VM.run()`,
  `new Function()`, `eval()`) `__dirname` is `undefined` and `__filename` is the name the engine uses for that
  code.
- `load(location)`: runs another script synchronously in the global scope, as a classic script (like a `<script>`).
  It only accepts local schemes (`embed://`, files): `load("http://...")` throws. Prefer modules.

## process

| | |
|---|---|
| `process.argv` | the arguments: `[executable, file, ...arguments]` |
| `process.env` | the environment when the process started. What you change is given to the programs you start. `process.env.NODE_ENV` is `"development"` unless the environment sets it |
| `process.cwd()` | the current directory: the one of the application |
| `process.exit([code])` | ends the process at once, with this code (0 by default). Only the listeners of its `exit` event run |
| `process.getOwner()` | `{ uid, gid, user, group }` |
| `process.setOwner(user [, group])` | changes the user (and group) of the process, by name or id. Neither exists on Windows: they throw |

It also has most of what the `process` of Node.js has: `nextTick()`, `platform`, `pid`, `stdout`, `hrtime()`, `memoryUsage()`, the signals and
`uncaughtException`... See [process](../../api/process.md#as-in-nodejs).

## OS

```javascript
import OS from "OS";        // or: import { platform, language } from "OS"
OS.platform;    // "mac", "windows", "linux" or "ios"
OS.language;    // the language of the user, a BCP 47 tag ("en-US", "fr-FR")
```

`OS` is a module, not a global. For the memory, the processors or the directories of the system, see
[`node:os`](../../api/node-os.md).

## Modules

nidium only has ES modules: there is no `require()`, `module.exports` or CommonJS. The details are in
[Modules](modules.md); in short:

- **Where**: `<script type="module" src="main.js">` in `<assets>` (deferred: it runs once the layout is in the
  document). `import()` works in any script and returns a promise. `import.meta.url`, `import.meta.filename` and
  `import.meta.dirname`, JSON modules (`import data from "./x.json"`) and top-level `await` are supported.
- **nidium's own modules** are imported by name: `import OS from "OS"`, `import DB from "DB"`,
  `import VM from "VM"`. The default export is the module object, and each of its own properties, methods included,
  is also a named export: `import OS, { platform } from "OS"`.
- **The ones of Node.js**: `node:fs`, `node:path`, `node:os`, `node:process`, `node:child_process`, `node:events`, `node:buffer` and
  `node:stream`, with or without `node:` ([the list](modules.md#the-modules-of-nodejs)).
- **Specifiers**: `./x.js` and `../x.js` are relative to the importing file; `/x.js`, `http://...`, `embed://...`
  are locations; for a missing extension, nidium tries `.js`, `.mjs` and `.json`; a directory goes through its
  `package.json` or `index.js`.
- **Plain names** (`"vue"`, `"@scope/pkg/sub"`): nidium looks in its own modules first (`"DB"`, `"OS"`, `"VM"`, and the ones of Node.js),
  then in the `modules` and `node_modules` directories next to the importing file and in each parent directory,
  then in the directories listed in the `NIDIUM_MODULE_PATH` environment variable (separated by `:`). From
  `package.json`, it reads `exports` (with the conditions `nidium`, `browser`, `import`, `module`, `default`), then
  `module`, then `main`, then falls back to `index.js`.
- **npm packages**: packages published as ES modules (Vue, three.js) work as they are: run `npm install` in the
  application directory and import them. A CommonJS file is read as a module, where `module` and `require` don't
  exist, so a package that is only CommonJS (React) needs a bundler: Vite with `vite-plugin-nidium` ([Building with
  Vite](../getting-started/vite.md)).
- Each location is evaluated once. `import` isn't confined to the application directory.

```javascript
// main.js: <script type="module" src="main.js">
import { parse } from "./lib/parser.js";
import config from "./config.json" with { type: "json" };
import DB from "DB";

const db = new DB("private://cache");
```

A shared library made with `NIDIUM_JS_REGISTER_MODULE()` (a `.dylib` on macOS, a `.so` on Linux; not on Windows yet) is imported by its
path: `import { hello } from "./libhello.dylib"`, or `await import(...)`. The object it registers is the default
export, and the properties of that object are named exports. It must be built against this version of nidium and
its JavaScript engine.

## Thread

`Thread` runs a function on another thread, in its own JavaScript context. Use it for CPU work (parsing,
compression, computation) that would block the event loop.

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

- The function is turned into source text and compiled again in the thread: **it has no access to its closure** or
  to the globals of the main context. Pass everything it needs as arguments. Bound and native functions aren't
  accepted (`new Thread()` throws).
- The arguments of `start()`, the values passed to `send()` and the returned value are copied: plain data, `Map`,
  `Set`, `Date`, typed arrays, `ArrayBuffer`s (copied, not transferred). A native object (`Canvas`, `ImageData`)
  arrives as an empty object.
- Events: `message` (each `send(data)`; `ev.data`) and `complete` (when the function returns; `ev.data` is its
  result, `null` if it threw). Use `onmessage`/`oncomplete` or `addEventListener()`.
- Inside the thread, you can use the language, `send()`, `console`, `URL`, `URLSearchParams`, `TextEncoder`,
  `TextDecoder`, `crypto` and `nativeModule()`. **No timers, no `import()` (rejected), no files, no network, no
  DOM, no canvas.** The function runs to its end; it can't wait for anything.
- Communication is one way after `start()`: the main thread can't send messages to a running thread. To run new
  work, start another `Thread`.
- `start()` can be called once per object. You can't stop a running thread from JS; all threads are stopped when
  the process ends. An exception in the thread is written to the console with its location.
- Each thread creates a JavaScript context: starting a thread that does nothing and getting its `complete` event
  takes about 1.5 ms (measured on an M-series Mac), plus the cost of copying the arguments and the result. Use
  threads for work that takes longer than that, and batch the data (one big argument is cheaper than many
  messages).

## VM

`VM` runs code from a string, in the current global, in a given scope, or in a separate global (a sandbox).

```javascript
import VM from "VM";

VM.run("1 + 2");                                           // 3
VM.run("x * 2", { scope: { x: 21 } });                     // 42: names resolve in the object first
const sandbox = { x: 1 };
VM.run("var y = x + 1; x = 10", { sandbox });              // runs in a new global made of sandbox
sandbox.x;                                                  // 10
sandbox.y;                                                  // 2
```

`VM.run(code, options)` returns the value of the last expression. `code` is a string (or a `Stream`). The options
are `scope` (an object whose properties are visible as variables, while the globals stay visible), `sandbox` (an
object that becomes the global of a new context: the application's globals aren't visible, and the variables the
code declares are set on the object), `filename` and `lineOffset` (for the messages and stack traces). A sandbox
isolates names, not resources: it's not a security boundary for hostile code.

## Native code

An application can open a shared library and call its functions without writing a binding: see [Write native
code](../native/write-native-code.md).

## Errors

An uncaught exception, in a script or a callback, is written to the console with its file, line and stack, and the
application goes on: the other callbacks keep running. An unhandled promise rejection is reported the same way. A
syntax error in the main script is reported and the process keeps running. In a standard application these first
become `error` and `unhandledrejection` events on `window` (see [the DOM](../dom/overview.md)).

## Garbage collection

The collector affects an application in these ways:

- The engine knows how much memory canvases and images use, and collects them when it adds up. It can't see other
  resources (WebGL and WebGPU buffers and textures, connections), so nidium also starts a collection every 10
  seconds if any JavaScript ran since the last one.
- Collections are incremental and concurrent: the engine marks in small steps while the script runs, and on its own
  threads, so a collection doesn't freeze a frame. `NIDIUM_NO_INCREMENTAL_GC=1` makes every collection
  non-incremental (to compare).
- After 10 seconds without any JavaScript, one shrinking collection compacts the heap and drops compiled code, so
  the first calls after a long idle period are a little slower.
- Objects that wait for something keep themselves alive (a socket, an HTTP request, a timer, a playing video, a
  thread...). Event listeners don't keep their target alive: an unreferenced object is collected with its
  listeners, which is what you want.
- `WeakRef` and `FinalizationRegistry` work; their callbacks run from the loop.

Allocation patterns matter as usual: a frame that allocates many objects makes the collector work more. Reuse
arrays and objects in hot paths.

## Pitfalls

- `setTimeout(fn, 0)` runs at the next turn of the loop, but when each timer sets the next one, the delay is at
  least 4 ms from the fifth: use `queueMicrotask()` or a resolved promise to run "right after".
- `console.error()` writes to stdout, and objects print as `[object Object]`.
- `TextDecoder` is UTF-8 only.
- `OS`, `DB` and `VM` are modules (`import OS from "OS"`), not globals.
- There is no `require()`: you have to bundle a script written for CommonJS (or a package that is only CommonJS).
- A `Thread` function can't use its closure, timers, `import()` or the network, and can't receive messages after
  `start()`.
- `process.exit()` ends the process immediately, without running anything else (no pending writes are awaited):
  close files and finish responses first.
