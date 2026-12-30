---
title: The standard DOM
---

# The standard DOM

nidium gives your application a browser-like DOM: `document`, elements, events, CSS stylesheets, `querySelector()`,
text fields, `<canvas>`, `<video>`. It's written in JS (`src/Embed/dom`, read from disk at run time) on top of
nidium's native parts. Each element that has a box is a native canvas laid out by Yoga (flexbox), its text is a
`Paragraph`, and Skia draws everything. Its goal is to run today's frameworks as published on npm,
without changes. React 19 and Vue 3 are the two that are tested, and similar ones (Preact, Solid, Svelte) run too. It
has **what these frameworks need, and doesn't try to be a full browser**: features their applications don't use are left
out, and layout is done by Yoga (flexbox) instead of the full CSS layout. This page explains when you get the DOM, what
an application looks like, and where to read more.

- [Turning it on](#turning-it-on)
- [A minimal application](#a-minimal-application)
- [When things happen](#when-things-happen)
- [What is there, what isn't](#what-is-there-what-isnt)
- [The other pages](#the-other-pages)
- [Debugging](#debugging)
- [Pitfalls](#pitfalls)

## Turning it on

Every NML file gets the standard DOM: nidium replaces `document` with a `Document` before the `<assets>` scripts run,
and the global object becomes a `Window`. `dom="standard"` on the `<application>` element, found in older files, is
accepted and changes nothing. `<application dom="none">` is the only way to have no DOM: `document` is then nidium's
native document, with `document.canvas`, a native canvas that fills the window (see [Canvas and
2D](../graphics/canvas.md)). The framework of 2016 (elements that were canvases, NSS, components) was removed in
December 2026.

In a standard application nidium's native classes stay available (`Canvas`, `Paragraph`, `Video`, `HTTP`, `File`,
`Socket`, `Thread`...), except `Image` (see [Pitfalls](#pitfalls)).

You run it like any other NML file (see [Your first application](../getting-started/first-application.md)):

```sh
./bin/nidium.app/Contents/MacOS/nidium path/to/index.nml       # macOS
./bin/nidium path/to/index.nml                                 # Linux
bin\nidium.exe path\to\index.nml                               # Windows
```

The current directory is the directory of the NML file, and `document.URL` is that directory as a `file://` URL:
relative URLs (`<img src>`, `<link href>`, `url()` in CSS, `<video src>`) are relative to it.

## A minimal application

`index.nml`:

```xml
<application>
    <meta>
        <title>Counter</title>
        <viewport>480x320</viewport>
        <resizable>true</resizable>
    </meta>
    <assets>
        <script type="module" src="main.js"></script>
    </assets>
    <layout>
        <style>
            body { margin: 0; padding: 24px; font: 15px system-ui; background: #f5f5f5; }
            .row { display: flex; align-items: center; gap: 12px; }
            button { padding: 6px 14px; border: 1px solid #ccc; border-radius: 6px; background: white; cursor: pointer; }
            button:hover { background: #eee; }
            #count { width: 40px; font-size: 24px; text-align: center; }
        </style>
        <h1>Counter</h1>
        <div class="row">
            <button id="minus">-</button>
            <div id="count">0</div>
            <button id="plus">+</button>
        </div>
    </layout>
</application>
```

`main.js`:

```js
/* A module script of <assets> runs once the <layout> is in the document */
const count = document.getElementById("count");
let n = 0;

document.getElementById("plus").addEventListener("click", () => { count.textContent = ++n; });
document.getElementById("minus").addEventListener("click", () => { count.textContent = --n; });
```

- `<layout>` is the content of `<body>`: its attributes go to `<body>`, and its children are built as elements. It's
  XML, so close every tag (`<br/>`, `<input/>`) and quote attribute values.
- `<style>` and `<link rel="stylesheet" href="..."/>` go in `<layout>` (or are added by a script). A `<script>` in
  `<layout>` is **not** run. Scripts go in `<assets>` (`<script src>`, inline `<script>`, `<script type="module">`).
  An inline script is XML text too: write `&lt;` for `<`, or put the script in a `<![CDATA[ ... ]]>` section.
- `<meta>` describes the window: `<title>`, `<viewport>WxH</viewport>`, `<resizable>true</resizable>`.

For React and Vue applications, see [React and Vue](react-and-vue.md). An application written for Vite is built into
an NML file by `@nidium/vite-plugin`: see [Building with Vite](../getting-started/vite.md).

## When things happen

1. `document` is created (`readyState` is `"loading"`), then the classic scripts in `<assets>` run, in order. The body
   is still empty at that point.
2. The `<layout>` is built in `<body>`, and `readyState` becomes `"interactive"`.
3. The module scripts (`type="module"`) in `<assets>` run, in order, like deferred scripts in HTML. The elements of
   the layout exist by then.
4. `DOMContentLoaded` fires on the document, `readyState` becomes `"complete"`, and the element with `autofocus` gets
   the focus.
5. `ready` (nidium's own name for it), then `load`, fire on `window`.
6. From then on, each frame runs the `requestAnimationFrame()` callbacks, applies the changes made to the document
   (styles, boxes), computes the layout, and draws the window if something visible changed. See [Performance of the
   DOM](performance.md).

A module script can use the elements of the layout right away. A classic script has to wait for `DOMContentLoaded` (or
`ready`/`load`). A module that imports over HTTP, or awaits at its top level, may finish after `DOMContentLoaded`:
nothing waits for it.

## What is there, what isn't

| Area | Supported | Not supported |
|---|---|---|
| Nodes | `Node`, `Element`, `Text`, `Comment`, `DocumentFragment`, `<template>`, attributes, `classList`, `dataset`, `innerHTML` (as XML) | shadow DOM, custom elements, `MutationObserver`, `Range`/`Selection`, `TreeWalker`, an HTML parser, `DOMParser` |
| Events | capture/bubble, `once`/`passive`/`signal`, mouse, pointer, wheel, keyboard, focus, input, composition, clipboard, `submit` | drag and drop |
| CSS | stylesheets, cascade, layers, `@media`, `@supports`, nesting, `var()`, `calc()`, colors up to `oklch()`/`color-mix()`, transforms, transitions, `@keyframes` animations | 3D, `z-index`, grid, float, table layout, `::before`/`::after` content, rule objects (`cssRules`, `insertRule()`) |
| Layout | flexbox (Yoga) with the CSS names, blocks as columns, `relative`/`absolute`, scrolling boxes, `getBoundingClientRect()`, `offsetWidth`... | `ResizeObserver`, `IntersectionObserver`, `position: sticky` |
| Text | paragraphs with spans and inline blocks, the main text properties, system fonts, `@font-face` (variable fonts, `unicode-range`) | `document.fonts`, `text-indent`, hyphens, selecting page text |
| Forms | focus, Tab, text fields (editing, undo, clipboard, input methods), checkboxes, radios, buttons, labels, `submit` events | `<select>` (only shows its value), validation, `contenteditable`, range/date/color pickers |
| Graphics | `<img>`, backgrounds, gradients, shadows, borders, round corners, outlines, `<canvas>` (2D, WebGL 1 and 2, WebGPU), `<svg>` (drawn from its markup) | styling the content of an `<svg>` with CSS, `filter`, `mask`, `clip-path`, `conic-gradient()` |
| Media | `<video>`, `<audio>`, `new Audio()`, the HTML API and events | `controls`, `playbackRate`, `<source>`, `<track>` |
| Window | `window`, `location` (read only), `history` (its state only), `navigator`, `matchMedia()`, `getComputedStyle()`, `localStorage`, `sessionStorage`, `requestIdleCallback()`, `MessageChannel`, `reportError()`, `fetch()` (without streams) | `XMLHttpRequest`, navigation between pages, `Blob`, `FormData` |

For the network and files, use nidium's native classes: `HTTP`, `WebSocket`, `File`, `fs` (see
[Network](../system/network.md) and [Files and storage](../system/files.md)).

## The other pages

Every DOM class is in the [API reference](../../api/dom/document.md), along with the [HTML
elements](../../api/dom/htmlelements.md), the [CSS properties](../../api/dom/css-properties.md) and the
[selectors](../../api/dom/selectors.md). The guides explain:

- [Nodes and events](nodes-and-events.md): finding and changing elements, markup (which is XML), the mouse, the
  keyboard, errors.
- [CSS](css.md): how to add stylesheets, what works and what doesn't, colors, media queries.
- [Layout and text](layout-and-text.md): how boxes are laid out (Yoga's flexbox), scrolling, text (paragraphs, spans,
  inline blocks, fonts), what a box paints (backgrounds, gradients, shadows, borders), `<img>`.
- [Forms and focus](forms-and-focus.md): the focus, the Tab key, text fields (keys, selection, undo, clipboard,
  input methods, `textFormats` for rich text), buttons, checkboxes, forms.
- [Canvas, video and audio](canvas-and-media.md): `<canvas>` with the 2D, WebGL and WebGPU contexts, `<video>` and
  `<audio>`.
- [React and Vue](react-and-vue.md): complete setups for React and Vue, with Vite or from npm without a build, what
  is tested, and the options that Solid and Svelte need.
- [Performance of the DOM](performance.md): what a change costs, what to animate, numbers against Chrome.

Working applications to read: `tests/dom/apps/react-todo` (React and TypeScript, built by Vite),
`tests/dom/apps/vue-sfc` (Vue single file components, built by Vite), `tests/dom/apps/vue-todo` (Vue from npm,
no build), `tests/dom/apps/three-scene` (three.js on WebGPU), `tests/dom/display` (what is displayed, checked
pixel by pixel).

## Debugging

- `console.log()` writes to the standard output of the process. `console` also has `debug`, `trace`, `dir`, `table`
  (as `log`), `assert`, `count`, `group`, `time`/`timeEnd`.
- An uncaught exception fires `error` on `window` (`unhandledrejection` for a promise), then is written to the console
  unless a listener called `preventDefault()`.
- `NIDIUM_HIDDEN_WINDOW=1` runs without showing the window (frames are still drawn, `document.getScreenData()` reads
  them), and `NIDIUM_MUTE=1` turns the sound off. Set both for automated runs.
- `document.getFrameStats()` returns `{ frames, drawn, partial, pixels, backdrops, moving, kept, mismatches }`. Compare the frames
  that ran with the frames that were drawn to check that an idle application draws nothing.
- `tests/dom/run.sh display` and `tests/dom/display/display.js` show how to check what is displayed, by reading pixels
  with `document.getScreenData()` and sending mouse events to the canvases.

## Pitfalls

- **The body is empty while the classic scripts of `<assets>` run.** `document.getElementById()` returns null there.
  Use a module script, or wait for `DOMContentLoaded`. In this case React reports "Target container is not a DOM
  element".
- `<layout>` and `innerHTML` are XML: `<br>`, `<input disabled>` or an unquoted attribute is a parse error. Write
  `<br/>`, `<input disabled="disabled"/>`.
- A `<script>` inside `<layout>` doesn't run, and an `onclick="..."` attribute does nothing. Set `onclick` to a
  function from JS, or call `addEventListener()`.
- `Image` is the HTML `<img>` constructor (`new Image(w, h)`), not nidium's image class, which isn't a global in a
  standard application. `Audio` is the `<audio>` constructor, and keeps `Audio.getContext()`.
- `clientWidth` and `clientHeight` are those of the last layout (an element you just added gets its size at the next
  frame). `getBoundingClientRect()`, `offsetWidth` and `offsetHeight` include what you just changed.
- `getComputedStyle()` returns computed values, not used values: `width` is `"auto"` or the value from the CSS
  (`"50%"`, `"calc(100% - 20px)"`), never the width of the box in pixels.
- `document.title` changes the `<title>` element, not the window title. Set `window.title` for that.
- An `<svg>` is drawn from its markup, as an image. Its attributes count (`fill`, `stroke`, `style`...), and
  `currentColor` is the `color` of the `<svg>` element, but stylesheet rules don't apply to the elements inside it
  (`.icon path { fill: red }` does nothing), and those elements get no mouse events.
