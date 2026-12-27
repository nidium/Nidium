/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    What the scripts of the web expect from a window, besides the document :
    navigator, reportError(), requestIdleCallback(), MessageChannel, and the
    methods of console that nidium doesn't have natively.
*/

import { Event, EventTarget, fire, defineEventHandler, finishInterface } from "./events.js";
import * as uievents from "./uievents.js";

/* {{{ ErrorEvent, reportError() */
const s_Error = Symbol("error");

class ErrorEvent extends Event {
    constructor(type, init = undefined) {
        if (arguments.length == 0) {
            throw new TypeError("ErrorEvent constructor: At least 1 argument required, but only 0 passed");
        }

        super(type, init);

        init = init || {};

        this[s_Error] = {
            message: init.message === undefined ? "" : String(init.message),
            filename: init.filename === undefined ? "" : String(init.filename),
            lineno: init.lineno >>> 0,
            colno: init.colno >>> 0,
            error: init.error
        };
    }

    get message() { return this[s_Error].message; }
    get filename() { return this[s_Error].filename; }
    get lineno() { return this[s_Error].lineno; }
    get colno() { return this[s_Error].colno; }
    get error() { return this[s_Error].error; }
}

finishInterface(ErrorEvent, "ErrorEvent");

function describeError(error) {
    try {
        if (error !== null && typeof error == "object" && "stack" in error) {
            return `${error.name || "Error"}: ${error.message}\n${String(error.stack).replace(/^/gm, "    ")}`;
        }

        return "Uncaught " + String(error);
    } catch (e) {
        return "Uncaught exception";
    }
}

let g_Reporting = false;

/*
    Fires the "error" event of an exception nobody caught on the window (the
    "unhandledrejection" one for the reason of a promise), with where it was
    thrown when it's known. Returns true if a listener canceled it : the error
    is then not written on the console.
*/
function fireError(error, promise = null, filename = "", lineno = 0, colno = 0) {
    /* The window is an EventTarget of this module once the document is the new one */
    const target = globalThis;
    let handled = false;

    if (g_Reporting || !(target instanceof EventTarget)) {
        return false;
    }

    g_Reporting = true;

    try {
        if (promise !== null) {
            const { PromiseRejectionEvent } = uievents.interfaces;

            handled = !fire(target, new PromiseRejectionEvent("unhandledrejection", {
                cancelable: true, promise, reason: error
            }));
        } else {
            handled = !fire(target, new ErrorEvent("error", {
                cancelable: true,
                message: error !== null && typeof error == "object" && "message" in error
                    ? String(error.message) : String(error),
                filename, lineno, colno, error
            }));
        }
    } catch (e) {
    } finally {
        g_Reporting = false;
    }

    return handled;
}

function reportError(error) {
    if (arguments.length == 0) {
        throw new TypeError("reportError: At least 1 argument required, but only 0 passed");
    }

    if (!fireError(error)) {
        console.error(describeError(error));
    }
}
/* }}} */

/* {{{ navigator */
/*
    navigator.audioSession : what the sound of the application is among the sound of the others
    (the Audio Session API, as Safari has it) : the type of the session of nidium (Audio.sessionType,
    the category of the session on iOS ; "mixed", which plays with the others without being silenced
    by the switch of the phone, is nidium's). The native Audio, kept here before the DOM replaces it
*/
const NativeAudio = typeof Audio == "object" && Audio !== null && "sessionType" in Audio ? Audio : null;

class AudioSession extends EventTarget {
    get type() {
        return NativeAudio !== null ? NativeAudio.sessionType : "auto";
    }

    set type(value) {
        if (NativeAudio !== null) {
            NativeAudio.sessionType = `${value}`;
        }
    }
}

finishInterface(AudioSession, "AudioSession");

const g_AudioSession = new AudioSession();
/* Read once : process belongs to the application, that may change it */
const g_Platform = process.platform;

