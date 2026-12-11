# Building applications with nidium

nidium runs JavaScript applications without a browser. It draws its own window, with its own rendering engine:
SpiderMonkey for JS, Skia on Metal or OpenGL for 2D, ANGLE for WebGL, Dawn for WebGPU, Yoga for layout, FFmpeg for
media. On top of the native objects, an embedded library gives applications a standard DOM with CSS, enough to run
React and Vue as published on npm. A headless product, `nidium-server`, runs the same JS without a window.

This directory is the documentation for people (and agents) who **build applications** with nidium. It explains
what exists, how it behaves, what it costs, and what doesn't exist. It doesn't cover the C++ code: `CLAUDE.md` at
the root of the repository does.

## Start here

1. [getting-started.md](getting-started.md): run nidium, write an NML file, what runs when, three minimal apps.
2. [architecture.md](architecture.md): how nidium is designed (one loop, conditional frames, canvases and
   records, partial redraw, threads, GC) and what it means for your code.
3. [performance.md](performance.md): the rules and the measured numbers.
4. [from-the-browser.md](from-the-browser.md): what differs from a browser (no sandbox, raw sockets, an HTTP server,
   local files, no `fetch()`...).

## Which way to build

| You are building | Use | Read |
|---|---|---|
| A UI: forms, lists, panels, documents, an app with React or Vue | the standard DOM: `<application dom="standard">` | [dom/](dom/README.md) |
| A game, a visualization, a custom renderer | native `Canvas` objects with 2D, WebGL or WebGPU contexts | [native/canvas.md](native/canvas.md) |
| A UI with a 3D view or a chart in it | the DOM, with a `<canvas>` element (same contexts as a native canvas) | [dom/canvas-and-media.md](dom/canvas-and-media.md) |
| A server, a CLI tool, a network service | `nidium-server` | [server.md](server.md) |

Don't use the elements, NSS styles and components of the 2016 framework (`src/Embed/framework`, NML files without
`dom="standard"` that put `<button>`, `<view>`... in their layout): it is being retired.

## Main features

**Runtime** ([native/system.md](native/system.md))

- Modern JavaScript (SpiderMonkey 153 ESR): ES modules, `import()`, top-level `await`, `Intl`, `WeakRef`...
- `import` and `require()` of npm packages from `node_modules`, CommonJS included, no bundler.
- Web globals: timers, `queueMicrotask`, `structuredClone`, `URL`, `URLSearchParams`, `TextEncoder`/`TextDecoder`,
  `atob`/`btoa`, `performance`, `console`.
- `Thread`: JS in parallel, with its own context; arguments and results are copied.
- `process` (argv, env, exit), `OS`, `VM`.

**Graphics** ([native/canvas.md](native/canvas.md), [native/text.md](native/text.md),
[native/window.md](native/window.md))

- A tree of canvases laid out by flexbox (Yoga), with mouse events, scrolling, opacity and cursors.
- The 2D context of HTML with additions (round rectangles, CSS box shadows and borders, fragment shaders on a
  canvas), recorded or on a GPU surface.
- Rich text: paragraphs of Skia, shaped by HarfBuzz, with bidi, fallback fonts, carets and hit testing.
- WebGL 1 and 2 through ANGLE (903 of 940 WebGL 1 conformance pages pass every check, 1932 of 2072 for WebGL 2)
  ([native/webgl.md](native/webgl.md)).
- WebGPU through Dawn, with three.js's WebGPU renderer working unmodified ([native/webgpu.md](native/webgpu.md)).
- Frames only when something changed, partial redraw of the window (Metal), display-paced
  `requestAnimationFrame()`.

**The standard DOM** ([dom/README.md](dom/README.md))

- Nodes, events, selectors, `innerHTML` (as XML), HTML elements and their reflected attributes.
- CSS stylesheets: the cascade, layers, nesting, media queries, `var()`, `calc()`, modern colors.
- Flexbox layout with CSS names, scrolling boxes, inline text laid out as paragraphs, backgrounds, gradients,
  shadows, borders, images.
- Focus, keyboard navigation, text fields with selection, undo, clipboard, input methods, and rich text formats.
- `<canvas>`, `<img>`, `<video>` and `<audio>`.
- React 19 and Vue 3 from npm, unmodified.

**Media** ([native/audio.md](native/audio.md), [native/video.md](native/video.md))

