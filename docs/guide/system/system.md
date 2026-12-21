---
title: Globals and threads
---

# Globals and threads

What every script has: the language level, timers and the web globals
(`URL`, `TextEncoder`, `structuredClone`...), `console`, `process`, the `OS`, `VM` and `DB` modules, `Thread`
(JavaScript on another thread), modules (`import`, npm packages), and what the garbage collector does
that an application can see. Files are in [Files and storage](files.md), the network in [Network](network.md).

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

The engine is V8 15.9 (the one of Chrome 159): current JavaScript. Checked to work: classes with private fields and
static blocks, `using` and `DisposableStack`, top-level `await` in modules, iterator helpers, the new `Set` methods,
`Promise.withResolvers()`/`Promise.try()`, `Array.fromAsync()`, `Object.groupBy()`, `RegExp.escape()`,
`Uint8Array.fromBase64()`, `Float16Array`, `Math.sumPrecise()`, `Error.isError()`, the `v` flag of regular
expressions, `Intl` (`Intl.Segmenter`, number and date formats), `WeakRef`, `FinalizationRegistry`,
`SharedArrayBuffer`, and `WebAssembly` on macOS and Linux. Not there: `Temporal`, decorators (a syntax error), and
`WebAssembly` on iOS (it would need to generate machine code).

`Intl` has the data of about 45 languages, the ones of Chromium on iOS (among them Arabic, Chinese, Czech, Danish,
Dutch, English, Finnish, French, German, Greek, Hebrew, Hindi, Indonesian, Italian, Japanese, Korean, Norwegian,
Polish, Portuguese, Russian, Spanish, Swedish, Thai, Turkish, Ukrainian and Vietnamese). Another language is
formatted in the language of the system, as for any language `Intl` doesn't know. `Intl.Segmenter` has no
dictionary of the words of Chinese: its words are cut at each character.

