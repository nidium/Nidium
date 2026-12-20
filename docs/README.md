# Building applications with nidium

nidium runs JavaScript applications without a browser. It draws its own window, with its own rendering engine:
V8 for JS, Skia on Metal or OpenGL for 2D, ANGLE for WebGL, Dawn for WebGPU, Yoga for layout, FFmpeg for
media. On top of the native objects, an embedded library gives applications a standard DOM with CSS, enough to run
React and Vue as published on npm.

This directory is the documentation for people (and agents) who **build applications** with nidium. It explains
what exists, how it behaves, what it costs, and what doesn't exist. It doesn't cover the C++ code: see
[contributing](guide/misc/contributing.md). It's published on [nidium.org](https://www.nidium.org/docs), with the
[API reference](api).

## Start here

1. [Your first application](guide/getting-started/first-application.md): run nidium, write an NML file, what runs when, three minimal apps.
2. [How nidium is designed](guide/concepts/architecture.md): how nidium is designed (one loop, conditional frames, canvases and
   records, partial redraw, threads, GC) and what it means for your code.
3. [Performance](guide/concepts/performance.md): the rules and the measured numbers.
4. [Coming from the browser](guide/getting-started/from-the-browser.md): what differs from a browser (no sandbox, raw sockets, an HTTP server,
   local files, no `localStorage`...).

## Which way to build

| You are building | Use | Read |
|---|---|---|
| A UI: forms, lists, panels, documents, an app with React or Vue | the standard DOM, what an NML file gets by default | [The standard DOM](guide/dom/overview.md) |
| A game, a visualization, a custom renderer | a `<canvas>` element, or native `Canvas` objects with 2D, WebGL or WebGPU contexts (`<application dom="none">`) | [Canvas and 2D](guide/graphics/canvas.md) |
| A UI with a 3D view or a chart in it | the DOM, with a `<canvas>` element (same contexts as a native canvas) | [Canvas, video and audio](guide/dom/canvas-and-media.md) |
| An interface described by a library of yours (a renderer, a toolkit), without the DOM | the display tree: elements and texts styled by CSS, laid out and drawn by nidium | [The display tree](guide/graphics/display.md) |

[Three ways to build an interface](guide/tutorial/three-ways.md) builds the same small things with each: native
canvases, the display tree, and the DOM.

An application written with Vite (TypeScript, Vue single file components, JSX, React) is built into an NML file
by `vite-plugin-nidium`: see [Building with Vite](guide/getting-started/vite.md).

The framework of 2016 (elements that were canvases, NSS styles, `.nc` components) was removed in December 2026.

## Main features

**Runtime** ([Globals and threads](guide/system/system.md))

- Modern JavaScript (V8 15.9): ES modules, `import()`, top-level `await`, `Intl`, `WeakRef`...
- ES modules only, no `require()`: `import` of the npm packages of `node_modules` that are ES modules, without a
  bundler; CommonJS packages (React) through Vite ([Building with Vite](guide/getting-started/vite.md)).
- Web globals: timers, `queueMicrotask`, `structuredClone`, `URL`, `URLSearchParams`, `TextEncoder`/`TextDecoder`,
  `atob`/`btoa`, `performance`, `console`.
- The Web Crypto API, as browsers have it ([Crypto](api/crypto.md)): `crypto.subtle` with AES (GCM, CBC, CTR, KW),
  RSA, ECDSA and ECDH on the curves of NIST, Ed25519, X25519, HMAC, SHA, PBKDF2, HKDF, keys in every format, and
  keys kept out of reach of JavaScript.
- `Thread`: JS in parallel, with its own context; arguments and results are copied.
- `process` (argv, env, exit), `OS`, `VM`.

**Graphics** ([Canvas and 2D](guide/graphics/canvas.md), [Text](guide/graphics/text.md),
[Window and input](guide/graphics/window.md))

- A tree of canvases laid out by flexbox (Yoga), with mouse events, scrolling, opacity and cursors.
- The 2D context of HTML with additions (round rectangles, CSS box shadows and borders, fragment shaders on a
  canvas), recorded or on a GPU surface.
- Rich text: paragraphs of Skia, shaped by HarfBuzz, with bidi, fallback fonts, carets and hit testing.
- WebGL 1 and 2 through ANGLE (903 of 940 WebGL 1 conformance pages pass every check, 1932 of 2072 for WebGL 2)
  ([WebGL](guide/graphics/webgl.md)).
- WebGPU through Dawn, with three.js's WebGPU renderer working unmodified ([WebGPU](guide/graphics/webgpu.md)).
- Frames only when something changed, partial redraw of the window (Metal), display-paced
  `requestAnimationFrame()`.

**The standard DOM** ([The standard DOM](guide/dom/overview.md))

- Nodes, events, selectors, `innerHTML` (as XML), HTML elements and their reflected attributes.
- CSS stylesheets: the cascade, layers, nesting, media queries, `var()`, `calc()`, modern colors.
- Flexbox layout with CSS names, scrolling boxes, inline text laid out as paragraphs, backgrounds, gradients,
  shadows, borders, images.
