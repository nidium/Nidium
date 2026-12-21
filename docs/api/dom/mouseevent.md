---
title: MouseEvent
description: "The mouse: where it is, and its buttons."
classes: MouseEvent UIEvent PointerEvent WheelEvent
---

# MouseEvent

The mouse: where it is, and its buttons. It's an [`Event`](event.md), whose target is the element under the mouse. `PointerEvent` and `WheelEvent` have more, below.

## Position

In points, as the sizes of CSS.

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

From the top left corner of the window. All these names give the same here.

### offsetX

```ts
readonly offsetX: number
readonly offsetY: number
readonly layerX: number
readonly layerY: number
```

From the top left corner of the target, inside its borders.

### movementX

```ts
readonly movementX: number
readonly movementY: number
```

Always 0: keep the last position to know how far it moved.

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

The ones that are down: 1 left, 2 right, 4 middle, added.

### detail

```ts
readonly detail: number
```

How many presses in a row at the same place: 2 on the second click.

### ctrlKey

```ts
readonly ctrlKey: boolean
readonly shiftKey: boolean
readonly altKey: boolean
readonly metaKey: boolean
getModifierState(key: string): boolean
```

The modifier keys held when the event came (Shift, Control, Alt/Option, Command for `metaKey`).

### relatedTarget

```ts
readonly relatedTarget: EventTarget | null
```

The element the mouse comes from, or goes to, for `mouseover`, `mouseout` and the like.

### view

```ts
readonly view: Window | null
readonly which: number
```

The window, and the old number of the button (1 left).

## PointerEvent

For the mouse, fired just before each mouse event: `pointerdown`, then `mousedown`. On a touch screen, each finger fires its own: see [Fingers](../../guide/dom/nodes-and-events.md#fingers).

### pointerType

```ts
readonly pointerType: string
readonly pointerId: number
readonly isPrimary: boolean
```

For the mouse: `"mouse"`, 1 and true. For a finger: `"touch"`, a number that is different for each finger, and true for the first one only.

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

How far to scroll, in points. Not whole numbers: the acceleration and the momentum of the system are in it.

Boxes are scrolled by nidium: canceling the event doesn't stop them.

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

Pressed and released on the same element: with the left button, twice, with the middle one, with the right one.

### mousedown

```ts
addEventListener("mousedown" | "mouseup" | "mousemove", (event: MouseEvent) => void)
```

A button is pressed or released, or the mouse moves. To drag something, listen to the last two on `document`, or use [`setPointerCapture()`](element.md#setpointercapture) with the pointer events.

### pointerdown

```ts
addEventListener("pointerdown" | "pointermove" | "pointerup" | "pointercancel", (event: PointerEvent) => void)
```

The same for the mouse and for each finger. `pointercancel` means the finger won't send anything more, because it now scrolls a box for example.

### gotpointercapture

```ts
addEventListener("gotpointercapture" | "lostpointercapture", (event: PointerEvent) => void)
```

An element [captured the pointer](element.md#setpointercapture), or no longer has it.

### mouseenter

```ts
addEventListener("mouseenter" | "mouseleave" | "mouseover" | "mouseout", (event: MouseEvent) => void)
```

The mouse comes in an element, or leaves it. The first two don't bubble.

### wheel

```ts
addEventListener("wheel", (event: WheelEvent) => void)
```

The wheel, or two fingers on a trackpad.
