---
title: With canvases
---

# With canvases

The application of [One application, three ways](three-ways.md), made of native `Canvas` objects: the
lowest level nidium gives an interface. A canvas is a rectangle that Yoga lays out (flexbox), that gets mouse
events, and that shows a box (`setBox()`: a background, borders, a text) or what its context draws. Nothing
else is done for you: you build the tree, you give each canvas its look, and you turn the moves of the mouse
into hovers and clicks.

The complete file is `examples/contacts/canvas/main.js`; this page goes through it in order. Its NML file is
the one of [the overview](three-ways.md#the-nml-file), with `dom="none"`.

- [Styles](#styles)
- [A text: a paragraph in a canvas](#a-text-a-paragraph-in-a-canvas)
- [Drawing: the avatar](#drawing-the-avatar)
- [Clicks and buttons](#clicks-and-buttons)
- [The window: layout](#the-window-layout)
- [The list: scrolling](#the-list-scrolling)
- [Rows, hover and selection](#rows-hover-and-selection)
- [The detail, and a chart](#the-detail-and-a-chart)
- [Changing what is shown](#changing-what-is-shown)
- [What this level doesn't give](#what-this-level-doesnt-give)

## Styles

A canvas that is a box of the interface paints itself from a `BoxStyle` (background, radius, borders,
shadows), and a text from a `TextStyle` (font, size, weight, color). Neither can be changed once made: make
one per look, share it between the canvases that look the same, and give a canvas another one to change it.

```js
import { contacts } from "./contacts.js";

let selected = null, hovered = null, showFavorites = false;     // rows (canvases), and the filter

const text = {
    title: new TextStyle({ size: 17, weight: 600, color: "#1d1d1f" }),
    muted: new TextStyle({ size: 13, color: "#86868b" }),
    name: new TextStyle({ size: 14, weight: 500, color: "#1d1d1f" }),
    big: new TextStyle({ size: 22, weight: 600, color: "#1d1d1f" }),
    body: new TextStyle({ size: 14, color: "#3a3a3c", lineHeight: 21 }),
    button: new TextStyle({ size: 13, weight: 500, color: "#1d1d1f" })
};

const box = {
    window: new BoxStyle({ background: "#f5f5f7" }),
    bar: new BoxStyle({ background: "#ffffff", borderWidth: [0, 0, 1, 0], borderColor: "#e5e5ea" }),
    list: new BoxStyle({ background: "#ffffff", borderWidth: [0, 1, 0, 0], borderColor: "#e5e5ea" }),
    rowHover: new BoxStyle({ background: "#f2f2f7", radius: 8 }),
    rowSelected: new BoxStyle({ background: "#dbe8ff", radius: 8 }),
    button: new BoxStyle({ background: "#ffffff", radius: 6, borderWidth: 1, borderColor: "#d1d1d6" }),
    buttonOn: new BoxStyle({ background: "#fff4d6", radius: 6, borderWidth: 1, borderColor: "#f3a712" })
};
```

`borderWidth` and `borderColor` take one value, or four (top, right, bottom, left). All the options:
[`BoxStyle`](../../api/boxstyle.md), [`TextStyle`](../../api/textstyle.md).

## A text: a paragraph in a canvas

A text is a `Paragraph`: built with `begin()` and `text()` (and `push()`/`pop()` for spans of other styles),
it shapes and breaks its lines itself ([Text](../graphics/text.md)). A canvas shows it with `setBox(look,
paragraph)` and takes its size from it with `setMeasure(paragraph)`: Yoga asks the paragraph how high it is
for the width the layout gives, so a text that wraps makes its canvas higher.

Every text of the application is made by one function:

```js
/* A canvas that shows a text, sized by it: setText() changes the text, setLook() the box behind it */
function label(style, string, options = {}) {
    const canvas = new Canvas(), paragraph = new Paragraph();
    let look = null;

    canvas.setText = (value) => {
        paragraph.begin(style, options);    // a paragraph is made again from its start
        paragraph.text(value);
        canvas.setMeasure(paragraph);       // the size of the canvas is the one of the text
        canvas.setBox(look, paragraph);     // what it paints: a box, and the text in it
    };
    canvas.setLook = (boxStyle) => {
        look = boxStyle;
        canvas.setBox(look, paragraph);
    };
    canvas.setText(string);

    return canvas;
}
```

- A paragraph can't be changed once built: `begin()` starts it again, and `setMeasure()` and `setBox()` tell
  the canvas that it changed (its size, then what it paints).
- `options` are the ones of `begin()`: `{ align: "center" }`, or `{ maxLines: 1, ellipsis: "…" }` for a name
  that ends with "…" when the list is too narrow for it.
- A canvas is a JS object like any other: `setText` and `setLook` are properties added to it.

## Drawing: the avatar

What a box can't paint is drawn with the 2D context of the canvas: here a disc of the color of the contact,
and their initials.

```js
/* A canvas with a 2D context: a circle and initials, drawn again when it's asked to */
function avatar(size) {
    const canvas = new Canvas({ layout: { width: size, height: size, flexShrink: 0 } });
    const ctx = canvas.getContext("2d", { record: true });  // a record, not a texture: repainted as a whole

    canvas.contact = null;
    canvas.addEventListener("paint", () => {
        ctx.clearRect(0, 0, size, size);
        if (canvas.contact === null) {
            return;
        }
        ctx.fillStyle = canvas.contact.color;
        ctx.beginPath();
        ctx.arc(size / 2, size / 2, size / 2, 0, Math.PI * 2);
        ctx.fill();
        ctx.fillStyle = "#ffffff";
        ctx.fontSize = size * 0.38;
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillText(canvas.contact.initials, size / 2, size / 2);
    });

    return canvas;
}
```

- `new Canvas({ layout })` makes a canvas with its layout: here a fixed size, that a row can't shrink
  ([below](#the-window-layout)).
- The drawing is done in the `paint` event, which nidium sends before the canvas is displayed the first
  time, after its size changed, and after `canvas.requestPaint()`: to show another contact, change
  `canvas.contact` and call `requestPaint()`. A canvas that is out of the window isn't painted.
- `record: true` makes a context that records what is drawn instead of drawing it into a texture of its
  own: 40 avatars cost no GPU memory, and repainting one is cheap. It's said when the context is made, by
  the first `getContext()`. Keep a surface (the default) for a canvas that is drawn bit by bit over time
  ([Canvas and 2D](../graphics/canvas.md#surfaces-and-records-what-a-canvas-costs)).
- The font of the 2D context is set with `fontSize` and `fontFamily`, not `font`. `fillText()` is for short
  strings: a text that wraps, or has emoji or several scripts, is a `Paragraph` (`ctx.drawParagraph()`).

## Clicks and buttons

A canvas gets `mousedown`, `mouseup` and `mousemove` (with `dblclick` and the drag events), and they go up to
its parents. There is no `click`: a click is a press and a release on the same canvas.

```js
/* There is no click event: a press and a release on the same canvas */
let pressed = null;

function onClick(canvas, callback) {
    canvas.cursor = "pointer";
    canvas.addEventListener("mousedown", (e) => {
        if (e.which === 1) {
            pressed = canvas;
        }
    });
    canvas.addEventListener("mouseup", (e) => {
        if (pressed === canvas) {
            callback(e);
        }
    });
}

function button(string, callback, layout = {}) {
    const canvas = label(text.button, string, { align: "center" });

    /* The widths of the borders are in the layout too: the text stays inside them */
    canvas.setLayout({ ...layout, flexShrink: 0,
                       paddingLeft: 12, paddingRight: 12, paddingTop: 6, paddingBottom: 6,
                       borderLeftWidth: 1, borderRightWidth: 1, borderTopWidth: 1, borderBottomWidth: 1 });
    canvas.setLook(box.button);
    onClick(canvas, callback);

    return canvas;
}
```

- `cursor` is the cursor shown over the canvas and over its children.
- The event is delivered to the topmost canvas under the mouse (the label inside a row, not the row), then to
  its parents: the listeners of the row get the presses on its texts.
- A press that is released elsewhere must be forgotten: the window's canvas does it (in
  [Rows](#rows-hover-and-selection), `pressed = null` on every `mouseup`, which comes after the ones of the
  canvases under the mouse).
- `setLayout(style)` gives a layout to a canvas that exists (here the one `label()` made). The text of a box
  is inside its paddings and the border widths of its layout: it gives the widths of the borders the
  `BoxStyle` draws.

## The window: layout

```js
const app = new Canvas({ layout: { flexGrow: 1, flexDirection: "column" } });

app.setBox(box.window);
document.canvas.add(app);                   // document.canvas fills the window and keeps what it has

const bar = new Canvas({ layout: {
    flexDirection: "row", alignItems: "center", columnGap: 12, height: 52, flexShrink: 0,
    paddingLeft: 16, paddingRight: 16, borderBottomWidth: 1
} });

bar.setBox(box.bar);
app.add(bar);

const title = label(text.title, "Contacts");
const spacer = new Canvas({ layout: { flexGrow: 1 } });     // no context, no box: it only takes room
const count = label(text.muted, "");
const favoritesOnly = button("Favorites only", () => {
    showFavorites = !showFavorites;
    favoritesOnly.setLook(showFavorites ? box.buttonOn : box.button);
    fillList();
}, { alignSelf: "center" });

bar.add(title);
bar.add(spacer);
bar.add(count);
bar.add(favoritesOnly);

const body = new Canvas({ layout: { flexGrow: 1, flexDirection: "row", minHeight: 0 } });

app.add(body);
```

- The `layout` of a canvas is the flexbox of CSS, with the names of CSS in camel case: `flexDirection`,
  `alignItems`, `columnGap`, `paddingLeft`, `minHeight`... Lengths are points, or `"50%"`. It's given when
  the canvas is made (`new Canvas({ layout })`), or after with `canvas.setLayout(style)`, as the button does.
  **What a layout leaves out has its initial value**: `setLayout()` replaces the whole style, give all of
  it each time.
- A canvas without layout is a column (`flexDirection: "column"`) whose children are stretched to its
  width. `app` fills `document.canvas` with `flexGrow: 1`; `body` takes the height `bar` leaves.
- `document.canvas` (with `dom="none"`) follows the size of the window, and so does everything laid out in it.
- A canvas without context and without box draws nothing and costs nothing to display: `spacer` is only room
  (`flexGrow: 1` pushes what follows it to the right). Containers are canvases like this.
- `add()` puts a canvas at the end of its parent: children are drawn after (over) their parent, in their
  order. A canvas keeps its children alive; `document.canvas` keeps `app`.

The other way to place canvases, properties one by one (`canvas.left = 20`, `canvas.flexDirection = "row"`),
is in [Canvas and 2D](../graphics/canvas.md#layout-properties). Don't mix it with a layout on one canvas.

## The list: scrolling

```js
/* The list: it scrolls, and clips what is out of it */
const list = new Canvas({ layout: {
    width: 260, flexShrink: 0, overflow: "scroll", borderRightWidth: 1,
    paddingLeft: 8, paddingRight: 8, paddingTop: 8, paddingBottom: 8
} });

list.setBox(box.list);
list.scrollableY = true;
body.add(list);
```

- `overflow: "scroll"` clips the children to the canvas; `scrollableY = true` makes the wheel and the
  trackpad scroll them, as far as they go (`innerHeight`). `scrollTop` reads and sets the position.
- A canvas only scrolls if it's shorter than what it has: its height must come from its parent (here `body`,
  which has `minHeight: 0` so that it can be shorter than its content), not from its children.
- There is no scroll bar at this level: draw one if you need it, from `scrollTop`, `innerHeight` and the
  `scroll` event.

## Rows, hover and selection

A row is a canvas in a row (`flexDirection: "row"`): the avatar, then a column with the name and the role. A
`Map` gives the contact of each row.

```js
/* A row per contact: an avatar, then the name over the role */
const rows = new Map();                     // canvas -> contact

for (const contact of contacts) {
    const row = new Canvas({ layout: {
        flexDirection: "row", alignItems: "center", columnGap: 10, flexShrink: 0,
        paddingLeft: 8, paddingRight: 8, paddingTop: 6, paddingBottom: 6
    } });
    const face = avatar(36), names = new Canvas({ layout: { flexGrow: 1, flexShrink: 1, minWidth: 0 } });

    face.contact = contact;
    names.add(label(text.name, contact.name, { maxLines: 1, ellipsis: "…" }));
    names.add(label(text.muted, contact.role, { maxLines: 1, ellipsis: "…" }));
    row.add(face);
    row.add(names);
    onClick(row, () => select(row));
    rows.set(row, contact);
}
```

`minWidth: 0` lets the column of texts be narrower than its texts (they end with "…"); without it, a long
name would push the row wider than the list.

Filtering takes every row out of the list, and puts back the ones that are shown, in their order:

```js
function fillList() {
    for (const row of rows.keys()) {
        row.removeFromParent();
    }
    let shown = 0;

    for (const [row, contact] of rows) {
        if (!showFavorites || contact.favorite) {
            list.add(row);
            shown++;
        }
    }
    list.scrollTop = 0;
    count.setText(`${shown} people`);
}
```

A row that is out of the tree isn't laid out nor drawn, and the `Map` keeps it alive for later. (A canvas can
also stay in the tree and be left out of the layout with its `display` property, but not one that has a
layout.)

Each row shows one of three looks: selected, under the mouse, or nothing. There is no `mouseover`: one
`mousemove` listener on the window's canvas gets the moves over everything, and goes up from the canvas under
the mouse to the row it's in.

```js
function paintRow(row) {
    row.setBox(row === selected ? box.rowSelected : row === hovered ? box.rowHover : null);
}

/* The mouse moves over a row, or over what a row has: the event goes up to here */
document.canvas.addEventListener("mousemove", (e) => {
    let row = e.target;

    while (row !== null && !rows.has(row)) {
        row = row.getParent();
    }
    if (row !== hovered) {
        const was = hovered;

        hovered = row;
        if (was !== null) paintRow(was);
        if (row !== null) paintRow(row);
    }
});
document.canvas.addEventListener("mouseup", () => { pressed = null; });
```

`setBox(null)` removes the box: the row paints nothing, and the list shows through it.

## The detail, and a chart

The detail is a column that takes the rest of the width, and scrolls when the window is too short for it:

```js
const detail = new Canvas({ layout: {
    flexGrow: 1, flexShrink: 1, minWidth: 0, rowGap: 16, overflow: "scroll",
    paddingLeft: 28, paddingRight: 28, paddingTop: 28, paddingBottom: 28
} });

detail.scrollableY = true;                  // it scrolls too, when the window is short
body.add(detail);

const head = new Canvas({ layout: {
    flexDirection: "row", alignItems: "center", columnGap: 16, flexShrink: 0
} });
const headText = new Canvas({ layout: { flexShrink: 1, minWidth: 0, rowGap: 4 } });
const bigFace = avatar(72);
const name = label(text.big, "");
const role = label(text.muted, "");
const bio = label(text.body, "");           // wraps: its height follows the width it's given
const favorite = button("", () => {
    const contact = rows.get(selected);

    contact.favorite = !contact.favorite;
    showContact(contact);
}, { alignSelf: "flex-start" });
const chartTitle = label(text.muted, "Activity this week");
const chart = new Canvas({ layout: { height: 90, flexShrink: 0 } });

headText.add(name);
headText.add(role);
head.add(bigFace);
head.add(headText);
```

`flexShrink: 0` keeps a part of the column at its height when the window is short: the column then
overflows, and scrolls. Yoga, unlike CSS, doesn't stop an item from shrinking under the size of what it has,
and a layout starts with `flexShrink: 1`, as in CSS.

The chart is drawn at whatever width the layout gives it: its `paint` event comes again each time that width
changes, and reads it.

```js
/* A bar chart, drawn with the 2D context at the width the layout gives */
const ctx = chart.getContext("2d", { record: true });

chart.addEventListener("paint", () => {
    const width = chart.layoutWidth, height = chart.layoutHeight;
    const contact = rows.get(selected), step = width / 7;

    ctx.clearRect(0, 0, width, height);
    for (let day = 0; day < 7; day++) {
        const h = contact.activity[day] / 10 * (height - 18);

        ctx.fillStyle = contact.color;
        ctx.fillRect(day * step + 4, height - 18 - h, step - 8, h, 4, 4);
        ctx.fillStyle = "#86868b";
        ctx.fontSize = 11;
        ctx.textAlign = "center";
        ctx.fillText("MTWTFSS"[day], day * step + step / 2, height - 3);
    }
});

for (const part of [head, bio, favorite, chartTitle, chart]) {
    detail.add(part);
}
```

`layoutWidth` and `layoutHeight` are the size the last layout gave, in points (the context draws in points
too). The two last arguments of `fillRect()` round its corners: an addition of nidium.

## Changing what is shown

```js
function showContact(contact) {
    bigFace.contact = contact;
    bigFace.requestPaint();
    name.setText(contact.name);
    role.setText(contact.role);
    bio.setText(contact.bio);
    favorite.setText(contact.favorite ? "Remove from favorites" : "Add to favorites");
    favorite.setLook(contact.favorite ? box.buttonOn : box.button);
    chart.requestPaint();
}

function select(row) {
    const was = selected;

    selected = row;
    if (was !== null) paintRow(was);
    paintRow(row);
    showContact(rows.get(row));
}

fillList();
select(rows.keys().next().value);
```

Nothing is drawn while this runs: nidium lays out and draws once, in the next frame (on macOS, only the parts of
the window that changed). An application that waits for the user runs no JS and draws nothing.

## What this level doesn't give

- **Text input**: no text field, no caret, no selection, no focus. `Paragraph` gives the geometry an editor
  needs ([Text](../graphics/text.md#geometry-lines-rectangles-carets)) and the window gives the keys and the
  text typed ([Window and input](../graphics/window.md)): the rest is yours.
- **Events of elements**: no `click`, `mouseover`, `mouseenter`, focus or keyboard navigation between
  controls.
- **Scroll bars**, and styles that cascade: each canvas gets its look explicitly.

That is what [the display tree](display-tree.md) and [the DOM](dom.md) add. The whole native canvas API
(events, scrolling, surfaces, shaders, background blurs) is in [Canvas and 2D](../graphics/canvas.md).
