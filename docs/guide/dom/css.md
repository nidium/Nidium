---
title: CSS
---

# CSS

How an application is styled. Stylesheets work as on the web: the cascade, variables, nesting, layers, media queries.
What is drawn has limits: the layout is flexbox only, and nothing is animated nor transformed by CSS. Every property
that is applied is in the [reference](../../api/dom/css-properties.md).

- [Adding styles](#adding-styles)
- [What works](#what-works)
- [What doesn't](#what-doesnt)
- [Sizes](#sizes)
- [Colors](#colors)
- [Media queries](#media-queries)
- [Changing styles from a script](#changing-styles-from-a-script)
- [Pitfalls](#pitfalls)

## Adding styles

In the `<layout>` of the application, in a `<style>` or a file:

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

The files are the ones of the application: a stylesheet on a server isn't loaded, and neither is an `@import` of one.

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
- Variables, with their fallback, and `@property`.
- Nested rules, `@media`, `@supports`.
- The [selectors](../../api/dom/selectors.md) of today, `:has()` and `:is()` included.

## What doesn't

These are read without an error, and do nothing:

| Not applied | Instead |
|---|---|
| `grid`, `float` | flexbox |
| `transform` | `left` and `top`, with `position: relative` |
| `transition`, `animation`, `@keyframes` | `requestAnimationFrame()`: see [Animating](performance.md#animating) |
| `z-index` | the order of the document: what comes last is above |
| `::before`, `::after` | an element |
| `pointer-events` | a test in the listener |
| `@font-face` | `document.loadFont()`: see [Fonts](layout-and-text.md#fonts) |
| `@container`, `@scope` | classes |

`CSS.supports("display: grid")` is true all the same: it says that the declaration is understood.

The rest of the list is in [CSS properties](../../api/dom/css-properties.md#without-effect).

## Sizes

All the units of CSS work: `px`, `em`, `rem`, `%`, `vw`, `vh`... with `calc()`, `min()`, `max()` and `clamp()`.

**The layout can't mix percentages and pixels.** `width: calc(100% - 200px)` is ignored, and the box keeps `auto`. Let
flexbox take what is left:

```css
.sidebar { width: 200px; }
.content { flex: 1; }
```

## Colors

Any notation: `#3fbdb9`, `rgb()`, `hsl()`, `oklch()`, `color-mix()`, names, `currentcolor`, and the ones of the system
(`canvas`, `highlight`, `accentcolor`...), relative colors (`rgb(from var(--accent) r g b / 50%)`). An alpha comes
last, also in `#rrggbbaa`. A color of a wider space than the display (`color(display-p3 …)`) is drawn as the closest
sRGB color.

`light-dark()` gives its second color when the element's `color-scheme` allows `dark` (`color-scheme: light dark` on
the root) and the system is dark, its first color otherwise, as in browsers. A theme the application chooses itself
can also be a class on the root element:

```css
:root { --bg: white; --text: #222; }
:root.dark { --bg: #14181a; --text: #eee; }
body { background: var(--bg); color: var(--text); }
```

## Media queries

They are evaluated again when the window is resized, and when the system switches between light and dark:

```css
@media (width < 600px) {
    .sidebar { display: none; }
}
```

A query can ask for `width`, `height`, `aspect-ratio`, `orientation` and `resolution` (`2dppx` on a Retina display).
On a desktop `hover` is `hover` and `pointer` is `fine`; on a phone they are `none` and `coarse`.
`prefers-reduced-motion` is always `no-preference`.
`prefers-color-scheme` is the appearance of the system (`window.colorScheme`), and follows it when it changes. The
system colors (`Canvas`, `Field`, the fields drawn by default) are dark only on an element whose `color-scheme` says
it can be (`color-scheme: light dark`, on `:root` for the whole page), as in browsers. The
media is `screen`.

From a script, use [`matchMedia()`](../../api/dom/mediaquerylist.md).

## The edges of the screen

On a phone the system covers parts of the window: the status bar, the camera, the bar to go home.
`env(safe-area-inset-top)`, `-right`, `-bottom` and `-left` give their sizes, and change when the phone is turned.
They are `0` on a desktop. A script reads the same values in
[`window.safeAreaInsets`](../../api/window.md#safeareainsets), and is told when they change by the
`safeareachange` event.

```css
body {
    padding: env(safe-area-inset-top) env(safe-area-inset-right)
             env(safe-area-inset-bottom) env(safe-area-inset-left);
}
```

While the keyboard of a phone is shown, the window is the part above it: `innerHeight` is smaller, `resize`
is fired, and `env(safe-area-inset-bottom)` is `0` (the keyboard covers the bar to go home). What is laid out
at the bottom of the window, as the field of a chat, is then right above the keyboard, and moves with it
while it comes and goes (a layout at each frame: [`window.keyboardResize`](../../api/window.md#keyboardresize)
`= "once"` changes the window once instead). The field that has the focus is scrolled into view, in the boxes
that scroll around it and in the window.

## Changing styles from a script

```js
panel.classList.add("open");                           // a change of state: a class
ball.style.left = `${x}px`;                            // a value that moves: the style of the element
document.documentElement.style.setProperty("--accent", "tomato");
```

Elements that match the same rules share their style, which is what makes thousands of them cheap. So prefer classes,
and keep `element.style` for what is different for each element, or changes at each frame.

A stylesheet that is added, removed, disabled, or whose text changes, only styles what its rules are about.
A sheet is its text, parsed once by nidium: there are no rule objects (`sheet.cssRules`, `insertRule()`). A
library that writes its rules one by one in a sheet (some CSS-in-JS ones do) needs its mode that writes the
text of a `<style>` instead.

`getComputedStyle()` gives what the CSS says, not the size of the box: a width of `50%` is `"50%"`. Use
[`clientWidth`](../../api/dom/element.md#clientwidth) for the size.

See [`CSSStyleDeclaration`](../../api/dom/cssstyledeclaration.md) and [`CSSStyleSheet`](../../api/dom/cssstylesheet.md).

## Pitfalls

- A page made for a browser can look wrong without any error: look for what is [not applied](#what-doesnt).
- Only the first radius of `border-radius` is used, for the four corners.
- `dashed` and `dotted` borders are drawn `solid`.
- A `<style>` in the `<layout>` is in an XML file: write `&lt;` for a `<`, as in `(width &lt; 600px)`, or put it in a
  `.css` file.