Differences for code written for older versions of nidium: the non-standard extensions of their engine are gone (`for each`, array comprehensions, `toSource()`...), there is no `require()` (see
[Modules](#modules)), modules are always strict, a function
inside an object given to a `Thread` throws (a function alone still goes), the text of the error messages and of
`error.stack` is V8's, and native modules must be rebuilt against V8.

## Timers and tasks

| | |
|---|---|
| `setTimeout(fn, ms, ...args)` | returns a number. No minimum delay, as in browsers: from the fifth timer set by a timer (nested), at least 4 ms |
| `setInterval(fn, ms, ...args)` | at least 1 ms, then 4 ms from its fifth run. An interval keeps its rhythm: the next run is scheduled from when it should have run, so it doesn't drift |
| `clearTimeout(id)`, `clearInterval(id)` | the same function; ignores what isn't a timer id |
| `setImmediate(fn, ...args)` | runs `fn` at the next turn of the loop. Returns `null`: it can't be cancelled (`clearImmediate` exists but has nothing to clear) |
| `queueMicrotask(fn)` | runs `fn` when the current script or callback finishes, like a promise reaction |
| `requestAnimationFrame(fn)` | runs `fn` at the next frame, see [Window and input](../graphics/window.md) |

All timers run on the event loop of the main thread. The loop sleeps between them: an application with nothing
scheduled uses no CPU. Every timer that runs makes the frame logic run (layout, then drawing
only if something visible changed): stop timers you don't need (see [Performance](../concepts/performance.md)).

Promise reactions and microtasks run after each callback that nidium makes into JS (a timer, an event, a socket
callback), before the next one.

## Web globals

Native, and available everywhere (inside a `Thread`, only `URL`, `URLSearchParams`, `TextEncoder`,
`TextDecoder` and `crypto`):

| | Notes |
|---|---|
| `URL`, `URLSearchParams` | the WHATWG URL parser (ada): `new URL(url, base)`, `URL.parse()`, `URL.canParse()`, `searchParams`, `toJSON()` |
| `TextEncoder` | UTF-8: `encode()`, `encodeInto()` |
| `TextDecoder` | **UTF-8 only**: another label (`"latin1"`, `"utf-16le"`) throws a `RangeError`. `fatal`, `ignoreBOM`, `decode(bytes, { stream: true })` |
| `crypto` | Web Crypto: `getRandomValues()`, `randomUUID()`, and `crypto.subtle` with SHA, HMAC, AES (GCM, CBC, CTR, KW), RSA, ECDSA and ECDH, Ed25519, X25519, PBKDF2 and HKDF ([Crypto](../../api/crypto.md)) |
| `structuredClone(value)` | deep copy (objects, arrays, `Map`, `Set`, `Date`, `RegExp`, typed arrays, `ArrayBuffer`...). What can't be cloned (a function, a native object) throws a `DataCloneError` |
| `atob()`, `btoa()` | base64 of binary strings (one byte per character). `btoa("→")` throws (`InvalidCharacterError`). For text, go through `TextEncoder`, or `Uint8Array.prototype.toBase64()` |
| `performance.now()`, `performance.timeOrigin` | milliseconds with decimals, since the start of the process; the clock `requestAnimationFrame()` times use |
| `global`, `self`, `window` | the global object |

`fetch()`, `Headers`, `Request` and `Response` are there, in the frontend. Not there: `XMLHttpRequest`, `Blob`,
`FormData`, `localStorage`, `Worker`,
`Buffer`, `EventSource`. See
[Coming from the browser](../getting-started/from-the-browser.md) for what replaces them. Every application, with
`<application dom="none">` too, also has `Event`, `CustomEvent`, `EventTarget`, `AbortController`, `DOMException`,
`MessageChannel`, `navigator`, `requestIdleCallback()`, `reportError()`. Standard applications (every NML file
but the ones with `dom="none"`) add what needs a document: `location`, `matchMedia()`, `getComputedStyle()`, the
classes of the nodes... (see [the DOM](../dom/overview.md)).

`Debug.serialize(value)` gives the structured clone of a value as an `ArrayBuffer`, and
`Debug.unserialize(buffer)` reads it back: a binary format to save values to a file.

## console

`console.log()`, `console.info()`, `console.warn()` and `console.error()` are the same function: they convert
each argument with `String()`, join them with spaces and write the line. **Everything goes to stdout**, errors
included, and objects print as `[object Object]`: log `JSON.stringify(value)`. `console.write(text)` writes
without a line feed. `console.show()`, `console.hide()` and `console.clear()` act on the console
window of nidium, when it was built with it.

There is no formatting with `%s`. The rest of the web's console has simple versions: `debug()`, `dir()` and `table()` (which log their arguments as `log()` does), `trace()`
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
| `process.argv` | the arguments: `[executable, file, ...arguments]` |
| `process.env` | the environment when the process started (a plain object: changing it changes nothing for the system). `process.env.NODE_ENV` is `"development"` unless the environment sets it |
| `process.cwd()` | the current directory, with a trailing `/` |
| `process.exit([code])` | ends the process at once, with this code (0 by default). Nothing after it runs, no event is fired |
| `process.getOwner()` | `{ uid, gid, user, group }` |
| `process.setOwner(user [, group])` | changes the user (and group) of the process, by name or id |

## OS

```javascript
import OS from "OS";        // or: import { platform, language } from "OS"
OS.platform;    // "mac", "linux" or "ios"
OS.language;    // the language of the user, a BCP 47 tag ("en-US", "fr-FR")
```

`OS` is a module, not a global.

## Modules

nidium only has ES modules: there is no `require()`, no `module.exports`, no CommonJS. The details are in
[Modules](modules.md); in short:

- **Where**: `<script type="module" src="main.js">` in `<assets>` (deferred: it runs once the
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
  ([Building with Vite](../getting-started/vite.md)).
- Each location is evaluated once. `import` isn't confined to the application directory.

```javascript
// main.js: <script type="module" src="main.js">
import { parse } from "./lib/parser.js";
import config from "./config.json" with { type: "json" };
import DB from "DB";

const db = new DB("private://cache");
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
  nor to the globals of the main context. Everything it needs comes through the arguments. A bound function can't be
  given (`new Thread()` throws). A native one isn't refused, but fails when the thread starts.
- The arguments of `start()`, what `send()` sends and the returned value are copied: plain data, `Map`,
  `Set`, `Date`, typed arrays, `ArrayBuffer`s (copied, not transferred). A native object (`Canvas`, `ImageData`) arrives
  as an empty object.
- Events: `message` (each `send(data)`; `ev.data`) and `complete` (when the function returns; `ev.data` is its
  result, `null` if it threw). Use `onmessage`/`oncomplete` or `addEventListener()`.
- Inside the thread: the language, `send()`, `console`, `URL`, `URLSearchParams`, `TextEncoder`, `TextDecoder`,
  `crypto` and `nativeModule()`.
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
context: the globals of the application aren't visible, and what the code declares lands on the object),
`filename` and `lineOffset` (for the messages and stack traces). Returns the value of the last expression. A sandbox isolates names, not resources: it's not a security boundary for hostile code.

## Native code

An application can open a shared library and call its functions, without a binding to write: see
[Write native code](../native/write-native-code.md).

## Errors

An exception nobody catches, in a script or a callback, is written on the console with its file, line and stack,
and the application goes on: the other callbacks keep running. A rejected promise nobody handles is reported the
same way. A syntax error in the main script is reported and the process keeps running.
In a standard application these first become `error` and `unhandledrejection` events of `window`
(see [the DOM](../dom/overview.md)).

## Garbage collection

What an application can see of the collector:

- The engine knows what the pixels of canvases and images weigh, and collects them when they weigh. What it isn't
  told about (the buffers and textures of WebGL and WebGPU, connections) is released by a collection nidium starts
  every 10 seconds when some JavaScript ran since the last one.
- Collections are incremental and concurrent: the engine marks in small steps while the script runs, and on its
  own threads, so a collection doesn't freeze a frame. `NIDIUM_NO_INCREMENTAL_GC=1` makes every collection
  non-incremental (to compare).
- After 10 seconds without any JavaScript, one shrinking collection compacts the heap and drops compiled code: the
  first calls after a long idle period are a little slower.
- Objects that wait for something keep themselves alive (a socket, an HTTP request, a timer, a playing video, a
  thread...). Event listeners don't keep their target alive: an object nobody references is collected with its
  listeners, which is what you want.
- `WeakRef` and `FinalizationRegistry` work; their callbacks run from the loop.

Allocation patterns matter as usual: a frame that allocates many objects makes the
collector work more. Reuse arrays and objects in hot paths.

## Pitfalls

- `setTimeout(fn, 0)` runs at the next turn of the loop, but a chain of timers that set the next one waits at
  least 4 ms from the fifth: use `queueMicrotask()` or a resolved promise to run "right after".
- `console.error()` writes on stdout, and objects print as `[object Object]`.
- `TextDecoder` is UTF-8 only.
- `OS`, `DB` and `VM` are modules (`import OS from "OS"`), not globals.
- There is no `require()`: a script written for CommonJS (or a package that is only CommonJS) has to be bundled.
- A `Thread` function can't use its closure, timers, `import()` or the network, and can't receive messages after
  `start()`.
- `process.exit()` ends the process immediately, without running anything else (no pending writes are awaited):
  close files and finish responses first.
