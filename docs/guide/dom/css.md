---
title: CSS
---

# CSS

This page is about styling your application. Stylesheets work as on the web: the cascade, variables, nesting, layers,
media queries, transforms, transitions and animations. There is a limit, though: layout is flexbox only. Every property that is applied is in the [reference](../../api/dom/css-properties.md).

- [Adding styles](#adding-styles)
- [What works](#what-works)
- [What doesn't](#what-doesnt)
- [Scoped styles](#scoped-styles)
- [Transforms](#transforms)
- [Transitions](#transitions)
- [Animations](#animations)
- [Sizes](#sizes)
- [Colors](#colors)
- [Media queries](#media-queries)
- [Changing styles from a script](#changing-styles-from-a-script)
- [Pitfalls](#pitfalls)

## Adding styles

Styles go in the `<layout>` of the application, in a `<style>` or a file:

```xml
<layout>
    <link rel="stylesheet" href="app.css"/>
    <style>
        .card { padding: 16px; border-radius: 8px; background: white; }
    </style>
    <div class="card">Hello</div>
</layout>
```

With Vite, import the file from a module, or write it in a Vue component: the plugin puts it in the layout.

Stylesheets have to be local files of your application: nidium doesn't load them from a server, not even through
`@import`.

## What works

```css
@layer base, app;

:root {
    --accent: #3fbdb9;
    --gap: 12px;
}

@layer app {
    .toolbar {
        display: flex;
        gap: var(--gap);
        padding: calc(var(--gap) / 2) var(--gap);

        button {
            border-radius: 6px;
            background: color-mix(in oklab, var(--accent), white 80%);

            &:hover { background: var(--accent); }
        }
    }
}
```

- The cascade: specificity, `!important`, `@layer`, inheritance, `inherit`, `initial`, `unset`, `revert`.
- Variables, with fallbacks, and `@property`.
- Nested rules, `@media`, `@supports`, `@scope`.
- Modern [selectors](../../api/dom/selectors.md), including `:has()` and `:is()`.

## What doesn't

These are parsed without an error, but do nothing:

| Not applied | Instead |
|---|---|
| `grid`, `float` | flexbox |
| `z-index` | the document order: later elements are drawn above |
| `::before`, `::after` | an element |
| `@container` | classes |

`CSS.supports("display: grid")` is still true: it only means that the declaration is understood.

The rest of the list is in [CSS properties](../../api/dom/css-properties.md#without-effect).

## Scoped styles

`@scope` keeps the rules of a component in it. `:scope` is its root:

```css
@scope (.card) {
    :scope { padding: 12px; }
    p { color: gray; }
}
```

- Only the `<p>` in a `.card` are gray. In a rule, `p` means `:scope p`: the root itself is only selected by `:scope`.
- `@scope (.card) to (.content)` stops at `.content`: neither it nor what it has gets the rules.
- When two scopes give the same property with the same specificity, the closest root wins.
- Always give the root: `@scope` alone, in a `<style>`, isn't about the parent of that `<style>`.

In a Vue component, `<style scoped>` does the same without `@scope`.

### Keeping the styles of the application out

To make a part of the document that the rules around don't reach, stop them at its children, and reset what it inherits:

```css
@scope (:root) to (.island > *) {
    /* the rules of the application */
    p { color: gray; }
    :scope.dark p { color: white; }
}

.island { all: initial; display: block; }

@scope (.island) {
    /* its own rules */
    p { color: teal; }
}
```

- Every stylesheet of the application has to be written this way: a rule out of the `@scope` still reaches the island.
- In `@scope (:root)`, write `:scope` for the root element: `:root`, `html` and `.dark p` (with the class on `<html>`)
  select nothing there. Leave `@font-face`, `@keyframes` and the `:root` rule of your variables out of it.
- Variables go through: `all: initial` doesn't reset them. The names of fonts and animations are shared too.

## Transforms

`transform` moves, scales and turns an element with everything in it, without changing the layout: the elements around
it stay where they are. `translate`, `rotate` and `scale` do the same as separate properties.

```css
.card:hover { transform: translateY(-4px) scale(1.02); }
.badge { rotate: -8deg; }
.dialog { position: absolute; left: 50%; top: 50%; transform: translate(-50%, -50%); }
```

- Text stays sharp when it's enlarged.
- The mouse finds an element where it's displayed, and `offsetX`/`offsetY` are relative to the element as if it wasn't
  transformed.
- An element with a transform is what its `position: absolute` children are placed from.
- A box that scrolls doesn't scroll further to reach what a transform moved out of it.
- `getComputedStyle(element).transform` returns the functions as they were written, with lengths in pixels, not a
  `matrix()`.

## Transitions

`transition` makes a property go to its new value over time, whatever changes it: a class, `:hover`, a script.

```css
.card { transition: transform 150ms ease-out, background-color 150ms; }
.card:hover { transform: translateY(-4px); background-color: #eef; }
```

- A change in the middle of a transition starts from the value on screen, without a jump.
- An element that was just added gets its first style at once. To make it appear with a transition, change its class
  in the next frame.
- A size only moves between two lengths: `auto` isn't one.

[Animating](performance.md#animating) says what each property costs.

## Animations

`@keyframes` describes the steps of an animation, and `animation` plays it. Unlike a transition, it starts by itself: when
the element is added, when it's displayed again, or when a class names the animation.

```css
@keyframes appear {
    from { opacity: 0; transform: translateY(20px); }
}
@keyframes spin {
    to { transform: rotate(360deg); }
}

.row     { animation: appear 200ms ease-out; }
.spinner { animation: spin 1s linear infinite; }
```

- Without a `from` or a `to`, the animation uses the values the element has.
- The values of the animation go away when it ends. To keep the last ones, add `forwards`.
- With a delay, the element shows its own values until the animation starts. To show the first ones instead, add
  `backwards`, or `both`.
- An `infinite` animation stops costing anything when it's scrolled out of view, as long as it only changes transforms,
  the opacity, colors or the background. The ones that change the layout (`width`, `left`) or a shadow keep running: pause
  them with `animation-play-state: paused`.

The element receives [events](../../api/dom/event.md#animationevent), such as `animationend`. To start an animation from
JavaScript, with values you compute, use [`element.animate()`](performance.md#animating).

## Sizes

All CSS units work: `px`, `em`, `rem`, `%`, `vw`, `vh`... with `calc()`, `min()`, `max()` and `clamp()`.

Percentages and pixels can be mixed in the layout: `width: calc(100% - 200px)`, and the same for heights, positions,
margins, paddings, gaps and `flex-basis`.

**`min()`, `max()` and `clamp()` can't have a percentage in the layout.** `width: min(100%, 600px)` is ignored, and the
box keeps `auto`. Use the limits instead: `width: 100%; max-width: 600px`.

To fill the remaining space, flexbox needs no computation:

```css
.sidebar { width: 200px; }
.content { flex: 1; }
```

## Colors

Any notation works: `#3fbdb9`, `rgb()`, `hsl()`, `oklch()`, `color-mix()`, names, `currentcolor`, system colors
(`canvas`, `highlight`, `accentcolor`...) and relative colors (`rgb(from var(--accent) r g b / 50%)`). Alpha comes
last, also in `#rrggbbaa`. A color from a wider space than the display (`color(display-p3 …)`) is drawn as the closest
sRGB color.

`light-dark()` uses its second color when the element's `color-scheme` allows `dark` (`color-scheme: light dark` on
the root) and the system is dark, and its first color otherwise, as in browsers. If your application chooses its own
theme, you can also use a class on the root element:

```css
:root { --bg: white; --text: #222; }
:root.dark { --bg: #14181a; --text: #eee; }
body { background: var(--bg); color: var(--text); }
```

## Media queries

Media queries are evaluated again when the window is resized, and when the system switches between light and dark:

```css
@media (width < 600px) {
    .sidebar { display: none; }
}
```

A query can test `width`, `height`, `aspect-ratio`, `orientation` and `resolution` (`2dppx` on a Retina display). On a
desktop `hover` is `hover` and `pointer` is `fine`; on a phone they are `none` and `coarse`. `prefers-reduced-motion`
is always `no-preference`. `prefers-color-scheme` is the system appearance (`window.colorScheme`), and follows its
changes. The system colors (`Canvas`, `Field`, the default look of text fields) are dark only on an element whose
`color-scheme` allows it (`color-scheme: light dark`, on `:root` for the whole page), as in browsers. The media type
is `screen`.

From a script, use [`matchMedia()`](../../api/dom/mediaquerylist.md).

## The edges of the screen

On a phone the system covers parts of the window: the status bar, the camera, the home bar.
`env(safe-area-inset-top)`, `-right`, `-bottom` and `-left` are the sizes of these areas, and change when the phone is
turned. They are `0` on a desktop. A script reads the same values in
[`window.safeAreaInsets`](../../api/window.md#safeareainsets), and the `safeareachange` event fires when they change.

```css
body {
    padding: env(safe-area-inset-top) env(safe-area-inset-right)
             env(safe-area-inset-bottom) env(safe-area-inset-left);
}
```

A desktop window without title bar has its own values, `env(titlebar-area-*)`: the room its buttons leave, see
[A window without title bar](../getting-started/first-application.md#a-window-without-title-bar).

While a phone's keyboard is shown, the window is the part above it: `innerHeight` is smaller, `resize` fires, and
`env(safe-area-inset-bottom)` is `0` (the keyboard covers the home bar). An element at the bottom of the window, such
as the text field of a chat, then sits right above the keyboard and moves with it as it opens and closes. This takes a
layout at each frame; [`window.keyboardResize`](../../api/window.md#keyboardresize) `= "once"` changes the window once
instead. The focused field is scrolled into view, in the scrolling boxes around it and in the window.

## Changing styles from a script

```js
panel.classList.add("open");                           // a change of state: a class
ball.style.left = `${x}px`;                            // a value that moves: the style of the element
document.documentElement.style.setProperty("--accent", "tomato");
```

Elements that match the same rules share one style, so having thousands of them is cheap. Prefer classes, and use
`element.style` only for values that differ from one element to the next or change at every frame.

When you add, remove, disable or edit a stylesheet, only the elements its rules can match are styled again. nidium
parses the text of a sheet once and keeps no rule objects (`sheet.cssRules`, `insertRule()`). If a library inserts its
rules one by one in a sheet (some CSS-in-JS libraries do), use its mode that writes the text of a `<style>` instead.

`getComputedStyle()` returns the CSS value, not the size of the box: a width of `50%` is `"50%"`. Use
[`clientWidth`](../../api/dom/element.md#clientwidth) for the size.

See [`CSSStyleDeclaration`](../../api/dom/cssstyledeclaration.md) and [`CSSStyleSheet`](../../api/dom/cssstylesheet.md).

## Pitfalls

- A page made for a browser can look wrong without any error: look for properties that are [not
  applied](#what-doesnt).
- Only the first radius of `border-radius` is used, for the four corners.
- `dashed` and `dotted` borders are drawn `solid`.
- A `<style>` in the `<layout>` is in an XML file. Write `&lt;` for a `<`, as in `(width &lt; 600px)`, or put it in a
  `.css` file.
