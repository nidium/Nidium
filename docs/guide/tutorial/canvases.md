---
title: With canvases
---

# With canvases

A native `Canvas` is a rectangle laid out by flexbox. It can paint a box (a background, a border, round corners)
and a text, draw with a 2D context, and receive mouse events. Everything else is built from canvases, so this is
where you see how nidium works, and where you do the most yourself.

The NML file of each step loads `main.js`: [Running the examples](three-ways.md#running-the-examples).

## 1. A card

A white card with two lines of text, in the middle of the window.

```js
// A page that fills the window and centers what it has
const page = new Canvas({ layout: { flexGrow: 1, justifyContent: "center", alignItems: "center" } });

page.setBox(new BoxStyle({ background: "#f2f2f7" }));
document.canvas.add(page);

// A text: two lines, in two styles
const text = new Paragraph();

text.begin(new TextStyle({ size: 20, weight: 600, color: "#1d1d1f" }), { align: "center" });
text.text("Hello, nidium\n");
text.push(new TextStyle({ size: 14, color: "#6e6e73" }));
text.text("A card made of one canvas");
text.pop();

// The card: a white box with round corners, as big as its text plus its padding
const card = new Canvas({ layout: { paddingLeft: 24, paddingRight: 24, paddingTop: 16, paddingBottom: 16 } });

card.setMeasure(text);
card.setBox(new BoxStyle({ background: "#ffffff", radius: 12 }), text);
page.add(card);
```

- `new Canvas({ layout })` makes a canvas and lays it out with the CSS flexbox properties, under their JavaScript
  names (`justifyContent`, `paddingLeft`). `flexGrow: 1` makes `page` fill the window.
- `setBox(style, text)` sets the content the canvas paints: a `BoxStyle` (the box) and a `Paragraph` (the text in
  it, inside the padding).
- A `Paragraph` is a text in one or several styles: `begin()` starts it, `text()` adds to it, `push()` and `pop()`
  change the style for a part.
- `setMeasure(text)` makes the canvas as big as its text. Without it, the layout alone sets the size.

## 2. A layout

A bar on top, a sidebar, and a content area that takes the remaining space. Resize the window: the sidebar keeps
its width.

```js
// A canvas with a background color
function box(layout, color) {
    const canvas = new Canvas({ layout });

    canvas.setBox(new BoxStyle({ background: color }));
    return canvas;
}

// A canvas that shows a text, as big as the text
function label(string) {
    const text = new Paragraph(), canvas = new Canvas();

    text.begin(new TextStyle({ size: 15, weight: 600, color: "#1d1d1f" }));
    text.text(string);
    canvas.setMeasure(text);
    canvas.setBox(null, text);
    return canvas;
}

// A column: the bar on top, then the rest
const app = box({ flexGrow: 1, flexDirection: "column" }, "#ffffff");
const bar = box({ height: 48, flexShrink: 0, justifyContent: "center", paddingLeft: 16 }, "#e5e5ea");

// A row: the sidebar keeps its width, the content takes what is left
const main = new Canvas({ layout: { flexGrow: 1, flexDirection: "row" } });
const sidebar = box({ width: 160, paddingLeft: 16, paddingTop: 16 }, "#f2f2f7");
const content = box({ flexGrow: 1, paddingLeft: 24, paddingTop: 16 }, "#ffffff");

document.canvas.add(app);
app.add(bar);
app.add(main);
main.add(sidebar);
main.add(content);

bar.add(label("My application"));
sidebar.add(label("Sidebar"));
content.add(label("Content"));
```

- The layout is flexbox, as in CSS: `flexDirection: "column"` stacks the bar and the rest, `"row"` puts the sidebar
  next to the content, `flexGrow: 1` takes the remaining space.
- `main` has no box: a canvas that paints nothing only takes up space, and costs nothing to draw.
- `box()` and `label()` are two small functions of the example. At this level, you write an interface with your own
  building blocks like these.

## 3. A list

Fifty rows that scroll. Clicking a row selects it.

```js
const style = new TextStyle({ size: 14, color: "#1d1d1f" });
const selectedLook = new BoxStyle({ background: "#dbe8ff", radius: 8 });

// The list: what doesn't fit scrolls, with the wheel and the trackpad
const list = new Canvas({ layout: { flexGrow: 1, overflow: "scroll", paddingLeft: 8, paddingRight: 8 } });

list.scrollableY = true;
list.setBox(new BoxStyle({ background: "#ffffff" }));
document.canvas.add(list);

let selected = null, pressed = null;

function select(row) {
    selected?.setBox(null, selected.text);     // the previous row loses its box
    row.setBox(selectedLook, row.text);
    selected = row;
}

for (let i = 1; i <= 50; i++) {
    const text = new Paragraph();

    text.begin(style);
    text.text(`Item ${i}`);

    const row = new Canvas({ layout: { flexShrink: 0, paddingLeft: 12, paddingTop: 10, paddingBottom: 10 } });

    row.text = text;
    row.setMeasure(text);
    row.setBox(null, text);
    row.cursor = "pointer";

    // A click is a press and a release on the same canvas
    row.addEventListener("mousedown", () => { pressed = row; });
    row.addEventListener("mouseup", () => {
        if (pressed === row) {
            select(row);
        }
    });

    list.add(row);
}
```

- `overflow: "scroll"` clips the rows that don't fit, and `scrollableY = true` lets the wheel and the trackpad
  scroll it.
- `flexShrink: 0` keeps each row at the height of its text: without it, the rows of a full list get smaller to
  fit.
- There is no `click` event: a click is a `mousedown` and a `mouseup` on the same canvas.
- Selecting a row gives it another box (`setBox()`). A canvas only paints the box you set, so you also have to
  remove the box of the previously selected row.

## Drawing yourself

A canvas also has a 2D context, for anything that isn't a box: a chart, a shape, a game. Draw in its `paint` event,
which fires when the canvas is first shown and after `requestPaint()`:

```js
const dot = new Canvas({ layout: { width: 40, height: 40 } });
const ctx = dot.getContext("2d", { record: true });

dot.addEventListener("paint", () => {
    ctx.clearRect(0, 0, 40, 40);
    ctx.fillStyle = "#e4572e";
    ctx.beginPath();
    ctx.arc(20, 20, 20, 0, Math.PI * 2);
    ctx.fill();
});
```

`record: true` keeps the drawing as a list of commands rather than in a texture. It suits content that is entirely
redrawn when it changes. See [Canvas](../graphics/canvas.md) for more.

## What you do yourself at this level

You create each box and each text, set its size, update what changes when something is selected, and handle the
clicks. The [display tree](display-tree.md) does the boxes, the texts and the changes of style from a stylesheet.
