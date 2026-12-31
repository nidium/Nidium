---
title: Your first application
---

# Your first application

This page explains how to run nidium, how an application is laid out on disk, what an NML file contains and in
which order things run. It then builds two minimal applications: one with the standard DOM, one with native
canvases.

- [Running nidium](#running-nidium)
- [The NML file](#the-nml-file)
- [What runs when](#what-runs-when)
- [A standard DOM application](#a-standard-dom-application)
- [A native canvas application](#a-native-canvas-application)
- [Modules and npm packages](#modules-and-npm-packages)
- [Debugging](#debugging)
- [Shipping an application](#shipping-an-application)
- [Pitfalls](#pitfalls)

## Running nidium

From the root of a built checkout (see [building nidium](../misc/building.md)):

```sh
./bin/nidium.app/Contents/MacOS/nidium path/to/index.nml [arguments]    # macOS
./bin/nidium path/to/index.nml [arguments]                              # Linux
bin\nidium.exe path\to\index.nml [arguments]                            # Windows
```

With an [installed](installing.md) nidium, the command is `nidium path/to/index.nml`.

Without a file, nidium opens `src/Embed/default.nml`. The arguments after the file are in `process.argv`
(`[executable, file, ...arguments]`). Arguments starting with `-` aren't taken as files to open.

nidium reads its JavaScript framework (the DOM, the polyfills) from `src/Embed/` at run time: the executable
must stay in a directory at the root of the checkout (`bin/`), unless it was built with `NIDIUM_EMBED`, which packs
`src/Embed` into it.

Useful environment variables while developing (this guide writes them as macOS and Linux shells do; in PowerShell, run
`$env:NIDIUM_MUTE = 1` first, and in `cmd`, `set NIDIUM_MUTE=1`):

| Variable | Effect |
|---|---|
| `NIDIUM_HIDDEN_WINDOW=1` | never show the window (frames are still drawn and can be read back), for tests and scripts |
| `NIDIUM_MUTE=1` | the audio graph runs, the output is silence |
| `NIDIUM_WEBGL_DEBUG=1` | print each WebGL error with the call and ANGLE's explanation |
| `NIDIUM_VERIFY_REDRAW=1` | check every partial redraw against a full one (prints `[redraw] MISMATCH`) |
| `NIDIUM_NO_HW_DECODING=1` | decode video on the CPU |
| `NODE_ENV=production` | `process.env.NODE_ENV` (default `"development"`), read by React and Vue |

More in [Window and input](../graphics/window.md) and [Performance](../concepts/performance.md).

## The NML file

An application is a directory with an `.nml` file (usually `index.nml`) and its scripts, styles and assets.
NML is XML: well formed, attributes quoted, `<br/>` closed, `&amp;` for `&`.

```xml
<application>
    <meta>
        <title>My app</title>            <!-- window title -->
        <viewport>1100x720</viewport>    <!-- window size in points (default 980x700, max 8000x8000) -->
        <resizable>true</resizable>      <!-- the user can resize the window (default: fixed size) -->
        <minsize>800x560</minsize>       <!-- the smallest size they can give it, in points (default 320x240);
                                              on a smaller screen (a phone) the window is scaled down to fit -->
        <orientation>landscape</orientation>  <!-- a phone: the only way the window turns (default: both) -->
        <statusbar>light</statusbar>     <!-- a phone: the text of the status bar, "dark", "light" or "hidden" -->
        <titlebar>hidden</titlebar>      <!-- no title bar: see "A window without title bar" below -->
        <windowbuttons>20,24</windowbuttons>  <!-- with it, on macOS: the left of the first button and their top -->
        <corners>square</corners>        <!-- on macOS: the corners of the window aren't rounded (default: the system's) -->
        <identifier>org.example.myapp</identifier>  <!-- max 128 chars; names the private:// directory -->
        <icon>icon.png</icon>            <!-- its icon (default: icon.png next to this file, if it's there) -->
    </meta>
    <assets>
        <script src="lib.js"></script>                 <!-- classic script, runs at once -->
        <script type="module" src="main.js"></script>  <!-- ES module, runs once the layout is made -->
        <script>console.log("inline");</script>
        <script type="module"><![CDATA[ if (1 < 2) console.log("a < in a CDATA section"); ]]></script>
    </assets>
    <layout>
        <link rel="stylesheet" href="app.css"/>
        <style>h1 { color: tomato; }</style>
        <h1>Hello</h1>
    </layout>
</application>
```

- An application gets the standard DOM: `document` is a real `Document`, `<layout>` holds HTML elements (written as
  XML) that become the children of `<body>`, `<style>` and `<link rel="stylesheet">` are CSS. (`dom="standard"`,
  found in older files, is accepted: it's the default.) With `<application dom="none">` there is no DOM: `document`
  is nidium's native object, and `document.canvas` a native canvas that fills the window, for applications that
  draw their own canvases (see [A native canvas application](#a-native-canvas-application)).
- `<meta>` is required. `<viewport>` is in points: on a Retina display the window has twice as many pixels. Set an
  `<identifier>` if you store anything in `private://`: without one, every such application shares the same
  directory.
- The icon is a square PNG, 1024 x 1024 pixels. While you develop, it's in the Dock on macOS, and on the window and in
  the task bar on Windows and Linux. On macOS the menus have the `<title>` as the name of the application. An icon
  over HTTP works too.
- `<assets>` lists scripts only: anything else there (a `<style src>`, a `<link>`) is ignored, with an error in the
  console. Stylesheets go in `<layout>`, as a `<link rel="stylesheet" href="..."/>` or a `<style>`, as above. A
  `type="module"` script is an ES module (it can `import`) and is deferred, as in HTML: the module scripts run in
  order once the layout is in the document. The others are classic scripts, run in order at once, before the layout
  exists, and they **share one global scope** (two top-level `const x` in two scripts collide).
- An inline script is XML text: write `<` as `&lt;`, or put the whole script in a `<![CDATA[ ... ]]>` section.
- Paths are relative to the NML file. `@import` only reads the application's local files.

## A window without title bar

`<titlebar>hidden</titlebar>` in `<meta>` removes the title bar: your application draws up to the top of the
window, and the three buttons that minimize, maximize and close it stay over what you draw. This works on macOS and
Windows; on Linux the tag is ignored and the window keeps its title bar.

- On macOS the buttons are at the top left. `<windowbuttons>20,24</windowbuttons>` moves them (the left of the first
  button, and their top, in points), for example lower when your bar is taller than a title bar.
- On Windows they are at the top right, with the size, the icons and the behavior of the ones of Windows 11 (the
  snap layouts show over the maximize button). Their color follows the background that is under them:
  [`window.titleBarButtons`](../../api/window.md#titlebarbuttons) sets it when it isn't the right one, over a picture
  for example.

Without a title bar, the application chooses where the window can be dragged from. In a standard application, use
CSS:

```css
.bar { app-region: drag; }        /* a press on the bar, and on what it has, moves the window */
.bar .tab { app-region: no-drag; }  /* but not on this */
```

Links and form controls (`<a href>`, `<button>`, `<input>`, `<select>`, `<textarea>`) are `no-drag` by default, so
they stay pressable in a bar that drags. `-webkit-app-region`, Electron's name for it, works too. A double click
where the window can be dragged does the same as on a title bar (zoom or minimize, depending on the system
settings). With native canvases it's a property: `canvas.windowDrag = true`, `false`, or `null` to follow the
parent. `window.dragsWindowAt(x, y)` returns true if a press at a point would move the window.

The edges of a window that can be resized stay the system's: a few points at the top of a bar, and a little more at the
corners, resize the window.

Leave room for the buttons: they hide what is under them. In CSS, `env(titlebar-area-x)`, `env(titlebar-area-y)`,
`env(titlebar-area-width)` and `env(titlebar-area-height)` are the part of the top of the window they leave, on the
right on macOS and on the left on Windows. The second value of `env()` is used where the window has a title bar, and in
full screen, where there are no buttons:

```css
.bar {
    position: absolute;
    top: 0;
    left: env(titlebar-area-x, 0);
    width: env(titlebar-area-width, 100%);
    height: env(titlebar-area-height, 40px);
}
```

For buttons of your own, `window.titleBarButtons = "none"` removes the ones of the window, and
[`window.minimize()`](../../api/window.md#minimize), [`maximize()`](../../api/window.md#maximize),
[`restore()`](../../api/window.md#restore) and [`quit()`](../../api/window.md#quit) do what they do. `quit()` doesn't
call [`window._onbeforeclose`](../../api/window.md#_onbeforeclose), as the button of the system does: if you use it, ask
the same question first. [`window.close()`](../../api/window.md#close) only hides the window.

In full screen on macOS, the system brings its own bar down when the mouse is at the top of the display.

## What runs when

A standard DOM application starts in this order:

1. The classic scripts of `<assets>`, in order. The document exists (`document.readyState == "loading"`) but
   `<body>` is empty: the layout isn't built yet.
2. The `<layout>` markup is turned into elements under `<body>`, and `readyState` becomes `"interactive"`.
3. The module scripts of `<assets>`, in order. The layout's elements exist, so they can mount the application at
   once.
4. `DOMContentLoaded` fires on the document, then `readyState` becomes `"complete"`.
5. `ready`, then `load`, fire on `window`.
6. The first frame: styles, layout, paint.

A module that imports over HTTP or awaits at its top level may finish after `DOMContentLoaded`: nothing waits for
it. A classic script should mount the application in `DOMContentLoaded` or later. A `<script>` written inside
`<layout>` doesn't run: scripts go in `<assets>`.

With `dom="none"`, `document.canvas` exists from the start, and `window`'s `ready` event comes after the module
scripts.

## A standard DOM application

`index.nml`:

```xml
<application>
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

[The standard DOM](../dom/overview.md) covers the DOM, CSS, text fields, `<canvas>`, `<video>` and frameworks (React,
Vue, Solid...). Libraries that draw in a `<canvas>` work too: three.js runs unmodified, from npm, with
its WebGPU renderer ([an example](../graphics/webgpu.md#threejs)).

## A native canvas application

`index.nml`:

```xml
<application dom="none">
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
window.addEventListener("ready", () => {
    const box = new Canvas(200, 100);        // width, height in points
    box.left = 20;
    box.top = 20;
    document.canvas.add(box);                // document.canvas fills the window, and keeps its children alive

    const ctx = box.getContext("2d");
    ctx.fillStyle = "#0a66e4";
    ctx.fillRect(0, 0, 200, 100);

    box.addEventListener("mousedown", (e) => console.log("down at", e.x, e.y));
});
```

The canvas API (layout properties, events, 2D context, shaders) is in [Canvas and 2D](../graphics/canvas.md).

[Three ways to build an interface](../tutorial/three-ways.md) builds a card, a layout and a list that scrolls, each
with native canvases, with the display tree and with the DOM.

## Modules and npm packages

- nidium only supports ES modules: there is no `require()` and no `module.exports`. A `<script type="module">` is
  an ES module; `import()` works in any script.
- nidium's native modules are imported by name: `import DB from "DB"`, `import VM from "VM"`.
- Packages are found in the `node_modules` directories of the importing file and its parents, through
  `package.json` (`exports` with the `nidium`, `browser`, `import`, `module`, `default` conditions, then `module`,
  `main`). Packages published as ES modules (Vue, three.js) are imported as they are: run `npm install` in the
  application's directory and import them.
- A CommonJS package (React), JSX, TypeScript and Vue single file components need a build: Vite with
  `@nidium/vite-plugin` writes an NML file and ES modules ([Building with Vite](vite.md)).
- Node's built-in modules (`fs`, `path`, `http`...) don't exist: nidium has its own APIs (`File`, `HTTP`, `Socket`).

Details: [Globals and threads](../system/system.md), and [React and Vue](../dom/react-and-vue.md) for these and other
frameworks.

## Debugging

- `console.log()` and friends write to stdout (and to nidium's console window, when it's open).
- An uncaught exception is printed with its stack. In a standard DOM application it first fires `error` (or
  `unhandledrejection`) on `window`.
- `document.getFrameStats()` returns `{frames, drawn, partial, pixels, backdrops, moving, kept, mismatches}`, with the number of
  frames run and drawn.
- `NIDIUM_HIDDEN_WINDOW=1 NIDIUM_MUTE=1` runs an application without a window or sound, and it can still read its
  own pixels. The tests run this way.
- For a crash in native code, run the debug build (`bin-debug/`), which checks most misuses of the JS engine.

## Shipping an application

`tools/package.py frontend` builds a nidium package (in `build/package`). An executable built with
`-DNIDIUM_EMBED=ON` carries `src/Embed` inside and runs from anywhere. Your application's files are read from its
directory; nothing is bundled or minified for you, unless it's built with Vite ([Building with Vite](vite.md)).

To give your application its own name and icon, see [An application for macOS](macos.md) and [An application for
iOS](ios.md). There is no equivalent for Windows and Linux yet: distribute the nidium package with your application's
directory.

## Pitfalls

- The NML file and the `<layout>` markup are XML: an unclosed `<br>` or `<input>` is a parse error.
- Classic scripts share their globals: use modules, or wrap each script in a block.
- `document.body` is empty while the classic scripts of `<assets>` run: use a module script, or wait for
  `load`/`ready`.
- A canvas added with `document.addToRootCanvas()` that no variable refers to is collected after a few seconds and
  disappears. Its own children are kept alive through it, as are the children of `document.canvas`.
- `fetch()` is supported, without streams; there is no `XMLHttpRequest` ([Network](../system/network.md)).
- Set `NIDIUM_MUTE=1` while testing, so that others don't hear your application by accident.
