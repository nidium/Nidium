---
title: Event
description: "The object passed to an event listener."
classes: Event CustomEvent
---

# Event

The object passed to an event listener. An event goes from the window down to its target, then back up when it bubbles.

## Constructor

### new Event()

```ts
new Event(type: string, options?: { bubbles?: boolean, cancelable?: boolean, composed?: boolean })
```

Creates an event, for `dispatchEvent()`.

### new CustomEvent()

```ts
new CustomEvent(type: string, options?: { detail?: any, bubbles?: boolean, cancelable?: boolean })
```

Creates an event that carries a value.

## What happened

### type

```ts
readonly type: string
```

The name of the event: `"click"`.

### target

```ts
readonly target: EventTarget | null
readonly srcElement: EventTarget | null
```

The object the event was sent to, such as the element that was clicked. `srcElement` is the old name.

### currentTarget

```ts
readonly currentTarget: EventTarget | null
```

The object whose listener is currently running.

### detail

```ts
readonly detail: any
```

The value of a `CustomEvent`.

### timeStamp

```ts
readonly timeStamp: number
```

The time the event was created, on the same clock as `performance.now()`.

### isTrusted

```ts
readonly isTrusted: boolean
```

True if nidium created the event, false if a script did.

## Canceling and stopping

### preventDefault()

```ts
preventDefault(): void
```

Cancels the default action of the event: typing a character, checking a box, submitting a form.

### defaultPrevented

```ts
readonly defaultPrevented: boolean
returnValue: boolean
```

True if the event was canceled. `returnValue` is the older name for the opposite: it's `false` once the event is canceled.

### stopPropagation()

```ts
stopPropagation(): void
cancelBubble: boolean
```

Stops the event from going further than the current target. `cancelBubble = true` does the same.

### stopImmediatePropagation()

```ts
stopImmediatePropagation(): void
```

Does the same, and also skips the other listeners of this target.

## Its way

### bubbles

```ts
readonly bubbles: boolean
readonly cancelable: boolean
readonly composed: boolean
```

`bubbles` is true if the event goes back up from its target, and `cancelable` is true if it can be canceled.

### eventPhase

```ts
readonly eventPhase: number
```

The current phase: `CAPTURING_PHASE` (1), `AT_TARGET` (2), `BUBBLING_PHASE` (3), or `NONE` (0).

### composedPath()

```ts
composedPath(): EventTarget[]
```

Returns all the objects the event goes through, from its target to the window.

## The other classes

| Class | Fired for |
|---|---|
| [`MouseEvent`, `PointerEvent`, `WheelEvent`](mouseevent.md) | the mouse, or a finger |
| [`KeyboardEvent`](keyboardevent.md) | the keyboard |
| [`InputEvent`, `CompositionEvent`, `ClipboardEvent`](inputevent.md) | typing, composition and the clipboard |
| `FocusEvent` | `focus`, `blur`, `focusin`, `focusout`. `relatedTarget` is the other element |
| `SubmitEvent` | `submit`. `submitter` is the button |
| `ErrorEvent`, `PromiseRejectionEvent` | uncaught [errors](window.md#error) |
| `MediaQueryListEvent` | `change` of a [`MediaQueryList`](mediaquerylist.md) |
| `WebGLContextEvent` | a [lost context](htmlcanvaselement.md#webglcontextlost) |
| [`TransitionEvent`](#transitionevent) | the CSS transitions |
| [`AnimationEvent`](#animationevent) | the `@keyframes` animations |
| `TouchEvent`, with its `Touch` | [fingers](../../guide/dom/nodes-and-events.md#fingers): `touchstart`, `touchmove`, `touchend`, `touchcancel` |

`ProgressEvent` and `MessageEvent` exist so that your code can create them. The DOM never fires the first one.

## TransitionEvent

| Event | Fired when |
|---|---|
| `transitionrun` | a transition is created, before its delay |
| `transitionstart` | its delay is over |
| `transitionend` | it reached its end |
| `transitioncancel` | it was interrupted: the value changed again, or the element isn't displayed anymore |

`propertyName` is the property (`"opacity"`), and `elapsedTime` the seconds it ran, without the delay. There is one event for each property. They bubble, and can't be canceled.

## AnimationEvent

| Event | Fired when |
|---|---|
| `animationstart` | the animation starts, after its delay |
| `animationiteration` | it starts again. If several iterations went by between two frames, there is one event |
| `animationend` | it reached its end. An `infinite` one never does |
| `animationcancel` | it was interrupted: nothing names it anymore, or the element isn't displayed anymore |

`animationName` is the name of the `@keyframes`, and `elapsedTime` the seconds it ran, without the delay. They bubble, and can't be canceled.
