# The standard DOM

nidium can give an application a DOM like the one of a browser: `document`, elements, events, CSS stylesheets,
`querySelector()`, text fields, `<canvas>`, `<video>`. It's written in JS (`src/Embed/dom`, read from disk at run
time) on top of the native parts of nidium: each element that has a box is a canvas of nidium, laid out by Yoga
(flexbox), its text is a `Paragraph`, and everything is drawn by Skia. Its goal is to run React 19 and Vue 3, as
published on npm, without changes. It's **what React and Vue need, not a browser**: what no such application uses
isn't there, and the layout is the flexbox of Yoga, not the layout of CSS. This page says how to turn it on, what
an application looks like, and where the rest is documented.

- [Turning it on](#turning-it-on)
- [A minimal application](#a-minimal-application)
- [When things happen](#when-things-happen)
- [What is there, what isn't](#what-is-there-what-isnt)
- [The other pages](#the-other-pages)
- [Debugging](#debugging)
- [Pitfalls](#pitfalls)

## Turning it on

Put `dom="standard"` on the `<application>` element of the NML file:

```xml
<application dom="standard">
```

Without it the application gets the framework of 2016 (elements that are canvases, NSS, components), which is
being retired: write new applications with the standard DOM. With it, nidium loads neither the old elements nor
their components; it replaces `document` by a `Document` before the scripts of `<assets>` run, and the global
object becomes a `Window`. The native classes of nidium stay available (`Canvas`, `Paragraph`, `Video`, `HTTP`,
`File`, `Socket`, `Thread`...), except `Image` (see [Pitfalls](#pitfalls)).

Running is the same as for any NML file (see [getting-started.md](../getting-started.md)):

```sh
./bin/nidium.app/Contents/MacOS/nidium path/to/index.nml       # macOS
bin-linux/nidium path/to/index.nml                             # Linux
```

The current directory is the one of the NML file, and `document.URL` is that directory as a `file://` URL: relative
URLs (`<img src>`, `<link href>`, `url()` in CSS, `<video src>`) are relative to it.

## A minimal application

`index.nml`:

```xml
<application dom="standard">
    <meta>
        <title>Counter</title>
        <viewport>480x320</viewport>
        <resizable>true</resizable>
    </meta>
    <assets>
        <script src="main.js"></script>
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
/* The scripts of <assets> run before the <layout> is in the document */
document.addEventListener("DOMContentLoaded", () => {
    const count = document.getElementById("count");
    let n = 0;

    document.getElementById("plus").addEventListener("click", () => { count.textContent = ++n; });
    document.getElementById("minus").addEventListener("click", () => { count.textContent = --n; });
});
```

- `<layout>` is the content of `<body>`: its attributes go to `<body>`, its children are built as elements. It's
  XML: every tag is closed (`<br/>`, `<input/>`), attribute values are quoted.
- `<style>` and `<link rel="stylesheet" href="..."/>` go in `<layout>` (or are added by a script). A `<script>` in
  `<layout>` is **not** run: scripts go in `<assets>` (`<script src>`, inline `<script>`, `<script type="module">`).
- `<meta>` gives the window: `<title>`, `<viewport>WxH</viewport>`, `<resizable>true</resizable>`.

React and Vue applications: see [react-and-vue.md](react-and-vue.md).

## When things happen

1. `document` is created (`readyState` is `"loading"`), then the scripts of `<assets>` run, in order. The body is
   empty at that time.
2. The `<layout>` is built in `<body>`. `readyState` becomes `"interactive"`, `DOMContentLoaded` fires on the
   document, `readyState` becomes `"complete"`, the element with `autofocus` gets the focus.
3. `ready` (the name nidium gives it) then `load` fire on `window`.
4. From then on, each frame: the `requestAnimationFrame()` callbacks, then what changed in the document is applied
   (styles, boxes), the layout is computed, and the window is drawn if something visible changed. See
   [performance.md](performance.md).

Use `DOMContentLoaded` (or `ready`/`load`) to reach the elements of the layout. A module script
(`type="module"`) runs at step 1 too.

## What is there, what isn't

| Area | There | Not there |
|---|---|---|
| Nodes | `Node`, `Element`, `Text`, `Comment`, `DocumentFragment`, `<template>`, attributes, `classList`, `dataset`, `innerHTML` (as XML) | shadow DOM, custom elements, `MutationObserver`, `Range`/`Selection`, `TreeWalker`, an HTML parser, `DOMParser` |
| Events | capture/bubble, `once`/`passive`/`signal`, mouse, pointer, wheel, keyboard, focus, input, composition, clipboard, `submit` | touch, drag and drop, pointer capture, modifier keys on mouse events |
| CSS | stylesheets, cascade, layers, `@media`, `@supports`, nesting, `var()`, `calc()`, colors up to `oklch()`/`color-mix()` | transitions, animations, transforms, `z-index`, grid, float, table layout, `::before`/`::after` content |
| Layout | flexbox (Yoga) with the names of CSS, blocks as columns, `relative`/`absolute`, scrolling boxes | `getBoundingClientRect()`, `offsetWidth`..., `ResizeObserver`, `IntersectionObserver`, `position: sticky` |
| Text | paragraphs with spans and inline blocks, the main text properties, system fonts, `document.loadFont()` | `@font-face`, `text-indent`, hyphens, selecting the text of the page |
| Forms | focus, Tab, text fields (editing, undo, clipboard, input methods), checkboxes, radios, buttons, labels, `submit` events | `<select>` (only shows its value), validation, `contenteditable`, range/date/color pickers |
| Graphics | `<img>`, backgrounds, gradients, shadows, borders, round corners, outlines, `<canvas>` (2D, WebGL 1 and 2, WebGPU) | SVG (not drawn), `filter`, `mask`, `clip-path`, `conic-gradient()` |
| Media | `<video>`, `<audio>`, `new Audio()`, the API and events of HTML | `controls`, `playbackRate`, `<source>`, `<track>` |
| Window | `window`, `location` (read only), `navigator`, `matchMedia()`, `getComputedStyle()`, `requestIdleCallback()`, `MessageChannel`, `reportError()` | `fetch`, `XMLHttpRequest`, `localStorage`, `history`, `crypto`, `Blob`, `FormData` |

For the network and files, use the native classes of nidium: `HTTP`, `WebSocket`, `File`, `fs` (see
[native/network.md](../native/network.md) and [native/files.md](../native/files.md)).

## The other pages

- [nodes-and-events.md](nodes-and-events.md): nodes and attributes, markup (`innerHTML` is XML), selectors, events
  and their classes, mouse and keyboard, the globals of the window, `new Image()`, `new Audio()`, errors.
- [css.md](css.md): how stylesheets get in, the cascade, every property and value that is understood, what is
  computed but not applied, `getComputedStyle()`, media queries.
- [layout-and-text.md](layout-and-text.md): how boxes are laid out (flexbox of Yoga), scrolling, text (paragraphs,
  spans, inline blocks, fonts), what a box paints (backgrounds, gradients, shadows, borders), `<img>`.
- [forms-and-focus.md](forms-and-focus.md): the focus, the Tab key, text fields (keys, selection, undo, clipboard,
  input methods, `textFormats` for rich text), buttons, checkboxes, forms.
- [canvas-and-media.md](canvas-and-media.md): `<canvas>` with the 2D, WebGL and WebGPU contexts, `<video>` and
  `<audio>`.
- [react-and-vue.md](react-and-vue.md): complete setups for React and Vue, npm packages without a bundler, what is
  tested.
- [performance.md](performance.md): what a change costs, what to animate, numbers against Chrome.

Working applications to read: `tests/dom/apps/react-todo`, `tests/dom/apps/vue-todo`, `tests/dom/apps/three-scene`
(three.js on WebGPU), `tests/dom/display` (what is displayed, checked pixel by pixel).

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

- **The body is empty while the scripts of `<assets>` run.** `document.getElementById()` returns null there:
  wait for `DOMContentLoaded`. React says "Target container is not a DOM element".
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
- SVG elements are in the tree but draw nothing: icons have to be images (`<img src="icon.png">`, a
  `background-image`) or drawn on a `<canvas>`.
- The modifier keys of mouse events (`shiftKey`, `metaKey`, `ctrlKey`, `altKey`) are always false: nidium doesn't
  give them with the mouse. Track `keydown`/`keyup` if a click depends on them.
