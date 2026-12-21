---
title: CSS properties
description: "The properties of CSS that change what is displayed, and the ones that don't yet."
classes: none
---

# CSS properties

The properties of CSS that change what is displayed, and the ones that don't yet. Any other one is read, inherited and given by `getComputedStyle()`, and does nothing: the last section has the ones an application may miss.

How styles are written, and where they come from, is in the [CSS guide](../../guide/dom/css.md).

## Box and layout

Everything is laid out with flexbox: see [Layout and text](../../guide/dom/layout-and-text.md#layout).

| Property | Values |
|---|---|
| `display` | `block`, `flex`, `inline`, `inline-block`, `inline-flex`, `none`, `contents`. The others are laid out as `block` |
| `position` | `static`, `relative`, `absolute`. `fixed` is `absolute`, `sticky` is `relative` |
| `top`, `right`, `bottom`, `left`, `inset` | lengths, percentages |
| `width`, `height`, and their `min-` and `max-` | lengths, percentages, `auto` |
| `aspect-ratio`, `box-sizing` | as in CSS |
| `margin`, `padding`, `border-width` | lengths, percentages for the first two. An `auto` margin takes the space that is left |
| `overflow` | `hidden` clips, `auto` and `scroll` scroll |
| `flex`, `flex-direction`, `flex-wrap`, `flex-flow`, `flex-grow`, `flex-shrink`, `flex-basis` | as in CSS |
| `justify-content` | `space-evenly` too |
| `align-items`, `align-self`, `align-content`, `place-content` | `align-content` also works on a block: `center` puts what it has in its middle |
| `gap`, `row-gap`, `column-gap` | lengths, percentages |

The logical names work too: `margin-inline`, `padding-block-start`, `inline-size`...

## Background and borders

| Property | Values |
|---|---|
| `background-color` | a color |
| `background-image` | `linear-gradient()`, `radial-gradient()`, `url()`, as many as needed |
| `background-size`, `background-position`, `background-repeat`, `background-origin`, `background-clip` | as in CSS |
| `border`, `border-color`, `border-style` | any style but `none` is drawn `solid` |
| `border-radius` | one radius for the four corners: the one of the top left |
| `box-shadow` | several, with a blur, a spread, `inset` |
| `outline`, `outline-offset` | as in CSS |
| `backdrop-filter` | `blur()`, `brightness()`, `saturate()`... but not `drop-shadow()` nor `url()` |

## Visibility

| Property | Values |
|---|---|
| `opacity` | from 0 to 1 |
| `visibility` | `hidden` hides the text and the background |
| `object-fit`, `object-position` | for `<img>` and `<video>` |

## Text

| Property | Values |
|---|---|
| `color` | a color |
| `font-family` | a list: the fonts of `document.loadFont()`, the ones of the system, `system-ui`, `monospace`... |
| `font-size` | lengths, `smaller`, `larger`, `medium`... |
| `font-weight` | numbers, `bold`. `bolder` is 700, `lighter` is 300 |
| `font-style`, `font` | as in CSS |
| `line-height`, `letter-spacing`, `word-spacing` | as in CSS |
| `text-align` | `start`, `end`, `left`, `right`, `center`, `justify` |
| `direction` | `ltr`, `rtl` |
| `white-space` | `normal`, `nowrap`, `pre`, `pre-wrap`, `pre-line` |
| `text-transform` | `uppercase`, `lowercase`, `capitalize` |
| `text-decoration` | `underline`, `overline`, `line-through`, with a style and a color |
| `text-shadow` | as in CSS |
| `text-overflow` | `ellipsis`, with `white-space: nowrap` and a hidden overflow |
| `line-clamp`, `-webkit-line-clamp` | a number of lines. From a script, use `style.webkitLineClamp` |
| `vertical-align` | `sub`, `super` and lengths for a text. `middle`, `top`, `bottom` for an inline block |

## Interaction

| Property | Values |
|---|---|
| `cursor` | `default`, `pointer`, `text`, `none`, `grab`, `grabbing`, `crosshair`, and the arrows that resize (`col-resize`, `ew-resize`...). `move` is `grab`, `cell` is `crosshair`, and any other name (`not-allowed`, `help`, `wait`...) is the arrow |
| `touch-action` | `none`, `pan-x`, `pan-y`: what a finger can scroll. See [Fingers](../../guide/dom/nodes-and-events.md#fingers) |
| `caret-color` | the caret of a text field |
| `app-region` | `drag` moves the window, `no-drag` doesn't. For a window [without title bar](../../guide/graphics/window.md) |

## Without effect

| Property | Instead |
|---|---|
| `transform`, `translate`, `rotate`, `scale` | `left` and `top`, with a `position` |
| `transition`, `animation` | `requestAnimationFrame()` and `element.style`: see [Animating](../../guide/dom/performance.md#animating) |
| `z-index`, `order` | the order of the document: what comes last is above |
| `grid`, `float`, tables | flexbox |
| `filter`, `mix-blend-mode`, `mask`, `clip-path` | a `<canvas>` |
| `pointer-events` | a test in the listener: the element still gets the mouse |
| `content` | an element: `::before` and `::after` have no box |
| `list-style` | a text in the item |
| `user-select`, `appearance`, `accent-color`, `resize` | the controls look as their CSS says |
| `text-indent`, `word-break`, `hyphens`, `tab-size`, `writing-mode`, `font-variant`, `font-feature-settings` | |
| `will-change`, `isolation`, `zoom`, `scroll-behavior`, `scroll-snap-type` | |
