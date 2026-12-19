---
title: Coming from the browser
---

# Coming from the browser

What changes for someone who builds web applications: nidium runs JavaScript, HTML-like markup and CSS without a
browser, as a native program. It has no sandbox, so an application reads and writes local files, opens raw TCP
sockets and runs servers. It has much of the web platform: a DOM made for React and Vue, canvases, WebGL, WebGPU,
media elements, and the whole Web Crypto API (`crypto.subtle`, with the algorithms of browsers). It lacks other parts
(`fetch`, `localStorage`, workers). This file lists the differences and what to use instead, with links to the
reference.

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

There is none of the browser's, on purpose: a nidium application is a program the user runs, like a native one.

- **No sandbox.** An application reads and writes any file the user can (`user://` is the home directory,
  `system://` the root of the disk, see [Files and storage](../system/files.md)), and can even call C libraries
  through `ctypes` (see [Write native code](../native/write-native-code.md)).
- **No same-origin policy, no CORS.** `HTTP` requests go to any host with any headers; nothing checks
  `Access-Control-Allow-Origin`. `location.origin` is `"null"`.
- **Raw sockets and servers.** An application can open TCP and UDP sockets, and listen: `HTTPServer`,
  `WebSocketServer`, `Socket.listen()` (see [Network](../system/network.md)).
- **No permission prompts.** Nothing asks the user before using the network, the disk or the audio.
- **TLS is verified** like in a browser: certificates are checked against the authorities of the system, and a
  bad certificate fails the connection. There is no "proceed anyway" page; `rejectUnauthorized: false` per
  connection disables the check (for a local server with a self-signed certificate).

The flip side: never run code or markup you don't trust in a nidium application, and don't `eval()` what comes
from the network. `VM.run()` with a `sandbox` isolates names, not access.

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

- **Standard DOM** (the default): `document` is a DOM with HTML elements, CSS stylesheets, events, focus and
  text fields, laid out with flexbox. It's what unmodified React 19 and Vue 3 run on. Start here for an
  interface. See [The standard DOM](../dom/overview.md).
- **Native canvases** (`<application dom="none">`: no DOM, `document.canvas` fills the window): the application
  builds a tree of `Canvas` objects and draws them with the 2D context, WebGL or WebGPU, laid out by Yoga
  (flexbox). For games, visualizations and custom-drawn interfaces. See [Canvas and 2D](../graphics/canvas.md). The
  two mix: a `<canvas>` of the DOM gives the same contexts.

An application written for Vite (TypeScript, JSX, Vue single file components, CommonJS packages such as React) is
built into an NML file by `vite-plugin-nidium`: see [Building with Vite](vite.md).

## Markup is XML

There is **no HTML parser**. The `<layout>` of an NML file, and what `innerHTML`, `outerHTML` and
`insertAdjacentHTML()` receive, are read as XML:

- every element is closed: `<br/>`, `<img src="a.png"/>`, `<input type="text"/>`;
- attributes are quoted and have a value: `<input disabled="disabled"/>`, not `<input disabled>`;
- only the XML entities and numeric references: `&amp;` `&lt;` `&gt;` `&quot;` `&apos;` `&#160;`, not
  `&nbsp;`;
- malformed markup throws a `SyntaxError`; whitespace-only text between two tags is dropped.

React and Vue create their nodes one by one, so this rarely matters. Two cases do: `dangerouslySetInnerHTML` and
`v-html` must get XML, and the compiler of Vue turns static parts of templates into HTML strings: build Vue
applications with `compilerOptions: { hoistStatic: false }` (`vite-plugin-nidium` sets it). There is no
`DOMParser` nor `XMLSerializer`.

## URLs and paths

- The application's base is the directory of its NML file. In a standard application `location.href` is
  `file:///path/to/app/` and relative URLs (`<img src>`, `<script src>`, stylesheets, `new URL(x,
  location.href)`) resolve against it, as in a browser. `import` is relative to the importing file.