- Focus, keyboard navigation, text fields with selection, undo, clipboard, input methods, and rich text formats.
- `<canvas>`, `<img>`, `<video>` and `<audio>`.
- React 19 and Vue 3 from npm, unmodified.

**Media** ([Audio](guide/media/audio.md), [Video](guide/media/video.md))

- An audio graph on its own thread (sources, gain, delay, stereo enhancer, custom nodes and sources in JS), cubeb
  output. One `AudioContext` per application.
- Video with FFmpeg: hardware decoding and GPU frames on macOS, synchronized to the sound, 10-bit and HDR.

**Network and files** ([Network](guide/system/network.md), [Files and storage](guide/system/files.md))

- TCP and TLS sockets (client and server), HTTP client, HTTP server, WebSocket client and server.
- TLS that verifies certificates against the system's authorities.
- Files (sync and async), streams, LevelDB, URL schemes for the app, the cache and user data.

## The documents

| File | What it covers |
|---|---|
| [Your first application](guide/getting-started/first-application.md) | running, NML files, load order, minimal apps, modules, debugging |
| [How nidium is designed](guide/concepts/architecture.md) | the design: loop, frames, canvases, composition, threads, GC, platforms |
| [Performance](guide/concepts/performance.md) | rules and numbers |
| [Coming from the browser](guide/getting-started/from-the-browser.md) | differences from a browser, API equivalents |
| [Building with Vite](guide/getting-started/vite.md) | building an application with Vite and `vite-plugin-nidium` |
| [Canvas and 2D](guide/graphics/canvas.md) | `Canvas`, layout, events, the 2D context, shaders |
| [Text](guide/graphics/text.md) | `Paragraph`, `TextStyle`, fonts |
| [Window and input](guide/graphics/window.md) | `window`, `document`, `Image`, input, frame stats, environment variables |
| [WebGL](guide/graphics/webgl.md) | WebGL 1 and 2 |
| [WebGPU](guide/graphics/webgpu.md) | WebGPU |
| [Audio](guide/media/audio.md) | the audio graph |
| [Video](guide/media/video.md) | `Video` |
| [Network](guide/system/network.md) | `Socket`, `HTTP`, `HTTPServer`, `WebSocket`, TLS |
| [Files and storage](guide/system/files.md) | `File`, `fs`, `Stream`, `DB`, paths and schemes |
| [Globals and threads](guide/system/system.md) | globals, web APIs, `process`, `OS`, `Thread`, `VM`, modules |
| [Write native code](guide/native/write-native-code.md) | calling C, C++, Rust, Swift and the libraries of the system |
| [The standard DOM](guide/dom/overview.md) | the standard DOM: overview and map of its pages |

## Ten things to know before writing code

1. NML and `innerHTML` are **XML**: close every tag (`<br/>`, `<input/>`), quote every attribute.
2. Classic `<script>`s share one global scope; prefer `<script type="module">`.
3. A module script of `<assets>` is deferred: it runs once the layout is in the document. A classic script runs
   before the layout exists: start it on `window`'s `load`/`ready` event.
4. There is no `XMLHttpRequest`, `localStorage`, `Worker` or Node `fs` module: use `fetch()` (without streams),
   `File`, `DB`, `Thread` ([Coming from the browser](guide/getting-started/from-the-browser.md) has the equivalents).
5. React (CommonJS on npm), JSX, TypeScript and Vue single file components need a build: Vite with
   `vite-plugin-nidium` ([Building with Vite](guide/getting-started/vite.md)). Vue alone runs without a build, imported from `node_modules` (render
   functions, or its runtime template compiler).
6. The DOM's layout is **flexbox only** (a block is a flex column): no grid, floats, tables, `z-index` or transforms.
7. An idle app must draw nothing: stop animation loops when there is nothing to animate.
8. Animate `left`/`top`/sizes/`opacity` through `el.style`; it's an order of magnitude cheaper than changing classes.
9. Geometry is the one of the last layout: read it in the next frame, not right after a change. The DOM has
   `clientWidth`/`scrollHeight`..., not `getBoundingClientRect()` nor `offset*`.
10. Run tests and background apps with `NIDIUM_HIDDEN_WINDOW=1 NIDIUM_MUTE=1`.

## Examples

- `tests/dom/apps`: the same todo application with React and TypeScript and with Vue single file components (both
  built by Vite), and with Vue from npm (no build), and a three.js scene on WebGPU, as tested.
- `tests/bench`: a benchmark made of native canvases (`<application dom="none">`).

## Versions

This documentation describes nidium as of December 2026: V8 15.9, Skia m159, ANGLE and Dawn of
Chrome 159, Yoga 3.2, HarfBuzz 13, SDL 3.4, FFmpeg 9.1, OpenSSL 4.1. macOS on arm64 is the main platform; Linux
builds and runs with OpenGL (no WebGPU, WebGL 1 only).