class Navigator {
    get audioSession() { return g_AudioSession; }
    get appCodeName() { return "Mozilla"; }
    get appName() { return "Netscape"; }
    get product() { return "Gecko"; }
    get vendor() { return "nidium"; }
    get appVersion() { return `5.0 (${this.platform}) nidium/${__nidium__.version}`; }
    get userAgent() { return `Mozilla/5.0 (${this.platform}) nidium/${__nidium__.version}`; }
    get language() { return __nidium__.language || "en-US"; }
    get languages() { return [this.language]; }
    get onLine() { return true; }
    get cookieEnabled() { return false; }
    get maxTouchPoints() { return g_Platform == "ios" ? 5 : 0; }

    get platform() {
        switch (g_Platform) {
            case "darwin": return "MacIntel";
            case "linux": return "Linux x86_64";
            case "win32": return "Win32";
            /* What libraries look for to know they are on iOS (Safari says "iPhone" or "iPad") */
            case "ios": return "iPhone";
            default: return g_Platform;
        }
    }

    /*
        A pattern of the web (durations, in ms : vibrate, pause, vibrate...) played by the haptics of the
        phone (window.haptic()) : false where there are none
    */
    vibrate(pattern) {
        const list = typeof pattern == "number" ? [pattern] : Array.from(pattern ?? [], Number);
        const events = [];
        let time = 0;

        list.forEach((ms, index) => {
            ms = Number.isFinite(ms) ? Math.max(ms, 0) : 0;

            if (index % 2 == 0 && ms > 0) {
                events.push({ time: time / 1000, duration: ms / 1000, intensity: 1, sharpness: 0.5 });
            }

            time += ms;
        });

        return events.length > 0 && globalThis.haptic(events) === true;
    }
}

if (__nidium__.gpu !== undefined) {
    /* WebGPU, when nidium is built with it */
    Object.defineProperty(Navigator.prototype, "gpu", {
        get() { return __nidium__.gpu; },
        enumerable: true, configurable: true
    });
}

finishInterface(Navigator, "Navigator");
/* }}} */

/* {{{ requestIdleCallback() */
const g_Idle = new Map();
let g_IdleId = 0;

function requestIdleCallback(callback, options = undefined) {
    if (typeof callback != "function") {
        throw new TypeError("requestIdleCallback: Argument 1 is not callable");
    }

    const id = ++g_IdleId;
    const timeout = options && options.timeout > 0 ? Number(options.timeout) : 0;
    const started = performance.now();

    /* After what is already scheduled : there is no better notion of idle yet */
    g_Idle.set(id, setTimeout(() => {
        const deadline = performance.now() + 8;

        g_Idle.delete(id);

        callback({
            didTimeout: timeout > 0 && performance.now() - started >= timeout,
            timeRemaining() {
                return Math.max(0, deadline - performance.now());
            }
        });
    }, 1));

    return id;
}

function cancelIdleCallback(id) {
    if (g_Idle.has(id)) {
        clearTimeout(g_Idle.get(id));
        g_Idle.delete(id);
    }
}
/* }}} */

/* {{{ MessageChannel */
const s_Message = Symbol("message");

class MessageEvent extends Event {
    constructor(type, init = undefined) {
        if (arguments.length == 0) {
            throw new TypeError("MessageEvent constructor: At least 1 argument required, but only 0 passed");
        }

        super(type, init);

        init = init || {};

        this[s_Message] = {
            data: init.data === undefined ? null : init.data,
            origin: init.origin === undefined ? "" : String(init.origin),
            lastEventId: init.lastEventId === undefined ? "" : String(init.lastEventId),
            source: init.source === undefined ? null : init.source,
            ports: Object.freeze(init.ports ? Array.from(init.ports) : [])
        };
    }

    get data() { return this[s_Message].data; }
    get origin() { return this[s_Message].origin; }
    get lastEventId() { return this[s_Message].lastEventId; }
    get source() { return this[s_Message].source; }
    get ports() { return this[s_Message].ports; }
}

finishInterface(MessageEvent, "MessageEvent");

const s_Port = Symbol("port");
let g_CreatingPort = false;

