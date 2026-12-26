# Building applications with nidium

nidium runs JavaScript applications without a browser. It has its own GPU rendering engine: V8
for JS, Skia on Metal, Direct3D or OpenGL for 2D, ANGLE for WebGL, Dawn for WebGPU, Yoga for layout, FFmpeg for media. On top
of the native objects, an embedded library provides a standard DOM with CSS, complete enough to run React, Vue
and similar frameworks as published on npm.

This directory is the documentation for people (and agents) who **build applications** with nidium. It explains
what exists and what doesn't, how each part behaves and what it costs. It doesn't cover the C++ code: see
[contributing](guide/misc/contributing.md). It's published on [nidium.org](https://www.nidium.org/docs), with the
[API reference](api).

## Start here

1. [Your first application](guide/getting-started/first-application.md): run nidium, write an NML file, learn what runs when, with minimal applications.
2. [How nidium is designed](guide/concepts/architecture.md): one loop, conditional frames, canvases and records,
   partial redraw, threads, GC, and what it means for your code.
3. [Performance](guide/concepts/performance.md): the rules and the measured numbers.
4. [Coming from the browser](guide/getting-started/from-the-browser.md): the differences from a browser (no
   sandbox, raw sockets, an HTTP server, local files, no `localStorage`...).

## Which way to build

| You are building | Use | Read |
|---|---|---|
| A UI: forms, lists, panels, documents, an application with React, Vue or another framework | the standard DOM, which an NML file gets by default | [The standard DOM](guide/dom/overview.md) |
| A game, a visualization, a custom renderer | a `<canvas>` element, or native `Canvas` objects with 2D, WebGL or WebGPU contexts (`<application dom="none">`) | [Canvas and 2D](guide/graphics/canvas.md) |
| A UI with a 3D view or a chart in it | the DOM, with a `<canvas>` element (same contexts as a native canvas) | [Canvas, video and audio](guide/dom/canvas-and-media.md) |
| An interface described by your own library (a renderer, a toolkit), without the DOM | the display tree: elements and texts styled by CSS, laid out and drawn by nidium | [The display tree](guide/graphics/display.md) |

[Three ways to build an interface](guide/tutorial/three-ways.md) builds the same small examples with native
canvases, the display tree, and the DOM.

An application written with Vite (TypeScript, Vue single file components, JSX, React) is built into an NML file
by `vite-plugin-nidium`: see [Building with Vite](guide/getting-started/vite.md).

The framework of 2016 (elements that were canvases, NSS styles, `.nc` components) was removed in December 2026.

## Main features

**Runtime** ([Globals and threads](guide/system/system.md))

- Modern JavaScript (V8 15.9): ES modules, `import()`, top-level `await`, `Intl`, `WeakRef`...
- ES modules only, no `require()`. npm packages that are ES modules are imported from `node_modules` without a
  bundler; CommonJS packages (React) go through Vite ([Building with Vite](guide/getting-started/vite.md)).
- Web globals: timers, `queueMicrotask`, `structuredClone`, `URL`, `URLSearchParams`, `TextEncoder`/`TextDecoder`,
  `atob`/`btoa`, `performance`, `console`.
- The Web Crypto API, as browsers have it ([Crypto](api/crypto.md)): `crypto.subtle` with AES (GCM, CBC, CTR, KW),
  RSA, ECDSA and ECDH on the NIST curves, Ed25519, X25519, HMAC, SHA, PBKDF2, HKDF, keys in every format, and keys
  kept out of reach of JavaScript.
- `Thread`: JS in parallel, with its own context; arguments and results are copied.
- `process` (argv, env, exit), `OS`, `VM`.

**Graphics** ([Canvas and 2D](guide/graphics/canvas.md), [Animation](guide/graphics/animation.md), [Text](guide/graphics/text.md),
[Window and input](guide/graphics/window.md))

- A tree of canvases laid out by flexbox (Yoga), with mouse events, scrolling, opacity and cursors.
- The HTML 2D context with additions (round rectangles, CSS box shadows and borders, fragment shaders on a canvas),
  recorded or on a GPU surface.
- Rich text: Skia paragraphs, shaped by HarfBuzz, with bidi, fallback fonts, carets and hit testing.
- WebGL 1 and 2 through ANGLE (903 of 940 WebGL 1 conformance pages pass every check, 1932 of 2072 for WebGL 2)
  ([WebGL](guide/graphics/webgl.md)).
- WebGPU through Dawn, with three.js's WebGPU renderer working unmodified ([WebGPU](guide/graphics/webgpu.md)).
- Frames drawn only when something changed, partial redraw of the window (macOS, Windows), display-paced
  `requestAnimationFrame()`.

**The standard DOM** ([The standard DOM](guide/dom/overview.md))

- Nodes, events, selectors, `innerHTML` (as XML), HTML elements and their reflected attributes.
- CSS stylesheets: the cascade, layers, nesting, media queries, `var()`, `calc()`, modern colors.
- Flexbox layout with CSS names, scrolling boxes, inline text laid out as paragraphs, backgrounds, gradients,
  shadows, borders, images.
