---
title: With the display tree
---

# With the display tree

A display tree is a tree of elements and texts, styled by CSS. nidium makes the canvases, the boxes, the texts and
the layout from it, and draws it again when something changes. You describe the interface, and still handle the
mouse yourself.

The NML file of each step loads `main.js`: [Running the examples](three-ways.md#running-the-examples).

## 1. A card

A white card with two lines of text, in the middle of the window.

```js
// A display tree, shown in the canvas that fills the window
const tree = new DisplayTree(document.canvas);

// Its stylesheet: it uses the names of our elements
tree.addSheet(`
    page { display: flex; height: 100%; justify-content: center; align-items: center;
           background: #f2f2f7; font-family: "Helvetica Neue" }
    card { display: block; padding: 16px 24px; border-radius: 12px; background: white; text-align: center }
    title { display: block; font-size: 20px; font-weight: 600; color: #1d1d1f }
    note { display: block; font-size: 14px; color: #6e6e73 }
`);

const page = tree.createElement("page");
const card = tree.createElement("card");
const title = tree.createElement("title");
const note = tree.createElement("note");

title.appendChild(tree.createText("Hello, nidium"));
note.appendChild(tree.createText("A card made of elements and a stylesheet"));
card.appendChild(title);
card.appendChild(note);
page.appendChild(card);
tree.root.appendChild(page);
```

- `new DisplayTree(document.canvas)` shows a tree in the canvas that fills the window. Add its elements to
  `tree.root`.
- The elements have the names you give them (`page`, `card`): the stylesheet uses the same names. They are
  inline by default, as in CSS: `display: block` or `flex` makes them boxes.
- `createElement()` and `createText()` make the nodes, `appendChild()` puts them together, as in the DOM.

## 2. A layout

A bar on top, a sidebar, and a content area that takes the remaining space. Resize the window: the sidebar keeps
its width.

```js
const tree = new DisplayTree(document.canvas);

tree.addSheet(`
    app { display: flex; flex-direction: column; height: 100%; font: 600 15px "Helvetica Neue"; color: #1d1d1f }
    bar { display: flex; align-items: center; height: 48px; flex-shrink: 0; padding-left: 16px; background: #e5e5ea }
    main { display: flex; flex-grow: 1 }
    sidebar { display: block; width: 160px; padding: 16px; background: #f2f2f7 }
    content { display: block; flex-grow: 1; padding: 16px 24px }
`);

// An element, and what it has: other elements, or strings for texts
function el(name, ...children) {
    const node = tree.createElement(name);

    for (const child of children) {
        node.appendChild(typeof child === "string" ? tree.createText(child) : child);
    }
    return node;
}

tree.root.appendChild(
    el("app",
        el("bar", "My application"),
        el("main",
            el("sidebar", "Sidebar"),
            el("content", "Content"))));
```

- The layout comes from the CSS in the stylesheet: `flex-direction`, `flex-grow`, `width`, `padding`.
- `el()` is a small function of the example that makes an element with its children. The code then has the same
  structure as the interface.

## 3. A list

Fifty rows that scroll. Clicking a row selects it.

```js
const tree = new DisplayTree(document.canvas);

tree.addSheet(`
    list { display: block; height: 100%; overflow-y: auto; padding: 0 8px;
           font: 14px "Helvetica Neue"; color: #1d1d1f }
    row { display: block; padding: 10px 12px; border-radius: 8px }
    row.selected { background: #dbe8ff }
`);

const list = tree.createElement("list");

for (let i = 1; i <= 50; i++) {
    const row = tree.createElement("row");

    row.appendChild(tree.createText(`Item ${i}`));
    list.appendChild(row);
}
tree.root.appendChild(list);

// The canvas of the window gets the mouse: nodeAt() says what is under it
let selected = null, pressed = null;

const rowAt = (e) => tree.nodeAt(e.x, e.y)?.closest("row") ?? null;

document.canvas.addEventListener("mousedown", (e) => { pressed = rowAt(e); });
document.canvas.addEventListener("mouseup", (e) => {
    const row = rowAt(e);

    if (row !== null && row === pressed) {
        if (selected !== null) {
            selected.className = "";
        }
        row.className = "selected";
        selected = row;
    }
});
```

- `overflow-y: auto` makes the list scroll, with the wheel and the trackpad.
- To select a row, give it a class: the stylesheet defines how `row.selected` looks, and the tree draws it at the
  next frame. The previously selected row loses its class.
- The window's canvas receives the mouse events. `tree.nodeAt(x, y)` returns the node under the mouse, and
  `closest()` finds the row it's in. A click is a `mousedown` and a `mouseup` on the same row.

## What you do yourself at this level

You handle the mouse: finding the node under it, the clicks, `:hover` (`node.setState("hover", true)`). There are
no text fields, and no focus or keyboard handling. The [DOM](dom.md) has all of that. See [The display
tree](../graphics/display.md) for more.
