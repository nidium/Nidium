---
title: The display tree
---

# The display tree

`DisplayTree`, `DisplayNode` and `DisplayStyle` let you build an interface as a tree of styled elements and texts,
like a document. nidium creates the boxes (the canvases, their layout with Yoga, the paragraphs of the text, the
painting of each box) and keeps them up to date when the tree changes, without any JS at each frame.
[The DOM](../dom/overview.md) is built on it, but you can use it without the DOM. You can create the styles yourself,
or get them [from a stylesheet](#with-stylesheets).

```js
const tree = new DisplayTree(canvas);             // the content of tree.root is displayed in this canvas

const text = new TextStyle({ size: 14, color: "#222222" });
const card = new DisplayStyle({
    layout: { paddingLeft: 12, paddingRight: 12, paddingTop: 8, paddingBottom: 8, flexShrink: 0 },
    box: new BoxStyle({ background: "#ffffff", radius: 8 }),
    text
});
const strong = new DisplayStyle({ display: "inline", text: new TextStyle({ size: 14, weight: 700 }) });

const node = new DisplayNode();                   // an element
const bold = new DisplayNode();

node.setStyle(card);
bold.setStyle(strong);
bold.appendChild(new DisplayNode("bold"));        // a text
node.appendChild(new DisplayNode("Some "));
node.appendChild(bold);
node.appendChild(new DisplayNode(" text"));
tree.root.appendChild(node);
```

## With stylesheets

The tree computes the styles itself from CSS, with Stylo, Firefox's style engine. You don't create any `DisplayStyle`:

```js
const tree = new DisplayTree(canvas);

tree.addSheet(`
    main, p { display: block }
    main { font: 14px Helvetica Neue; color: #222 }
    .card { padding: 8px 12px; background: white; border-radius: 8px }
    .card:hover { background: #eef }
    b { font-weight: 700 }
`);

const card = tree.createElement("p"), bold = tree.createElement("b");

card.className = "card";
bold.appendChild(tree.createText("bold"));
card.appendChild(tree.createText("Some "));
card.appendChild(bold);
tree.root.appendChild(tree.createElement("main")).appendChild(card);

card.setState("hover", true);          // the state of a pseudo-class: nidium doesn't know where your mouse is
card.styleText = "margin-left: 20px";  // the style of the element itself
card.computed("background-color");     // "rgb(238, 238, 255)", once a frame styled it
```

- `tree.addSheet(css, options)` returns the number of the sheet, to pass to `tree.removeSheet(number)`: adding or
  removing a sheet only restyles the elements its rules can match. The options are the URL of the sheet (`url`), the
  media queries it applies to (`media`), the sheet to insert it before (`before`), a function that reads its imports
  (`importer`), and whether it's a sheet of defaults (`userAgent`). `tree.clearSheets()` removes all the sheets except
  the sheets of defaults.
- `tree.matchMedia(queries)` returns whether media queries match the window. You can also query CSS itself without a
  tree: `DisplayTree.supports(condition)`, `DisplayTree.declared(declarations, property)` (the value `margin: 1px 2px`
  sets for `margin-left`), `DisplayTree.longhands()`.
- `tree.createElement(name, data)` creates an element that the tree styles, and `tree.createText(text, data)` a text.
  Set what selectors match on the element itself: `id`, `className`, `namespace`, `setAttribute(name, value)`
  (`null` removes it), `styleText`, `setState(name, on)`. You can only write these; reading them gives `undefined`.
- `node.computed(property)` returns the computed value of a property, as CSS writes it (a shorthand is built from
  the computed values of its longhands). The second argument is a pseudo-element (`"before"`), or `null`.
  `node.computed(property, null, true)` returns a color as it's painted (`rgb()`, whatever space it was written in),
  for code that draws with it.
- You can also find elements with selectors: `node.matches(selector)`, `node.closest(selector)`,
  `node.querySelector(selector)` and `node.querySelectorAll(selector)` (an array, in the order of the tree),
  on an element or on `tree.root`. They accept every selector a stylesheet can use (`:has()`, `:is()`,
  `:nth-child(2n of .on)`, attributes, your states), and run in the same engine, in native code: finding 20 elements
  among 200 takes a microsecond.
- There is no stylesheet by default: an element is `display: inline` until a rule says otherwise. Each
  element directly in `tree.root` is a styling root (`:root`).
- You choose the element names, and they keep their case: `tree.createElement("Card")` is matched by the selector
  `Card`. Nothing is assumed from HTML (an element can have a namespace, which is how the DOM marks its elements as
  HTML).
- CSS colors work in any space: `oklch()`, `color(display-p3 ...)`, `color-mix()` are displayed as the closest sRGB
  color.
- Set `node.leaf = true` to keep the children of an element from being displayed.
- Media queries and viewport units (`vw`, `vh`) refer to the window, and follow its size.
- `background-image` takes `linear-gradient()`, `radial-gradient()`, `conic-gradient()` and their `repeating-` variants, with the other `background-*` properties. To show
  a picture, set `node.image` to a loaded `Image`: `object-fit` and `object-position` place it in the box.
- Not supported: `url()` in `background-image`, and anything the nidium DOM doesn't support (flexbox
  only).
## What the boxes are

The boxes are CSS boxes, on Yoga's flexbox (as in the DOM: no grid, no float, no table):

- a **block** (`display: "block"`, the default) lays its children out in a column; a **flex container**
  (`"flex"`) follows its layout;
- the texts and the inline elements between two blocks form one paragraph (a **run**): white space
  collapses across them, and lines break in it. A box that only contains text is the canvas of its paragraph;
- an inline element (`"inline"`) that only contains text is a **span**: a part of that paragraph with its own text
  style, without a canvas (`node.isSpan`, `node.hasCanvas`). One that has a block inside is displayed as a
  block. One with `plain: false` (it has a padding, a border: some feature of a box), or with
  `"inline-block"` or `"inline-flex"`, is an **atom**: the text keeps a place for it, and its canvas is
  put there once the lines are known;
- an element without a style isn't displayed, and neither are its children (`setStyle(null)`: `display: none`).

## `DisplayStyle`

`new DisplayStyle(options)` creates a style. It can't be changed: share one between the nodes that look the same, and
set another one on a node to change its look. All the options are optional.

| Option | |
|---|---|
| `display` | `"block"` (default), `"flex"`, `"inline"`, `"inline-block"`, `"inline-flex"`, `"contents"` |
| `layout` | The layout of the box, in the format of `canvas.setLayout()` ([Canvas and 2D](canvas.md)). `block`, `flex` and `atom` set another one for a box that is a child of a block, an item of a flex container, or an atom of a text (CSS doesn't lay a box out the same way in each) |
| `box` | A `BoxStyle`: the look of the box |
| `text` | A `TextStyle`: the style of its text. Not inherited: set it in each style |
| `opacity` | 0 to 1 |
| `outOfFlow` | True for a box positioned by its layout (`position: "absolute"`): it isn't part of the text around it |
| `plain` | False for an inline element with a feature of a box, such as a padding or a border (it's then an atom, not a span) |
| `ownsText` | False for a box whose text must have its own canvas (one that scrolls) |
| `row` | True for a flex container in a row: its texts get narrower instead of overflowing |
| `scrollX`, `scrollY` | The wheel scrolls its content (set `overflow: "scroll"` in the layout). See [Scrolling](#scrolling) |
| `decoration`, `decorationColor`, `decorationStyle` | Lines on its text and on the text of its spans, as in `TextStyle` |
| `background`, `baselineShift` | For a span: the color behind its text, and its distance under the line |
| `hidden` | Its text has no line or background (for a text whose color is transparent) |
| `align`, `rtl`, `wrap`, `maxLines` | Options of its paragraphs, as in `Paragraph.begin()` (`maxLines` ends with "…") |
| `collapse` (default true), `newlines`, `nowrap` | White space: `collapse` merges several spaces into one, `newlines` keeps new lines, `nowrap` prevents line breaks |
| `transform` | `"uppercase"`, `"lowercase"`, `"capitalize"` (Latin, Greek and Cyrillic letters) |
| `atomTop`, `atomWidth`, `atomHeight`, `atomAlign` | For an atom: its top margin, the sum of its horizontal margins, the sum of its vertical margins, and its alignment in the line (0 on the baseline, 1 middle, 2 top, 3 bottom) |

## `DisplayNode`

- `new DisplayNode()` creates an element, `new DisplayNode("a text")` a text. The second argument is its `data`:
  any value you want to attach to the node.
- The tree: `appendChild(node)`, `insertBefore(node, ref)`, `remove()`, and `parent`, `firstChild`,
  `lastChild`, `previousSibling`, `nextSibling`. Inserting a node removes it from its previous place.
- `setStyle(style)`, `text` (of a text node), `lineBreak` (true for an element that ends a line, like `<br>`).
- `getBounds()` returns `{ left, top, width, height }` in the window as of the last frame, or null if the node isn't
  displayed. For a span, it's the area its text covers.
- `isText`, `isSpan`, `hasCanvas`.
- A node keeps its parent and its children alive, so a reference to any node, or to the tree, is enough.

## `DisplayTree`

- `new DisplayTree(canvas)`: one per canvas. `canvas.displayTree` is the tree, and the canvas keeps it
  alive. If the canvas has a context, its own drawing is under the boxes.
- `tree.root`: the node whose box is the canvas. It has no style, and a text directly in it isn't displayed.
- Changes are processed once per frame, before the layout: a frame after a change, `getBounds()` returns the new
  positions. `tree.flush()` processes them now (without computing the layout).
- `tree.nodeAt(x, y)`: the node displayed at a point of the window, spans included. `pointer-events: none` (or
  `pointerEvents: "none"` in a `DisplayStyle`) makes it find what is under a node instead.
- `tree.paragraphsBuilt`: the number of paragraphs built. A text that didn't change isn't shaped again,
  whatever happens around it: watch this number when something is slow.

## Scrolling

A box scrolls when its style says so: `overflow: auto` or `scroll` in a stylesheet, `scrollX` and `scrollY` in a
`DisplayStyle`. The wheel, the trackpad and a finger move it, and a scroll bar shows on its right side while it moves.

- `node.scrollTop`, `node.scrollLeft` and `node.scrollTo(left, top)` read and set the position, which always stays
  within the content. `node.scrollIntoView()` makes a node visible.
- `tree.takeScrolled()` returns the nodes that were scrolled since the last call.
- `tree.scrollBarEvent(type, x, y, button)` gives the scroll bars the mouse, so that they can be dragged
  ([example](../../api/displaytree.md#scrollbarevent)).
- If the canvas of the tree itself scrolls (`canvas.scrollableY = true`), all of this applies to it too, through
  `tree.root`: it gets a scroll bar, and its position stays within its content.
- There is no scroll bar for horizontal scrolling.
- In a list of 50 rows or more, only the rows near the view are built. The others keep their nodes and take up their space.
  See [Long lists](../dom/performance.md#long-lists): it works the same without the DOM. `whole: true` in the
  `DisplayStyle` of the list, or of a row, turns it off.

## What it costs, and what it doesn't do

- The cost of a change depends on what it touches: when the children of a box change, its runs are compared with the
  previous ones, and only the paragraphs whose content changed are built again.
- Nodes don't get mouse events yet (use `nodeAt()` from a listener of the canvas, then
  `closest()` to find the element you want).
- 5,000 nodes whose `styleText` changes at each frame take 1.3 ms of script, and a frame of 14 ms: 0.5 µs a node for
  the styles, 1.2 µs a node for nidium to read them and rebuild what depends on them, and the rest for the layout and
  the window.
- `transform` doesn't support every alphabet.
