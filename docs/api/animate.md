---
title: Animate
description: "Animates the values a function sets: the properties of canvases, the style of elements, or the numbers and colors of your own objects"
group: Animation
---

# Animate

Animates the values a function sets. Write the end state, and nidium goes there over time. The guide has more examples:
[Animation](../guide/graphics/animation.md).

```js
const move = Animate(300, Animate.ease.outCubic, () => {
    canvas.left += 200;
    canvas.opacity = 0.5;
});

await move.finished;
```

## Function

### Animate()

```ts
Animate(block: (...objects: any[]) => void, ...objects: any[]): Animation
Animate(options: number | AnimateOptions, block: (...objects: any[]) => void, ...objects: any[]): Animation
Animate(options: number | AnimateOptions, ease: (time: number) => number, block: (...objects: any[]) => void, ...objects: any[]): Animation

interface AnimateOptions {
  /** Milliseconds, of one way. 250 by default, or the time a spring takes to stop */
  duration?: number
  /** One of Animate.ease, bezier(), steps(), spring(), or your own function. Animate.ease.inOut by default */
  ease?: (time: number) => number
  /** Milliseconds before it starts */
  delay?: number
  /** How many times it's played, or true for one that never ends */
  loop?: number | boolean
  /** Each time, it goes there and comes back */
  reverse?: boolean
  /** 2 is two times faster. 1 by default */
  speed?: number
}
```

Runs `block` once, immediately, and animates the values it sets. Returns an [`Animation`](animation.md).

- `options`: The duration in milliseconds, or an object with the settings
- `ease`: How the values go from one to the other
- `block`: Sets the values to go to. It isn't called again
- `objects`: Your own objects to animate, passed to `block`

**Canvases** need nothing more: any canvas `block` sets is animated, including in the functions it calls. These properties are animated, and the others are set at once:

- `left`, `top`, `right`, `bottom`
- `width`, `height`, and their `min` and `max`
- the margins, the paddings and the gaps
- `translateX`, `translateY`, `scale`, `scaleX`, `scaleY`, `rotation`, `originX`, `originY`
- `opacity`, `scrollLeft`, `scrollTop`

A canvas reads as if it was already at its end: after the example above, `canvas.opacity` is `0.5` at once, and only the display is in between. With `reverse`, it ends where it started, so it keeps the value it had.

**Elements** need nothing more either: what `block` writes in `element.style` is animated, from the displayed value to the one the new style gives. It works for every property CSS can animate, and `element.style` already has the final value. With `reverse`, the style is put back as it was before `block`. Classes, attributes and `setAttribute("style")` aren't animated.

```js
Animate(Animate.spring(), () => { panel.style.transform = "translateX(200px)"; });
```

**Your own objects** go after `block`, which gets them as arguments and must use those. Their numbers are animated, and so are texts made of a number and a unit (`"10px"`), read as a number in `block`. Colors written as `#rrggbb`, `#rgb`, `rgb()` or `rgba()` are animated too, but not color names. They change at each frame, before the `requestAnimationFrame()` callbacks.

```js
Animate(500, Animate.ease.outBack, (p) => { p.x += 100; }, player);
```

A value that can't be in between is set at once: a text, a value of a canvas that wasn't set before or that goes from points to a percentage, or `auto` in a style. So are the changes `block` makes after an `await`.

Animate a property again and the new animation starts from the displayed value. Set it outside of `block`, and it stops being animated. When the user scrolls a canvas, its scroll animation stops.

```js
// Goes on until you stop it
const pulse = Animate({ duration: 800, loop: true, reverse: true }, () => { canvas.opacity = 0.3; });
```

## Methods

### value()

```ts
Animate.value(from: number, to: number, options: number | AnimateOptions, change: (value: number) => void): Animation
```

Animates a number, and gives it to `change` at each frame, before the `requestAnimationFrame()` callbacks.

- `from`: The first value
- `to`: The last value
- `options`: The duration in milliseconds, or the settings of `Animate()`
- `change`: Called with the value at each frame

```js
Animate.value(0, 100, { duration: 400, ease: Animate.ease.outQuad }, (v) => drawGauge(v));
```

### spring()

```ts
Animate.spring(options?: { stiffness?: number, damping?: number }): (time: number) => number
```

An easing that moves like a spring. When it takes over a value that was moving, it keeps its speed, which feels natural for things the user drags or interrupts.

- `options.stiffness`: How strong it pulls. 170 by default
- `options.damping`: How fast it stops. 26 by default; less makes it bounce

Without a `duration`, the animation lasts until the spring stops. With one, the spring is made faster or slower to fit.

```js
Animate(Animate.spring({ stiffness: 200, damping: 15 }), () => { canvas.top = 0; });
```

### bezier()

```ts
Animate.bezier(x1: number, y1: number, x2: number, y2: number): (time: number) => number
```

The same curve as `cubic-bezier()` in CSS. `x1` and `x2` are between 0 and 1.

### steps()

```ts
Animate.steps(count: number, atStart?: boolean): (time: number) => number
```

Goes in `count` jumps instead of smoothly. With `atStart`, the first jump is immediate.

## Properties

### ease

```ts
readonly Animate.ease: { [name: string]: (time: number) => number }
```

The easings that are ready to use. Each is a function from 0 to 1, which you can also call yourself: `Animate.ease.outQuad(0.5)`.

- `linear`
- `in`, `out`, `inOut`: `ease-in`, `ease-out` and `ease-in-out` in CSS
- `inQuad`, `outQuad`, `inOutQuad`, and the same for `Cubic`, `Quart`, `Quint`, `Sine`, `Expo`, `Circ`, `Elastic`, `Back` and `Bounce`

`in` starts slowly, `out` ends slowly, `inOut` does both. `Elastic` and `Back` go past the end before they stop there.

A function of your own takes the time from 0 to 1 and returns how far the value is. It's called 257 times when you first use it, not at each frame, so it must always return the same result for the same time.