class MessagePort extends EventTarget {
    constructor() {
        if (!g_CreatingPort) {
            throw new TypeError("Illegal constructor");
        }

        super();

        this[s_Port] = { other: null, started: false, closed: false, queue: [] };
    }

    postMessage(message, transfer = undefined) {
        const port = this[s_Port];
        const other = port.other;

        /* The message is copied now, and delivered by a task of its own */
        const data = structuredClone(message);

        if (port.closed || !other || other[s_Port].closed) {
            return;
        }

        const state = other[s_Port];

        state.queue.push(data);

        if (state.started) {
            flushPort(other);
        }
    }

    start() {
        const port = this[s_Port];

        if (!port.started) {
            port.started = true;
            flushPort(this);
        }
    }

    close() {
        const port = this[s_Port];

        port.closed = true;
        port.queue.length = 0;
    }
}

function flushPort(port) {
    const state = port[s_Port];

    while (state.queue.length) {
        const data = state.queue.shift();

        setImmediate(() => {
            if (!state.closed) {
                fire(port, new MessageEvent("message", { data }));
            }
        });
    }
}

defineEventHandler(MessagePort.prototype, "message");
defineEventHandler(MessagePort.prototype, "messageerror");

/* Setting onmessage starts the port, addEventListener() doesn't */
{
    const descriptor = Object.getOwnPropertyDescriptor(MessagePort.prototype, "onmessage");
    const set = descriptor.set;

    descriptor.set = function(value) {
        set.call(this, value);
        this.start();
    };

    Object.defineProperty(MessagePort.prototype, "onmessage", descriptor);
}

finishInterface(MessagePort, "MessagePort");

const s_Ports = Symbol("ports");

class MessageChannel {
    constructor() {
        g_CreatingPort = true;

        try {
            const port1 = new MessagePort(), port2 = new MessagePort();

            port1[s_Port].other = port2;
            port2[s_Port].other = port1;

            this[s_Ports] = [port1, port2];
        } finally {
            g_CreatingPort = false;
        }
    }

    get port1() { return this[s_Ports][0]; }
    get port2() { return this[s_Ports][1]; }
}

finishInterface(MessageChannel, "MessageChannel");
/* }}} */

/* {{{ console */
function extendConsole(console) {
    const counts = new Map(), timers = new Map();

    /* Called without the console, as in a browser : const { log } = console, promise.catch(console.error) */
    for (const name of ["log", "info", "warn", "error", "debug", "trace"]) {
        if (typeof console[name] == "function") {
            console[name] = console[name].bind(console);
        }
    }

    const define = (name, fn) => {
        if (typeof console[name] != "function") {
            console[name] = fn;
        }
    };

    define("debug", (...args) => console.log(...args));
    define("trace", (...args) => console.log(...args, "\n" + String(new Error().stack).split("\n").slice(1).join("\n")));
    define("dir", (value) => console.log(value));
    define("dirxml", (...args) => console.log(...args));
    define("table", (value) => console.log(value));
    define("assert", (condition, ...args) => {
        if (!condition) {
            console.error("Assertion failed" + (args.length ? ":" : ""), ...args);
        }
    });
    define("count", (label = "default") => {
        counts.set(label, (counts.get(label) || 0) + 1);
        console.log(`${label}: ${counts.get(label)}`);
    });
    define("countReset", (label = "default") => counts.delete(label));
    define("group", (...args) => {
        if (args.length) console.log(...args);
    });
    define("groupCollapsed", (...args) => console.group(...args));
    define("groupEnd", () => {});
    define("time", (label = "default") => timers.set(label, performance.now()));
    define("timeLog", (label = "default", ...args) => {
        if (timers.has(label)) {
            console.log(`${label}: ${(performance.now() - timers.get(label)).toFixed(3)}ms`, ...args);
        }
    });
    define("timeEnd", (label = "default") => {
        console.timeLog(label);
        timers.delete(label);
    });
    define("timeStamp", () => {});
}
/* }}} */

export { ErrorEvent, MessageEvent, MessagePort, MessageChannel, Navigator, reportError, fireError,
    requestIdleCallback, cancelIdleCallback, extendConsole };
