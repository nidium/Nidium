---
title: CSS
---

# CSS

How stylesheets get into a standard application, how the cascade works, which properties and values are
understood, and, more important, which of them change what is displayed. The short version: the parser and the
cascade are complete enough for the CSS of real applications (nesting, layers, `var()`, `calc()`, `oklch()`), but
what is drawn is the flexbox of Yoga with backgrounds, borders, shadows and text; many properties are computed and
then ignored. Layout and painting are detailed in [Layout and text](layout-and-text.md).

- [Where styles come from](#where-styles-come-from)
- [The cascade](#the-cascade)
- [Values](#values)
- [Properties](#properties)
- [Computed but not applied](#computed-but-not-applied)
- [At-rules](#at-rules)
- [getComputedStyle() and the CSSOM](#getcomputedstyle-and-the-cssom)
- [Media queries](#media-queries)
- [Pitfalls](#pitfalls)

## Where styles come from

- `<style>` elements, in the `<layout>` of the NML file or added by a script (`document.head.appendChild(style)`).
  The text of a `<style>` in `<layout>` is inside XML: `>` and `&` (nesting) are fine, a `<` isn't.
- `<link rel="stylesheet" href="app.css"/>`, read synchronously from a local file (relative to the directory of
  the application). Only `file:` URLs: a sheet on a server isn't loaded.
- `@import "other.css";` in a sheet, the same way (local files, 8 levels at most), with its media and
  `supports()` conditions and `layer()`.
- `document.adoptedStyleSheets` with constructed sheets (`new CSSStyleSheet()`, `replaceSync()`).
- The `style` attribute, and `element.style` (a `CSSStyleDeclaration`: `cssText`, `setProperty(name, value,
  priority)`, `getPropertyValue()`, `removeProperty()`, and a camelCase property for every property:
  `el.style.backgroundColor`, `el.style.cssFloat`). Declarations are kept as written: `el.style.margin = "4px"`
  reads back `"4px"`, it isn't split in four.
- The default stylesheet of HTML (`display: block` for `div`, `p`, `h1`..., margins of `body`, `p`, headings and
  lists, `b` bold, `a` underlined, the look of form controls, `:focus-visible` outline...).

Adding, removing or changing a `<style>` or a `<link>` makes every style of the document computed again: build the
sheets once, at start, and change classes afterwards.

## The cascade

- Origins (the default sheet, then the author's), `!important` (which reverses them), cascade layers (`@layer`,
  named and anonymous, `layer()` on `@import`), specificity, then the order of the rules.
- The `style` attribute wins over the rules, `!important` in it too.
- Inheritance as in CSS (color, fonts, text properties, `visibility`, `cursor`, custom properties...), and the
  keywords `inherit`, `initial`, `unset`, `revert`, `revert-layer`, `all`.
- Custom properties (`--name: value`) and `var(--name, fallback)`, in any value, inherited unless `@property`
  says otherwise (`@property` and its `initial-value` are applied).
- Nesting: rules inside rules, with or without `&`.

Computed styles are shared objects: elements that match the same rules, with the same `style` attribute, under
parents that give them the same inherited values, share one style. This is what makes thousands of similar
elements cheap (see [Performance of the DOM](performance.md)).

## Values

- **Lengths**: `px`, `em`, `rem`, `%`, `vw`, `vh`, `vmin`, `vmax` (and the `s`/`l`/`d` variants, `vi`, `vb`), `pt`,
  `pc`, `in`, `cm`, `mm`, `q`, `lh`, `rlh`; `ex` and `ch` are half the font size, `ic` and `cap` the font size.
- **Math**: `calc()`, `min()`, `max()`, `clamp()`, nested, computed to pixels when they only have absolute or
  font relative lengths (`calc(10px * 3)` is `30px`). One that mixes percentages and pixels
  (`calc(100% - 20px)`, `min(50%, 120px)`) stays as it is, **and the layout ignores it** (the box keeps
  `auto`): use flexbox (`flex: 1`, margins, `gap`) instead, or compute the value in JS.
- **Colors**: `#rgb`, `#rgba`, `#rrggbb`, `#rrggbbaa`, `rgb()`/`rgba()`, `hsl()`/`hsla()`, `hwb()`, `lab()`,
  `lch()`, `oklab()`, `oklch()`, `color()` (`srgb`, `srgb-linear`, `display-p3`), `color-mix(in <space>, ...)`,
  `light-dark()` (always the light one), the named colors, `transparent`, `currentcolor`, and the system colors
  (`canvas`, `canvastext`, `buttonface`, `field`, `highlight`, `accentcolor`...). Commas or spaces, alpha as a
  number or a percentage. Everything is computed to `rgb()`/`rgba()` (sRGB). Relative colors (`from`) aren't
  read.
- **Angles** (for gradients): `deg`, `grad`, `rad`, `turn`.
- **Images**: `url()`, `linear-gradient()`, `radial-gradient()`.

## Properties

What is applied, by area. Anything not in these lists isn't drawn (see the next section).

**Box and layout** (Yoga, see [Layout and text](layout-and-text.md#layout)):
`display` (`block`, `flex`, `inline`, `inline-block`, `inline-flex`, `none`, `contents`; `grid`, `table`,
`list-item`... are laid out as blocks), `position` (`static`, `relative`, `absolute`; `fixed` is `absolute`,
`sticky` is `static`), `top`, `right`, `bottom`, `left`, `inset`, `width`, `height`, `min-width`, `min-height`,
`max-width`, `max-height`, `aspect-ratio`, `box-sizing`, `margin` (and `auto` margins), `padding`, `border-width`,
`overflow` (`hidden` clips, `auto`/`scroll` scroll), `flex-direction`, `flex-wrap`, `flex-flow`, `flex`,
`flex-grow`, `flex-shrink`, `flex-basis`, `justify-content` (`space-evenly` too), `align-items`, `align-self`,
`align-content` (also on a block: it centers or ends its content vertically), `gap`, `row-gap`, `column-gap`,
`place-content`, the logical names (`margin-inline`, `padding-block-start`, `inline-size`...).

**Paint** (see [Layout and text](layout-and-text.md#paint)):
`background` and its longhands (`background-color`, `background-image`, `background-size`,
`background-position`, `background-repeat`, `background-origin`, `background-clip`), `border`, `border-color`,
`border-style` (any style but `none`/`hidden` is drawn solid), `border-radius` (one radius: the top left one is
used for the four corners, `%` too), `box-shadow` (several, `inset`, spread, blur), `backdrop-filter` (every function but `drop-shadow()` and `url()`), `outline`, `outline-offset`,
`opacity`, `visibility` (`hidden` hides the text and the background), `object-fit`, `object-position` (for
`<img>`, `<video>`), `cursor`.

**Text** (see [Layout and text](layout-and-text.md#text)):
`color`, `font` (shorthand), `font-family` (the whole list), `font-size` (lengths, keywords, `smaller`,
`larger`), `font-weight` (numbers, `bold`; `bolder` is 700 and `lighter` 300, not relative), `font-style`,
`line-height`, `letter-spacing`, `word-spacing`, `text-align` (`left`, `right`, `center`, `justify`, `start`,
`end`), `direction`, `white-space` (`normal`, `nowrap`, `pre`, `pre-wrap`, `pre-line`), `text-transform`,
`text-decoration` (`underline`, `overline`, `line-through`, with style and color; not the thickness),
`text-shadow`, `vertical-align` (`sub`, `super`, lengths on spans; `middle`, `top`, `bottom` on inline blocks),
`text-overflow: ellipsis` (with `white-space: nowrap` and a hidden overflow), `line-clamp` (and
`-webkit-line-clamp`), `caret-color` (text fields).

`cursor` takes `default`, `pointer`, `text`, `none`, `grab`, `grabbing`, `crosshair`, `col-resize`, `row-resize`,
`ew-resize`, `ns-resize`, `e-resize`, `w-resize`, `n-resize`, `s-resize` (`move` and `all-scroll` are `grab`,
`cell` is `crosshair`); a cursor image falls back to the keyword after it, anything else is `default`.

## Computed but not applied

These parse, cascade and show up in `getComputedStyle()`, but change nothing on screen:

- `transform`, `translate`, `rotate`, `scale`, `transform-origin`: move elements with `left`/`top` (and
  `position: relative` or `absolute`) instead.
- `transition`, `animation`, `@keyframes`: nothing is animated, and `transitionend`/`animationend` never fire.
  Animate with `requestAnimationFrame()` and `el.style` (see [Performance of the DOM](performance.md#animating)).
- `z-index`: boxes are drawn in the order of the document, later ones above. Put what must be on top last.
- `order`: items are laid out in the order of the document.
- `float`, `clear`, grids (`grid-template-*`...), tables (`border-collapse`, `border-spacing`, `table-layout`):
  laid out as blocks. A `display: table-row` is a row whose cells share its width.
- `filter`, `mix-blend-mode`, `isolation`, `clip-path`, `mask`.
- `pointer-events`: an element with `pointer-events: none` still gets the mouse.
- `user-select`, `resize`, `appearance`, `accent-color`, `will-change`, `zoom`, `content` (no `::before`/`::after`
  boxes), `quotes`, `list-style-*` (lists have no markers), `text-indent`, `word-break`, `overflow-wrap`,
  `hyphens`, `tab-size`, `writing-mode`, `font-variant`, `font-feature-settings`, `font-stretch`,
  `text-decoration-thickness`, `background-attachment`, `justify-items`, `justify-self`, `scroll-margin`,
  `scroll-padding`.
- One radius per corner: only `border-top-left-radius` is used, for all four.
- Border styles: `dashed`, `dotted`, `double`, `groove`... are drawn as `solid`.

## At-rules

| Rule | |
|---|---|
| `@media` | applied, evaluated again when the window is resized |
| `@supports` | applied (`selector()` too) |
| `@layer` | applied (blocks and statements) |
| `@import` | local files only |
| `@property` | applied (`inherits`, `initial-value`) |
| `@keyframes`, `@font-face` | kept as CSSOM objects, not used. Fonts are loaded with `document.loadFont()` (see [Layout and text](layout-and-text.md#fonts)) |
| `@container`, `@scope`, `@starting-style` | parsed, their rules are **ignored** |
| `@page`, `@counter-style`, `@font-feature-values`, `@view-transition`... | kept as text, ignored |

`CSS.supports("display: grid")` is true: it says the declaration parses, not that it's laid out.

## getComputedStyle() and the CSSOM

`getComputedStyle(element, pseudo)` returns a read-only `CSSStyleDeclaration` of computed values: colors as
`rgb()`, lengths in pixels when they can be known without the layout (`2em` is `32px`), and otherwise what the
style said: `auto`, `50%`, `calc(100% - 20px)`. It never gives the size of the box after the layout (there is no
`getBoundingClientRect()`; `clientWidth` and `clientHeight` give the size of the box of the last frame).

The CSSOM: `document.styleSheets`, `element.sheet` of a `<style>`/`<link>`, `CSSStyleSheet` (`cssRules`,
`insertRule()`, `deleteRule()`, `replaceSync()`, `replace()`, `disabled`, `media`), `CSSStyleRule`
(`selectorText`, `style`, nested `cssRules`), `CSSMediaRule`, `CSSSupportsRule`, `CSSImportRule`,
`CSSLayerBlockRule`, `CSSLayerStatementRule`, `CSSKeyframesRule`, `CSSFontFaceRule`, `CSSPropertyRule`,
`MediaList`, `StyleSheetList`. Changing a rule through them restyles the document like editing the sheet.

## Media queries

Features: `width`, `height`, `aspect-ratio` (and `min-`/`max-`, and the range syntax `(400px <= width < 800px)`),
`orientation`, `resolution` (the pixel ratio of the display: `2dppx` on Retina), `color`. Fixed answers:
`prefers-color-scheme: light`, `prefers-reduced-motion: no-preference`, `hover: hover`, `pointer: fine`,
`display-mode: standalone`, `color-gamut: srgb`. The media types `all` and `screen` match, `print` doesn't.

`matchMedia(query)` gives a `MediaQueryList` with `matches`, and fires `change` (or calls its `addListener()`
callbacks) when the window is resized across the query. A resize only recomputes the styles when the result of a
media query of the sheets changed or a style uses `vw`/`vh` lengths.

## Pitfalls

- `calc()` mixing `%` and `px` is ignored by the layout: `width: calc(100% - 20px)` gives `auto`. Use flex or
  margins.
- No `transform`, `transition`, `animation`, `z-index`, `order`, grid or float: the CSS parses, nothing happens.
  An application written for the web looks wrong without an error.
- Only the top left `border-radius` is used.
- `pointer-events: none` doesn't let the mouse through.
- `@container` and `@scope` blocks are silently ignored, `@font-face` too.
- `<link>` and `@import` only read local files.
- Adding a `<style>` element at run time recomputes every style: prefer classes.
- A `<style>` in `<layout>` is XML text: a `<` inside it (in a comment, a string) is a parse error of the NML file.
