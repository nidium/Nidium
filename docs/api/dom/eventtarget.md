---
title: EventTarget
description: "What events are sent to: the window, the document, every node."
---

# EventTarget

What events are sent to: the window, the document, every node.

The objects of nidium that have events (`HTTP`, `Canvas`...) have functions of the same names, with fewer options: see [`Events`](../events.md).

## Constructor

### new EventTarget()

```ts
new EventTarget()
```

Makes one of your own. A class can extend it.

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

Calls a function at each event of a type. An object with a `handleEvent()` function works too.

- `capture`: called on the way down to the target, before the listeners of what is in it
- `once`: removed after the first event
- `passive`: can't cancel the event
- `signal`: removes the listener when it's [aborted](abortsignal.md)

### removeEventListener()

```ts
removeEventListener(type: string, listener: (event: Event) => void, options?: boolean | { capture?: boolean }): void
```

Removes a listener: the same function, with the same `capture`.

### dispatchEvent()

```ts
dispatchEvent(event: Event): boolean
```

Sends an event, and calls the listeners before it returns. Returns false when one of them canceled it.

```js
panel.dispatchEvent(new CustomEvent("close", { detail: { saved: true }, bubbles: true }));
```
