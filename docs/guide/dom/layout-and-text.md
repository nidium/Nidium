---
title: Layout and text
---

# Layout and text

How a standard application is displayed: each element that has a box gets a canvas of nidium, Yoga lays the
canvases out from their computed styles (the flexbox of CSS, with the names and meanings of CSS), text is laid
out as paragraphs by Skia and HarfBuzz, and each box paints its background, borders and shadows itself. This page
says what to expect from each part, and what to write differently than for a browser.

- [Boxes](#boxes)
- [Layout](#layout)
- [Positions](#positions)
- [Scrolling](#scrolling)
- [Text](#text)
- [Fonts](#fonts)
- [Paint](#paint)
- [Images](#images)
- [Measuring](#measuring)
- [Pitfalls](#pitfalls)

## Boxes

- An element with `display: none` has no box. So do `<head>`, `<script>`, `<style>`, `<template>`, `[hidden]`,
  `<audio>` without `controls` (the default stylesheet hides them).
- An element with `display: contents` has no box: its children are laid out as children of its parent.
- An inline element that only has text and no padding, border nor margin (a **span**: `<b>`, `<a>`, `<span>`,
  `<em>`...) has no canvas of its own: it's a style inside the paragraph of its parent.
- Every other element is a canvas of nidium: blocks, flex containers, inline blocks, form controls, `<img>`,
  `<canvas>`, `<video>`.
- **Replaced elements** have a size of their own: `<img>` (its image, or its `width`/`height` attributes),
  `<video>` (the video, its poster, or 300x150), `<canvas>` (its bitmap, 300x150 by default), `<input>` (150
  pixels wide, a line high; checkboxes and radios 13x13), `<textarea>` (`cols` and `rows`), `<select>` (100
  pixels), buttons (their label). CSS sizes override it; one size alone keeps the proportions of a picture.
- `<svg>` has the size of its `width` and `height` attributes, of its `viewBox` without them (300 by 150 without
  anything), and keeps its proportions when CSS gives one size. It's drawn in the middle of its box, whole.
- `<iframe>`, `<object>`, `<embed>`, `<math>`, `<progress>` and `<meter>` are boxes that draw nothing.

## Layout

This is the flexbox of Yoga, not the layout of CSS:

- **A flex container** (`display: flex` or `inline-flex`) is one, with `flex-direction`, `flex-wrap`,
  `justify-content` (including `space-evenly`), `align-items`, `align-content`, `gap`; its items have
  `flex-grow`, `flex-shrink`, `flex-basis`, `align-self`. `order` is ignored.
- **A block** is a column: its children are stacked and stretched to its width, and it's as high as what it
  contains. Margins don't collapse.
- **A run of text**: what a box has of text and inline boxes between two blocks is one paragraph, measured by
  Yoga (it knows the height of the lines). See [Text](#text).
- Sizes: `width`, `height`, `min-*`, `max-*` in pixels or percentages, `aspect-ratio`, `box-sizing`, `margin`
  (`auto` margins center), `padding`, borders. A length the layout can't take (`calc(100% - 20px)`,
  `fit-content`, `min-content`) is ignored: the size is `auto`.
- `align-content: center` (or `end`) on a block moves its content when the block is higher than it: this is how
  the label of a `<button>` is centered, and the simplest way to center text vertically in a box of fixed height.
- **Not laid out**: grids (`display: grid` is a block), floats, tables (a `table-row` is a row whose
  `table-cell`s share the width, the rest are blocks), multi-column, `z-index` (boxes are drawn in the order
  of the document), transforms.

A typical app layout, a sidebar and a content that scrolls:

```css
html, body { height: 100%; margin: 0; }
body { display: flex; }
#sidebar { width: 220px; flex-shrink: 0; display: flex; flex-direction: column; }
#main { flex: 1; min-width: 0; display: flex; flex-direction: column; }
#content { flex: 1; min-height: 0; overflow-y: auto; padding: 20px; }
```

## Positions

- `static`: in the flow.
- `relative`: in the flow, moved by `top`/`left`/`right`/`bottom`, and the box its absolute children are placed
  in.
- `absolute`: out of the flow, placed in the closest ancestor that isn't static (or the window). Always give it
  `top` or `bottom`, and `left` or `right`: without them it goes to the top left corner of its parent, not to the
  place it would have had in the flow.
- `fixed` is `absolute`: placed like it, and scrolled with what it's in. Put fixed overlays (dialogs, toasts) as
  absolute children of the body, outside what scrolls.
- `sticky` is `relative`: it doesn't stick, and its `top` or `left` moves it.
- A box that scrolls is where its absolute children are placed, whatever its own `position`.

What comes later in the document is drawn above. An overlay is the last child of `<body>`, not a box with a high
`z-index`.

## Scrolling

- A box with `overflow: auto` or `overflow: scroll` (or `overflow-y`) scrolls what it has: the wheel and the
  trackpad move it as they move a view of the system (on macOS the distances, the acceleration and the momentum
  are the ones AppKit gives, read as they are; see [Canvas and 2D](../graphics/canvas.md#scrolling)). A box
  at its end lets the one around it scroll, a gesture keeps the box it started on, and there is no bounce at
  the ends yet. What is outside isn't drawn. `overflow: hidden` clips
  without scrolling. The window scrolls when the document is higher than it.
- A bar shows while the box is scrolled (over its right side, it takes no room). When the mouse is over that
  side the bar widens on a track: its thumb can be dragged, a press above or below it scrolls by nearly a
  page.
- `scroll` fires on the element (on the document for the window), at most once per frame.
- `scrollTop`, `scrollLeft`, `scrollTo(x, y)` (or `{ left, top }`), `scroll()`, `scrollBy()`, `scrollHeight`,
  `scrollWidth`, `clientHeight`, `clientWidth`. `scrollTop` and `scrollLeft` aren't always whole numbers (half
  points on a display with a ratio of 2), as in a browser. The window is `document.documentElement` (`document.
  documentElement.scrollTop = 0`). The sizes are those of the last layout; a position that is set is kept in
  bounds after the next layout, so `box.scrollTop = box.scrollHeight` right after adding rows goes to the end of
  them.
- Not done: `window.scrollX`/`scrollY`/`window.scrollTo()`, smooth scrolling, a bar for
  horizontal scrolling (the box still scrolls sideways), `position: sticky`, scrolling clipped to round corners.

A scrolling box has to have a bounded height: in a flex column give it `flex: 1; min-height: 0`, or a `height`.

## Text

All text is laid out by the `Paragraph` of nidium (Skia's paragraphs, shaped by HarfBuzz: ligatures, emoji,
right-to-left scripts, font fallback):

- What a box has of text and inline boxes between two blocks is a **run**: one paragraph, drawn by one canvas
  that Yoga measures, so the height of wrapped text is known by the layout. A box that only has text is that
  canvas itself. A paragraph is only built again when what it's made of changed.
- **Spans** (inline boxes without padding, border, margin, shadow or outline) are styles pushed in the
  paragraph: their `color`, fonts, `text-decoration` (also on the text of their children) and
  `background-color` (behind their characters). The mouse finds them from the place of their characters, so a
  link inside a text gets its events and `:hover`.
- **Atoms** (`inline-block`, `inline-flex`, form controls, images, a span with a padding or a border) are boxes
  placed in the line where the paragraph keeps room for them. An atom doesn't break across lines. Placing them
  may need the layout to run again in the same frame (up to 4 times).
- An inline box that contains a block is displayed as a block.
- White space is collapsed as `white-space` says (`normal`, `nowrap`, `pre`, `pre-wrap`, `pre-line`), across the
  text nodes of a run. `<br>` is a line feed.
- In a flex container, a run of text is an item.

Applied: `font-family` (the whole list, then the fonts of the system for the characters it lacks), `font-size`,
`font-weight`, `font-style`, `color`, `line-height` (`normal` is the one of the font), `letter-spacing`,
`word-spacing`, `text-align` (`justify` too), `direction`, `white-space`, `text-transform`, `text-decoration`
(lines, style, color; not the thickness), `text-shadow`, `vertical-align` (`sub`, `super`, lengths on spans;
`middle`, `top`, `bottom` on atoms), `text-overflow: ellipsis` (with `white-space: nowrap` and
`overflow: hidden`), `line-clamp`, `visibility`.

Not done: `text-indent`, `word-break`, `overflow-wrap` (a word longer than its line is cut where the line ends, as `overflow-wrap: anywhere` would), `hyphens`, tabs (`tab-size`),
floats around text, `::first-line`, `::first-letter`, list markers, and selecting the text of the page (only
text fields have a selection).

```css
.title { font: 600 15px system-ui; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.excerpt { line-clamp: 3; overflow: hidden; }
```

## Fonts

- `system-ui`, `-apple-system`, `BlinkMacSystemFont`, `ui-sans-serif` are the font of macOS (San Francisco), and
  `ui-monospace` its monospaced one. `sans-serif` is Helvetica Neue, `serif` Times New Roman, `monospace` Menlo.
  On Linux these names are asked to fontconfig, which picks what is installed.
- Any font installed on the system can be named (`"Menlo"`, `"Hiragino Sans"`).
- The default font is 16px `system-ui`; form controls use 13.33px `system-ui`, and `<textarea>` 13.33px
  `monospace`.
- `@font-face` isn't used. Load a font file with `document.loadFont()`, then name it:

```js
document.loadFont({ file: "fonts/Inter-Regular.ttf", name: "Inter" });   // true when it loaded
```

```css
body { font-family: Inter, system-ui; }
```

## Paint

What a box draws behind its content, in this order: its outer shadows, its background color, the layers of
`background-image` (the last one first), its inner shadows, its borders; then its outline around it.

- **Backgrounds**: a color, and any number of layers: `linear-gradient()`, `radial-gradient()` (circles and
  ellipses), `url()`, each with `background-size` (`cover`, `contain`, lengths, `auto`), `background-position`,
  `background-repeat` (per axis), `background-origin`, `background-clip`, clipped to the round corners.
- **The window**: the background of the root element, or else of the body, is drawn by the window, at its size.
- **Borders**: widths and colors per side, drawn along the round corners; every style but `none`/`hidden` is
  drawn as `solid`.
- **`border-radius`**: one radius for the four corners (the top left one), in pixels or percent.
- **`box-shadow`**: several, with offsets, blur, spread, and `inset`. As in CSS, an outer shadow is only
  around the box (nothing under a transparent box).
- **`outline`** (width, color, `outline-offset`), drawn solid, around the round corners. An inline element with
  an outline becomes an atom.
- **`opacity`**: applied to the box and what it contains.
- `visibility: hidden` hides the background, borders and text of the box.

Not done: `conic-gradient()`, `repeating-*-gradient()` (drawn once), `background-attachment`, `border-image`,
`filter`, `mask`, `clip-path`, one radius per corner, dashed or dotted borders.

## Images

`<img>` and `url()` share one loader: each URL (relative to the directory of the application, or `http(s):`, or
`data:`) is loaded once by the image class of nidium and shared by everything that uses it. A box waiting for an
image is painted again when it arrives. PNG, JPEG, WebP and what the system decodes (CoreGraphics on macOS;
libpng, libjpeg and libwebp on Linux, so no GIF there), and SVG, which stays sharp at any size.

`<img>`:

- Its size is the one of its image, or the one its `width`/`height` attributes give (one of them alone, or one
  CSS size alone, keeps the proportions). Before the image is loaded it's 0x0 unless sized.
- `object-fit` (`fill` by default, `contain`, `cover`, `none`, `scale-down`) and `object-position` place the
  picture in the box; round corners clip it.
- `naturalWidth`, `naturalHeight`, `complete`, `currentSrc`, `decode()` (a promise), and the `load` and `error`
  events. `width` and `height` are the attributes, or the size of the image without them (not the size of the
  box).
- `new Image(width, height)` makes an `<img>`.
- Not done: `srcset`, `sizes`, `<picture>`, `loading="lazy"` (everything loads at once).

A loaded URL stays in memory for the life of the application: an image that changed on disk isn't read again.

## Measuring

There is no `getBoundingClientRect()`, `offsetWidth`, `offsetHeight`, `offsetLeft`, `offsetTop`,
`getClientRects()`, `ResizeObserver` nor `IntersectionObserver`. What exists:

- `element.clientWidth`, `clientHeight`: the size of the box inside its borders, from the last layout (0 before
  the first frame that showed it).
- `scrollWidth`, `scrollHeight`, `scrollTop`, `scrollLeft`.
- Mouse events: `clientX`/`clientY` (window) and `offsetX`/`offsetY` (inside the borders of the target).
- A `<canvas autosize>` gets a `resize` event when its box changes size, and `window` gets `resize`.

So read sizes in a `requestAnimationFrame()` callback after the element was added (the first one may still be
before its layout: wait two frames to be sure), and lay things out with flexbox rather than with measured
numbers.

Where an element is in the window, for a slider or a handle that follows the pointer: at `pointerdown` on it,
`event.clientX - event.offsetX` is the left of its inside (and `clientY - offsetY` the top). Keep it, and follow
the next moves on `document` (see [dragging](nodes-and-events.md)). `offsetX` is from the target, the innermost
element under the pointer: a thumb inside the track is a target of its own, so make it a sibling that comes after
the track (it is then drawn over it), or only start when `down.target === track`:

```js
track.addEventListener("pointerdown", (down) => {
    const left = down.clientX - down.offsetX;
    const controller = new AbortController();
    const { signal } = controller;
    const follow = (event) => {
        const value = Math.min(1, Math.max(0, (event.clientX - left) / track.clientWidth));
        thumb.style.left = `${value * 100}%`;
    };

    follow(down);
    document.addEventListener("pointermove", follow, { signal });
    document.addEventListener("pointerup", () => controller.abort(), { signal });
});
```

## Pitfalls

- `display: grid` lays out as a column, `float` does nothing, tables are rows of equal cells.
- In a flex column of a bounded height (a page that scrolls: `flex: 1; min-height: 0; overflow-y: auto`), every
  child is **shrunk** to make everything fit, even below the height of its content, which then overflows: Yoga has
  no `min-height: auto`. Give the children of such a column `flex-shrink: 0`.
- `z-index` is ignored: order the document so that what is above comes last.
- `position: fixed` scrolls with its container: keep fixed overlays out of scrolling boxes.
- `calc(100% - Npx)` is ignored for sizes.
- A word longer than its line is cut where the line ends (a browser lets it overflow): give a narrow label
  `white-space: nowrap`, with `overflow: hidden` and `text-overflow: ellipsis`.
- An atom (inline-block, button, image in a text) never breaks across lines.
- Only the top left corner radius counts.
- No geometry API: lay out with CSS, or read `clientWidth`/`clientHeight` after a frame.
- What an `<svg>` has is drawn from its attributes: CSS rules don't style it.
