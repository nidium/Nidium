---
title: The standard DOM
---

# The standard DOM

nidium gives an application a DOM like the one of a browser: `document`, elements, events, CSS stylesheets,
`querySelector()`, text fields, `<canvas>`, `<video>`. It's written in JS (`src/Embed/dom`, read from disk at run
time) on top of the native parts of nidium: each element that has a box is a canvas of nidium, laid out by Yoga
(flexbox), its text is a `Paragraph`, and everything is drawn by Skia. Its goal is to run React 19 and Vue 3, as
published on npm, without changes. It's **what React and Vue need, not a browser**: what no such application uses
isn't there, and the layout is the flexbox of Yoga, not the layout of CSS. This page says when it's there, what
an application looks like, and where the rest is documented.

- [Turning it on](#turning-it-on)
- [A minimal application](#a-minimal-application)
- [When things happen](#when-things-happen)
- [What is there, what isn't](#what-is-there-what-isnt)
- [The other pages](#the-other-pages)
- [Debugging](#debugging)
- [Pitfalls](#pitfalls)

## Turning it on

Every NML file gets the standard DOM: nidium replaces `document` by a `Document` before the scripts of `<assets>`
run, and the global object becomes a `Window`. `dom="standard"` on the `<application>` element, which older files
have, is accepted and changes nothing. `<application dom="none">` is the only way to have no DOM: `document` is
then the native one of nidium, with `document.canvas`, a native canvas that fills the window (see
[Canvas and 2D](../graphics/canvas.md)). The framework of 2016 (elements that were canvases, NSS, components) was
removed in December 2026.

In a standard application the native classes of nidium stay available (`Canvas`, `Paragraph`, `Video`, `HTTP`,
`File`, `Socket`, `Thread`...), except `Image` (see [Pitfalls](#pitfalls)).

Running is the same as for any NML file (see [Your first application](../getting-started/first-application.md)):

```sh
./bin/nidium.app/Contents/MacOS/nidium path/to/index.nml       # macOS
bin-linux/nidium path/to/index.nml                             # Linux
```

The current directory is the one of the NML file, and `document.URL` is that directory as a `file://` URL: relative
URLs (`<img src>`, `<link href>`, `url()` in CSS, `<video src>`) are relative to it.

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

- `<layout>` is the content of `<body>`: its attributes go to `<body>`, its children are built as elements. It's
  XML: every tag is closed (`<br/>`, `<input/>`), attribute values are quoted.
- `<style>` and `<link rel="stylesheet" href="..."/>` go in `<layout>` (or are added by a script). A `<script>` in
  `<layout>` is **not** run: scripts go in `<assets>` (`<script src>`, inline `<script>`, `<script type="module">`).
  An inline script is XML text too: write `&lt;` for `<`, or put the script in a `<![CDATA[ ... ]]>` section.
- `<meta>` gives the window: `<title>`, `<viewport>WxH</viewport>`, `<resizable>true</resizable>`.

React and Vue applications: see [React and Vue](react-and-vue.md). An application written for Vite is built
into an NML file by `vite-plugin-nidium`: see [Building with Vite](../getting-started/vite.md).

## When things happen

1. `document` is created (`readyState` is `"loading"`), then the classic scripts of `<assets>` run, in order. The
   body is empty at that time.
2. The `<layout>` is built in `<body>`, and `readyState` becomes `"interactive"`.
3. The module scripts (`type="module"`) of `<assets>` run, in order, as the deferred scripts of HTML: the elements
   of the layout are there.
4. `DOMContentLoaded` fires on the document, `readyState` becomes `"complete"`, the element with `autofocus` gets
   the focus.
5. `ready` (the name nidium gives it) then `load` fire on `window`.
6. From then on, each frame: the `requestAnimationFrame()` callbacks, then what changed in the document is applied
   (styles, boxes), the layout is computed, and the window is drawn if something visible changed. See
   [Performance of the DOM](performance.md).

A module script reaches the elements of the layout at once; a classic script waits for `DOMContentLoaded` (or
`ready`/`load`). A module that imports over HTTP, or awaits at its top level, may finish after
`DOMContentLoaded`: nothing waits for it.

## What is there, what isn't

| Area | There | Not there |
|---|---|---|
| Nodes | `Node`, `Element`, `Text`, `Comment`, `DocumentFragment`, `<template>`, attributes, `classList`, `dataset`, `innerHTML` (as XML) | shadow DOM, custom elements, `MutationObserver`, `Range`/`Selection`, `TreeWalker`, an HTML parser, `DOMParser` |
| Events | capture/bubble, `once`/`passive`/`signal`, mouse, pointer, wheel, keyboard, focus, input, composition, clipboard, `submit` | touch, drag and drop, pointer capture, modifier keys on mouse events |
| CSS | stylesheets, cascade, layers, `@media`, `@supports`, nesting, `var()`, `calc()`, colors up to `oklch()`/`color-mix()` | transitions, animations, transforms, `z-index`, grid, float, table layout, `::before`/`::after` content, rule objects (`cssRules`, `insertRule()`) |
| Layout | flexbox (Yoga) with the names of CSS, blocks as columns, `relative`/`absolute`, scrolling boxes | `getBoundingClientRect()`, `offsetWidth`..., `ResizeObserver`, `IntersectionObserver`, `position: sticky` |
| Text | paragraphs with spans and inline blocks, the main text properties, system fonts, `document.loadFont()` | `@font-face`, `text-indent`, hyphens, selecting the text of the page |
| Forms | focus, Tab, text fields (editing, undo, clipboard, input methods), checkboxes, radios, buttons, labels, `submit` events | `<select>` (only shows its value), validation, `contenteditable`, range/date/color pickers |
| Graphics | `<img>`, backgrounds, gradients, shadows, borders, round corners, outlines, `<canvas>` (2D, WebGL 1 and 2, WebGPU), `<svg>` (drawn from its markup) | styling what an `<svg>` has with CSS, `filter`, `mask`, `clip-path`, `conic-gradient()` |
| Media | `<video>`, `<audio>`, `new Audio()`, the API and events of HTML | `controls`, `playbackRate`, `<source>`, `<track>` |
| Window | `window`, `location` (read only), `history` (its state only), `navigator`, `matchMedia()`, `getComputedStyle()`, `requestIdleCallback()`, `MessageChannel`, `reportError()`, `fetch()` (without streams) | `XMLHttpRequest`, `localStorage`, navigation between pages, `Blob`, `FormData` |

For the network and files, use the native classes of nidium: `HTTP`, `WebSocket`, `File`, `fs` (see
[Network](../system/network.md) and [Files and storage](../system/files.md)).

## The other pages

Every class of the DOM is in the [API reference](../../api/dom/document.md), with the
[HTML elements](../../api/dom/htmlelements.md), the [properties of CSS](../../api/dom/css-properties.md) and the
[selectors](../../api/dom/selectors.md). The guides explain:

- [Nodes and events](nodes-and-events.md): finding and changing elements, markup (which is XML), the mouse, the
  keyboard, errors.
- [CSS](css.md): how stylesheets get in, what works and what doesn't, colors, media queries.
- [Layout and text](layout-and-text.md): how boxes are laid out (flexbox of Yoga), scrolling, text (paragraphs,
  spans, inline blocks, fonts), what a box paints (backgrounds, gradients, shadows, borders), `<img>`.
- [Forms and focus](forms-and-focus.md): the focus, the Tab key, text fields (keys, selection, undo, clipboard,
  input methods, `textFormats` for rich text), buttons, checkboxes, forms.
- [Canvas, video and audio](canvas-and-media.md): `<canvas>` with the 2D, WebGL and WebGPU contexts, `<video>` and
  `<audio>`.
- [React and Vue](react-and-vue.md): complete setups for React and Vue, with Vite or from npm without a build,
  what is tested.
- [Performance of the DOM](performance.md): what a change costs, what to animate, numbers against Chrome.

Working applications to read: `tests/dom/apps/react-todo` (React and TypeScript, built by Vite),
`tests/dom/apps/vue-sfc` (Vue single file components, built by Vite), `tests/dom/apps/vue-todo` (Vue from npm,
no build), `tests/dom/apps/three-scene` (three.js on WebGPU), `tests/dom/display` (what is displayed, checked
pixel by pixel).

## Debugging

- `console.log()` writes on the standard output of the process. `console` also has `debug`, `trace`, `dir`,
  `table` (as `log`), `assert`, `count`, `group`, `time`/`timeEnd`.
- An exception nobody caught fires `error` on `window` (`unhandledrejection` for a promise), then is written on
  the console unless a listener called `preventDefault()`.
- `NIDIUM_HIDDEN_WINDOW=1` runs without showing the window (frames are still drawn, `document.getScreenData()`
  reads them), `NIDIUM_MUTE=1` makes the sound silent: what automated runs set.
- `document.getFrameStats()` gives `{ frames, drawn, partial, pixels, mismatches }`: the frames run and the ones
  that were drawn, to check that an idle application draws nothing.
- `tests/dom/run.sh display` and `tests/dom/display/display.js` show how to check what is displayed: pixels read
  with `document.getScreenData()`, and mouse events given to the canvases.

## Pitfalls

- **The body is empty while the classic scripts of `<assets>` run.** `document.getElementById()` returns null
  there: use a module script, or wait for `DOMContentLoaded`. React says "Target container is not a DOM element".
- `<layout>` and `innerHTML` are XML: `<br>`, `<input disabled>` or an unquoted attribute is a parse error. Write
  `<br/>`, `<input disabled="disabled"/>`.
- A `<script>` inside `<layout>` doesn't run, and an `onclick="..."` attribute does nothing: only `onclick`
  set to a function from JS, or `addEventListener()`.
- `Image` is the `<img>` constructor of HTML (`new Image(w, h)`), not the image class of nidium, which isn't a
  global of a standard application. `Audio` is the `<audio>` constructor, and keeps `Audio.getContext()`.
- No geometry API: `getBoundingClientRect()`, `offsetWidth`, `offsetTop` don't exist. `clientWidth`,
  `clientHeight`, `scrollWidth`, `scrollHeight` do, with the sizes of the last layout (the next frame for what was
  just added).
- `getComputedStyle()` gives computed values, not used ones: `width` is `"auto"` or what the CSS said
  (`"50%"`, `"calc(100% - 20px)"`), never the width in pixels of the box.
- `document.title` changes the `<title>` element, not the title of the window: set `window.title` for that.
- An `<svg>` is drawn from its markup, as a picture: its attributes count (`fill`, `stroke`, `style`...), and
  `currentColor` is the `color` of the `<svg>` element, but the rules of the stylesheets don't reach what it
  has (a `.icon path { fill: red }` does nothing), and what it has gets no event of the mouse.
- The modifier keys of mouse events (`shiftKey`, `metaKey`, `ctrlKey`, `altKey`) are always false: nidium doesn't
  give them with the mouse. Track `keydown`/`keyup` if a click depends on them.
