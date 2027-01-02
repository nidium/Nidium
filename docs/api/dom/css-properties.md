---
title: CSS properties
description: "The CSS properties that change what is displayed, and those that have no effect yet."
classes: none
---

# CSS properties

The CSS properties that change what is displayed, and those that have no effect yet. Any other property is parsed, inherited and returned by `getComputedStyle()`, but does nothing. The last section lists those an application may miss.

To learn how to write and load styles, see the [CSS guide](../../guide/dom/css.md).

## Box and layout

Everything is laid out with flexbox: see [Layout and text](../../guide/dom/layout-and-text.md#layout).

| Property | Values |
|---|---|
| `display` | `block`, `flex`, `inline`, `inline-block`, `inline-flex`, `none`, `contents`. Other values are laid out as `block` |
| `position` | `static`, `relative`, `absolute`. `fixed` is `absolute`, `sticky` is `relative` |
| `top`, `right`, `bottom`, `left`, `inset` | lengths, percentages |
| `width`, `height`, and their `min-` and `max-` variants | lengths, percentages, `auto` |
| `aspect-ratio`, `box-sizing` | as in CSS |
| `margin`, `padding`, `border-width` | lengths, percentages for the first two. An `auto` margin takes the remaining space |
| `overflow` | `hidden` clips, `auto` and `scroll` scroll |
| `flex`, `flex-direction`, `flex-wrap`, `flex-flow`, `flex-grow`, `flex-shrink`, `flex-basis` | as in CSS |
| `order` | as in CSS, for the items of a flex container. The items with a higher `order` are also drawn above |
| `justify-content` | as in CSS, including `space-evenly` |
| `align-items`, `align-self`, `align-content`, `place-content` | `align-content` also works on a block: `center` centers its content vertically |
| `gap`, `row-gap`, `column-gap` | lengths, percentages |

The logical names work too: `margin-inline`, `padding-block-start`, `inline-size`...

## Background and borders

| Property | Values |
|---|---|
| `background-color` | a color |
| `background-image` | `linear-gradient()`, `radial-gradient()`, `conic-gradient()` and their `repeating-` variants, `url()`, as many as needed |
| `background-size`, `background-position`, `background-repeat`, `background-origin`, `background-clip` | as in CSS |
| `border`, `border-color`, `border-style` | `solid`, `dashed` and `dotted`. Any other style but `none` is drawn `solid` |
| `border-radius` | as in CSS: one or two radii per corner |
| `box-shadow` | several shadows, with a blur, a spread, `inset` |
| `outline`, `outline-offset` | as in CSS |
| `backdrop-filter` | `blur()`, `brightness()`, `saturate()`... but not `drop-shadow()` or `url()`. Also `liquid-glass()`, one of the [effects of nidium](../../guide/graphics/effects.md) |

## Visibility

| Property | Values |
|---|---|
| `opacity` | from 0 to 1 |
| `visibility` | `hidden` hides the text and the background |
| `object-fit`, `object-position` | for `<img>` and `<video>` |

## Transforms

| Property | Values |
|---|---|
| `transform` | `translate()`, `scale()`, `rotate()`, `skew()`, `matrix()` and their variants. 3D functions are drawn flat, without perspective |
| `translate`, `rotate`, `scale` | as in CSS, applied before `transform` |
| `transform-origin` | lengths, percentages, `left`, `center`... Default: the middle of the box |
| `will-change` | `transform`: the element is drawn from a texture while it moves, or while an element around it does. For [the pages of a board](../../guide/concepts/performance.md#a-board-that-pans-and-zooms). Other names have no effect |

They have no effect on inline text (a `<span>`): use `display: inline-block`. See [Transforms](../../guide/dom/css.md#transforms).

## Transitions

| Property | Values |
|---|---|
| `transition-property` | names of properties, `all`, `none` |
| `transition-duration`, `transition-delay` | `200ms`, `0.2s` |
| `transition-timing-function` | `linear`, `ease`, `ease-in`, `ease-out`, `ease-in-out`, `cubic-bezier()`, `steps()` |
| `transition` | the shorthand. Several transitions are separated by commas |

The element receives the [events of its transitions](event.md#transitionevent). See [Animating](../../guide/dom/performance.md#animating).

## Animations

| Property | Values |
|---|---|
| `animation-name` | names of `@keyframes`, `none` |
| `animation-duration`, `animation-delay` | `200ms`, `0.2s`. A negative delay starts in the middle |
| `animation-timing-function` | as for a transition. It applies from one keyframe to the next |
| `animation-iteration-count` | a number, `infinite` |
| `animation-direction` | `normal`, `reverse`, `alternate`, `alternate-reverse` |
| `animation-fill-mode` | `none`, `forwards`, `backwards`, `both` |
| `animation-play-state` | `running`, `paused` |
| `animation` | the shorthand. Several animations are separated by commas: for the same property, the last one wins |

The element receives the [events of its animations](event.md#animationevent). See [Animations](../../guide/dom/css.md#animations).

## Text

| Property | Values |
|---|---|
| `color` | a color |
| `font-family` | a list: fonts of `@font-face` or `document.loadFont()`, system fonts, `system-ui`, `monospace`... |
| `font-size` | lengths, `smaller`, `larger`, `medium`... |
| `font-weight` | numbers, `bold`. `bolder` is 700, `lighter` is 300 |
| `font-style`, `font` | as in CSS |
| `line-height`, `letter-spacing`, `word-spacing` | as in CSS |
| `font-variant-ligatures` | as in CSS. `none` keeps `=>` or `!=` as they are written, with a font that has ligatures for programming |
| `font-feature-settings` | as in CSS: the OpenType features of the font (`"tnum"`, `"ss01"`, `"liga" 0`) |
| `text-align` | `start`, `end`, `left`, `right`, `center`, `justify` |
| `direction` | `ltr`, `rtl` |
| `white-space` | `normal`, `nowrap`, `pre`, `pre-wrap`, `pre-line` |
| `overflow-wrap`, `word-wrap` | `normal`, `anywhere`, `break-word`: whether a word longer than its line is broken |
| `word-break` | `normal`, `break-all` |
| `text-transform` | `uppercase`, `lowercase`, `capitalize` |
| `text-decoration` | `underline`, `overline`, `line-through`, with a style and a color |
| `text-shadow` | as in CSS |
| `text-overflow` | `ellipsis`, with `white-space: nowrap` and a hidden overflow |
| `line-clamp`, `-webkit-line-clamp` | a number of lines |
| `vertical-align` | `sub`, `super` and lengths for text. `middle`, `top`, `bottom` for an inline block |

## Interaction

| Property | Values |
|---|---|
| `cursor` | `default`, `pointer`, `text`, `none`, `grab`, `grabbing`, `crosshair`, and the resize arrows (`col-resize`, `ew-resize`...). `move` shows `grab`, `cell` shows `crosshair`, and any other name (`not-allowed`, `help`, `wait`...) shows the arrow |
| `touch-action` | `none`, `pan-x`, `pan-y`: the directions a finger can scroll. See [Fingers](../../guide/dom/nodes-and-events.md#fingers) |
| `pointer-events` | `none`: the mouse, the wheel and the fingers go through the element, to what is under it. Inherited: a descendant that says `auto` gets them. The other values, for SVG, have no effect |
| `caret-color` | the color of the caret in a text field |
| `app-region` | `drag` moves the window, `no-drag` doesn't. For a window [without title bar](../../guide/graphics/window.md) |

## Scrolling and long lists

| Property | Values |
|---|---|
| `content-visibility` | `visible`, on a list or on a row: its content is always built, even far out of view. By default, [a long list](../../guide/dom/performance.md#long-lists) only builds the rows near the view. `auto` and `hidden` have no effect |
| `overscroll-behavior`, `-x`, `-y` | What a box does at the ends of what it scrolls: `auto` (the box around it scrolls, or it bounces), `contain` (it bounces, the box around it never scrolls), `none` (neither). On the root element or the body, it's for the window |
| `overflow-anchor` | `none`, on a box that scrolls: it [doesn't follow](../../guide/dom/layout-and-text.md#scrolling) what changes above the content in view. On an element inside: this element isn't the one kept in place. Default: `auto` |

## Without effect

| Property | Instead |
|---|---|
| `perspective`, `transform-style`, `backface-visibility` | nothing: there is no 3D |
| `z-index` | the document order, or `order` in a flex container: later elements are drawn above |
| `grid`, `float`, tables | flexbox |
| `filter`, `mix-blend-mode`, `mask`, `clip-path` | a `<canvas>` |
| `content` | an element: `::before` and `::after` have no box |
| `list-style` | a text in the item |
| `user-select`, `appearance`, `accent-color`, `resize` | style the controls with other CSS properties |
| `text-indent`, `hyphens`, `tab-size`, `writing-mode`, `font-variant` (but its ligatures) | |
| `isolation`, `zoom`, `scroll-behavior`, `scroll-snap-type` | |
