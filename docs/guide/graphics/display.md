---
title: The display tree
---

# The display tree

`DisplayTree`, `DisplayNode` and `DisplayStyle` make an interface the way a document describes one: elements
that have a style, and texts. Nidium makes the boxes of it (the canvases, their layout with Yoga, the
paragraphs of the text, what each box paints) and keeps them up to date when the tree changes, without any
JS at each frame. It's what [the DOM](../dom/overview.md) displays with, and it knows nothing of it. A style is an object you make, or comes [from a stylesheet](#with-stylesheets).

```js
const tree = new DisplayTree(canvas);             // what tree.root has is displayed in this canvas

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

The tree computes the styles itself from CSS, with Stylo, the style engine of Firefox, and no `DisplayStyle` is made:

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

card.setState("hover", true);          // what a pseudo-class asks : nidium doesn't know where your mouse is
card.styleText = "margin-left: 20px";  // the style of the element itself
card.computed("background-color");     // "rgb(238, 238, 255)", once a frame styled it
```

- `tree.addSheet(css, options)` gives the number of the sheet, for `tree.removeSheet(number)`: a sheet that comes or
  goes only styles what its rules are about. The options say where it comes from (`url`), the media queries it's
  for (`media`), the sheet it goes before (`before`), who reads what it imports (`importer`), and whether it's a
  sheet of defaults (`userAgent`). `tree.clearSheets()` forgets the ones that aren't.
- `tree.matchMedia(queries)` tells whether media queries match the window, and what CSS says is asked without a
  tree: `DisplayTree.supports(condition)`, `DisplayTree.declared(declarations, property)` (what `margin: 1px 2px`
  says of `margin-left`), `DisplayTree.longhands()`.
- `tree.createElement(name, data)` makes an element the tree styles; `tree.createText(text, data)` a text.
  What the selectors read is told to the element: `id`, `className`, `namespace`, `setAttribute(name, value)`
  (null: not anymore), `styleText`, `setState(name, on)`. These are only set: the node doesn't give them back.
- `node.computed(property)` is the computed value of a property, as CSS writes it (a shorthand is made of
  what its longhands computed to). The second argument is a pseudo-element (`"before"`), or `null`:
  `node.computed(property, null, true)` gives a color as it's painted
  (`rgb()`, whatever space it was written in), for what draws with it.
- The selectors that style also find: `node.matches(selector)`, `node.closest(selector)`,
  `node.querySelector(selector)` and `node.querySelectorAll(selector)` (an array, in the order of the tree),
  on an element or on `tree.root`. Everything the stylesheets can write is understood (`:has()`, `:is()`,
  `:nth-child(2n of .on)`, attributes, your states), by the same engine, in native code: finding 20 elements
  among 200 takes a microsecond.
- There is no stylesheet by default: an element is `display: inline` until a rule says otherwise. Each
  element of `tree.root` is a root of what is styled (`:root`).
