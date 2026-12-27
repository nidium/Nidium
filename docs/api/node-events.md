---
title: "node:events"
description: "EventEmitter, as in Node.js"
group: Node.js modules
---

# node:events

The `EventEmitter` of [the `events` of Node.js](https://nodejs.org/api/events.html), whose documentation applies. For the events of the interface and of the objects of nidium, see [Events](events.md) and [`EventTarget`](dom/eventtarget.md).

```js
import EventEmitter, { once } from "node:events";

class Download extends EventEmitter {
    start() {
        this.emit("progress", 0.5);
    }
}

const download = new Download();

download.on("progress", (value) => console.log(value));
download.start();

setTimeout(() => download.emit("done", "a.zip"), 100);
const [file] = await once(download, "done");
```

An `EventEmitter` has `on()`, `once()`, `off()`, `prependListener()`, `prependOnceListener()`, `removeAllListeners()`, `emit()`, `listeners()`, `listenerCount()`, `eventNames()` and `setMaxListeners()`. An `error` event without a listener is thrown.

The module also has `once()`, `on()` (an async iterator), `listenerCount()`, `getEventListeners()`, `getMaxListeners()`, `setMaxListeners()`, `addAbortListener()`, and the values `defaultMaxListeners`, `errorMonitor`, `captureRejections` and `captureRejectionSymbol`. `init` and `usingDomains` are there for old packages.

`getEventListeners()` and `listenerCount()` only know an `EventEmitter`: for an `EventTarget`, the first throws and the second returns 0. `EventEmitterAsyncResource` doesn't exist.
