# Getting started

How to run nidium, how an application is laid out on disk, what an NML file contains and in which order things
run. Then three minimal applications: one with the standard DOM, one with native canvases, one for the server.

- [Running nidium](#running-nidium)
- [The NML file](#the-nml-file)
- [What runs when](#what-runs-when)
- [A standard DOM application](#a-standard-dom-application)
- [A native canvas application](#a-native-canvas-application)
- [A server script](#a-server-script)
- [Modules and npm packages](#modules-and-npm-packages)
- [Debugging](#debugging)
- [Shipping an application](#shipping-an-application)
- [Pitfalls](#pitfalls)

## Running nidium

From the root of a built checkout (the build itself is described in `CLAUDE.md`):

```sh
./bin/nidium.app/Contents/MacOS/nidium path/to/index.nml [arguments]    # macOS
./bin-linux/nidium path/to/index.nml [arguments]                        # Linux
./bin/nidium-server script.js [arguments]                               # the server, .js or .mjs
./bin/nidium-server -i                                                  # the server's REPL
```

Without a file the frontend opens `src/Embed/default.nml`. The arguments after the file are in `process.argv`
(`[executable, file, ...arguments]`). Arguments starting with `-` aren't taken as files to open.

The frontend reads its JavaScript framework (the DOM, the polyfills) from `src/Embed/` at run time: the executable
must stay in a directory at the root of the checkout (`bin/`), unless it was built with `NIDIUM_EMBED`, which packs
`src/Embed` into it.

Useful environment variables while developing:

| Variable | Effect |
|---|---|
| `NIDIUM_HIDDEN_WINDOW=1` | never show the window (frames are still drawn and can be read back): tests, scripts |
| `NIDIUM_MUTE=1` | the audio graph runs, the output is silence |
| `NIDIUM_WEBGL_DEBUG=1` | print each WebGL error with the call and ANGLE's explanation |
| `NIDIUM_VERIFY_REDRAW=1` | check every partial redraw against a full one (prints `[redraw] MISMATCH`) |
| `NIDIUM_NO_HW_DECODING=1` | decode video on the CPU |
| `NODE_ENV=production` | `process.env.NODE_ENV` (default `"development"`), read by React and Vue |

More in [native/window.md](native/window.md) and [performance.md](performance.md).

## The NML file

An application is a directory with an `.nml` file (usually `index.nml`) and its scripts, styles and assets.
NML is XML: well formed, attributes quoted, `<br/>` closed, `&amp;` for `&`.

```xml
<application dom="standard">
    <meta>
        <title>My app</title>            <!-- window title -->
        <viewport>1100x720</viewport>    <!-- window size in points (default 980x700, max 8000x8000) -->
        <resizable>true</resizable>      <!-- the user can resize the window (default: fixed size) -->
        <identifier>org.example.myapp</identifier>  <!-- max 128 chars; names the private:// directory -->
    </meta>
    <assets>
        <script src="lib.js"></script>                 <!-- classic script -->
        <script type="module" src="main.js"></script>  <!-- ES module -->
        <script>console.log("inline");</script>
    </assets>
    <layout>
        <link rel="stylesheet" href="app.css"/>
        <style>h1 { color: tomato; }</style>
        <h1>Hello</h1>
    </layout>
</application>
```

- `<application dom="standard">` asks for the standard DOM: `document` is a real `Document`, `<layout>` holds HTML
  elements (written as XML) that become the children of `<body>`, `<style>` and `<link rel="stylesheet">` are CSS.
  Without `dom="standard"` the application uses native canvases (and the legacy framework, which you shouldn't use).
- `<meta>` is required. `<viewport>` is in points: on a Retina display the window has twice as many pixels.
  Give an `<identifier>` if you store anything in `private://`: without one, every such application shares the same
  directory.
- `<assets>` lists the scripts, run in order. A `type="module"` script is an ES module (it can `import`); the others
  are classic scripts that **share one global scope** (two top-level `const x` in two scripts collide).
- Paths are relative to the NML file. `<link>` and `@import` only read local files of the application.

## What runs when

Verified order for a standard DOM application:

1. The scripts of `<assets>`, in order. The document exists (`document.readyState == "loading"`) but `<body>` is
   empty: the layout isn't built yet. Define your classes, components and stores here.
2. The `<layout>` markup is turned into elements under `<body>`.
3. `DOMContentLoaded` fires on the document, then `readyState` becomes `"complete"`.
4. `ready`, then `load`, fire on `window`.
5. The first frame: styles, layout, paint.

Mount your application (React, Vue, your own code) in `DOMContentLoaded` or later. A `<script>` written inside
`<layout>` doesn't run: scripts go in `<assets>`.

For a native application, `window`'s `ready` event is where the root canvas is ready to receive your canvases
(`document.addToRootCanvas(canvas)`).

## A standard DOM application

`index.nml`:

```xml
<application dom="standard">
    <meta>
        <title>Counter</title>
        <viewport>360x200</viewport>
    </meta>
    <assets>
        <script src="app.js"></script>
    </assets>
    <layout>
        <style>
            body { margin: 0; padding: 24px; font: 15px system-ui; display: flex; gap: 12px; align-items: center; }
            button { padding: 6px 14px; border-radius: 6px; border: 1px solid #ccc; background: white; }
            button:hover { background: #f0f0f0; }
        </style>
        <button id="inc">+1</button>
        <span id="count">0</span>
    </layout>
</application>
```

`app.js`:

```js
window.addEventListener("load", () => {
    let n = 0;
    const count = document.getElementById("count");
    document.getElementById("inc").addEventListener("click", () => {
        count.textContent = String(++n);
    });
});
```

Everything about the DOM, CSS, text fields, `<canvas>`, `<video>` and React/Vue is in [dom/README.md](dom/README.md).

## A native canvas application

`index.nml`:

```xml
<application>
    <meta>
        <title>Native</title>
        <viewport>400x300</viewport>
    </meta>
    <assets>
        <script src="main.js"></script>
    </assets>
    <layout></layout>
</application>
```

`main.js`:

```js
let box;                                     // keep a reference: the root doesn't keep its children alive

window.addEventListener("ready", () => {
    box = new Canvas(200, 100);              // width, height in points
    box.left = 20;
    box.top = 20;
    document.addToRootCanvas(box);           // the root canvas fills the window

    const ctx = box.getContext("2d");
    ctx.fillStyle = "#0a66e4";
    ctx.fillRect(0, 0, 200, 100);

    box.addEventListener("mousedown", (e) => console.log("down at", e.x, e.y));
});
```

The canvas API (layout properties, events, 2D context, shaders) is in [native/canvas.md](native/canvas.md).

## A server script

```js
// server.js: ./bin/nidium-server server.js
const server = new HTTPServer("127.0.0.1", 8080);     // address to bind, port
server.onrequest = (req, res) => {
    console.log(req.method, req.url);
    res.write("hello\n");
    res.end();
};
console.log("listening on 8080");
```

The server process keeps running when the script ends: it's a server. A script that is done calls
`process.exit(0)`. See [server.md](server.md) and [native/network.md](native/network.md) for the real API.

## Modules and npm packages

- `import` and `require()` both work, in the frontend and in the server. A `.mjs` file given to the server and a
  `<script type="module">` are modules; `import()` works in any script.
- Packages are found in the `node_modules` directories of the importing file and its parents, through
  `package.json` (`exports` with the `nidium`, `browser`, `import`/`require`, `default` conditions, then `module`,
  `main`). `import` takes CommonJS packages (React): `import React, { useState } from "react"`.
- No build step is needed: `npm install` in the application's directory and import what npm installed. Without a
  bundler there is no JSX: use `React.createElement` (or a tagged template library such as `htm`) and Vue render
  functions or templates compiled at run time. A bundle made by esbuild (IIFE or ESM, JSX included) runs as well.
- Node's built-in modules (`fs`, `path`, `http`...) don't exist: nidium has its own APIs (`File`, `HTTP`, `Socket`).

Details: [native/system.md](native/system.md), and [dom/react-and-vue.md](dom/react-and-vue.md) for the frameworks.

## Debugging

- `console.log()` and friends write to stdout (and to the console window of the frontend, when it's open).
- An exception nobody catches is printed with its stack. In a standard DOM application it first fires `error` (or
  `unhandledrejection`) on `window`.
- `document.getFrameStats()` gives `{frames, drawn, partial, pixels, mismatches}`: frames run and frames drawn.
- `NIDIUM_HIDDEN_WINDOW=1 NIDIUM_MUTE=1` runs an application without disturbing anyone, and it can still read its
  own pixels: this is how the tests run.
- A crash in native code: run the debug build (`bin-debug/`), which checks most misuses of the JS engine.

## Shipping an application

`tools/package.py frontend` builds a package of the frontend (in `build/package`). An executable built with
`-DNIDIUM_EMBED=ON` carries `src/Embed` inside and runs from anywhere. Your application's files are read from its
directory; nothing is bundled or minified for you.

## Pitfalls

- The NML file and the `<layout>` markup are XML: an unclosed `<br>` or `<input>` is a parse error.
- Classic scripts share their globals: use modules, or wrap each script in a block.
- `document.body` is empty while the `<assets>` scripts run: wait for `load`/`ready`.
- The server doesn't exit by itself: call `process.exit()`.
- A canvas added with `document.addToRootCanvas()` that no variable refers to is collected after a few seconds and
  disappears. Its own children are kept alive through it.
- There is no `fetch()` and no `XMLHttpRequest`: use `HTTP` ([native/network.md](native/network.md)).
- Don't run applications with sound for others to hear by accident: `NIDIUM_MUTE=1` while testing.
