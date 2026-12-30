---
title: Coming from the browser
---

# Coming from the browser

This page is for people who build web applications. nidium runs JavaScript, HTML-like markup and CSS without a
browser, as a native program. It has no sandbox, so an application reads and writes local files, opens raw TCP
sockets and runs servers. It supports much of the web platform: a DOM made for frameworks like React and Vue, canvases, WebGL,
WebGPU, media elements, and the whole Web Crypto API (`crypto.subtle`, with the same algorithms as browsers). It
lacks other parts (workers, IndexedDB). This page lists the differences and what to use instead, with links to
the reference.

- [The security model](#the-security-model)
- [Two kinds of applications](#two-kinds-of-applications)
- [Markup is XML](#markup-is-xml)
- [URLs and paths](#urls-and-paths)
- [What exists and what doesn't](#what-exists-and-what-doesnt)
- [Networking](#networking)
- [Storage](#storage)
- [Workers become threads](#workers-become-threads)
- [The page lifecycle](#the-page-lifecycle)
- [Pitfalls](#pitfalls)

## The security model

nidium has none of the browser's security model, on purpose: an application is a program the user runs, like any
native program.

- **No sandbox.** An application reads and writes any file the user can (`user://` is the home directory,
  `system://` is the root of the disk, see [Files and storage](../system/files.md)), and can even call C libraries
  through `ctypes` (see [Write native code](../native/write-native-code.md)).
- **No same-origin policy, no CORS.** `HTTP` requests go to any host with any headers; nothing checks
  `Access-Control-Allow-Origin`. `location.origin` is `"null"`.
- **Raw sockets and servers.** An application can open TCP and UDP sockets, and listen: `HTTPServer`,
  `WebSocketServer`, `Socket.listen()` (see [Network](../system/network.md)).
- **No permission prompts.** Nothing asks the user before using the network, the disk or the audio.
- **TLS is verified** like in a browser: certificates are checked against the system's authorities, and a bad
  certificate fails the connection. There is no "proceed anyway" page; `rejectUnauthorized: false` disables the
  check for one connection (for a local server with a self-signed certificate).

So never run code or markup you don't trust in a nidium application, and don't `eval()` anything that comes from
the network. `VM.run()` with a `sandbox` isolates names, not access.

## Two kinds of applications

An application is an `.nml` file (markup with `<meta>`, `<assets>` and `<layout>`) run by nidium:

```xml
<application>
    <meta>
        <title>My app</title>
        <identifier>com.example.myapp</identifier>
        <viewport>1024x768</viewport>
    </meta>
    <assets>
        <script type="module" src="main.js"></script>
    </assets>
    <layout>
        <link rel="stylesheet" href="app.css"/>
        <div id="root"></div>
    </layout>
</application>
```

```sh
./bin/nidium.app/Contents/MacOS/nidium path/to/index.nml
```

- **Standard DOM** (the default): `document` is a DOM with HTML elements, CSS stylesheets, events, focus and text
  fields, laid out with flexbox. React 19, Vue 3 and similar frameworks run on it unmodified. Start here for an interface. See [The
  standard DOM](../dom/overview.md).
- **Native canvases** (`<application dom="none">`: no DOM, `document.canvas` fills the window): the application
  builds a tree of `Canvas` objects and draws them with the 2D context, WebGL or WebGPU, laid out by Yoga
  (flexbox). Use it for games, visualizations and custom-drawn interfaces. See [Canvas and
  2D](../graphics/canvas.md). You can mix the two: a DOM `<canvas>` provides the same contexts.

An application written for Vite (TypeScript, JSX, Vue single file components, CommonJS packages such as React) is
built into an NML file by `@nidium/vite-plugin`: see [Building with Vite](vite.md).

## Markup is XML

There is **no HTML parser**. The `<layout>` of an NML file, and the markup you pass to `innerHTML`, `outerHTML` and
`insertAdjacentHTML()`, are read as XML:

- every element is closed: `<br/>`, `<img src="a.png"/>`, `<input type="text"/>`;
- attributes are quoted and have a value: `<input disabled="disabled"/>`, not `<input disabled>`;
- only the XML entities and numeric references are supported: `&amp;` `&lt;` `&gt;` `&quot;` `&apos;` `&#160;`, not
  `&nbsp;`, which is displayed as it's written;
- malformed markup throws a `SyntaxError`; whitespace-only text between two tags is dropped.

React and Vue create their nodes one by one, so this rarely matters. Two cases do: `dangerouslySetInnerHTML` and
`v-html` must get XML, and Vue's compiler turns static parts of templates into HTML strings, so build Vue
applications with `compilerOptions: { hoistStatic: false }` (`@nidium/vite-plugin` sets it). There is no `DOMParser`
or `XMLSerializer`.

## URLs and paths

- The application's base is the directory of its NML file. In a standard application `location.href` is
  `file:///path/to/app/` and relative URLs (`<img src>`, `<script src>`, stylesheets, `new URL(x,
  location.href)`) resolve against it, as in a browser. `import` is relative to the importing file.
- Absolute paths and `file://` URLs are confined to the application's directory; the schemes `user://`,
  `system://`, `private://` (the application's own storage) and `embed://` (nidium's framework) reach the rest.
  `http://` and `https://` URLs work wherever a location is read (images, scripts, modules, media, `File.read()`).
- There is no navigation between pages: an application is one document. `location.reload()` loads it again;
  `location.assign()` and `history.back()` exist but do nothing, and `history` only keeps the last state you set. Routers must use an
  in-memory mode (React Router's `MemoryRouter`, Vue Router's `createMemoryHistory()`).
- npm packages that are ES modules are imported from `node_modules` as published, without a bundler (see
  [Globals and threads](../system/system.md#modules)). There is no `require()`: CommonJS packages go through Vite
  ([Building with Vite](vite.md)).
- Files and programs of the computer are reached with [the modules of Node.js](../system/modules.md#the-modules-of-nodejs) nidium has
  (`node:fs`, `node:path`, `node:child_process`...).

## What exists and what doesn't

In a standard application:

| Exists | Doesn't |
|---|---|
| DOM nodes, `querySelector`, events (mouse, pointer, keyboard, focus, input, clipboard), `CustomEvent`, `AbortController` | `MutationObserver`, `ResizeObserver`, `IntersectionObserver` |
| CSS: stylesheets, the cascade, variables, media queries, flexbox, backgrounds, borders, shadows, transforms, transitions, `@keyframes` animations, `getComputedStyle()`, `matchMedia()` | grid, floats, tables, `z-index` |
| `<canvas>` (2D, WebGL 1 and 2, WebGPU), `<img>`, `<video>`, `<audio>`, text fields, buttons, checkboxes | `<iframe>`, form submission, `<select>` popups, `contenteditable` |
| `element.animate()`, `requestAnimationFrame()`, `requestIdleCallback()`, `performance.now()`, timers, `queueMicrotask()`, `structuredClone()` | navigation (`location.assign()` and `history.back()` do nothing) |
| `URL`, `URLSearchParams`, `TextEncoder`, `TextDecoder` (UTF-8 only), `atob`/`btoa` | `Blob`, `File` (the web's: nidium's `File` is another class), `FormData`, `FileReader` |
| Web Crypto: `crypto.getRandomValues()`, `randomUUID()`, and [`crypto.subtle`](../../api/crypto.md) with the algorithms of browsers (AES-GCM, CBC, CTR and KW, RSA-OAEP, RSA-PSS and PKCS #1, ECDSA and ECDH on the NIST curves, Ed25519, X25519, HMAC, SHA, PBKDF2, HKDF), keys in every format (raw, SPKI, PKCS #8, JWK) | Ed448, X448 |
| `fetch()`, `Headers`, `Request`, `Response` (without streams); `WebSocket` | `XMLHttpRequest`, `EventSource`, WebRTC |
| `localStorage`, `sessionStorage` | IndexedDB, cookies, Cache API |
| `SharedArrayBuffer`, but it can't be passed to a `Thread` | `Worker`, `SharedWorker`, service workers |
| | `navigator.clipboard`, geolocation, notifications |

[The standard DOM](../dom/overview.md) has the details of the DOM, and [Globals and threads](../system/system.md)
the globals that exist everywhere.

## Networking

| Browser | nidium |
|---|---|
| `fetch(url)` | `fetch(url)`, or `new HTTP(url, options, callback)` for its events (`headers`, `progress`, `response`, `error`) |
| `XMLHttpRequest` | `fetch()`, or `HTTP` |
| `new WebSocket(url)` | the same; `new WebSocket(url, { headers })` also sends headers with the handshake |
| `EventSource` | `HTTP` with `progress` events (each chunk as it arrives), or a `Socket` |
| (a server) | `HTTPServer`, `WebSocketServer`, `Socket.listen()` |
| (impossible) | raw TCP/UDP: `new Socket(host, port).connect()` |
| downloading a big file | `new Stream(url)`: reads by packets |

`fetch()` works as on the web: `Headers`, `Request`, `Response`, an `AbortSignal` to stop it, JSON and bytes. A
relative URL reads the application's files.

```javascript
const response = await fetch("https://api.example.org/items", { signal: AbortSignal.timeout(10000) });
if (!response.ok) throw new Error(`${response.status} ${response.statusText}`);
const items = await response.json();
```

The differences: no streams (`response.body` is `null`, and the promise resolves once the whole body has arrived),
no `Blob` or `FormData`, no cookies, no cache, no CORS (a response is never opaque), and
responses are
decompressed from gzip, deflate and brotli, not zstd. `HTTP` adds progress events, bodies converted according to their `Content-Type` (an image becomes an
`Image`), and connections to a server whose certificate isn't valid (`rejectUnauthorized: false`, for tests). See
[`fetch()`](../../api/globals.md#fetch) and [Network](../system/network.md).

## Storage

| Browser | nidium |
|---|---|
| `localStorage`, `sessionStorage` | [the same](../../api/storage.md), without the `storage` event. Or `DB` (`import DB from "DB"`) on `private://`: synchronous `get`/`set`/`delete` of any cloneable value |
| IndexedDB | `DB` (LevelDB): a key-value store, without indexes or transactions |
| Cache API, files the application downloads | `File` on `private://` |
| Downloads, "Save as" | `File` on `user://Downloads/...` or any path |
| `<input type="file">`, File System Access | the paths themselves, with `File`; `window.openFileDialog()` and `window.saveFileDialog()` for the native dialogs (see [Window and input](../graphics/window.md)) |
| cookies | headers you set on `HTTP` requests yourself |

```javascript
import DB from "DB";
const store = new DB("private://store");
store.set("prefs", { theme: "dark" });
store.get("prefs").theme;                       // "dark"
```

`private://` is a directory per application, named after the `<identifier>` of the NML file: always set one.
`com.example.notes` becomes `~/Library/Caches/nidium/com/example/notes/` on macOS,
`%LOCALAPPDATA%\nidium\com\example\notes\` on Windows and `~/.cache/nidium/com/example/notes/` on Linux. A macOS application made with `nidium build` uses
`~/Library/Application Support/com.example.notes/`. See [Files and storage](../system/files.md).

## Workers become threads

| Browser | nidium |
|---|---|
| `new Worker("worker.js")`, `postMessage()` | `new Thread(function (args) { ... send(x); return result; })`, `thread.start(args)` |
| `onmessage` in the page | `thread.onmessage`, `thread.oncomplete` |

A `Thread` runs one function in another JavaScript context and ends when it returns. The function has no closure
(it's compiled again from its source), gets its data from the arguments (copied), sends messages with `send()`, and
can't receive any after it has started. It has no timers, no `require`/`import`, no network and no DOM. See
[Globals and threads](../system/system.md#thread).

## The page lifecycle

- The classic scripts of `<assets>` run in order before the layout; they share one global scope (a top-level
  `const` in two scripts collides, as in a browser). Module scripts don't share it, and are deferred as in HTML:
  they run once the layout is in the document, before `DOMContentLoaded`.
- `window` fires `ready` (also named `load`) after the module scripts.
- There is no reload (restart the application), no tabs and no back button.
- Uncaught exceptions and unhandled rejections fire `error`/`unhandledrejection` on `window`, and are written to
  stdout unless a listener cancels the event; the application keeps running.
- A frame is only drawn when something changed; an idle application runs no JavaScript and draws nothing. A
  `requestAnimationFrame()` loop that never stops costs a frame's work each time: stop it when nothing moves (see
  [Performance](../concepts/performance.md)).

## Pitfalls

- IndexedDB and `Worker` don't exist: use `DB` and `Thread` (tables above). Libraries that need them need a small adapter.
- Markup must be well-formed XML, in the layout and in `innerHTML`.
- Without `<identifier>`, `private://` (and `localStorage`, which is in it) is shared with every other application without one.
- `history` goes nowhere: use your router's memory mode.
- `console.log(object)` prints `[object Object]`: log `JSON.stringify(object)`.
- `TextDecoder` and `encoding` options are UTF-8 only (`"utf8"` is the spelling nidium's own APIs accept).
- No sandbox: the application can do anything the user can. Treat everything from the network as untrusted.
