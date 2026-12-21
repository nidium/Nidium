---
title: Events
description: "What every object that fires events has, and what their listeners are given."
group: Essentials
---

# Events

The objects of nidium that fire events (a `Canvas`, a `Video`, an `HTTP` request...) have the methods below. Each event can also be listened to with a property: `video.onready = fn`.

```js
const video = new Video(canvas);

video.addEventListener("ready", () => video.play());
video.on("end", () => console.log("done"));     // the same method
```

The objects of the DOM have the events of the web instead.

## Listening

### addEventListener()

```ts
addEventListener(name: string, listener: (event: any) => void): void
```

Adds a listener. `on()` is the same method. There is no third argument: options such as `{ once: true }` are ignored. The `on<name>` property is called first.

- `name`: Name of the event
- `listener`: The function to call

### removeEventListener()

```ts
removeEventListener(name: string, listener?: (event: any) => void): void
```

Removes a listener.

- `name`: Name of the event
- `listener`: The function. Without it, all the listeners of this event are removed

### fireEvent()

```ts
fireEvent(name: string, event: object): void
```

Calls the listeners of an event. `emit()` is the same method.

- `name`: Name of the event
- `event`: What the listeners are given

## Event

The events nidium fires have the methods below. An event you fire with `fireEvent()` is the object you passed, which gets a `type` when it has none.

### stopPropagation()

```ts
stopPropagation(): void
```

The event doesn't go up to the parents (the mouse events of the canvases do otherwise).

### preventDefault()

```ts
preventDefault(): void
```

Cancels what the event does by default. Two events look at it: `scroll` (the canvas isn't scrolled) and `webglcontextlost` (the context can be restored).