- Names are yours, and keep their case: `tree.createElement("Card")` is matched by the selector `Card`. Nothing
  of HTML is assumed (an element can be given a namespace, which is how the DOM tells that its elements are
  HTML's).
- Colors are the ones of CSS, in any space: `oklch()`, `color(display-p3 ...)`, `color-mix()` are displayed as
  the sRGB color that is the closest.
- `node.leaf = true` for an element that isn't made of what it has: its children aren't displayed.
- Media queries and the lengths of the viewport (`vw`, `vh`) are about the window, and follow its size.
- Not there: the layers of a background (`background-image`), and every limit of the DOM of nidium (flexbox
  only).

## What the boxes are

The boxes of CSS, on the flexbox of Yoga (as for the DOM: no grid, no float, no table):

- a **block** (`display: "block"`, the default) lays what it has out in a column; a **flex container**
  (`"flex"`) as its layout says;
- the texts and the inline elements that are between two blocks are one paragraph (a **run**): white space
  collapses across them, lines break in it. A box that only has text is the canvas of its paragraph;
- an inline element (`"inline"`) that only has text is a **span**: a part of that paragraph with its text
  style, without a canvas (`node.isSpan`, `node.hasCanvas`). One that has a block inside is displayed as a
  block. One that says `plain: false` (it has a padding, a border: something of a box), or is
  `"inline-block"` or `"inline-flex"`, is an **atom**: a place is kept for it in the text, and its canvas is
  put there once the lines are known;
- an element without a style isn't displayed, nor what it has (`setStyle(null)`: `display: none`).

## `DisplayStyle`

`new DisplayStyle(options)`. It can't be changed: share one between the nodes that look the same, give a
node another one to change it. All the options are optional.

| Option | |
|---|---|
| `display` | `"block"` (default), `"flex"`, `"inline"`, `"inline-block"`, `"inline-flex"`, `"contents"` |
| `layout` | The layout of the box, as `canvas.setLayout()` takes it ([Canvas and 2D](canvas.md)). `block`, `flex` and `atom` give another one for a box that is a child of a block, an item of a flex container, or an atom of a text (CSS doesn't lay a box out the same way in each) |
| `box` | A `BoxStyle`: what it paints |
| `text` | A `TextStyle`: the style of its text. Not inherited: give it to each style |
| `opacity` | 0 to 1 |
| `outOfFlow` | True for a box its layout places (`position: "absolute"`): it isn't a part of the text around it |
| `plain` | False for an inline element that has something of a box (it's then an atom, not a span) |
| `ownsText` | False for a box whose text must have its own canvas (one that scrolls) |
| `row` | True for a flex container in a row: its texts get narrower rather than overflow |
| `scrollX`, `scrollY` | The wheel scrolls what it has (give the layout `overflow: "scroll"`) |
| `decoration`, `decorationColor`, `decorationStyle` | Lines on its text and on the text of its spans, as `TextStyle` has them |
| `background`, `baselineShift` | As a span: the color behind its text, how far under its line it is |
| `hidden` | Its text has no line nor background (for a text whose color is transparent) |
| `align`, `rtl`, `wrap`, `maxLines` | Its paragraphs, as `Paragraph.begin()` takes them (`maxLines` ends with "…") |
| `collapse` (default true), `newlines`, `nowrap` | White space: several are one; new lines are kept; lines don't break |
| `transform` | `"uppercase"`, `"lowercase"`, `"capitalize"` (Latin, Greek and Cyrillic letters) |
| `atomTop`, `atomWidth`, `atomHeight`, `atomAlign` | As an atom: its top margin, the sum of its horizontal and of its vertical margins, and how it's placed in its line (0 on the baseline, 1 middle, 2 top, 3 bottom) |

## `DisplayNode`

- `new DisplayNode()` is an element, `new DisplayNode("a text")` a text. A second argument is its `data`:
  whatever the node stands for, for you.
- The tree: `appendChild(node)`, `insertBefore(node, ref)`, `remove()`, and `parent`, `firstChild`,
  `lastChild`, `previousSibling`, `nextSibling`. A node that is put somewhere is taken from where it was.
- `setStyle(style)`, `text` (of a text node), `lineBreak` (true for an element that ends a line, as `<br>`).
- `getBounds()`: `{ left, top, width, height }` in the window as of the last frame, null for what isn't
  displayed. For a span, what its text covers.
- `isText`, `isSpan`, `hasCanvas`.
- A node keeps what it's in and what it has alive: keep a reference to one node, or to the tree.

## `DisplayTree`

- `new DisplayTree(canvas)`: one per canvas. `canvas.displayTree` is the tree, and the canvas keeps it
  alive. What the canvas draws itself, if it has a context, is under the boxes.
- `tree.root`: the node whose box is the canvas. It has no style, and a text directly in it isn't displayed.
- Changes are looked at once per frame, before the layout: a frame after a change, `getBounds()` tells where
  things are. `tree.flush()` looks now (it doesn't lay out).
- `tree.nodeAt(x, y)`: the node that displays what is at a point of the window, a span included.
- `tree.paragraphsBuilt`: how many paragraphs were made. A text that didn't change isn't shaped again,
  whatever happens around it: watch this number when something is slow.

## What it costs, and what it doesn't do

- A change costs what it touches: the box whose children changed gets its runs compared with what they
  were, and only a paragraph whose content changed is made again.
- The events of the mouse aren't given to nodes yet (use `nodeAt()` from a listener of the canvas, then
  `closest()` for the element you listen for), and there are no scroll bars.
- 5,000 nodes whose `styleText` changes at each frame take 1.3 ms of script, and a frame of 14 ms: the styles
  0.5 µs a node, what nidium reads of them and makes again 1.2 µs, the layout and the window the rest.
- `transform` doesn't know every alphabet.
