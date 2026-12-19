---
title: With the display tree
---

# With the display tree

The application of [One application, three ways](three-ways.md), described as a document: elements that
have names, classes and children, texts, and a stylesheet. A `DisplayTree` styles them with Stylo (the style
engine of Firefox), and makes and keeps up to date what [the canvas version](canvases.md) made by hand: the
canvases and their layout, the paragraphs of the texts, the boxes. It's what the DOM displays with, without
the DOM: no `document`, no events of elements. You still tell the tree where the mouse is.

The complete file is `examples/contacts/display-tree/main.js`; this page goes through it in order. Its NML file
is the one of [the overview](three-ways.md#the-nml-file), with `dom="none"`.

- [The tree and its stylesheet](#the-tree-and-its-stylesheet)
- [Elements and texts](#elements-and-texts)
- [The window](#the-window)
- [The list](#the-list)
- [Changing what is shown](#changing-what-is-shown)
- [The mouse](#the-mouse)
- [Without a stylesheet: `DisplayStyle`](#without-a-stylesheet-displaystyle)
- [What this level doesn't give](#what-this-level-doesnt-give)

## The tree and its stylesheet

A tree is displayed in a canvas: here `document.canvas`, which fills the window. Its stylesheet is CSS, read
by the same engine as the one of the DOM, with the flexbox of Yoga for the layout ([Layout and
text](../dom/layout-and-text.md#layout)).

```js
import { contacts } from "./contacts.js";

let selected = null, showFavorites = false;     // a row (a node), and the filter

const tree = new DisplayTree(document.canvas);

tree.addSheet(`
    * { box-sizing: border-box }
    app, bar, main, list, row, names, line, detail, head, bio, button, chart, day, fill { display: block }

    app { display: flex; flex-direction: column; height: 100%; background: #f5f5f7;
          font: 14px "Helvetica Neue"; color: #1d1d1f }

    bar { display: flex; align-items: center; gap: 12px; height: 52px; flex-shrink: 0; padding: 0 16px;
          background: white; border-bottom: 1px solid #e5e5ea }
    .title { font-size: 17px; font-weight: 600; flex-grow: 1 }
    .muted { color: #86868b; font-size: 13px }

    button { padding: 6px 12px; border: 1px solid #d1d1d6; border-radius: 6px; background: white;
             font-size: 13px; font-weight: 500 }
    button:hover { background: #f2f2f7 }
    button.on { background: #fff4d6; border-color: #f3a712 }

    main { display: flex; flex-grow: 1; min-height: 0 }

    list { width: 260px; flex-shrink: 0; overflow-y: auto; padding: 8px;
           background: white; border-right: 1px solid #e5e5ea }
    row { display: flex; align-items: center; gap: 10px; padding: 6px 8px; border-radius: 8px }
    row:hover { background: #f2f2f7 }
    row.selected { background: #dbe8ff }
    row.hidden { display: none }
    names { flex: 1; min-width: 0 }
    .name { font-weight: 500 }
    .name, .muted { white-space: nowrap; overflow: hidden; text-overflow: ellipsis }

    avatar { display: flex; align-items: center; justify-content: center; flex-shrink: 0;
             width: 36px; height: 36px; border-radius: 50%; color: white; font-size: 14px }
    avatar.big { width: 72px; height: 72px; font-size: 27px }

    detail { flex: 1; min-width: 0; padding: 28px; display: flex; flex-direction: column; gap: 16px;
             overflow-y: auto }
    detail > * { flex-shrink: 0 }
    head { display: flex; align-items: center; gap: 16px }
    .big-name { display: block; font-size: 22px; font-weight: 600; margin-bottom: 4px }
    bio { line-height: 21px; color: #3a3a3c }
    detail > button { align-self: flex-start }

    chart { display: flex; gap: 8px; height: 90px }
    day { display: flex; flex-direction: column; justify-content: flex-end; flex: 1; gap: 4px;
          text-align: center; font-size: 11px; color: #86868b }
    fill { border-radius: 4px }
`);
```

- **The names of the elements are yours**: `app`, `row`, `avatar`. Nothing of HTML is assumed, and there is no
  stylesheet by default: an element is `display: inline` until a rule says otherwise, which is why the first
  rule lists the blocks. (`button` and `span` are names like the others here.)
- `height: 100%` on `app`: the root of the tree is the canvas, which has the size of the window.
- The rest is CSS as a browser reads it: classes, `:hover`, `>`, `*`, shorthands (`padding: 0 16px`,
  `flex: 1`), `border-radius: 50%` for a disc, `text-overflow: ellipsis`, `line-height`.
- **`flex-shrink: 0` in a column that scrolls** (`detail > *`): Yoga doesn't keep an item at least as high as
  what it has (CSS's `min-height: auto`). Without it, the parts of the detail would shrink and overlap in a
  short window, instead of overflowing it and scrolling.
- `tree.addSheet()` returns a number for `tree.removeSheet()`: a theme can be changed by adding another sheet
  and removing this one. Media queries (`@media (max-width: 600px)`) follow the size of the window.

## Elements and texts

`tree.createElement(name)` makes an element the tree styles; `tree.createText(string)` a text. Two small
functions make the code read like markup:

```js
/* An element of a name, with a class, and what it has: other elements or texts */
function el(name, className, ...children) {
    const node = tree.createElement(name);

    if (className) {
        node.className = className;
    }
    for (const child of children) {
        node.appendChild(typeof child === "string" ? tree.createText(child) : child);
    }
    return node;
}

/* A text of its own, to change later: node.text = "..." */
const text = (value) => tree.createText(value);

function avatar(contact, big) {
    const node = el("avatar", big ? "big" : "", text(contact.initials));

    node.styleText = `background: ${contact.color}`;   // what this element declares itself
    return node;
}
```

- What a selector reads is **told** to an element: `className`, `id`, `setAttribute(name, value)`,
  `setState(name, on)`. These are only set: the node doesn't give them back, so the application keeps its own
  state (here `selected` and `showFavorites`) and computes the classes from it.
- `styleText` is the style of the element itself, as a `style` attribute: what is different for each
  element (the color of a contact) without a rule per value.
- A text node shows its `text`, which can be changed: keep the ones that change in a variable.

## The window

The parts that change later are kept in variables; the rest is made in one expression that has the shape of
the interface:

```js
const count = text("");
const filter = el("button", "", "Favorites only");
const list = el("list", "");

const name = text(""), role = text(""), bio = text("");
const favorite = el("button", "", text(""));
const chart = el("chart", "");
const bigFace = el("avatar", "big", text(""));

const days = [];

for (const letter of "MTWTFSS") {
    const fill = el("fill", "");

    days.push(fill);
    chart.appendChild(el("day", "", fill, letter));
}

const app = el("app", "",
    el("bar", "", el("span", "title", "Contacts"), el("span", "muted", count), filter),
    el("main", "",
        list,
        el("detail", "",
            el("head", "", bigFace, el("names", "", el("span", "big-name", name), el("span", "muted", role))),
            el("bio", "", bio),
            favorite,
            el("span", "muted", "Activity this week"),
            chart)));

tree.root.appendChild(app);
```

- `tree.root` is the node whose box is the canvas. Only elements are displayed in it (a text directly in it
  isn't).
- The chart is made of boxes: a `day` is a column whose `fill` is pushed to the bottom
  (`justify-content: flex-end`), and gets its height in percent of the chart's (in
  [Changing what is shown](#changing-what-is-shown)). The canvas version drew it with a 2D context; here
  there is nothing to draw.
- A text and the inline elements next to it are one paragraph: `bio` is a block whose text wraps, and its
  height follows. The `span` of the role, in `names` (a block), is a part of the paragraph of its text with
  its own style, without a canvas (`node.isSpan`); the ones of `bar`, a flex container, are items of it, and
  boxes, as in CSS.

## The list

```js
/* A row per contact */
const rows = [];

for (const contact of contacts) {
    const row = el("row", "", avatar(contact),
        el("names", "", el("line", "name", contact.name), el("line", "muted", contact.role)));

    row.data = contact;                     // what the node stands for, for us
    list.appendChild(row);
    rows.push(row);
}
```

- `overflow-y: auto` in the stylesheet makes `list` scroll with the wheel and the trackpad; that's all it
  takes. It has no scroll bar, and a script can't scroll it (a node has no `scrollTop`).
- `data` is anything the application wants a node to carry: here its contact, found again when the row is
  clicked.
- To filter, rows aren't taken out of the tree: they get the class `hidden` (`display: none`). The tree only
  styles again the elements whose classes changed.

## Changing what is shown

```js
function rowClass(row) {
    return [row === selected ? "selected" : "", showFavorites && !row.data.favorite ? "hidden" : ""].join(" ");
}

function fillList() {
    for (const row of rows) {
        row.className = rowClass(row);
    }
    count.text = `${rows.filter((row) => !showFavorites || row.data.favorite).length} people`;
    filter.className = showFavorites ? "on" : "";
}

function select(row) {
    const was = selected, contact = row.data;

    selected = row;
    if (was !== null) {
        was.className = rowClass(was);
    }
    row.className = rowClass(row);

    bigFace.firstChild.text = contact.initials;
    bigFace.styleText = `background: ${contact.color}`;
    name.text = contact.name;
    role.text = contact.role;
    bio.text = contact.bio;
    favorite.firstChild.text = contact.favorite ? "Remove from favorites" : "Add to favorites";
    favorite.className = contact.favorite ? "on" : "";
    days.forEach((fill, day) => {
        fill.styleText = `height: ${contact.activity[day] * 10}%; background: ${contact.color}`;
    });
}
```

Nothing is styled, laid out or drawn while this runs: the tree looks at what changed once, at the next frame,
styles again only the elements that changed (and what their rules can be about), and shapes again only the
paragraphs whose text changed. `tree.paragraphsBuilt` counts the paragraphs made, to check it.

## The mouse

The events go to the canvas the tree is in, not to the nodes. `tree.nodeAt(x, y)` gives the node displayed at
a point (as of the last frame), and `closest(selector)` the element around it that matters: the same selectors
as the stylesheet, run natively.

```js
const canvas = document.canvas;
let hovered = null, pressed = null;

const clickable = (x, y) => tree.nodeAt(x, y)?.closest("row, button") ?? null;

canvas.addEventListener("mousemove", (e) => {
    const node = clickable(e.x, e.y);

    if (node !== hovered) {
        hovered?.setState("hover", false);
        node?.setState("hover", true);      // :hover is what we say it is
        hovered = node;
        canvas.cursor = node ? "pointer" : "default";
    }
});
canvas.addEventListener("mousedown", (e) => { pressed = e.which === 1 ? clickable(e.x, e.y) : null; });
canvas.addEventListener("mouseup", (e) => {
    const node = clickable(e.x, e.y);

    if (node !== null && node === pressed) {
        if (node === filter) {
            showFavorites = !showFavorites;
            fillList();
        } else if (node === favorite) {
            selected.data.favorite = !selected.data.favorite;
            select(selected);
            fillList();
        } else {
            select(node);
        }
    }
    pressed = null;
});

fillList();
select(rows[0]);
```

- `:hover` in the stylesheet matches what `setState("hover", true)` says: nidium doesn't know where the mouse
  is for the tree. `:active`, `:focus`, `:checked` and any other pseudo-class work the same way.
- A click is a press and a release over the same element, as with canvases; `e.x` and `e.y` are in the
  window, as `nodeAt()` takes them.
- `canvas.cursor` is the cursor over the whole canvas: it's changed as the mouse moves.

## Without a stylesheet: `DisplayStyle`

The tree can also be given styles as objects, without CSS: `new DisplayNode()` instead of
`tree.createElement()`, and `node.setStyle(new DisplayStyle({ layout, box, text }))`, where `layout` is what
`canvas.setLayout()` takes, `box` a `BoxStyle` and `text` a `TextStyle`, as in [the canvas
version](canvases.md#styles). There are no selectors then, and nothing cascades: a style is given to each
element, and shared between the ones that look the same. It's what a library that computes its styles itself
would use. [The display tree](../graphics/display.md) describes both ways.

## What this level doesn't give

- **Events of elements**: no `click`, `mouseover` or focus; the canvas gets the events and `nodeAt()` finds
  the node.
- **Text input**: no text fields.
- **Scroll bars**, and scrolling from a script.
- **Pictures**: no `background-image`, and no element that shows an image (the DOM has `<img>`).

The DOM adds all of these, on top of a display tree: [With the DOM](dom.md).