- Focus, keyboard navigation, text fields with selection, undo, clipboard, input methods, and rich text formats.
- `<canvas>`, `<img>`, `<video>` and `<audio>`.
- React 19 and Vue 3 from npm, unmodified. Similar frameworks (Preact, Solid, Svelte) run too.

**Media** ([Audio](guide/media/audio.md), [Video](guide/media/video.md))

- An audio graph on its own thread (sources, gain, delay, stereo enhancer, custom nodes and sources in JS), cubeb
  output. One `AudioContext` per application.
- Video with FFmpeg: hardware decoding and GPU frames on macOS and Windows, synchronized with the sound, 10-bit and HDR.

**Network and files** ([Network](guide/system/network.md), [Files and storage](guide/system/files.md))

- TCP and TLS sockets (client and server), HTTP client, HTTP server, WebSocket client and server.
- TLS, with certificates verified against the system's authorities.
- Files (sync and async), streams, LevelDB, URL schemes for the application, the cache and user data.

## The documents

| File | What it covers |
|---|---|
| [Your first application](guide/getting-started/first-application.md) | running, NML files, load order, minimal applications, modules, debugging |
| [How nidium is designed](guide/concepts/architecture.md) | the design: loop, frames, canvases, composition, threads, GC, platforms |
| [Performance](guide/concepts/performance.md) | rules and numbers |
| [Coming from the browser](guide/getting-started/from-the-browser.md) | differences from a browser, API equivalents |
| [Building with Vite](guide/getting-started/vite.md) | building an application with Vite and `vite-plugin-nidium` |
| [Canvas and 2D](guide/graphics/canvas.md) | `Canvas`, layout, events, the 2D context, shaders |
| [Animation](guide/graphics/animation.md) | `Animate()`: canvases, objects, numbers in a text, easings, springs |
| [Text](guide/graphics/text.md) | `Paragraph`, `TextStyle`, fonts |
| [Window and input](guide/graphics/window.md) | `window`, `document`, `Image`, input, frame stats, environment variables |
| [WebGL](guide/graphics/webgl.md) | WebGL 1 and 2 |
| [WebGPU](guide/graphics/webgpu.md) | WebGPU |
| [Audio](guide/media/audio.md) | the audio graph |
| [Video](guide/media/video.md) | `Video` |
| [Network](guide/system/network.md) | `Socket`, `HTTP`, `HTTPServer`, `WebSocket`, TLS |
| [Files and storage](guide/system/files.md) | `File`, `fs`, `Stream`, `DB`, paths and schemes |
| [Globals and threads](guide/system/system.md) | globals, web APIs, `process`, `OS`, `Thread`, `VM`, modules |
| [Write native code](guide/native/write-native-code.md) | calling C, C++, Rust, Swift and the system libraries |
| [The standard DOM](guide/dom/overview.md) | the standard DOM: overview and map of its pages |

## Ten things to know before writing code

1. NML and `innerHTML` are **XML**: close every tag (`<br/>`, `<input/>`), quote every attribute.
2. Classic `<script>`s share one global scope; prefer `<script type="module">`.
3. A module script in `<assets>` is deferred: it runs once the layout is in the document. A classic script runs
   before the layout exists, so start its work on `window`'s `load`/`ready` event.
4. There is no `XMLHttpRequest`, `localStorage`, `Worker` or Node `fs` module: use `fetch()` (without streams),
   `File`, `DB`, `Thread` ([Coming from the browser](guide/getting-started/from-the-browser.md) has the equivalents).
5. React (CommonJS on npm), JSX, TypeScript and Vue single file components need a build: Vite with
   `vite-plugin-nidium` ([Building with Vite](guide/getting-started/vite.md)). Vue alone runs without a build, imported from `node_modules` (render
   functions, or its runtime template compiler).
6. The DOM's layout is **flexbox only** (a block is a flex column): no grid, floats, tables or `z-index`.
7. An idle application must draw nothing: stop animation loops when there is nothing to animate.
8. Animate with CSS transitions, `@keyframes`, `element.animate()` or [`Animate()`](guide/graphics/animation.md), which
   animates `el.style` as well as canvases (`transform` and `opacity` are the cheapest). In a loop of your own, change `el.style`
   rather than classes.
9. `getBoundingClientRect()`, `offsetWidth`, `offsetTop`... include what you just changed, and lay it out if needed: read
   first, change after. `clientWidth` and `clientHeight` are from the last layout. There is no `ResizeObserver`.
10. Run tests and background applications with `NIDIUM_HIDDEN_WINDOW=1 NIDIUM_MUTE=1`.

## Examples

- `tests/dom/apps`: the same todo application with React and TypeScript, with Vue single file components (both
  built by Vite) and with Vue from npm (no build), and a three.js scene on WebGPU. The tests run them.
- `tests/bench`: a benchmark made of native canvases (`<application dom="none">`).

## Versions

This documentation describes nidium as of December 2026: V8 15.9, Skia m159, ANGLE and Dawn from Chrome 159, Yoga
3.2, HarfBuzz 13, SDL 3.4, FFmpeg 9.1, OpenSSL 4.1. macOS on arm64 is the main platform; Windows 11 (x64) draws with
Direct3D, with WebGL 1 and 2 and WebGPU; Linux builds and runs with
OpenGL (no WebGPU, WebGL 1 only).
