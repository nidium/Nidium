---
title: Events
description: "The methods of objects that fire events, and the events their listeners receive."
group: Runtime
---

# Events

nidium's own objects that fire events (a `Canvas`, a `Video`, an `HTTP` request...) have the methods below. The event they hand a listener is a `JSEvent`, the one global of that name; it isn't the `Event` of the DOM, and an application never constructs one. You can also listen to each event with a property: `video.onready = fn`.

```js
const video = new Video(canvas);

video.addEventListener("ready", () => video.play());
video.on("end", () => console.log("done"));     // the same method
```

DOM objects have the web's event methods instead.

## Listening

### addEventListener()

```ts
addEventListener(name: string, listener: (event: any) => void): void
```

Adds a listener. `on()` is the same method. There is no third argument: options such as `{ once: true }` are ignored. The `on<name>` property is called first.

[`Socket`](socket.md), [`Stream`](stream.md), [`HTTPServer`](httpserver.md) and [`WebSocketServer`](websocketserver.md) are different: they only call their `on<name>` properties, with the arguments their pages give.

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
- `event`: The object passed to the listeners

## Event

The events nidium fires have the methods below. When you call `fireEvent()`, the event is the object you passed, with a `type` added if it has none.

### stopPropagation()

```ts
stopPropagation(): void
```

Stops the event from going up to the parents. Only the mouse events of canvases do.

### preventDefault()

```ts
preventDefault(): void
```

Cancels the default action of the event. Three events support it: `scroll` (the canvas isn't scrolled), `webglcontextlost` (the context can be restored) and the `finger` of a window (it scrolls nothing, and a prevented `start` produces no mouse events). On every other event it sets `defaultPrevented` and nothing reads it.

