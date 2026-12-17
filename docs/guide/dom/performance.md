---
title: Performance of the DOM
---

# Performance of the DOM

What a change to the document costs, seen from an application: how a frame applies the changes, which changes
are cheap (moving elements with inline styles, toggling a class few selectors use) and which recompute a lot
(stylesheets that change, `:has()`, structural pseudo-classes), with the numbers of the repository and a
benchmark against Chrome. The general frame model of nidium (when a frame runs, when the window is drawn) is in
[How nidium is designed](../concepts/architecture.md) and [Performance](../concepts/performance.md).

- [The frame, seen from the DOM](#the-frame-seen-from-the-dom)
- [What a change costs](#what-a-change-costs)
- [Animating](#animating)
- [Numbers](#numbers)
- [Rules of thumb](#rules-of-thumb)
- [Measuring](#measuring)

## The frame, seen from the DOM

Changes to the document aren't applied when they are made. Scripts change nodes, attributes and styles; the style
engine only notes what may now be styled differently. Then, once per frame:

1. The `requestAnimationFrame()` callbacks run.
2. `resize` fires if the window changed size.
3. **The changes are applied** (`Display.flush()`): each element the style engine queued gets its style computed
   again (each element once, whatever the number of changes); a style that comes out as the same shared object
   changes nothing, and children are only looked at when their parent's style changed. Then the boxes whose
   children changed get their canvases, in the order of the document, moved as little as possible. The
   paragraph of a run of text is only built again when what it's made of changed.
4. Yoga computes the layout; inline blocks are placed in their lines (the layout runs again, up to 4 times, when
   one moved); `scroll` events fire.
5. The window is drawn only if what it shows changed (on macOS with Metal, only the parts that changed).

Consequences:

- Making 1,000 changes in one task costs one style pass and one layout, not 1,000. There is no layout
  thrashing: reading `clientWidth` or `scrollHeight` never forces a layout, it gives the values of the last one.
- An application at rest costs nothing: no frame is drawn while nothing changes. A `requestAnimationFrame()` loop
  that never stops still runs its JS, the style pass and the layout at each refresh of the display: stop it
  when there is nothing to animate.
- `document.getFrameStats()` tells the frames that ran and the ones that were drawn.

## What a change costs

From cheapest to most expensive:

| Change | What is recomputed |
|---|---|
| A class that no selector uses, an attribute no selector reads | nothing |
| The `style` attribute with the same properties, other values (an animation) | that element, without the cascade; see [Animating](#animating) |
| A class or attribute that selectors only use on their subject (`.on`, `button.primary`) | the style of that element (and its children if what they inherit changed) |
| A class used on an ancestor in selectors (`.done .label`, `.dark *`) | the element and its subtree |
| A class used with `+` or `~` | the element and its following siblings |
| `:hover`, `:active`, `:focus` changing | as much as the selectors that use them need (a `.row:hover .x` restyles the row's subtree) |
| A node inserted or removed | the new nodes; and if any rule uses a structural pseudo-class (`:first-child`, `:nth-child()`, `:last-child`...) or a sibling combinator, the whole subtree of the parent |
| Any change of the tree while a rule uses `:has()` | every element of the document |
| A `<style>` or `<link>` added, removed or edited, a rule changed through the CSSOM | every element of the document, and the rules are indexed again |
| The window resized | nothing, unless a media query of the sheets changes its answer or a style uses `vw`/`vh`: then every style |

A computed style is shared by all the elements that match the same rules with the same `style` attribute under
parents that give the same inherited values: a list of 10,000 identical rows has a handful of styles, and each
row costs the creation of its canvases, not a cascade.

Text: changing a text node rebuilds the paragraph of its run (shaping by HarfBuzz) and nothing else. A long
article made of many paragraphs only rebuilds the ones that changed; one huge paragraph edited at each frame is
expensive. A new text style (another font size, color, weight) makes the paragraphs that use it again: this is
what made resizing the window expensive before media query results were remembered (421 paragraphs of 20,000
words: 32 ms per step of the resize then, 2 ms now, 6 ms when the lines break again).

## Animating

There are no CSS transitions nor animations: an animation is a `requestAnimationFrame()` loop that sets inline
styles. This path is optimized: when an element's `style` attribute keeps the same declarations with other values,
its new style is derived from the last one without matching rules nor cascading, and for some properties the
change goes straight to Yoga or to the canvas:

- **Cheapest**: `left`, `top`, `right`, `bottom`, `width`, `height`, `min-*`, `max-*` (lengths given to Yoga one
  by one), `opacity` (given to the canvas), `background-color`, `background-image`, `background-size`,
  `background-position`, `box-shadow`, `border-*-radius` (the box is only painted again).
- **Derived but applied as a whole**: other non-inherited longhands (`margin-left`, `padding-top`...).
- **Full recomputation** (about 55 µs per element: rules, cascade, a layout template, a paint): a shorthand
  (`background`, `margin`, `inset`, `border`), `var()`, an inherited property (`color`, `font-size`), `display`,
  `position`, borders and outlines, a property that an `!important` rule also sets, a class toggled at each
  frame, and any element that is inline, a span, or a replaced element (`<img>`, `<canvas>`, `<input>`).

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

Use longhands (`style.backgroundColor`, not `style.background`), set the same properties at each frame, keep the
animated elements `position: absolute` or `relative` blocks, and stop the loop when the animation ends. With this,
1,000 elements moved at each frame cost 4 ms of JS (33 ms when each one got a full style), and a page that only
does this runs 1,000 moving elements at 120 fps, 2,000 at 77 fps.

For thousands of small moving things (particles, charts, games), draw on one `<canvas>` instead: one element,
one layout node.

## Numbers

`tests/dom/apps/rows` creates, updates, swaps and removes rows of three `<span>` with the DOM API alone (the
operations of the usual framework benchmarks). Median of 5 runs, in nidium and in Chrome 159, on the same Apple
silicon Mac, December 2026. "script" is the time of the DOM calls, "frame" the time until the next frame was drawn,
which includes waiting for the display (60 Hz here: 16 ms at least).

| Operation | nidium script | nidium frame | Chrome script | Chrome frame |
|---|---|---|---|---|
| create 1,000 rows | 2.3 ms | 24 ms | 1.4 ms | 26 ms |
| replace 1,000 rows | 2.0 ms | 22 ms | 2.0 ms | 25 ms |
| append 1,000 rows to 1,000 | 1.7 ms | 20 ms | 1.0 ms | 25 ms |
| clear 1,000 rows | 0.5 ms | 16 ms | 0.8 ms | 15 ms |
| update every 10th row | 0.4 ms | 16 ms | 0.1 ms | 16 ms |
| select a row, swap two, remove one | 0.2 ms | 16 ms | under 0.1 ms | 17 ms |
| create 10,000 rows | 21 ms | 156 ms | 10 ms | 95 ms |

The first time is longer, as JavaScript isn't compiled yet: 4.4 ms for the first 1,000 rows.

Call by call, once compiled (nanoseconds, the best of 7 runs):

| Call | nidium | Chrome |
|---|---|---|
| `appendChild()` in the document | 57 | 40 |
| `setAttribute()` in the document | 37 | 35 |
| `getElementById()` | 16 | 20 |
| `dispatchEvent()`, 5 levels | 129 | 260 |
| `createElement()` | 161 | 90 |
| `textContent = …` | 111 | 60 |
| `classList.toggle()` | 191 | 80 |
| `style.left = …` | 146 | 45 |
| `querySelectorAll(".a")` in 200 elements | 1,600 | 350 |

The DOM of nidium is JavaScript, which the engine compiles: reading and moving nodes costs what it does in Chrome.
What is slower is what handles text, as the `style` attribute that is written again at each change, and what looks at
many elements, as `querySelectorAll()`. Several searches in the same part of the document cost less when nothing is
added or removed between them: search first, then change.

## Rules of thumb

- Write the stylesheets once, at start; change classes and inline styles afterwards. Never add `<style>`
  elements in a loop (a CSS-in-JS library that inserts rules as components mount restyles everything each time).
- Avoid `:has()` in an application whose tree changes often. Keep `:nth-child()`, `:first-child`,
  `:last-child` and `+`/`~` for small containers, or know that inserting in their parent restyles all its
  children.
- Prefer classes used on the element itself (`.item.selected`) over ancestor classes that restyle subtrees
  (`.selected .item`), for state that changes often.
- Animate `left`/`top`/`width`/`height`/`opacity` through `element.style` longhands, in
  `requestAnimationFrame()`, and stop when done.
- Batch changes in one task; don't wait for a frame between them.
- Read sizes after a frame (`requestAnimationFrame()`), and lay out with flexbox rather than with measured
  numbers.
- Long lists: thousands of rows are fine to create once (10,000 in under 300 ms to the frame); for more, or for
  lists that change constantly, show only what is visible, from `scroll` events, `scrollTop` and
  `clientHeight` (there is no `IntersectionObserver`).
- Run React and Vue with `NODE_ENV=production` when measuring (a Vite build is a production build already).
- Images are loaded once per URL and kept: reusing a URL is free.

## Measuring

- `performance.now()`, `console.time()`/`console.timeEnd()` around DOM calls give the script time.
- The frame: `requestAnimationFrame(() => setTimeout(done, 0))` after a change measures until the next frame
  ran (what the rows benchmark does).
- `document.getFrameStats()`: `frames` run, `drawn`, `partial` (drawn in part), `pixels` drawn: check that a
  screen at rest draws nothing.
- `tests/dom/run.sh bench` runs the rows benchmark; `tests/dom/apps/rows/index.html` runs the same file in a
  browser to compare.
