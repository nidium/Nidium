---
title: One application, three ways
---

# One application, three ways

nidium gives an application three levels to build its interface with, one on top of the other. This tutorial
builds the same small application with each of them, so that what each level does for you, and what it leaves
to you, can be compared line by line:

1. [With canvases](canvases.md): a tree of native `Canvas` objects, laid out by flexbox, that paint boxes and
   texts and draw with a 2D context. You place everything, and you handle the mouse yourself.
2. [With the display tree](display-tree.md): elements and texts styled by a stylesheet; nidium makes the
   canvases, the paragraphs and the layout from them. You still tell it where the mouse is.
3. [With the DOM](dom.md): the markup of the NML file, a CSS file, `document`, `click` events, text fields,
   scroll bars. What a web developer expects.

Each level is made of the one under it: the DOM displays its elements with a display tree, and a display tree
makes canvases. Read the three pages in order to see how nidium works, or go straight to the DOM to build an
application.

- [The application](#the-application)
- [Running the examples](#running-the-examples)
- [The NML file](#the-nml-file)
- [The data](#the-data)
- [The three, side by side](#the-three-side-by-side)
- [Which one to use](#which-one-to-use)
- [Mixing them](#mixing-them)

## The application

A list of contacts:

- a bar at the top, with a title, the number of people shown and a "Favorites only" button that filters the
  list (and, with the DOM, a search field);
- under it, on the left, the list: a row per contact, with a round avatar with initials, a name and a role;
  rows highlight under the mouse and when selected, and the list scrolls;
- on the right, the selected contact: a big avatar, the name, a text that wraps, a button that adds or
  removes them from the favorites, and a bar chart of their week.

The window can be resized: the list keeps its width, the detail takes the rest, its text wraps again, and the
detail scrolls when the window is too short for it.

## Running the examples

The three applications are in `examples/contacts` of the repository (`canvas`, `display-tree`, `dom`). From
the root of a built checkout:

```sh
./bin/nidium.app/Contents/MacOS/nidium examples/contacts/canvas/index.nml          # macOS
./bin/nidium.app/Contents/MacOS/nidium examples/contacts/display-tree/index.nml
./bin/nidium.app/Contents/MacOS/nidium examples/contacts/dom/index.nml
./bin-linux/nidium examples/contacts/dom/index.nml                                 # Linux
```

Each directory has everything it needs, `contacts.js` included: the scripts and stylesheets an NML file names
are read from its own directory (a `<script src="../x.js">` isn't loaded).

## The NML file

An application starts from an NML file ([Your first application](../getting-started/first-application.md)).
The one of the canvas and display tree versions:

```xml
<application dom="none">
    <meta>
        <title>Contacts (canvases)</title>
        <viewport>760x520</viewport>
        <resizable>true</resizable>
        <minsize>560x360</minsize>
    </meta>
    <assets>
        <script type="module" src="main.js"></script>
    </assets>
    <layout></layout>
</application>
```

- `dom="none"`: no DOM. `document` is the native one of nidium, and `document.canvas` a canvas that fills the
  window and follows its size: what the application adds its canvases (or its display tree) to.
- `<viewport>` is the size of the window in points, `<resizable>` lets the user change it, down to
  `<minsize>`.
- `type="module"`: an ES module, which can `import`. It runs once the application is loaded.
- `<layout>` is empty: there is nothing to put in it without a DOM.

The DOM version has no `dom="none"`, and its `<layout>` holds the markup of the interface:
[With the DOM](dom.md#the-nml-file).

## The data

The three load the same module, `contacts.js`: 40 made-up people, the same at each run.

```js
const firsts = ["Ada", "Bruno", "Chloé", "Dmitri", "Elena", "Farid", "Grace", "Hugo", "Iris", "Jonas"];
const lasts = ["Moreau", "Okafor", "Lindqvist", "Tanaka"];
const roles = ["Designer", "Engineer", "Product manager", "Researcher", "Support"];
const colors = ["#e4572e", "#29335c", "#f3a712", "#669bbc", "#8a4fff", "#2a9d8f"];

export const contacts = [];

for (let i = 0; i < 40; i++) {
    const first = firsts[i % firsts.length], last = lasts[Math.floor(i / firsts.length)];

    contacts.push({
        name: `${first} ${last}`,
        initials: first[0] + last[0],
        role: roles[i % roles.length],
        color: colors[i % colors.length],
        bio: `${first} joined the team ${2 + i % 7} years ago and works on ` +
             `${["the editor", "the mobile app", "billing", "onboarding"][i % 4]}. ` +
             "Ask them about anything; they answer within the day, and usually with a drawing.",
        activity: Array.from({ length: 7 }, (_, d) => (i * 7 + d * 13) % 10 + 1),   // 1 to 10, a day each
        favorite: i % 3 === 0
    });
}
```

## The three, side by side

| | Canvases | Display tree | DOM |
|---|---|---|---|
| What you make | `Canvas` objects | `DisplayNode` elements and texts | HTML elements, in markup or from JS |
| Layout | `new Canvas({ layout: { flexDirection: "row", ... } })` | CSS in a stylesheet | CSS in a stylesheet |
| A text | a `Paragraph` given to a canvas | a text node | a text node |
| A box (background, border, radius) | a `BoxStyle` given to a canvas | CSS | CSS |
| Changing a text | `paragraph.begin()` again, `setMeasure()`, `setBox()` | `node.text = "..."` | `element.textContent = "..."` |
| Hover | listen to `mousemove`, find the row, give it another `BoxStyle` | listen to `mousemove`, `nodeAt()`, `setState("hover", true)` | `:hover` in CSS |
| A click | `mousedown` and `mouseup` on the same canvas | `mousedown` and `mouseup` on the same node, found with `nodeAt()` | the `click` event |
| Scrolling | `overflow: "scroll"` and `scrollableY = true` | `overflow-y: auto` | `overflow-y: auto`, with a scroll bar |
| Free drawing | the 2D context of a canvas | (a canvas next to the tree) | a `<canvas>` element |
| Text fields, focus, keyboard navigation | to write yourself | to write yourself | there |
| `main.js` | 280 lines | 200 lines (45 of them CSS) | 85 lines, and 45 of CSS |

Each level does more for you, and has more to do when something changes: the elements, events and focus of
the DOM are JavaScript objects on top of a display tree, whose styles and boxes are native, on top of canvases.
All three draw the same way, and an application at rest costs nothing in any of them ([How nidium is
designed](../concepts/architecture.md)).

## Which one to use

- **The DOM**, for an application: forms, lists, panels, documents, and anything written with React or Vue
  ([React and Vue](../dom/react-and-vue.md)). It's the one that gives text fields, the focus, the keyboard and
  scroll bars.
- **The display tree**, for an interface that a library of yours describes (a renderer of your own, a UI
  toolkit, a framework that isn't the DOM), when the DOM is more than you need and you want styles and text
  laid out for you.
- **Canvases**, for what draws itself: a game, a visualization, an editor of something that isn't text, a
  custom component that animates. Also to understand what the two others make.

## Mixing them

- A DOM application draws freely in a `<canvas>` element, which gives the same 2D, WebGL and WebGPU contexts as
  a native canvas ([Canvas, video and audio](../dom/canvas-and-media.md)).
- A display tree is displayed in a canvas: the canvas can be one of yours in a tree of canvases, and what it
  draws with its own context is under the boxes of the tree.
- The native classes (`Canvas`, `Paragraph`, `TextStyle`, `BoxStyle`) are there in a DOM application too.
