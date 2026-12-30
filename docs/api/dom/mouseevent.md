---
title: MouseEvent
description: "A mouse event, with the position of the mouse and its buttons."
classes: MouseEvent UIEvent PointerEvent WheelEvent
---

# MouseEvent

A mouse event, with the position of the mouse and its buttons. It's an [`Event`](event.md), whose target is the element under the mouse. `PointerEvent` and `WheelEvent`, described below, add more members.

## Position

Positions are in points, like CSS sizes.

### clientX

```ts
readonly clientX: number
readonly clientY: number
readonly x: number
readonly y: number
readonly pageX: number
readonly pageY: number
readonly screenX: number
readonly screenY: number
```

The position from the top left corner of the window. All these names return the same value in nidium.

### offsetX

```ts
readonly offsetX: number
readonly offsetY: number
readonly layerX: number
readonly layerY: number
```

The position from the top left corner of the target, inside its borders.

### movementX

```ts
readonly movementX: number
readonly movementY: number
```

Always 0. To know how far the mouse moved, keep its last position.

## Buttons

### button

```ts
readonly button: number
```

The button that was pressed or released: 0 left, 1 middle, 2 right.

### buttons

```ts
readonly buttons: number
```

The sum of the buttons that are down: 1 left, 2 right, 4 middle.

### detail

```ts
readonly detail: number
```

The number of consecutive presses at the same place: 2 on the second click.

### ctrlKey

```ts
readonly ctrlKey: boolean
readonly shiftKey: boolean
readonly altKey: boolean
readonly metaKey: boolean
getModifierState(key: string): boolean
```

The modifier keys held down during the event (Shift, Control, Alt/Option, Command for `metaKey`).

### relatedTarget

```ts
readonly relatedTarget: EventTarget | null
```

The element the mouse comes from, or goes to, for `mouseover`, `mouseout` and similar events.

### view

```ts
readonly view: Window | null
readonly which: number
```

The window, and the old number of the button (1 for left).

## PointerEvent

For the mouse, a pointer event is fired just before each mouse event: `pointerdown`, then `mousedown`. On a touch screen, each finger fires its own events: see [Fingers](../../guide/dom/nodes-and-events.md#fingers).

### pointerType

```ts
readonly pointerType: string
readonly pointerId: number
readonly isPrimary: boolean
```

For the mouse: `"mouse"`, 1 and true. For a finger: `"touch"`, a different number for each finger, and true for the first finger only.

### pressure

```ts
readonly pressure: number
readonly width: number
readonly height: number
readonly tangentialPressure: number
readonly tiltX: number
readonly tiltY: number
readonly twist: number
readonly altitudeAngle: number
readonly azimuthAngle: number
getCoalescedEvents(): PointerEvent[]
getPredictedEvents(): PointerEvent[]
```

`pressure` is 0.5 while a finger is down, and always 0 for the mouse. The others keep their default values.

## WheelEvent

### deltaX

```ts
readonly deltaX: number
readonly deltaY: number
readonly deltaZ: number
```

The distance to scroll, in points. The values aren't whole numbers, because they include the system's acceleration and momentum.

nidium scrolls the boxes itself, so canceling the event doesn't stop them.

### deltaMode

```ts
readonly deltaMode: number
```

Always `WheelEvent.DOM_DELTA_PIXEL` (0).

## Events

### click

```ts
addEventListener("click" | "dblclick" | "auxclick" | "contextmenu", (event: MouseEvent) => void)
```

Fired when a button is pressed and released on the same element: `click` for the left button, `dblclick` for two clicks, `auxclick` for the middle button, `contextmenu` for the right button.

### mousedown

```ts
addEventListener("mousedown" | "mouseup" | "mousemove", (event: MouseEvent) => void)
```

Fired when a button is pressed or released, or the mouse moves. To drag something, listen to `mouseup` and `mousemove` on `document`, or use [`setPointerCapture()`](element.md#setpointercapture) with the pointer events.

### pointerdown

```ts
addEventListener("pointerdown" | "pointermove" | "pointerup" | "pointercancel", (event: PointerEvent) => void)
```

The same events, for the mouse and for each finger. `pointercancel` means the finger won't send any more events, for example because it's now scrolling a box.

### gotpointercapture

```ts
addEventListener("gotpointercapture" | "lostpointercapture", (event: PointerEvent) => void)
```

Fired when an element [captures the pointer](element.md#setpointercapture), or loses it.

### mouseenter

```ts
addEventListener("mouseenter" | "mouseleave" | "mouseover" | "mouseout", (event: MouseEvent) => void)
```

Fired when the mouse enters or leaves an element. `mouseenter` and `mouseleave` don't bubble.

### wheel

```ts
addEventListener("wheel", (event: WheelEvent) => void)
```

Fired when the user scrolls with the wheel, or with two fingers on a trackpad.

A pinch on a trackpad (macOS, Linux) is a `wheel` event too, as in browsers: `ctrlKey` is `true`, and `deltaY` is negative when
the fingers open. `Math.exp(-event.deltaY / 100)` is how much to zoom by. It scrolls nothing.
