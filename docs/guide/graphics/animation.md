---
title: Animation
---

# Animation

An interface feels better when things move to their new place instead of jumping there. With `Animate()`, you don't
compute the steps in between. You write a function that sets the final values, as you would without an animation, and
nidium takes care of the frames:

```js
// Jumps
panel.left = 200;

// Slides there in 300 ms
Animate(300, () => { panel.left = 200; });
```

You can animate anything that is a number, not only what moves: a price that counts up in a text, the progress of a
download, the volume of a sound, the camera of a 3D scene. For example, this counts from 0 to 1,250 in the text of an
element:

```js
Animate.value(0, 1250, 800, (value) => {
    total.textContent = `${Math.round(value)} €`;
});
```

This way of writing animations is inspired by the
[animation blocks of UIKit](https://developer.apple.com/library/archive/documentation/WindowsViews/Conceptual/ViewPG_iPhoneOS/AnimatingViews/AnimatingViews.html#//apple_ref/doc/uid/TP40009503-CH6-SW4), on iOS, and by
[tatween](https://github.com/paraboul/tatween), a JavaScript library that brought them to the web.

`Animate()` calls your function once, immediately, and records each value it sets: where it starts and where it ends.
Then, at every frame, nidium computes the value for the current time and displays it. There are two cases, depending on
what you animate:

| | Canvases and elements of the DOM | Everything else |
|---|---|---|
| For example | `panel.left`, `element.style.opacity` | a number shown in a text, `player.x` |
| How to write it | use the canvas or the element directly | pass the object after the function, and use the argument |
| Which properties | for a canvas, the position, the scale, the rotation, the sizes, the opacity, the scroll ([list](../../api/animate.md)); for an element, what CSS can animate | any number, or a text such as `"10px"` |
| At each frame | nidium moves it, no JavaScript runs | nidium changes the property of your object |
| The value you read | the final one, immediately | the current one, which changes at each frame |

Canvases and styles belong to nidium, so their properties know when they are set inside an animation. Setting a property of
your own object doesn't run any code of nidium, so `Animate()` can't see it. That's why you pass the object: your function
receives a [`Proxy`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/Proxy) of it, which
records the changes.

```js
// A canvas: nothing to pass
Animate(300, () => { panel.left = 200; });

// An element: nothing to pass either
Animate(300, () => { element.style.left = "200px"; });

// Your own object: pass it, and use the argument
Animate(300, (p) => { p.x = 200; }, player);
```

You can mix both in the same function. When you only need a number, `Animate.value()` passes it to a function at each
frame, as in the counter above: use it for a text, a drawing or a setting. `Animate()` works with or without the DOM.

- [Quick example](#quick-example)
- [The values you read](#the-values-you-read)
- [Easings](#easings)
- [Springs](#springs)
- [Delay, loop, reverse](#delay-loop-reverse)
- [Waiting, pausing, stopping](#waiting-pausing-stopping)
- [Interrupting an animation](#interrupting-an-animation)
- [Your own objects](#your-own-objects)
- [Numbers and text](#numbers-and-text)
- [Elements of the DOM](#elements-of-the-dom)
- [Costs](#costs)
- [Pitfalls](#pitfalls)

All the options are in the reference of [`Animate()`](../../api/animate.md).

## Quick example

```js
const panel = new Canvas(200, 120);
const ctx = panel.getContext("2d");

panel.position = "absolute";
panel.left = -200;
panel.top = 40;
ctx.fillStyle = "#3355ff";
ctx.fillRect(0, 0, 200, 120);
document.canvas.add(panel);

Animate(300, Animate.ease.outCubic, () => {
    panel.left = 20;
    panel.opacity = 0.8;
});
```

The panel slides in for 300 milliseconds. Every canvas the function changes is animated, including in the functions it
calls, so you can reuse the code you already have:

```js
Animate(300, () => showDetails(contact));
```

You can animate:

- how a canvas is displayed: `translateX`, `translateY`, `scale`, `rotation` ([Moving, scaling,
  turning](canvas.md#moving-scaling-turning)), `opacity`, `scrollLeft` and `scrollTop`
- its layout: the position (`left`, `top`, `right`, `bottom`), the sizes with their minimum and maximum, the margins, the
  paddings and the gaps

The other properties change immediately. To move something, prefer `translateX` and `translateY` to `left` and `top`:
they cost less, and the neighbors of the canvas don't move.

```js
// A button that shrinks a little while it's pressed
button.addEventListener("mousedown", () => Animate(120, () => { button.scale = 0.95; }));
button.addEventListener("mouseup", () => Animate(120, () => { button.scale = 1; }));
```

## The values you read

A canvas already has its final value for your code, and only the display is in between:

```js
panel.left = 0;
Animate(300, () => { panel.left = 100; });

panel.left;         // 100, right away
panel.layoutLeft;   // the displayed position, as of the last frame
```

Your code doesn't have to know that an animation is running. `panel.left += 10` always adds 10 to the final position.

## Easings

An easing decides how the value goes from start to end. Pass it after the duration, or as the `ease` option:

```js
Animate(400, Animate.ease.outBack, () => { panel.top = 200; });
```

| Easing | Use it for |
|---|---|
| `outCubic`, `outQuad`, `out` | something that appears or answers the user: it starts fast and slows down |
| `inCubic`, `inQuad`, `in` | something that leaves |
| `inOut` (the default), `inOutCubic` | something that moves from one place to another |
| `outBack`, `outElastic`, `outBounce` | a playful effect: the value goes past its end, or bounces |
| `linear` | a steady movement, such as a progress bar |

`Animate.bezier(x1, y1, x2, y2)` takes the same values as `cubic-bezier()` in CSS, and `Animate.steps(n)` moves in jumps. An
easing can also be your own function, which takes the time from 0 to 1 and returns the progress:

```js
Animate(400, (t) => t * t * (3 - 2 * t), () => { panel.top = 40; });
```

## Springs

A spring has no fixed duration. It pulls the value to its end, and stops when it's at rest:

```js
const spring = Animate.spring({ stiffness: 200, damping: 18 });

Animate(spring, () => { panel.left = 300; });
```

A higher `stiffness` pulls harder, and a lower `damping` bounces more. When a spring interrupts another animation, it starts
at the current speed, so the movement has no visible break. This makes springs the best choice for things the user
drags, throws or changes their mind about.

## Delay, loop, reverse

Pass an object instead of the duration to set the other options:

```js
// Blinks until you stop it
const pulse = Animate({ duration: 800, loop: true, reverse: true }, () => { panel.opacity = 0.3; });

// Three round trips
Animate({ duration: 100, loop: 3, reverse: true }, () => { panel.left += 10; });

// The rows appear one after the other
rows.forEach((row, i) => {
    Animate({ duration: 250, delay: i * 40 }, () => { row.opacity = 1; });
});
```

`duration` is the time of one way, so a round trip with `reverse` takes twice as long. With `reverse`, a canvas ends where it
started.

## Waiting, pausing, stopping

`Animate()` returns an [`Animation`](../../api/animation.md). Its `finished` promise tells when it's over:

```js
await Animate(200, () => { panel.opacity = 0; }).finished;
panel.removeFromParent();
```

Use it to play animations one after the other:

```js
await Animate(200, () => { panel.left = 100; }).finished;
await Animate(200, () => { panel.top = 100; }).finished;
```

`pause()` and `resume()` do what they say. `stop()` leaves the values where they are, and `finish()` jumps to the end. The promise
resolves to `true` when the animation reached its end, and to `false` otherwise.

## Interrupting an animation

Start a new animation whenever you want, without stopping the previous one. For each property, the last animation wins, and
it starts from the displayed value:

```js
button.addEventListener("mousedown", () => Animate(150, () => { button.opacity = 0.6; }));
button.addEventListener("mouseup", () => Animate(150, () => { button.opacity = 1; }));
```

If you set a property outside of `Animate()`, it changes immediately and stops being animated. The same happens to
`scrollTop` and `scrollLeft` when the user scrolls.

## Your own objects

For a drawing, a game or a 3D scene, pass your objects after the function. It receives them as arguments:

```js
const ball = { x: 0, y: 0, radius: 10 };

Animate(500, Animate.ease.outBounce, (b) => {
    b.y = 300;
    b.radius = 20;
}, ball);
```

Use the argument (`b`), not the original object: a change made to `ball` directly isn't animated. Only the object itself is
watched, so to animate `player.position.x`, pass `player.position`. The real `ball` changes at every frame, before the `requestAnimationFrame()` callbacks, so a drawing loop reads the right values.

Colors are animated too, when both are written as `#rrggbb`, `#rgb`, `rgb()` or `rgba()`. Color names such as `"red"` are set
at once:

```js
const shape = { fill: "#ff5533" };

Animate(300, (s) => { s.fill = "#3355ff"; }, shape);
```

During the animation, `shape.fill` is an `rgba()` text that you can give to `ctx.fillStyle`.

## Numbers and text

`Animate.value()` animates a single number, and calls your function with it at every frame. What you do with the number is up
to you. Write it in a text:

```js
Animate.value(0, 100, { duration: 400, ease: Animate.ease.outCubic }, (percent) => {
    label.textContent = `${Math.round(percent)}%`;
});
```

Round the number or format it yourself, because the values in between have decimals. In a canvas, draw it:

```js
Animate.value(0, 100, 400, (percent) => {
    ctx.clearRect(0, 0, 200, 40);
    ctx.fillText(`${Math.round(percent)}%`, 10, 25);
});
```

To animate several numbers together, put them in an object and pass it to `Animate()`, as in the previous section.

## Elements of the DOM

Set the style of an element in the function, and it goes there:

```js
Animate(300, () => {
    card.style.transform = "translateX(200px)";
    card.style.backgroundColor = "gold";
});
```

It starts from what is displayed, even if the value comes from a stylesheet. Every property that CSS can animate works,
colors and shadows included, with all the easings of this page. That includes springs, which CSS doesn't have:

```js
const spring = Animate.spring({ stiffness: 300, damping: 20 });

card.addEventListener("mousedown", () => Animate(spring, () => { card.style.transform = "scale(0.95)"; }));
card.addEventListener("mouseup", () => Animate(spring, () => { card.style.transform = "scale(1)"; }));
```

As with canvases, `card.style.transform` is the final value right away. `getComputedStyle(card)` returns the displayed one.

Only what the function writes in `style` is animated, not the effect of a class or an attribute. For those, use [CSS transitions
or `@keyframes`](../dom/performance.md#animating). Don't give a CSS transition to a property that you also animate here.
[`element.animate()`](../../api/dom/element.md#animate) is there too, for keyframes.

## Costs

- **Canvases** are animated by nidium itself. No JavaScript runs during the frames.
- **`translateX`, `translateY`, `scale`, `rotation`, `opacity`, `scrollLeft` and `scrollTop`** don't change the layout. The other properties compute it again at each frame, so give
  the canvases you move `position = "absolute"`: moving one then doesn't move its neighbors.
- **Elements** don't run JavaScript during the frames either. `transform` and `opacity` cost the least, because the element isn't
  styled or laid out again.
- **Your own objects** run some JavaScript at each frame.
- When nothing is animated, no frame runs. An animation with `loop: true` keeps the application busy, so stop it when it's hidden.

## Pitfalls

- Only the changes made while the function runs are animated. After an `await` or in a timer, they are immediate.
- A value needs a start: a canvas whose `width` was never set changes size immediately. So does a change from points to
  a percentage.
- In a style, `auto` has no value in between, so `height` can't go from `auto` to `200px`: it changes immediately.
- Colors are animated in the style of an element. In a canvas, draw them yourself from a number.
- `panel.left` is the final value. To know where a canvas is displayed, read `layoutLeft`.
