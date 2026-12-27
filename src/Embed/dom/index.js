/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The DOM of the web, in JS (see docs/guide/dom). This file gives the
    window what doesn't depend on the document : it is always loaded.
*/

import DOMException from "./DOMException.js";
import * as events from "./events.js";
import * as platform from "./platform.js";
import * as storage from "./storage.js";
import * as uievents from "./uievents.js";

function expose(name, value) {
    Object.defineProperty(globalThis, name, { value, writable: true, configurable: true, enumerable: false });
}

expose("DOMException", DOMException);

for (const name of ["Event", "CustomEvent", "EventTarget", "AbortController", "AbortSignal"]) {
    expose(name, events[name]);
}

for (const name of ["ErrorEvent", "MessageEvent", "MessagePort", "MessageChannel", "Navigator",
                    "reportError", "requestIdleCallback", "cancelIdleCallback"]) {
    expose(name, platform[name]);
}

for (const name of Object.keys(uievents.interfaces)) {
    expose(name, uievents.interfaces[name]);
}

expose("navigator", new platform.Navigator());
expose("Storage", storage.Storage);

for (const name of ["localStorage", "sessionStorage"]) {
    expose(name, storage[name]);
}

/* The event being dispatched */
Object.defineProperty(globalThis, "event", {
    configurable: true,
    get: events.currentEvent,
    set(value) {
        Object.defineProperty(globalThis, "event", { value, writable: true, configurable: true, enumerable: true });
    }
});

platform.extendConsole(console);

/* Node sets it; the builds of the frameworks only read it */
if (typeof process == "object" && process.env && process.env.NODE_ENV === undefined) {
    process.env.NODE_ENV = "development";
}