- An audio graph on its own thread (sources, gain, delay, stereo enhancer, custom nodes and sources in JS), cubeb
  output. One `AudioContext` per application, frontend only.
- Video with FFmpeg: hardware decoding and GPU frames on macOS, synchronized to the sound, 10-bit and HDR.

**Network and files** ([native/network.md](native/network.md), [native/files.md](native/files.md))

- TCP and TLS sockets (client and server), HTTP client, HTTP server, WebSocket client and server.
- TLS that verifies certificates against the system's authorities.
- Files (sync and async), streams, LevelDB, URL schemes for the app, the cache and user data.

## The documents

| File | What it covers |
|---|---|
| [getting-started.md](getting-started.md) | running, NML files, load order, minimal apps, modules, debugging |
| [architecture.md](architecture.md) | the design: loop, frames, canvases, composition, threads, GC, platforms |
| [performance.md](performance.md) | rules and numbers |
| [from-the-browser.md](from-the-browser.md) | differences from a browser, API equivalents |
| [server.md](server.md) | `nidium-server`: scripts, REPL, workers, daemon |
| [native/canvas.md](native/canvas.md) | `Canvas`, layout, events, the 2D context, shaders |
| [native/text.md](native/text.md) | `Paragraph`, `TextStyle`, fonts |
| [native/window.md](native/window.md) | `window`, `document`, `Image`, input, frame stats, environment variables |
| [native/webgl.md](native/webgl.md) | WebGL 1 and 2 |
| [native/webgpu.md](native/webgpu.md) | WebGPU |
| [native/audio.md](native/audio.md) | the audio graph |
| [native/video.md](native/video.md) | `Video` |
| [native/network.md](native/network.md) | `Socket`, `HTTP`, `HTTPServer`, `WebSocket`, TLS |
| [native/files.md](native/files.md) | `File`, `fs`, `Stream`, `DB`, paths and schemes |
| [native/system.md](native/system.md) | globals, web APIs, `process`, `OS`, `Thread`, `VM`, modules |
| [dom/README.md](dom/README.md) | the standard DOM: overview and map of its pages |

## Ten things to know before writing code

1. NML and `innerHTML` are **XML**: close every tag (`<br/>`, `<input/>`), quote every attribute.
2. Classic `<script>`s share one global scope; prefer `<script type="module">`.
3. Start your app on `window`'s `load`/`ready` event: the layout isn't built while the `<assets>` scripts run.
4. There is no `fetch()`, `XMLHttpRequest`, `localStorage`, `Worker`, `crypto` or Node `fs` module: use `HTTP`,
   `File`, `DB`, `Thread` ([from-the-browser.md](from-the-browser.md) has the equivalents).
5. No build step needed: import React or Vue straight from `node_modules` and use `React.createElement` or Vue
   render functions (Vue's runtime template compiler works too). A bundle made by esbuild (JSX included) also runs.
   Templates precompiled in Node (Vite, compiler-sfc) need `compilerOptions: { hoistStatic: false }`.
6. The DOM's layout is **flexbox only** (a block is a flex column): no grid, floats, tables, `z-index` or transforms.
7. An idle app must draw nothing: stop animation loops when there is nothing to animate.
8. Animate `left`/`top`/sizes/`opacity` through `el.style`; it's an order of magnitude cheaper than changing classes.
9. Geometry is the one of the last layout: read it in the next frame, not right after a change. The DOM has
   `clientWidth`/`scrollHeight`..., not `getBoundingClientRect()` nor `offset*`.
10. Run tests and background apps with `NIDIUM_HIDDEN_WINDOW=1 NIDIUM_MUTE=1`.

## Examples

- `tests/dom/apps`: the same todo application with React and with Vue, and a three.js scene on WebGPU, as tested.
- `tests/bench`: a benchmark made of native canvases.
- `~/dev/nidium-demo` (a separate checkout, not in this repository): `dom-showcase` (every feature of the DOM, with
  the look of macOS), `dom-form` (a form and a rich text editor), `vue` (Vue 3), and older native demos.

## Versions

This documentation describes nidium as of December 2026: SpiderMonkey 153 ESR, Skia m159, ANGLE and Dawn of
Chrome 159, Yoga 3.2, HarfBuzz 13, SDL 3.4, FFmpeg 9.1, OpenSSL 4.1. macOS on arm64 is the main platform; Linux
builds and runs with OpenGL (no WebGPU, WebGL 1 only). What is planned and what is missing is in `ROADMAP.md`.
