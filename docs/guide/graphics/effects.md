---
title: Built-in effects
description: "The effects nidium has for what is behind an element or a canvas, such as liquid glass: in backdrop-filter and in BackgroundEffect"
---

# Built-in effects

nidium has effects for what is **behind** an element or a canvas. Each one is a function you write next to the ones
of CSS (`blur()`, `saturate()`...), in the same two places:

```css
/* On any element. Not standard: browsers ignore the declaration */
.card {
    border-radius: 36px;
    backdrop-filter: blur(1px) saturate(150%) liquid-glass();
}
```

```js
// On a canvas, or as the effect of a BoxStyle
canvas.backgroundEffect = new BackgroundEffect({
    filter: "blur(1px) saturate(150%) liquid-glass(depth 60px)", radius: 36
});
```

- Parameters are written `name value`, separated by commas, in any order. All of them are optional, and none can be
  negative.
- The functions of CSS are applied first, wherever they're written: an effect reads what they give. With several
  built-in effects, only the last one is drawn.
- The effect has the size and the corners of the element (`border-radius`), or of the canvas and the `radius` and
  `spread` of its `BackgroundEffect`.
- `CSS.supports("backdrop-filter", "liquid-glass()")` tells whether an effect exists.

## liquid-glass()

A thick piece of glass, flat in the middle and round on its rim. The rim bends what is under it, separates its colors
a little, and catches the light from the top left.

| Parameter | Default | |
|---|---|---|
| `depth` | `48px` | How thick the glass is: how far the rim bends what is under it. |
| `bevel` | `30px` | How wide the round rim is. |
| `dispersion` | `0.35` | How much the colors separate on the rim. A number or a percentage. |
| `shine` | `1` | The light on the edge. A number or a percentage, `0` for none. |

The glass is clear: add a `blur()` to frost it, and a translucent `background` to tint it.

## Animating them

In CSS, transitions and animations change the parameters, from or to `none` as well:

```css
.card { backdrop-filter: blur(1px) liquid-glass(); transition: backdrop-filter 0.3s }
.card:hover { backdrop-filter: blur(1px) liquid-glass(depth 80px, shine 1.5) }
```

With a `BackgroundEffect`, the parameters are its uniforms:

```js
canvas.backgroundEffect.setUniform("depth", 80);        // points
```

As long as nothing moves under the glass and its `blur()` stays the same, changing the parameters doesn't compute the
blur again ([what effects cost](canvas.md#what-it-costs)).

To write your own, give a [shader](canvas.md#shaders) to a `BackgroundEffect`.
