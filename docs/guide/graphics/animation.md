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

| | Canvases | Everything else |
|---|---|---|
| For example | `panel.left`, `panel.opacity` | a number shown in a text, `player.x`, the `style` of an element |
| How to write it | use the canvas directly | pass the object after the function, and use the argument |
| Which properties | the position, the sizes, the margins, the opacity, the scroll ([list](../../api/animate.md)) | any number, or a text such as `"10px"` |
| At each frame | nidium moves the canvas, no JavaScript runs | nidium changes the property of your object |
| The value you read | the final one, immediately | the current one, which changes at each frame |

The `Canvas` class belongs to nidium, so its properties know when they are set inside an animation. Setting a property of
your own object doesn't run any code of nidium, so `Animate()` can't see it. That's why you pass the object: your function
receives a [`Proxy`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/Proxy) of it, which
records the changes.

```js
// A canvas: nothing to pass
Animate(300, () => { panel.left = 200; });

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
- [With Vue](#with-vue)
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

You can animate the position (`left`, `top`, `right`, `bottom`), the sizes with their minimum and maximum, the margins,
the paddings, the gaps, `opacity`, `scrollLeft` and `scrollTop`. The other properties change immediately.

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
button.addEventListener("mouseenter", () => Animate(150, () => { button.opacity = 1; }));
button.addEventListener("mouseleave", () => Animate(150, () => { button.opacity = 0.6; }));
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

## With Vue

Pass a `ref` to `Animate()`, and set its `value` in the function:

```js
const percent = ref(0);

Animate(800, (p) => { p.value = 100; }, percent);
```

`percent` changes at every frame, and Vue updates everything that depends on it: the template, the computed values, the
watchers. An object made with `reactive()` works the same way:

```js
const stats = reactive({ sales: 0, visitors: 0 });

Animate(800, (s) => {
    s.sales = 1250;
    s.visitors = 340;
}, stats);
```

Here is a complete application. It shows a number and a bar, and three buttons animate both to 0, 50 or 100. Everything
comes from a single animated value.

`src/App.vue`:

```vue
<script setup>
import { computed, ref } from "vue";

const percent = ref(0);
const text = computed(() => `${Math.round(percent.value)}%`);

function goTo(value) {
    Animate(800, Animate.ease.outCubic, (p) => { p.value = value; }, percent);
}
</script>

<template>
    <main>
        <p class="number">{{ text }}</p>
        <div class="track">
            <div class="bar" :style="{ width: `${percent}%` }"></div>
        </div>
        <div class="buttons">
            <button @click="goTo(0)">0</button>
            <button @click="goTo(50)">50</button>
            <button @click="goTo(100)">100</button>
        </div>
    </main>
</template>

<style>
main { display: flex; flex-direction: column; gap: 16px; padding: 32px; }
.number { margin: 0; font-size: 48px; font-weight: 700; color: #223; }
.track { height: 12px; border-radius: 6px; background-color: #dde3f0; overflow: hidden; }
.bar { height: 12px; border-radius: 6px; background-color: #3355ff; }
.buttons { display: flex; gap: 8px; }
button { padding: 8px 20px; border: none; border-radius: 6px; background-color: #3355ff; color: white; }
</style>
```

`src/main.js`:

```js
import { createApp } from "vue";
import App from "./App.vue";

createApp(App).mount("#app");
```

Click a button while the number is moving: it leaves from the number on the screen, without a jump. The project has the
same `index.html` and `vite.config` as any Vue application, see [React and
Vue](../dom/react-and-vue.md#vue-with-single-file-components).

## Elements of the DOM

Pass the `style` of an element as you would any other object:

```js
Animate(300, (style) => { style.left = "200px"; style.opacity = 0.5; }, element.style);
```

The properties must have a value in the `style` attribute first, with the same unit. CSS transitions and
`@keyframes` aren't supported.

## Costs

- **Canvases** are animated by nidium itself. No JavaScript runs during the frames.
- **`opacity`, `scrollLeft` and `scrollTop`** don't change the layout. The other properties compute it again at each frame, so give
  the canvases you move `position = "absolute"`: moving one then doesn't move its neighbors.
- **Your own objects and the DOM** run some JavaScript at each frame. An element is also styled again.
- When nothing is animated, no frame runs. An animation with `loop: true` keeps the application busy, so stop it when it's hidden.

## Pitfalls

- Only the changes made while the function runs are animated. After an `await` or in a timer, they are immediate.
- A value needs a start: a canvas whose `width` was never set changes size immediately. So does a change from points to
  a percentage.
- Colors can't be animated yet, except by drawing them yourself from a number.
- `panel.left` is the final value. To know where a canvas is displayed, read `layoutLeft`.
