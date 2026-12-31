---
title: Performance of the DOM
---

# Performance of the DOM

This page explains how much a change to the document costs: how a frame applies the changes, which changes are cheap
(inline styles, a class on the element) and which ones restyle a lot (a class on an ancestor, a stylesheet that
changes), with numbers measured against Chrome. nidium's general frame model (when a frame runs, when the window is
drawn) is in [How nidium is designed](../concepts/architecture.md) and [Performance](../concepts/performance.md).

- [The frame, seen from the DOM](#the-frame-seen-from-the-dom)
- [What a change costs](#what-a-change-costs)
- [Animating](#animating)
- [Numbers](#numbers)
- [Rules of thumb](#rules-of-thumb)
- [Measuring](#measuring)

## The frame, seen from the DOM

Changes to the document aren't applied when they are made. When a script changes a node, an attribute or a style, the
change is passed to the element's native node, and the style engine (Firefox's Stylo) records which elements may need
new styles. Then, once per frame:

1. The `requestAnimationFrame()` callbacks run.
2. `resize` fires if the window changed size.
3. **The styles are computed** in native code, only for the elements that need it. An element whose computed values
   stay the same keeps everything. For the others, nidium checks which values changed (a length, a color), and only
   redoes the part they affect: the layout of the box, its painting, or its text. A paragraph is only rebuilt when its
   content or styles change.
4. Yoga computes the layout; inline blocks are placed in their lines (the layout runs again, up to 4 times, when
   one moved); `scroll` events fire.
5. The window is drawn only if what it shows changed (on macOS with Metal and on Windows, only the parts that changed).

Steps 3 to 5 run no JavaScript for plain boxes and text. They do for the few things the DOM still draws itself: text
fields and other controls, and video.

Consequences:

- Making 1,000 changes in one task costs one style pass and one layout, not 1,000. Reading a size or a place
  (`clientWidth`, `offsetHeight`, `getBoundingClientRect()`, `scrollHeight`, `scrollTop` in a box that is scrolled) and
  setting `scrollTop` lay out what you just changed: do it once, after your changes. After 8 layouts in a frame,
  `scrollHeight` and `scrollTop` return the values of the last one; the others are always right.
- An idle application costs nothing: no frame is drawn while nothing changes. A `requestAnimationFrame()` loop that
  never stops still runs its JS, the style pass and the layout at each display refresh, so stop it when there is
  nothing to animate.
- `document.getFrameStats()` returns how many frames ran and how many were drawn.

## What a change costs

Measured in a document of 5,000 rows of two elements (15,000 elements), from the change until the styles are up to
date again:

| Change | What is styled again | Time |
|---|---|---|
| A class or an attribute no selector uses | nothing | 0.1 ms |
| The `style` attribute of an element (`el.style.left = ...`) | that element: its cascade, without matching the rules | 0.4 ms |
| A class or attribute that selectors use on the element (`.row.on`) | that element, and its children if a value they inherit changed | 0.5 ms |
| A row added at the end | the row | 0.5 to 1 ms |
| A class on a row, with a `.list:has(.on)` rule in the sheets | the row, and the element with the `:has()` | 0.8 ms |
| A stylesheet added, removed, disabled, or whose text changed | the elements its rules can match | 2 to 2.5 ms |
| A row added first, when a rule uses `+`, `~` or `:nth-child()` on the rows | every row after it, and their content | 7 ms |
| A class that selectors use on an ancestor (`.dark .row`, on the body) | the subtree, here every element | 8 ms |
| The window resized | nothing, unless a media query in the sheets changes its result or a style uses `vw`/`vh`: then every style | |

Chrome takes the same time for the class on an ancestor (7.7 ms) and for the stylesheets (2 to 3 ms), and less for the
row added first (0.2 ms, because it only looks at the rows a rule can match).

Elements that end up with the same computed values share one style, and the data nidium derives from it. A list of
10,000 identical rows uses only a handful of styles, so each row costs a box but no style.

Changing a text node rebuilds the paragraph of its run (shaping by HarfBuzz) and nothing else. A long article made of
many paragraphs only rebuilds those that changed, but one huge paragraph edited at each frame is expensive. A new text
style (another font size, color, weight) rebuilds the paragraphs that use it. Resizing the window rebuilds none,
unless a media query changes its result: with 421 paragraphs of 20,000 words, a resize step takes 2 ms, or 6 ms when
the lines break again.

## Animating

CSS transitions work as in a browser, with their events (`transitionrun`, `transitionstart`, `transitionend` and
`transitioncancel`), and so do [`@keyframes` animations](css.md#animations). No JavaScript runs while a value changes. `opacity` and the transforms are the cheapest: the
element is neither styled nor laid out again until the end. To move something that has many elements in it, such as a
page or a dialog, use a transform and the opacity: its content is [drawn only once](../concepts/performance.md#moving-a-large-panel).
For a board of many pages that pans and zooms, add [`will-change: transform`](../concepts/performance.md#a-board-that-pans-and-zooms)
to the pages.

```css
.panel { opacity: 1; transition: opacity 200ms ease-out, transform 200ms ease-out; }
.panel.closed { opacity: 0; transform: translateY(20px); }
```

```js
const panel = document.querySelector(".panel");

panel.addEventListener("transitionend", (e) => console.log(e.propertyName, e.elapsedTime));
panel.classList.add("closed");
```

When the values are only known in JavaScript, use [`element.animate()`](../../api/dom/element.md#animate). It costs the
same as a CSS animation, and you can wait for it, pause it or reverse it:

```js
const rows = document.querySelectorAll(".row");

rows.forEach((row, i) => {
    row.animate([{ opacity: 0, transform: "translateY(12px)" }, { opacity: 1, transform: "none" }],
                { duration: 200, delay: i * 30, easing: "ease-out", fill: "backwards" });
});
```

To go from what is displayed to a new style, set the style in a function you pass to
[`Animate()`](../graphics/animation.md#elements-of-the-dom). You don't write the starting values, and you can use springs:

```js
Animate(Animate.spring(), () => { panel.style.transform = "translateX(200px)"; });
```

An animation that can't be seen doesn't run frames: scrolled out of view, a spinner costs nothing. This is true of the
transforms, the opacity, the colors and the background. An animation of the layout, such as `height`, always runs.

For an animation that follows something else, such as the mouse, set inline styles in a `requestAnimationFrame()` loop.
Changing a `style` attribute doesn't match the rules again, and nidium only reads the values that changed:

- **Cheapest**: `left`, `top`, `right`, `bottom`, sizes, margins and paddings (the box is laid out, not painted),
  `opacity`, `background-color`, `box-shadow`, `border-radius` (painted, not laid out).
- **More expensive**: an inherited property (`color`, `font-size`), because the children are styled again and a new
  text style rebuilds the paragraphs.
- **Structure**: `display`, `position`, or an inline element that becomes a block. The boxes of the parent are
  rebuilt.

Shorthands and `var()` cost no more than longhands.

```js
const dots = Array.from(document.querySelectorAll(".dot"));     // position: absolute in the CSS

function step(t) {
    for (let i = 0; i < dots.length; i++) {
        const s = dots[i].style;
        s.left = `${(200 + Math.cos(t / 500 + i) * 150).toFixed(1)}px`;
        s.top = `${(200 + Math.sin(t / 700 + i) * 150).toFixed(1)}px`;
        s.opacity = `${(0.5 + 0.5 * Math.sin(t / 300 + i)).toFixed(2)}`;
    }
    if (running) requestAnimationFrame(step);
}
requestAnimationFrame(step);
```

Keep the animated elements out of the flow (`position: absolute`), so that moving one lays out nothing else, and stop
the loop when the animation ends. This table compares the same page in nidium and in Chrome 159, each in its window on
a 120 Hz display. It shows the processor time of all their processes (as a percentage of one core, see
[Performance](../concepts/performance.md#compared-with-a-browser)):

| | nidium | Chrome |
|---|---|---|
| 1,000 elements, one moves at each frame | 14%, 120 fps | 38%, 120 fps |
| 1,000 elements, all move at each frame | 56%, 120 fps (0.3 ms of script per frame) | 52%, 120 fps (0.17 ms) |
| 5,000 elements, all move | 101%: a frame takes about 18 ms, 55 fps (1.3 ms of script) | 116%, 120 fps (0.4 ms) |

A few moving elements in an otherwise static document cost less than half as much as in a browser. Thousands that a script
moves at each frame cost more: each is an element in JavaScript and a native node, and the frame is built on one thread.

For thousands of small moving things (particles, charts, games), draw on one `<canvas>` instead, which is one element
and one layout node. Or make them nodes of a [display tree](../graphics/display.md), which are styled, laid out and
painted the same way without the DOM: 5,000 moving nodes take 1.3 ms of script per frame, and the whole frame takes 14
ms.

## Numbers

`tests/dom/apps/rows` creates, updates, swaps and removes rows of three `<span>` with the DOM API alone (the
operations of the usual framework benchmarks). Median of 3 launches of 5 runs, in nidium and in Chrome 159, on the same Apple
silicon Mac, December 2026, each in its window on a 120 Hz display. "script" is the time spent in the DOM calls, and
"frame" is the time until the next frame was drawn, which includes waiting for the display (8.3 ms at most at 120 Hz).

| Operation | nidium script | nidium frame | Chrome script | Chrome frame |
|---|---|---|---|---|
| create 1,000 rows | 3.5 ms | 12 ms | 1.1 ms | 18 ms |
| replace 1,000 rows | 3.3 ms | 11 ms | 1.6 ms | 15 ms |
| append 1,000 rows to 1,000 | 2.5 ms | 10 ms | 1 ms | 17 ms |
| clear 1,000 rows | 0.7 ms | 9 ms | 0.7 ms | 11 ms |
| update every 10th row | 0.2 ms | 9 ms | 0.1 ms | 12 ms |
| select a row, swap two, remove one | 0.1 ms | 8 to 9 ms | under 0.1 ms | 10 to 12 ms |
| create 10,000 rows | 27 ms | 56 ms | 11 ms | 95 ms |

The frame is short because nidium only lays out and paints the rows near the view ([Long lists](#long-lists)).
The first run takes longer, because the JavaScript isn't compiled yet.

The same comparison for single calls, once compiled (nanoseconds, best of 7 runs):

| Call | nidium | Chrome |
|---|---|---|
| `appendChild()` in the document | 247 | 60 |
| `setAttribute()` in the document | 102 | 35 |
| `getElementById()` | 16 | 20 |
| `dispatchEvent()`, 5 levels | 127 | 260 |
| `createElement()` | 203 | 80 |
| `textContent = …` | 240 | 60 |
| `classList.toggle()` | 195 | 80 |
| `style.left = …` | 149 | 45 |
| `querySelectorAll(".a")` in 200 elements | 970 | 350 |

nidium's DOM is written in JavaScript, which the engine compiles, so reading nodes costs the same as in Chrome.
Changing the document costs more, because each element also has a native node, which nidium styles, lays out and
paints without JavaScript. `querySelector()`, `matches()` and `closest()` are
answered by the engine that styles the document, without JavaScript either. `querySelectorAll()` looks at each element.

## Long lists

In a list of 50 rows or more that scrolls, nidium only builds the rows near the view: the text, layout and drawing of the
others wait until they come close. There is nothing to turn on, and it works with any framework. It applies when the rows
are children of the same block, or of a flex column that stretches them, inside something that scrolls vertically.

A row that isn't built still takes up its space. Its height is the one in its style, or the one it had when it was last
shown, or a guess: nidium looks at the rows of the same kind built so far, and at the length of the text. With heights
that aren't in the style:

- `scrollHeight` is an estimate, which gets closer as rows are shown;
- setting `scrollTop` to a far position can land a few rows away. `scrollIntoView()` goes to the right row.

Give the rows a `height` when you know it: positions are then exact.

In a chat:

- `list.scrollTop = list.scrollHeight` goes to the end, including the messages you just added. Do it again each time a
  message arrives or grows, if the reader is at the end.
- Older messages added above, or a message deleted there, don't move the one being read. Only at the very top (`scrollTop`
  is 0), where what you add is shown: call `scrollIntoView()` on the message that was first, or add the difference of
  `scrollHeight` to `scrollTop`, as on the web.

Reading the size or position of something inside a row builds that row first, so the result is right. Reading many of them
builds the whole list. `content-visibility: visible`, on the list or on a row, always builds everything in it.

The elements themselves are still created and styled. For lists of tens of thousands of rows, or lists that are replaced
often, create only the visible rows, using `scroll` events, `scrollTop` and `clientHeight` (there is no
`IntersectionObserver`). Give that list `overflow-anchor: none`, since your code decides what is where.

## Rules of thumb

- Write the stylesheets once, at startup, and change classes and inline styles afterwards. Adding, removing or
  changing a stylesheet makes nidium walk the document to find what its rules can match (2 ms for 15,000 elements):
  fine when a component mounts, not at each frame.
- Keep `:nth-child()`, `+` and `~` for small containers, or add nodes at the end of the big ones: inserting a node
  before others restyles them all. `:has()` on a parent (`.list:has(.on)`) costs little, because nidium tracks what it
  depends on.
- Prefer classes used on the element itself (`.item.selected`) over ancestor classes that restyle subtrees
  (`.selected .item`), for state that changes often.
- Animate through `element.style`, in `requestAnimationFrame()`, and stop when done.
- Batch changes in one task; don't wait for a frame between them.
- Read sizes after a frame (`requestAnimationFrame()`), and lay out with flexbox rather than with measured
  numbers.
- Create long lists whole: nidium only builds the rows near the view (see [Long lists](#long-lists)).
- Run React and Vue with `NODE_ENV=production` when measuring (a Vite build is a production build already).
- Images are loaded once per URL and kept: reusing a URL is free. An image is decoded in the background before its
  `load` event, and its texture counts towards `window.cacheBudget`: a page with a thousand images keeps textures for
  those it showed recently. Identical `<svg>` markup is also a single image, however many elements use it.

## Measuring

- `performance.now()`, `console.time()`/`console.timeEnd()` around DOM calls measure the script time.
- To measure the frame, call `requestAnimationFrame(() => setTimeout(done, 0))` after a change: `done` is called once
  the next frame ran (the rows benchmark does this).
- `document.getFrameStats()` returns the number of `frames` that ran, how many were `drawn`, how many were `partial`
  (drawn in part), and the `pixels` drawn. Use it to check that an idle screen draws nothing.
- `tests/dom/run.sh bench` runs the rows benchmark; `tests/dom/apps/rows/index.html` runs the same file in a
  browser to compare.
