---
title: EventTarget
description: "The base class of everything that receives events: the window, the document, every node."
---

# EventTarget

The base class of everything that receives events: the window, the document, every node.

nidium's own objects that fire events (`HTTP`, `Canvas`...) have functions with the same names, but fewer options: see [`Events`](../events.md).

## Constructor

### new EventTarget()

```ts
new EventTarget()
```

Creates your own event target. A class can extend it.

## Methods

### addEventListener()

```ts
addEventListener(type: string, listener: (event: Event) => void, options?: boolean | {
    capture?: boolean
    once?: boolean
    passive?: boolean
    signal?: AbortSignal
}): void
```

Calls a function each time an event of this type is fired. An object with a `handleEvent()` function works too.

- `capture`: called on the way down to the target, before the listeners of its descendants
- `once`: removed after the first event
- `passive`: the listener can't cancel the event
- `signal`: removes the listener when it's [aborted](abortsignal.md)

### removeEventListener()

```ts
removeEventListener(type: string, listener: (event: Event) => void, options?: boolean | { capture?: boolean }): void
```

Removes a listener. Pass the same function, with the same `capture`.

### dispatchEvent()

```ts
dispatchEvent(event: Event): boolean
```

Sends an event, and calls the listeners before it returns. Returns false if one of them canceled it.

```js
panel.dispatchEvent(new CustomEvent("close", { detail: { saved: true }, bubbles: true }));
```