- Absolute paths and `file://` URLs are confined to the application's directory; the schemes `user://`,
  `system://`, `private://` (the application's own storage) and `embed://` (nidium's framework) reach the rest.
  `http://` and `https://` URLs work wherever a location is read (images, scripts, modules, media, `File.read()`).
- There is no navigation between pages, no `location.assign()`: an application is one document, and `history`
  only keeps the state it's given.
  Routers must use an in-memory mode (React Router's `MemoryRouter`, Vue Router's `createMemoryHistory()`).
- npm packages that are ES modules are imported from `node_modules` as published, without a bundler (see
  [Globals and threads](../system/system.md#modules)). There is no `require()`: CommonJS packages go through Vite
  ([Building with Vite](vite.md)).

## What exists and what doesn't

In a standard application:

| Exists | Doesn't |
|---|---|
| DOM nodes, `querySelector`, events (mouse, pointer, keyboard, focus, input, clipboard), `CustomEvent`, `AbortController` | `MutationObserver`, `ResizeObserver`, `IntersectionObserver` |
| CSS: stylesheets, the cascade, variables, media queries, flexbox, backgrounds, borders, shadows, `getComputedStyle()`, `matchMedia()` | grid, floats, tables, `z-index`, transforms, transitions and animations (animate from JS) |
| `<canvas>` (2D, WebGL 1 and 2, WebGPU), `<img>`, `<video>`, `<audio>`, text fields, buttons, checkboxes | `<iframe>`, form submission, `<select>` popups, `contenteditable` |
| `requestAnimationFrame()`, `requestIdleCallback()`, `performance.now()`, timers, `queueMicrotask()`, `structuredClone()` | `history`, `location.assign()`, navigation |
| `URL`, `URLSearchParams`, `TextEncoder`, `TextDecoder` (UTF-8 only), `atob`/`btoa` | `Blob`, `File` (the web's: nidium's `File` is another class), `FormData`, `FileReader` |
| Web Crypto: `crypto.getRandomValues()`, `randomUUID()`, and [`crypto.subtle`](../../api/crypto.md) with what browsers have (AES-GCM, CBC, CTR and KW, RSA-OAEP, RSA-PSS and PKCS #1, ECDSA and ECDH on the curves of NIST, Ed25519, X25519, HMAC, SHA, PBKDF2, HKDF), keys in every format (raw, SPKI, PKCS #8, JWK) | Ed448, X448 |
| `WebSocket` (nidium's, see below) | `fetch`, `XMLHttpRequest`, `EventSource`, WebRTC |
| | `localStorage`, `sessionStorage`, IndexedDB, cookies, Cache API |
| | `Worker`, `SharedWorker`, service workers, `SharedArrayBuffer` |
| | `navigator.clipboard`, geolocation, notifications |

The details of the DOM are in [The standard DOM](../dom/overview.md). The globals that exist everywhere are in
[Globals and threads](../system/system.md).

## Networking

| Browser | nidium |
|---|---|
| `fetch(url)`, `XMLHttpRequest` | `new HTTP(url, options, callback)`: events `headers`, `progress`, `response`, `error` |
| `new WebSocket(url)` | `new WebSocket(url)`: `onopen`, `onmessage`, `onclose`, `send()`, `close()`; no `readyState`, no `onerror`, no `addEventListener`, and `send()` before `onopen` is lost |
| `EventSource` | `HTTP` with `progress` events (each chunk as it arrives), or a `Socket` |
| (a server) | `HTTPServer`, `WebSocketServer`, `Socket.listen()` |
| (impossible) | raw TCP/UDP: `new Socket(host, port).connect()` |
| downloading a big file | `new Stream(url)`: reads by packets |

A promise wrapper covers what most code wants from `fetch()`:

```javascript
function httpRequest(url, { method = "GET", headers = {}, body, rejectUnauthorized } = {}) {
    return new Promise((resolve, reject) => {
        const http = new HTTP(url);
        http.addEventListener("response", (ev) => resolve({
            status: ev.statusCode,
            ok: ev.statusCode >= 200 && ev.statusCode < 300,
            headers: ev.headers,                 // names in lower case
            text: ev.data,                       // always a string, because of eval: false
            json() { return JSON.parse(ev.data); },
        }));
        http.addEventListener("error", (ev) => reject(new Error(ev.error)));
        http.request({ method, headers, data: body, eval: false, rejectUnauthorized });
    });
}

const res = await httpRequest("https://api.example.org/items");
const items = res.json();
```

`eval: false` makes the body a UTF-8 string whatever its `Content-Type` (by default, types nidium doesn't know
arrive as an `ArrayBuffer`). For binary content leave `eval` out and read the `ArrayBuffer`. The differences with
`fetch()` that matter: one request at a time per `HTTP` object, a request fails after 15 seconds without
anything received (the `timeout` option), bodies aren't decompressed, there is no cookie jar and no CORS. See
[Network](../system/network.md).

## Storage

| Browser | nidium |
|---|---|
| `localStorage`, `sessionStorage` | `DB` (`import DB from "DB"`) on `private://`: synchronous `get`/`set`/`delete` of any cloneable value |
| IndexedDB | `DB` (LevelDB): a key-value store, no indexes nor transactions |
| Cache API, files the app downloads | `File` on `private://` |
| Downloads, "Save as" | `File` on `user://Downloads/...` or any path |
| `<input type="file">`, File System Access | the paths themselves, with `File`; `window.openFileDialog()` for a native dialog (see [Window and input](../graphics/window.md)) |
| cookies | headers you set on `HTTP` requests yourself |

```javascript
import DB from "DB";
const store = new DB("private://store");      // ~/Library/Caches/nidium/<identifier>/store on macOS
store.set("prefs", { theme: "dark" });
store.get("prefs").theme;                       // "dark"
```

`private://` is a directory per application, named after the `<identifier>` of the NML file: always set one. See
[Files and storage](../system/files.md).

## Workers become threads

| Browser | nidium |
|---|---|
| `new Worker("worker.js")`, `postMessage()` | `new Thread(function (args) { ... send(x); return result; })`, `thread.start(args)` |
| `onmessage` in the page | `thread.onmessage`, `thread.oncomplete` |

A `Thread` runs one function in another JavaScript context and ends when it returns. The function has no
closure (it's compiled again from its source), gets its data from the arguments (copied), sends messages with
`send()`, and can't receive any after it started. Inside: no timers, no `require`/`import`, no network, no DOM.
See [Globals and threads](../system/system.md#thread).

## The page lifecycle

- The classic scripts of `<assets>` run in order before the layout; they share one global scope (a top-level
  `const` in two scripts collides, as in a browser). Module scripts don't share it, and are deferred as in HTML:
  they run once the layout is in the document, before `DOMContentLoaded`.
- `window` fires `ready` (also named `load`) after the module scripts.
- There is no reload: restart the application. There are no tabs and no back button.
- Uncaught exceptions and unhandled rejections fire `error`/`unhandledrejection` on `window`, and are written on
  stdout unless a listener cancels the event; the application keeps running.
- A frame is only drawn when something changed; an application at rest runs no JavaScript and draws nothing. A
  `requestAnimationFrame()` loop that never stops costs a frame's work each time: stop it when nothing moves
  (see [Performance](../concepts/performance.md)).

## Pitfalls

- Looking for `fetch`, `localStorage` or `Worker`: they don't exist; use `HTTP`, `DB` and `Thread` (tables
  above). Libraries that need them (data-fetching hooks, persisted stores) need a small adapter.
- Markup must be well-formed XML, in the layout and in `innerHTML`.
- Without `<identifier>`, `private://` is shared with every other application without one.
- `history` goes nowhere: use the memory mode of routers.
- `console.log(object)` prints `[object Object]`: log `JSON.stringify(object)`.
- `TextDecoder` and `encoding` options are UTF-8 only (`"utf8"` is the spelling nidium's own APIs accept).
- No sandbox: the application can do anything the user can. Treat everything from the network as untrusted.
