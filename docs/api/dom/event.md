---
title: Event
description: "What a listener is given."
classes: Event CustomEvent
---

# Event

What a listener is given. An event goes from the window down to its target, then back up when it bubbles.

## Constructor

### new Event()

```ts
new Event(type: string, options?: { bubbles?: boolean, cancelable?: boolean, composed?: boolean })
```

Makes an event, for `dispatchEvent()`.

### new CustomEvent()

```ts
new CustomEvent(type: string, options?: { detail?: any, bubbles?: boolean, cancelable?: boolean })
```

Makes an event that carries a value.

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

What it was sent to: the element that was clicked. `srcElement` is its old name.

### currentTarget

```ts
readonly currentTarget: EventTarget | null
```

What the listener that runs was added to.

### detail

```ts
readonly detail: any
```

The value of a `CustomEvent`.

### timeStamp

```ts
readonly timeStamp: number
```

When it was made, on the clock of `performance.now()`.

### isTrusted

```ts
readonly isTrusted: boolean
```

True when nidium made it, false when a script did.

## Canceling and stopping

### preventDefault()

```ts
preventDefault(): void
```

Cancels what the event does: a key typed, a box checked, a form submitted.

### defaultPrevented

```ts
readonly defaultPrevented: boolean
returnValue: boolean
```

Whether it was canceled. `returnValue` is the old name, the other way round.

### stopPropagation()

```ts
stopPropagation(): void
cancelBubble: boolean
```

The event doesn't go further than this target. `cancelBubble = true` does the same.

### stopImmediatePropagation()

```ts
stopImmediatePropagation(): void
```

The same, and the other listeners of this target aren't called either.

## Its way

### bubbles

```ts
readonly bubbles: boolean
readonly cancelable: boolean
readonly composed: boolean
```

Whether it goes back up from its target, and whether it can be canceled.

### eventPhase

```ts
readonly eventPhase: number
```

Where it is: `CAPTURING_PHASE` (1), `AT_TARGET` (2), `BUBBLING_PHASE` (3), or `NONE` (0).

### composedPath()

```ts
composedPath(): EventTarget[]
```

Everything it goes through, from its target to the window.

## The other classes

| Class | Fired for |
|---|---|
| [`MouseEvent`, `PointerEvent`, `WheelEvent`](mouseevent.md) | the mouse, or a finger |
| [`KeyboardEvent`](keyboardevent.md) | the keyboard |
| [`InputEvent`, `CompositionEvent`, `ClipboardEvent`](inputevent.md) | what is typed, composed and pasted |
| `FocusEvent` | `focus`, `blur`, `focusin`, `focusout`. `relatedTarget` is the other element |
| `SubmitEvent` | `submit`. `submitter` is the button |
| `ErrorEvent`, `PromiseRejectionEvent` | [errors](window.md#error) nobody caught |
| `MediaQueryListEvent` | `change` of a [`MediaQueryList`](mediaquerylist.md) |
| `WebGLContextEvent` | a [lost context](htmlcanvaselement.md#webglcontextlost) |
| `TouchEvent`, with its `Touch` | [fingers](../../guide/dom/nodes-and-events.md#fingers): `touchstart`, `touchmove`, `touchend`, `touchcancel` |

`AnimationEvent`, `TransitionEvent`, `ProgressEvent` and `MessageEvent` exist so that your code can create them. The DOM never fires the first three.
