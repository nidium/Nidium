---
title: Performance of the DOM
---

# Performance of the DOM

What a change to the document costs, seen from an application: how a frame applies the changes, which changes
are cheap (inline styles, a class of the element) and which style a lot again (a class of an ancestor, a
stylesheet that changes), with numbers measured against Chrome. The general frame model of nidium (when a frame
runs, when the window is drawn) is in [How nidium is designed](../concepts/architecture.md) and
[Performance](../concepts/performance.md).

- [The frame, seen from the DOM](#the-frame-seen-from-the-dom)
- [What a change costs](#what-a-change-costs)
- [Animating](#animating)
- [Numbers](#numbers)
- [Rules of thumb](#rules-of-thumb)
- [Measuring](#measuring)

## The frame, seen from the DOM

Changes to the document aren't applied when they are made. Scripts change nodes, attributes and styles; each
change is told to the native node of its element, and the style engine (Stylo, the one of Firefox) notes what
may now be styled differently. Then, once per frame:

1. The `requestAnimationFrame()` callbacks run.
2. `resize` fires if the window changed size.
3. **The styles are computed**, for the elements that need it and no other, in native code. An element whose
   computed values are the ones it had keeps everything; for the others nidium reads what changed (a length,
   a color), and only does that part again: the layout of the box, what it paints, or its text. The
   paragraph of a text is only built again when what it's made of changed.
4. Yoga computes the layout; inline blocks are placed in their lines (the layout runs again, up to 4 times, when
   one moved); `scroll` events fire.
5. The window is drawn only if what it shows changed (on macOS with Metal, only the parts that changed).

No JavaScript runs in steps 3 to 5 for what is a box and a text. It does for what the DOM still draws itself:
text fields, images, the layers of a background, a box that scrolls.

Consequences:

- Making 1,000 changes in one task costs one style pass and one layout, not 1,000. There is no layout
  thrashing: reading `clientWidth` or `scrollHeight` never forces a layout, it gives the values of the last one.
- An application at rest costs nothing: no frame is drawn while nothing changes. A `requestAnimationFrame()` loop
  that never stops still runs its JS, the style pass and the layout at each refresh of the display: stop it
  when there is nothing to animate.
- `document.getFrameStats()` tells the frames that ran and the ones that were drawn.

## What a change costs

Measured in a document of 5,000 rows of two elements (15,000 elements), from the change to the time the styles
are known again:

| Change | What is styled again | Time |
|---|---|---|
| A class or an attribute no selector reads | nothing | 0.1 ms |
| The `style` attribute of an element (`el.style.left = ...`) | that element: its cascade, without matching the rules | 0.4 ms |
| A class or attribute that selectors read on the element (`.row.on`) | that element, and its children if what they inherit changed | 0.5 ms |
| A row added at the end | the row | 0.5 to 1 ms |
| A class of a row, with a `.list:has(.on)` rule in the sheets | the row, and the element the `:has()` is about | 0.8 ms |
| A stylesheet added, removed, disabled, or whose text changed | what its rules can be about | 2 to 2.5 ms |
| A row added first, when a rule uses `+`, `~` or `:nth-child()` on the rows | every row after it, and what they have | 7 ms |
| A class that selectors read on an ancestor (`.dark .row`, on the body) | the subtree: here every element | 8 ms |
| The window resized | nothing, unless a media query of the sheets changes its answer or a style uses `vw`/`vh`: then every style | |

Chrome takes the same time for the class of an ancestor (7.7 ms) and for the stylesheets (2 to 3 ms), and less
for the row added first (0.2 ms: it only looks at the rows a rule can be about).

Elements that end up with the same computed values share one style, and what nidium makes of it: a list of
10,000 identical rows has a handful of styles, and each row costs its box, not a style.

Text: changing a text node rebuilds the paragraph of its run (shaping by HarfBuzz) and nothing else. A long
article made of many paragraphs only rebuilds the ones that changed; one huge paragraph edited at each frame is
expensive. A new text style (another font size, color, weight) makes the paragraphs that use it again. Resizing the
window makes none, unless a media query changes its answer: with 421 paragraphs of 20,000 words, a step of the
resize takes 2 ms, 6 ms when the lines break again.

## Animating

There are no CSS transitions nor animations: an animation is a `requestAnimationFrame()` loop that sets inline
styles. A `style` attribute that changes doesn't match the rules again, and nidium only reads the values that
changed:

- **Cheapest**: `left`, `top`, `right`, `bottom`, sizes, margins and paddings (the box is laid out, not painted),
  `opacity`, `background-color`, `box-shadow`, `border-radius` (painted, not laid out).
- **More**: an inherited property (`color`, `font-size`): the children are styled again, and a new text style
  makes the paragraphs again.
- **Structure**: `display`, `position`, or an inline element that becomes a block: the boxes of the parent are
  made again.

Shorthands and `var()` cost nothing more than longhands.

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

Keep the animated elements out of the flow (`position: absolute`), so that moving one lays out nothing else, and
stop the loop when the animation ends. The same page in nidium and in Chrome 159, each in its window on a 120 Hz
display, as the processor time of all their processes (a part of one core, see
[Performance](../concepts/performance.md#compared-with-a-browser)):

| | nidium | Chrome |
|---|---|---|
| 1,000 elements, one moves at each frame | 16 to 19%, 120 fps | 44 to 46%, 120 fps |
| 1,000 elements, all move at each frame | 58 to 64%, 120 fps (0.4 ms of script per frame) | 57 to 60%, 120 fps (0.15 ms) |
| 5,000 elements, all move | 100%: a frame takes about 17 ms, 58 fps (1.5 ms of script) | 117%, 120 fps (0.35 ms) |

A few things that move, in a document that otherwise stays as it is, cost less than half what they do in a
browser. Thousands that move at each frame cost more: each is an element in JavaScript and a native node, and the
frame is made on one thread.

For thousands of small moving things (particles, charts, games), draw on one `<canvas>` instead: one element,
one layout node. Or make them nodes of a [display tree](../graphics/display.md), which are styled, laid
out and painted the same way without the DOM: 5,000 that move take 1.3 ms of script per frame, and a frame of 14 ms.

## Numbers

`tests/dom/apps/rows` creates, updates, swaps and removes rows of three `<span>` with the DOM API alone (the
operations of the usual framework benchmarks). Median of 5 runs, in nidium and in Chrome 159, on the same Apple
silicon Mac, December 2026, each in its window on a 120 Hz display. "script" is the time of the DOM calls, "frame"
the time until the next frame was drawn, which includes waiting for the display (8.3 ms at most at 120 Hz).

| Operation | nidium script | nidium frame | Chrome script | Chrome frame |
|---|---|---|---|---|
| create 1,000 rows | 3.5 ms | 18.5 ms | 1.2 ms | 17 ms |
| replace 1,000 rows | 3.5 ms | 16 ms | 1.6 ms | 14 ms |
| append 1,000 rows to 1,000 | 2.6 ms | 13 ms | 1.1 ms | 16 ms |
| clear 1,000 rows | 0.7 ms | 7 ms | 0.7 ms | 8.4 ms |
| update every 10th row | 0.3 ms | 8.5 ms | 0.1 ms | 9.3 ms |
| select a row, swap two, remove one | 0.1 ms | 7 to 8 ms | under 0.1 ms | 9 to 10 ms |
| create 10,000 rows | 27 ms | 126 ms | 11 ms | 96 ms |

The first time is longer, as JavaScript isn't compiled yet.

Call by call, once compiled (nanoseconds, the best of 7 runs):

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
| `querySelectorAll(".a")` in 200 elements | 1,600 | 350 |

The DOM of nidium is JavaScript, which the engine compiles: reading nodes costs what it does in Chrome. What changes
the document costs more, as each element also has a native node, which is what nidium styles, lays out and paints
without JavaScript. `querySelectorAll()` looks at each element. Several searches in the same part of the document cost
less when nothing is added or removed between them: search first, then change.

## Rules of thumb

- Write the stylesheets once, at start; change classes and inline styles afterwards. A sheet that comes, goes
  or changes costs what its rules can be about, which is a walk of the document (2 ms for 15,000 elements):
  fine when a component mounts, not at each frame.
- Keep `:nth-child()`, `+` and `~` for small containers, or add at the end of the big ones: a node that comes
  before others makes them all styled again. `:has()` on a parent (`.list:has(.on)`) costs little: what it depends on is followed.
- Prefer classes used on the element itself (`.item.selected`) over ancestor classes that restyle subtrees
  (`.selected .item`), for state that changes often.
- Animate through `element.style`, in `requestAnimationFrame()`, and stop when done.
- Batch changes in one task; don't wait for a frame between them.
- Read sizes after a frame (`requestAnimationFrame()`), and lay out with flexbox rather than with measured
  numbers.
- Long lists: thousands of rows are fine to create once (10,000 in under 300 ms to the frame); for more, or for
  lists that change constantly, show only what is visible, from `scroll` events, `scrollTop` and
  `clientHeight` (there is no `IntersectionObserver`). Rows that are out of sight cost little per frame: nidium
  doesn't go through the elements of a row when all the row draws is out of what the list shows. A list of
  3,000 rows of ten elements each takes 2.4 ms per frame while it scrolls, and 1.5 ms when something else
  on the page is animated (Apple M5 Max).
- Run React and Vue with `NODE_ENV=production` when measuring (a Vite build is a production build already).
- Images are loaded once per URL and kept: reusing a URL is free. A picture is decoded in the background before its
  `load` event, and its texture is part of what `window.cacheBudget` limits: a page with a thousand pictures has textures for
  the ones it showed lately. The same `<svg>` markup is one picture too, however many elements have it.

## Measuring

- `performance.now()`, `console.time()`/`console.timeEnd()` around DOM calls give the script time.
- The frame: `requestAnimationFrame(() => setTimeout(done, 0))` after a change measures until the next frame
  ran (what the rows benchmark does).
- `document.getFrameStats()`: `frames` run, `drawn`, `partial` (drawn in part), `pixels` drawn: check that a
  screen at rest draws nothing.
- `tests/dom/run.sh bench` runs the rows benchmark; `tests/dom/apps/rows/index.html` runs the same file in a
  browser to compare.
