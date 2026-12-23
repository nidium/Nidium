---
title: Animation (DOM)
description: "An animation of an element, started by element.animate(): wait for it, pause it, reverse it or change its speed."
classes: Animation KeyframeEffect AnimationPlaybackEvent DocumentTimeline
---

# Animation (DOM)

An animation of an element, returned by [`element.animate()`](element.md#animate). It follows the Web Animations API of browsers. Canvases have another function, [`Animate()`](../animate.md), which returns [an object of its own](../animation.md).

```js
const slide = panel.animate(
    [{ transform: "translateX(100%)" }, { transform: "none" }],
    { duration: 250, easing: "ease-out" }
);

await slide.finished;
```

The animation starts with the next frame. It's applied above the styles of the element, CSS animations and transitions included. When several animations change the same property, the last one created wins.

## Properties

### finished

```ts
readonly finished: Promise<Animation>
```

Resolves when the animation reaches its end, even if the element isn't displayed. Rejects with an `AbortError` when `cancel()` is called. An infinite animation never resolves it.

### ready

```ts
readonly ready: Promise<Animation>
readonly pending: boolean
```

`play()` and `pause()` take effect at the next frame: `pending` is true until then, and `ready` resolves at that point.

### playState

```ts
readonly playState: "idle" | "running" | "paused" | "finished"
```

What the animation is doing. During its delay, it's `"running"`.

### currentTime

```ts
currentTime: number | null
```

The position in the animation, in milliseconds, delay included. Set it to jump somewhere:

```js
const fade = box.animate({ opacity: [0, 1] }, 1000);

fade.pause();
slider.addEventListener("input", () => { fade.currentTime = Number(slider.value); });
```

### startTime

```ts
startTime: number | null
readonly timeline: DocumentTimeline
```

The time at which the animation started, or null while it's paused or pending. `timeline` is always `document.timeline`, whose `currentTime` is on the same clock as `performance.now()`.

### playbackRate

```ts
playbackRate: number
```

The speed: 2 is twice as fast, and a negative number plays backwards. To change it while the animation runs, prefer `updatePlaybackRate()`.

### id

```ts
id: string
```

A name of your choice, empty by default.

### effect

```ts
readonly effect: KeyframeEffect | null
```

The keyframes and the timing. See [`KeyframeEffect`](#keyframeeffect).

### replaceState

```ts
readonly replaceState: "active" | "persisted" | "removed"
```

When an animation with `fill: "forwards"` is over and a newer one, also over, covers all its properties, nidium removes the older one: its state becomes `"removed"` and the `remove` event fires. Call `persist()` to keep it.

## Methods

### play()

```ts
play(): void
```

Starts or resumes the animation. Starts it again from the beginning if it was finished.

### pause()

```ts
pause(): void
```

Pauses the animation. The element keeps its current values.

### reverse()

```ts
reverse(): void
```

Plays the animation in the other direction, from where it is. Use it to close a panel that is still opening:

```js
const open = panel.animate({ transform: ["translateX(-100%)", "none"] }, { duration: 250, fill: "both" });

closeButton.addEventListener("click", () => open.reverse());
```

### finish()

```ts
finish(): void
```

Jumps to the end. Throws an `InvalidStateError` for an infinite animation.

### cancel()

```ts
cancel(): void
```

Stops the animation and removes its effect.

### updatePlaybackRate()

```ts
updatePlaybackRate(rate: number): void
```

Changes the speed without a jump.

### commitStyles()

```ts
commitStyles(): void
```

Writes the current values in the `style` attribute of the element. Prefer it to `fill: "forwards"` to keep the final values: the element then has ordinary styles, that your code can change.

```js
const move = box.animate({ transform: "translateX(200px)" }, { duration: 300, fill: "forwards" });

await move.finished;
move.commitStyles();
move.cancel();
```

### persist()

```ts
persist(): void
```

Keeps the animation when a newer one covers it.

## Events

### finish

```ts
onfinish: (event: AnimationPlaybackEvent) => void
```

Fired when the animation reaches its end. The event has the `currentTime` of the animation and the `timelineTime`.

### cancel

```ts
oncancel: (event: AnimationPlaybackEvent) => void
```

Fired after `cancel()`.

### remove

```ts
onremove: (event: AnimationPlaybackEvent) => void
```

Fired when a newer animation replaces this one.

## KeyframeEffect

```ts
new KeyframeEffect(target: Element | null, keyframes: Keyframes, options?: number | KeyframeOptions): KeyframeEffect
```

The keyframes and the timing of an animation. The arguments are the ones of [`element.animate()`](element.md#animate). To create an animation without starting it, pass the effect to `new Animation(effect)`, then call `play()`.

| Member | |
|---|---|
| `target` | the animated element |
| `composite` | `"replace"`, `"add"` or `"accumulate"` |
| `getKeyframes()`, `setKeyframes(keyframes)` | returns or replaces the keyframes |
| `getTiming()`, `updateTiming(options)` | returns or changes the options |
| `getComputedTiming()` | returns the options with `activeDuration`, `endTime` and `localTime` |
| `pseudoElement` | always null |

## Differences with browsers

- `getAnimations()` returns the animations started by JavaScript. CSS animations and transitions aren't in the list: use [their events](event.md#animationevent).
- `::before`, `::after` and `iterationStart` aren't supported: they throw a `NotSupportedError`. Neither are timelines that follow a scroll.
- `composite: "add"` adds to the value set by the styles of the element, not to the value of another animation.
- `getComputedTiming()` has no `progress` nor `currentIteration`.
