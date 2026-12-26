---
title: Three ways to build an interface
---

# Three ways to build an interface

nidium offers three levels to build an interface, each one built on the previous one:

1. [With canvases](canvases.md): native `Canvas` objects, laid out with flexbox, that paint boxes and texts.
   You place everything and handle the mouse yourself.
2. [With the display tree](display-tree.md): elements and texts styled by a stylesheet. nidium lays them out
   and draws them; you still handle the mouse.
3. [With the DOM](dom.md): markup, CSS and `click` events, as on the web.

Each page builds the same three small examples, so that you can compare the levels side by side:

| Step | What it shows |
|---|---|
| 1. A card | a box with a background, round corners and two lines of text, in the middle of the window |
| 2. A layout | a bar on top, a sidebar of a fixed width, and a content area that takes the rest of the window |
| 3. A list | fifty rows that scroll, and can be selected with a click |

Each step is a short, complete program that looks the same at all three levels:

| | Canvases | Display tree | DOM |
|---|---|---|---|
| 1. A card | 21 lines of JS | 23 lines of JS | markup and CSS, no JS |
| 2. A layout | 37 lines of JS | 26 lines of JS | markup and CSS, no JS |
| 3. A list | 41 lines of JS | 36 lines of JS | 14 lines of JS, and CSS |

## Running the examples

The examples are in `examples/tutorial` in the repository, with a directory per step. From the root of a built
checkout:

```sh
./bin/nidium.app/Contents/MacOS/nidium examples/tutorial/canvas/1-card/index.nml        # macOS
./bin/nidium.app/Contents/MacOS/nidium examples/tutorial/display-tree/3-list/index.nml
./bin/nidium examples/tutorial/dom/2-layout/index.nml                                  # Linux
bin\nidium.exe examples\tutorial\dom\2-layout\index.nml                               # Windows
```

With canvases and with the display tree, the NML file is the same for every step: it opens a window and loads
`main.js`, which builds everything.

```xml
<application dom="none">
    <meta>
        <title>A card (canvases)</title>
        <viewport>480x320</viewport>
        <resizable>true</resizable>
    </meta>
    <assets>
        <script type="module" src="main.js"></script>
    </assets>
</application>
```

- `dom="none"` turns the DOM off. `document.canvas` is the canvas that fills the window and follows its size. The
  application adds its canvases, or its display tree, to it.
- `<viewport>` is the size of the window, in points; `<resizable>` lets the user change it.

With the DOM, the NML file contains the interface itself: see [With the DOM](dom.md).

## Which one to use

- **The DOM**, for an application: forms, lists, panels, and anything written with a framework such as React or Vue ([React and
  Vue](../dom/react-and-vue.md)). It's the only level with text fields, focus and keyboard handling, and scroll
  bars.
- **The display tree**, for an interface described by your own library (a renderer, a toolkit), when the DOM is
  more than you need and you want styles and text laid out for you.
- **Canvases**, for anything you draw yourself: a game, a visualization, an editor for something other than text,
  an animated component. They also help you understand the two other levels.

The levels mix: a DOM application draws freely in a `<canvas>` element, which has the same 2D, WebGL and WebGPU
contexts as a native canvas ([Canvas, video and audio](../dom/canvas-and-media.md)), and a display tree can be
shown in any canvas of your application.

## A complete application

`examples/contacts` builds a larger application three times, once with each level: a list of contacts that scrolls
and filters, rows that highlight under the mouse, a detail view with a text that wraps, buttons, a chart drawn with
a 2D context, and a window that can be resized. Read it once the three pages are clear.

```sh
./bin/nidium.app/Contents/MacOS/nidium examples/contacts/canvas/index.nml
./bin/nidium.app/Contents/MacOS/nidium examples/contacts/display-tree/index.nml
./bin/nidium.app/Contents/MacOS/nidium examples/contacts/dom/index.nml
```
