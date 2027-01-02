---
title: Layout and text
---

# Layout and text

This page explains how a standard application is displayed, what to expect from each part, and what to write
differently than for a browser. Each element that has a box gets a native canvas. Yoga lays the canvases out from
their computed styles (CSS flexbox, with the CSS names and meanings), Skia and HarfBuzz lay out text as paragraphs,
and each box paints its own background, borders and shadows.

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

- An element with `display: none` has no box. Neither do `<head>`, `<script>`, `<style>`, `<template>`, `[hidden]` and
  `<audio>` without `controls` (the default stylesheet hides them).
- An element with `display: contents` has no box: its children are laid out as children of its parent.
- An inline element that contains only text and has no padding, border or margin (a **span**: `<b>`, `<a>`, `<span>`,
  `<em>`...) has no canvas of its own. It's a style inside its parent's paragraph.
- Every other element is a native canvas: blocks, flex containers, inline blocks, form controls, `<img>`, `<canvas>`,
  `<video>`.
- **Replaced elements** have their own size: `<img>` (its image, or its `width`/`height` attributes), `<video>` (the
  video, its poster, or 300x150), `<canvas>` (its bitmap, 300x150 by default), `<input>` (150 pixels wide, a line
  high; checkboxes and radios 13x13), `<textarea>` (`cols` and `rows`), `<select>` (100 pixels), buttons (their
  label). CSS sizes override it, and a flex container stretches them as any other item (`align-items`).
- **Images, videos, canvases and `<svg>` keep their proportions**: the side you don't set follows the other, also with
  `max-width: 100%` and the other limits. In a flex container, an image without a size is stretched, as in a browser: set
  `align-self: flex-start` (or `align-items: center` on the container) to keep its size.
- The `width` and `height` attributes of `<img>`, `<video>` and `<svg>` are sizes that any CSS rule overrides
  (`height: auto`). Those of an `<svg>` can have a unit (`1em`). Without them it has the size of its `viewBox`, or 300 by
  150. It's drawn whole, in the middle of its box.
- `<iframe>`, `<object>`, `<embed>`, `<math>`, `<progress>` and `<meter>` are boxes that draw nothing.

## Layout

Layout is done by Yoga (flexbox), so it differs from CSS layout:

- **A flex container** (`display: flex` or `inline-flex`) works as in CSS, with `flex-direction`, `flex-wrap`,
  `justify-content` (including `space-evenly`), `align-items`, `align-content` and `gap`. Its items support
  `flex-grow`, `flex-shrink`, `flex-basis`, `align-self` and `order` (not for the children of a `display: contents` item).
  As in CSS, an item isn't shrunk below its content (its longest word, its boxes, the size of its image) unless you set
  `min-width: 0` (`min-height: 0` in a column) or hide its overflow.
- **A block** is a column: its children are stacked and stretched to its width, and it's as high as its content.
  Margins don't collapse.
