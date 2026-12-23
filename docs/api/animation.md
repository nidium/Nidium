---
title: Animation
description: "An animation that plays, to wait for it, pause it or stop it"
group: Animation
---

# Animation

An animation that plays. [`Animate()`](animate.md) returns it. You don't have to keep it: it plays to its end anyway. The animations of [`element.animate()`](dom/web-animation.md) are another class.

```js
const slide = Animate(300, () => { list.scrollTop = 1200; });

button.addEventListener("mousedown", () => slide.stop());

if (await slide.finished) {
    showEnd();
}
```

## Properties

### finished

```ts
readonly finished: Promise<boolean>
```

`true` once the animation reached its end. `false` when it was stopped, or when other animations or values took over all its properties.

### playing

```ts
readonly playing: boolean
```

`true` until it's over or paused.

### duration

```ts
readonly duration: number
```

The duration in milliseconds, of one way. Useful for a spring, which decides its own.

## Methods

### pause()

```ts
pause(): void
```

Pauses it. Keep the `Animation` while it's paused.

### resume()

```ts
resume(): void
```

Continues from where it was paused.

### stop()

```ts
stop(): void
```

Stops it. The values stay where they are.

### finish()

```ts
finish(): void
```

Goes to the end at once.