- **A run of text**: the text and inline boxes between two blocks form one paragraph. Yoga measures it, so the layout
  knows how high the wrapped text is. See [Text](#text).
- Sizes: `width`, `height`, `min-*`, `max-*` in pixels, percentages or both (`calc(100% - 20px)`, `min(100%, 600px)`), `aspect-ratio`,
  `box-sizing`, `margin` (`auto` margins center), `padding`, borders. A length the layout doesn't support
  (`fit-content`, `min-content`) is ignored: the size is `auto`.
- `align-content: center` (or `end`) on a block moves its content when the block is taller than the content. This is
  how the label of a `<button>` is centered, and the simplest way to center text vertically in a box of fixed height.
- **Not laid out**: grids (`display: grid` is a block), floats, tables (a `table-row` is a row whose
  `table-cell`s share the width, the rest are blocks), multi-column, `z-index` (boxes are drawn in the order
  of the document).

A typical application layout, with a sidebar and content that scrolls:

```css
html, body { height: 100%; margin: 0; }
body { display: flex; }
#sidebar { width: 220px; flex-shrink: 0; display: flex; flex-direction: column; }
#main { flex: 1; min-width: 0; display: flex; flex-direction: column; }
#content { flex: 1; min-height: 0; overflow-y: auto; padding: 20px; }
```

## Positions

- `static`: in the flow.
- `relative`: in the flow, moved by `top`/`left`/`right`/`bottom`. Its absolute children are placed relative to it.
- `absolute`: out of the flow, placed in the closest ancestor that isn't static (or the window). Always set `top` or
  `bottom`, and `left` or `right`: without them it goes to the top left corner of its parent, not to the place it
  would have had in the flow.
- `fixed` behaves as `absolute`: it's placed the same way, and scrolls with its container. Make fixed overlays
  (dialogs, toasts) absolute children of the body, outside any scrolling box.
- `sticky` behaves as `relative`: it doesn't stick, and its `top` or `left` moves it.
- The absolute children of a scrolling box are placed relative to it, whatever its own `position`.

Elements that come later in the document are drawn above. To make an overlay, use the last child of `<body>`, not a
high `z-index`.

## Scrolling

- A box with `overflow: auto` or `overflow: scroll` (or `overflow-y`) scrolls its content. The wheel and the trackpad
  feel native (on macOS, distances, acceleration and momentum come straight from AppKit; see [Canvas and
  2D](../graphics/canvas.md#scrolling)). When a box reaches its end, the box around it scrolls next, but a single
  gesture stays on the box it started on. With a trackpad (on macOS) or a finger, the
  content can be pulled past its ends and springs back. `scrollTop` doesn't change meanwhile, and no `scroll` event
  fires. `overscroll-behavior: contain` makes a box bounce at its ends instead of scrolling the box around it, and
  `none` turns the bounce off too (on the root element or the body, it's for the window). Content outside the box isn't drawn.
  `overflow: hidden` clips without scrolling. The window scrolls when the document is taller than it.
- A scroll bar shows while the box is scrolled. It's drawn over the right side and takes no room. When the mouse is
  over that side, the bar widens and shows a track. You can drag its thumb, and a press above or below the thumb
  scrolls by nearly a page.
- `scroll` fires on the element (on the document for the window), at most once per frame.
- `scrollTop`, `scrollLeft`, `scrollTo(x, y)` (or `{ left, top }`), `scroll()`, `scrollBy()`, `scrollHeight`,
  `scrollWidth`, `clientHeight`, `clientWidth` work. `scrollTop` and `scrollLeft` aren't always whole numbers (half
  points on a display with a ratio of 2), as in a browser. To scroll the window, use `document.documentElement`
  (`document.documentElement.scrollTop = 0`). All of them include what you just changed, so
  `box.scrollTop = box.scrollHeight` right after adding rows scrolls to the last of them.
- What is in view stays in place when something above it is added, removed or resized, as in Chrome: `scrollTop`
  changes instead. Not at the very top, where what you add is shown. `overflow-anchor: none` on the box turns it off.
- Not supported: `window.scrollX`/`scrollY`/`window.scrollTo()`, smooth scrolling, a bar for horizontal scrolling (the
  box still scrolls sideways), `position: sticky`, scrolling clipped to round corners.

A scrolling box needs a bounded height: in a flex column, set `flex: 1; min-height: 0`, or a `height`.

## Text

All text is laid out by nidium's `Paragraph` (Skia's paragraphs, shaped by HarfBuzz: ligatures, emoji, right-to-left
scripts, font fallback):

- The text and inline boxes between two blocks form a **run**: one paragraph, drawn by one canvas that Yoga measures,
  so the layout knows the height of wrapped text. A box that contains only text is that canvas itself. A paragraph is
  only rebuilt when its content or styles change.
- **Spans** (inline boxes without padding, border, margin, shadow or outline) are styles inside the paragraph: their
  `color`, fonts, `text-decoration` (also on the text of their children) and `background-color` (behind their
  characters). Mouse hits are found from the position of their characters, so a link inside a text gets its events and
  `:hover`.
- **Atoms** (`inline-block`, `inline-flex`, form controls, images, a span with padding or a border) are boxes placed
  in the line, where the paragraph reserves room for them. An atom doesn't break across lines. Placing them may need
  the layout to run again in the same frame (up to 4 times).
- An inline box that contains a block is displayed as a block.
- White space is collapsed according to `white-space` (`normal`, `nowrap`, `pre`, `pre-wrap`, `pre-line`), across the
  text nodes of a run. `<br>` is a line feed.
- In a flex container, a run of text is an item.

These properties are applied: `font-family` (the whole list, then the system fonts for missing characters),
`font-size`, `font-weight`, `font-style`, `color`, `line-height` (`normal` is the font's own, as in a browser), `letter-spacing`,
`word-spacing`, `text-align` (`justify` too), `direction`, `white-space`, `text-transform`, `text-decoration` (lines,
style, color; not the thickness), `text-shadow`, `vertical-align` (`sub`, `super`, lengths on spans; `middle`, `top`,
`bottom` on atoms), `text-overflow: ellipsis` (with `white-space: nowrap` and `overflow: hidden`), `line-clamp`,
`visibility`.

Text larger than its box is drawn outside of it, as in a browser: a word longer than its line, a line with
`white-space: nowrap`, letters taller than their `line-height`, a shadow. `overflow: hidden` clips it. To break long words
instead, use `overflow-wrap: anywhere` or `break-word`, or `word-break: break-all`.

Not supported: `text-indent`, `hyphens`, tabs (`tab-size`), floats around text, `::first-line`,
`::first-letter`, list markers, and selecting page text (only text fields have a selection).

```css
.title { font: 600 15px system-ui; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.excerpt { line-clamp: 3; overflow: hidden; }
```

## Fonts

- `system-ui`, `-apple-system`, `BlinkMacSystemFont`, `ui-sans-serif` are the macOS system font (San Francisco), and
  `ui-monospace` is its monospaced font. `sans-serif` is Helvetica Neue, `serif` Times New Roman, `monospace` Menlo.
  On Windows they are Segoe UI, and Consolas for `monospace`. On Linux, fontconfig picks an installed font for these names.
- You can name any font installed on the system (`"Menlo"`, `"Hiragino Sans"`).
- The default font is 16px `system-ui`; form controls use 13.33px `system-ui`, and `<textarea>` 13.33px
  `monospace`.
- Your own fonts are declared with `@font-face`, as on the web. The CSS of [Fontsource](https://fontsource.org) packages
  works as it is:

```css
@font-face {
    font-family: Inter;
    font-weight: 100 900;                 /* a variable font: every weight between the two */
    src: url(fonts/inter-latin.woff2) format("woff2");
    unicode-range: U+0-FF, U+2000-206F;   /* the characters this file is for */
}

body { font-family: Inter, system-ui; }
```

- A font is only loaded when a text has a character it is for (`unicode-range`), with a style it's the closest to.
  A file of the application is there for the first frame. One on a server (`http:`, `https:`) is downloaded in the
  background: the text shows with the next font of the list, then again with the right one (`font-display` is ignored,
  it's always `swap`).
- `src` is a list of `url()` and `local()`: the first one that can be read is used. TTF, OTF and WOFF2 files work (on
  Windows, use TTF or OTF).
- A variable font is drawn at the exact `font-weight` that is asked (`450`), within the weights of its rule. Of its other
  axes, only the slant of an `oblique` face is set: there is no `font-variation-settings`.
- Not there: `document.fonts` and the `FontFace` class, `size-adjust` and the `*-override` descriptors.
- `document.loadFont()` loads a font file from a script, at once:

```js
document.loadFont({ file: "fonts/Inter-Regular.ttf", name: "Inter" });   // true when it loaded
```

## Paint

Behind its content, a box draws, in this order: its outer shadows, its background color, the layers of
`background-image` (last layer first), its inner shadows and its borders. Its outline is then drawn around it.

- **Backgrounds**: a color, and any number of layers (`linear-gradient()`, `radial-gradient()` with circles and
  ellipses, `conic-gradient()`, their `repeating-` variants, `url()`), each with `background-size` (`cover`, `contain`, lengths, `auto`), `background-position`,
  `background-repeat` (per axis), `background-origin`, `background-clip`, clipped to the round corners.
- **The window**: the background of the root element, or else of the body, fills the whole window.
- **Borders**: widths and colors per side, drawn along the round corners: `solid`, `dashed` or `dotted` (any
  other style but `none` and `hidden` is drawn as `solid`).
- **`border-radius`**: as in CSS, one or two radii per corner, in pixels or percent.
- **`box-shadow`**: several, with offsets, blur, spread, and `inset`. As in CSS, an outer shadow is only drawn around
  the box (nothing shows under a transparent box).
- **`outline`** (width, style, color, `outline-offset`), around the round corners. An inline element with
  an outline becomes an atom.
- **`opacity`**: applied to the box and its content.
- `visibility: hidden` hides the background, borders and text of the box.

Not supported: `background-attachment`, `border-image`,
`filter`, `mask`, `clip-path`.

## Images

`<img>` and `url()` share one loader: each URL (relative to the directory of the application, or `http(s):`, or
`data:`) is loaded once by nidium's image class and shared by everything that uses it. A box waiting for an image is
repainted when it arrives. The supported formats are PNG, JPEG, WebP, any other format the system decodes
(CoreGraphics on macOS; libpng, libjpeg and libwebp on Windows and Linux, so no GIF there), and SVG, which stays sharp at any
size.

`<img>`:

- Its size is the size of its image, or the size set by its `width`/`height` attributes or by CSS (one of them
  alone keeps the proportions). Before the image is loaded it's 0x0 unless you set a size.
- `object-fit` (`fill` by default, `contain`, `cover`, `none`, `scale-down`) and `object-position` place the image in
  the box, and round corners clip it.
- It supports `naturalWidth`, `naturalHeight`, `complete`, `currentSrc`, `decode()` (a promise), and the `load` and
  `error` events. `width` and `height` are the attributes, or the size of the image without them (not the size of the
  box).
- `new Image(width, height)` creates an `<img>`.
- Not supported: `srcset`, `sizes`, `<picture>`, `loading="lazy"` (everything loads at once).

A loaded URL stays in memory for the life of the application: an image that changed on disk isn't read again.

## Measuring

- `element.getBoundingClientRect()`: where the element is in the window and its size, as it's displayed: scrolled, and with
  its transforms.
- `offsetWidth`, `offsetHeight`, `offsetLeft`, `offsetTop`, `offsetParent`: the box as it was laid out, without
  transforms.
- `clientWidth`, `clientHeight`: the size of the box inside its borders.
- `scrollWidth`, `scrollHeight`, `scrollTop`, `scrollLeft`, and `window.scrollX`, `window.scrollY`.
- Mouse events: `clientX`/`clientY` (window) and `offsetX`/`offsetY` (inside the borders of the target).
- The `resize` event, on a `<canvas autosize>` when its box changes size, and on `window`.

There is no `getClientRects()`, `ResizeObserver` or `IntersectionObserver`.

The first four include what you just changed: nidium styles and lays out the document before it answers, only if something
changed. Reading many elements in a row is cheap. Changing one, reading, changing the next and so on costs a layout each
time, so read everything first, then change it.

This puts a menu under the button that opens it:

```js
const rect = button.getBoundingClientRect();

menu.style.left = `${rect.left}px`;
menu.style.top = `${rect.bottom + 4}px`;
```

A slider or a handle that follows the pointer needs to know where its element is:

```js
track.addEventListener("pointerdown", (down) => {
    const { left, width } = track.getBoundingClientRect();
    const controller = new AbortController();
    const { signal } = controller;
    const follow = (event) => {
        const value = Math.min(1, Math.max(0, (event.clientX - left) / width));
        thumb.style.left = `${value * 100}%`;
    };

    follow(down);
    document.addEventListener("pointermove", follow, { signal });
    document.addEventListener("pointerup", () => controller.abort(), { signal });
});
```

## Pitfalls

- `display: grid` lays out as a column, `float` does nothing, and tables are rows of equal cells.
- In a flex column with a bounded height (a page that scrolls: `flex: 1; min-height: 0; overflow-y: auto`), a child that
  has a `height`, or that hides its overflow, is **shrunk** to make everything fit, as in a browser. Set
  `flex-shrink: 0` on it.
- `z-index` is ignored: order the document so that the elements on top come last.
- `position: fixed` scrolls with its container: keep fixed overlays out of scrolling boxes.
- A long word or URL goes out of a narrow box, over what is next to it. Set `overflow-wrap: anywhere` on text you don't
  control (messages, file names), or `white-space: nowrap`, `overflow: hidden` and `text-overflow: ellipsis` on a label.
- An atom (inline-block, button, image in a text) never breaks across lines.
- The content of an `<svg>` is drawn from its attributes: CSS rules don't style it.
