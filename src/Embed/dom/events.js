/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    Events of the DOM : https://dom.spec.whatwg.org/#events

    An EventTarget only knows its listeners. What makes a tree of them is
    the s_GetParent method, that the nodes override : dispatch() builds the
    path of an event with it.
*/

import DOMException from "./DOMException.js";

const s_Listeners = Symbol("listeners");
const s_Handlers = Symbol("handlers");
const s_GetParent = Symbol("getParent");
const s_Activation = Symbol("activationBehavior");
const s_PreActivation = Symbol("legacyPreActivationBehavior");
const s_CanceledActivation = Symbol("legacyCanceledActivationBehavior");
const s_IsMouseEvent = Symbol("isMouseEvent");

const s_Type = Symbol("type");
const s_Target = Symbol("target");
const s_CurrentTarget = Symbol("currentTarget");
const s_Phase = Symbol("phase");
const s_Flags = Symbol("flags");
const s_Path = Symbol("path");
const s_Trusted = Symbol("trusted");
const s_TimeStamp = Symbol("timeStamp");

const NONE = 0, CAPTURING_PHASE = 1, AT_TARGET = 2, BUBBLING_PHASE = 3;

/* Flags of an event */
const F_BUBBLES = 1, F_CANCELABLE = 2, F_COMPOSED = 4, F_STOP = 8, F_STOP_IMMEDIATE = 16, F_CANCELED = 32,
      F_PASSIVE = 64, F_INITIALIZED = 128, F_DISPATCH = 256;

/* The event whose listeners are running : window.event */
let g_CurrentEvent;

function report(error) {
    if (typeof globalThis.reportError == "function") {
        globalThis.reportError(error);
    } else {
        console.error(error && error.stack ? String(error) + "\n" + error.stack : String(error));
    }
}

/* {{{ Event */
const isTrusted = Object.getOwnPropertyDescriptor({
    get isTrusted() {
        return this[s_Trusted] === true;
    }
}, "isTrusted");

isTrusted.configurable = false;

class Event {
    constructor(type, init = undefined) {
        if (arguments.length == 0) {
            throw new TypeError("Event constructor: At least 1 argument required, but only 0 passed");
        }

        let flags = F_INITIALIZED;

        if (init !== undefined && init !== null) {
            if (typeof init != "object" && typeof init != "function") {
                throw new TypeError("Event constructor: Argument 2 can't be converted to a dictionary");
            }

            if (init.bubbles) flags |= F_BUBBLES;
            if (init.cancelable) flags |= F_CANCELABLE;
            if (init.composed) flags |= F_COMPOSED;
        }

        this[s_Type] = String(type);
        this[s_Target] = null;
        this[s_CurrentTarget] = null;
        this[s_Phase] = NONE;
        this[s_Flags] = flags;
        this[s_Path] = null;
        this[s_Trusted] = false;
        this[s_TimeStamp] = performance.now();

        /* An own property that can't be changed, as the specification wants */
        Object.defineProperty(this, "isTrusted", isTrusted);
    }

    get type() { return this[s_Type]; }
    get target() { return this[s_Target]; }
    get srcElement() { return this[s_Target]; }
    get currentTarget() { return this[s_CurrentTarget]; }
    get eventPhase() { return this[s_Phase]; }
    get bubbles() { return (this[s_Flags] & F_BUBBLES) != 0; }
    get cancelable() { return (this[s_Flags] & F_CANCELABLE) != 0; }
    get composed() { return (this[s_Flags] & F_COMPOSED) != 0; }
    get defaultPrevented() { return (this[s_Flags] & F_CANCELED) != 0; }
    get timeStamp() { return this[s_TimeStamp]; }

    get cancelBubble() {
        return (this[s_Flags] & F_STOP) != 0;
    }

    set cancelBubble(value) {
        if (value) {
            this[s_Flags] |= F_STOP;
        }
    }

    get returnValue() {
        return (this[s_Flags] & F_CANCELED) == 0;
    }

    set returnValue(value) {
        if (!value) {
            this.preventDefault();
        }
    }

    stopPropagation() {
        this[s_Flags] |= F_STOP;
    }

    stopImmediatePropagation() {
        this[s_Flags] |= F_STOP | F_STOP_IMMEDIATE;
    }

    preventDefault() {
        if ((this[s_Flags] & (F_CANCELABLE | F_PASSIVE)) == F_CANCELABLE) {
            this[s_Flags] |= F_CANCELED;
        }
    }

    composedPath() {
        const path = this[s_Path];

        /* Only while the event is dispatched. There is no closed tree to hide yet */
        return path && this[s_CurrentTarget] ? path.slice() : [];
    }

    initEvent(type, bubbles = false, cancelable = false) {
        if (arguments.length == 0) {
            throw new TypeError("Event.initEvent: At least 1 argument required, but only 0 passed");
        }

        if (this[s_Flags] & F_DISPATCH) {
            return;
        }

        this[s_Flags] = F_INITIALIZED | (bubbles ? F_BUBBLES : 0) | (cancelable ? F_CANCELABLE : 0);
        this[s_Type] = String(type);
        this[s_Target] = null;
    }
}

for (const [name, value] of [["NONE", NONE], ["CAPTURING_PHASE", CAPTURING_PHASE], ["AT_TARGET", AT_TARGET],
                             ["BUBBLING_PHASE", BUBBLING_PHASE]]) {
    Object.defineProperty(Event, name, { value, enumerable: true });
    Object.defineProperty(Event.prototype, name, { value, enumerable: true });
}

function finishInterface(cls, name) {
    const proto = cls.prototype;

    /* The members of an interface are enumerable, the ones of a class aren't */
    for (const key of Object.getOwnPropertyNames(proto)) {
        if (key != "constructor") {
            const descriptor = Object.getOwnPropertyDescriptor(proto, key);

            if (descriptor.configurable && !descriptor.enumerable) {
                descriptor.enumerable = true;
                Object.defineProperty(proto, key, descriptor);
            }
        }
    }

    Object.defineProperty(proto, Symbol.toStringTag, { value: name, configurable: true });
}

finishInterface(Event, "Event");

const s_Detail = Symbol("detail");

class CustomEvent extends Event {
    constructor(type, init = undefined) {
        if (arguments.length == 0) {
            throw new TypeError("CustomEvent constructor: At least 1 argument required, but only 0 passed");
        }

        super(type, init);

        this[s_Detail] = init !== undefined && init !== null && init.detail !== undefined ? init.detail : null;
    }

    get detail() {
        return this[s_Detail];
    }

    initCustomEvent(type, bubbles = false, cancelable = false, detail = null) {
        if (arguments.length == 0) {
            throw new TypeError("CustomEvent.initCustomEvent: At least 1 argument required, but only 0 passed");
        }

        if (this[s_Flags] & F_DISPATCH) {
            return;
        }

        this.initEvent(type, bubbles, cancelable);
        this[s_Detail] = detail;
    }
}

finishInterface(CustomEvent, "CustomEvent");
/* }}} */

/* {{{ EventTarget */

/*
    A listener : {callback, capture, once, passive, signal, removed}, and
    for the one of an "onxxx" attribute, handler: true (its callback is the
    value of the attribute, null when there is none)
*/
function flatten(options) {
    return typeof options == "boolean" ? options : options !== undefined && options !== null && !!options.capture;
}

/* Bare calls (addEventListener(...) in a script) are for the global object */
function receiver(self) {
    if (self === undefined || self === null) {
        self = globalThis;
    }

    if (self[s_Listeners] === undefined) {
        throw new TypeError("'this' does not implement interface EventTarget");
    }

    return self;
}

class EventTarget {
    constructor() {
        this[s_Listeners] = null;
    }

    addEventListener(type, callback, options = undefined) {
        const self = receiver(this);

        if (arguments.length < 2) {
            throw new TypeError("EventTarget.addEventListener: At least 2 arguments required");
        }

        let capture = false, once = false, passive = null, signal = null;

        if (typeof options == "boolean") {
            capture = options;
        } else if (options !== undefined && options !== null) {
            capture = !!options.capture;
            once = !!options.once;

            if (options.passive !== undefined) {
                passive = !!options.passive;
            }

            if (options.signal !== undefined) {
                signal = options.signal;

                if (signal === null || typeof signal != "object" || typeof signal.aborted != "boolean") {
                    throw new TypeError("EventTarget.addEventListener: 'signal' member of AddEventListenerOptions"
                        + " does not implement interface AbortSignal");
                }
            }
        }

        if (callback === undefined || callback === null) {
            return;
        }

        if (typeof callback != "function" && typeof callback != "object") {
            throw new TypeError("EventTarget.addEventListener: Argument 2 is not an object");
        }

        if (signal && signal.aborted) {
            return;
        }

        type = String(type);

        let all = self[s_Listeners];

        if (all === null) {
            all = self[s_Listeners] = new Map();
        }

        let list = all.get(type);

        if (list === undefined) {
            all.set(type, list = []);
        } else {
            for (let i = 0; i < list.length; i++) {
                if (list[i].callback === callback && list[i].capture === capture && !list[i].handler) {
                    return;
                }
            }
        }

        const listener = { callback, capture, once, passive: passive === true, handler: false, removed: false, unfollow: null };

        list.push(listener);

        if (self[s_Sources]) {
            holdDependent(self);
        }

        if (signal) {
            /* The signal can outlive it : it lets go of a listener that is removed */
            listener.unfollow = signal[s_AddAlgorithm](() => {
                removeListener(self, type, listener);
            });
        }
    }

    removeEventListener(type, callback, options = undefined) {
        const self = receiver(this);

        if (arguments.length < 2) {
            throw new TypeError("EventTarget.removeEventListener: At least 2 arguments required");
        }

        const all = self[s_Listeners];

        if (all === null || callback === undefined || callback === null) {
            return;
        }

        const capture = flatten(options);
        const list = all.get(String(type));

        if (list === undefined) {
            return;
        }

        for (let i = 0; i < list.length; i++) {
            if (list[i].callback === callback && list[i].capture === capture && !list[i].handler) {
                removeListener(self, String(type), list[i]);
                return;
            }
        }
    }

    dispatchEvent(event) {
        const self = receiver(this);

        if (arguments.length == 0) {
            throw new TypeError("EventTarget.dispatchEvent: At least 1 argument required, but only 0 passed");
        }

        if (event === null || typeof event != "object" || event[s_Flags] === undefined) {
            throw new TypeError("EventTarget.dispatchEvent: Argument 1 does not implement interface Event");
        }

        if ((event[s_Flags] & (F_DISPATCH | F_INITIALIZED)) != F_INITIALIZED) {
            throw new DOMException("An attempt was made to use an object that is not, or is no longer, usable",
                                   "InvalidStateError");
        }

        event[s_Trusted] = false;

        return dispatch(self, event);
    }

    /* The target the events go to after this one : none, unless it is in a tree */
    [s_GetParent](event) {
        return null;
    }
}

finishInterface(EventTarget, "EventTarget");

function removeListener(target, type, listener) {
    const all = target[s_Listeners];
    const list = all ? all.get(type) : undefined;

    listener.removed = true;

    if (listener.unfollow) {
        listener.unfollow();
        listener.unfollow = null;
    }

    if (list === undefined) {
        return;
    }

    const index = list.indexOf(listener);

    if (index != -1) {
        /* A copy : a dispatch that is going on keeps the list it started with */
        if (list.length == 1) {
            all.delete(type);
        } else {
            const copy = list.slice();
            copy.splice(index, 1);
            all.set(type, copy);
        }
    }

    if (target[s_Sources]) {
        holdDependent(target);
    }
}

/* Runs the listeners of |target| for this phase. Returns false once the propagation is stopped */
function invoke(target, event, phase) {
    const all = target[s_Listeners];

    if (event[s_Flags] & F_STOP) {
        return false;
    }

    if (all === null || all === undefined) {
        return true;
    }

    /* Never modified in place : see removeListener() and the push of a new list below */
    const list = all.get(event[s_Type]);

    if (list === undefined) {
        return true;
    }

    event[s_CurrentTarget] = target;

    const count = list.length;

    for (let i = 0; i < count; i++) {
        const listener = list[i];

        if (listener.removed
            || (phase == CAPTURING_PHASE && !listener.capture)
            || (phase == BUBBLING_PHASE && listener.capture)) {
            continue;
        }

        let callback = listener.callback;

        if (listener.handler) {
            callback = callback.value;

            if (callback === null) {
                continue;
            }
        }

        if (listener.once) {
            removeListener(target, event[s_Type], listener);
        }

        const previous = g_CurrentEvent;

        g_CurrentEvent = event;

        if (listener.passive) {
            event[s_Flags] |= F_PASSIVE;
        }

        try {
            if (listener.handler) {
                if (target === globalThis && event[s_Type] == "error" && "lineno" in event) {
                    /* window.onerror gets the error itself, and cancels the event by returning true */
                    if (callback.call(target, event.message, event.filename, event.lineno, event.colno,
                                      event.error) === true) {
                        event.preventDefault();
                    }
                } else if (callback.call(target, event) === false) {
                    /* An "onxxx" attribute : returning false cancels the event */
                    event.preventDefault();
                }
            } else if (typeof callback == "function") {
                callback.call(target, event);
            } else {
                const handleEvent = callback.handleEvent;

                if (typeof handleEvent != "function") {
                    throw new TypeError("The handleEvent property of the listener is not a function");
                }

                handleEvent.call(callback, event);
            }
        } catch (e) {
            report(e);
        }

        event[s_Flags] &= ~F_PASSIVE;
        g_CurrentEvent = previous;

        if (event[s_Flags] & F_STOP_IMMEDIATE) {
            return false;
        }
    }

    return true;
}

/*
    https://dom.spec.whatwg.org/#concept-event-dispatch, without what the
    shadow trees add (retargeting) : the target is the same along the path.
    Returns false when the event was canceled.
*/
function dispatch(target, event) {
    event[s_Flags] |= F_DISPATCH;
    event[s_Target] = target;

    let parent = target[s_GetParent](event);
    let activation = null;

    /* A click of the mouse does what the element clicked is for, unless a listener cancels it */
    const isClick = event[s_Type] == "click" && event[s_IsMouseEvent] === true;

    if (parent === null) {
        /* The common case of an object that isn't in a tree : no path to build */
        if (isClick && typeof target[s_Activation] == "function") {
            activation = target;

            if (typeof activation[s_PreActivation] == "function") {
                activation[s_PreActivation](event);
            }
        }

        event[s_Path] = [target];
        event[s_Phase] = AT_TARGET;

        if (invoke(target, event, CAPTURING_PHASE)) {
            invoke(target, event, BUBBLING_PHASE);
        }
    } else {
        const path = [target];

        while (parent !== null) {
            path.push(parent);
            parent = parent[s_GetParent](event);
        }

        event[s_Path] = path;

        /* The first target of the path with something to do once a click was dispatched */
        if (isClick) {
            for (let i = 0; i < path.length; i++) {
                if (typeof path[i][s_Activation] == "function") {
                    if (i == 0 || (event[s_Flags] & F_BUBBLES)) {
                        activation = path[i];
                    }
                    break;
                }
            }

            /* A checkbox is checked before the listeners run, and unchecked if they cancel the click */
            if (activation !== null && typeof activation[s_PreActivation] == "function") {
                activation[s_PreActivation](event);
            }
        }

        let running = true;

        event[s_Phase] = CAPTURING_PHASE;

        for (let i = path.length - 1; i > 0 && running; i--) {
            running = invoke(path[i], event, CAPTURING_PHASE);
        }

        if (running) {
            event[s_Phase] = AT_TARGET;
            running = invoke(target, event, CAPTURING_PHASE) && invoke(target, event, BUBBLING_PHASE);
        }

        if (running && (event[s_Flags] & F_BUBBLES)) {
            event[s_Phase] = BUBBLING_PHASE;

            for (let i = 1; i < path.length && running; i++) {
                running = invoke(path[i], event, BUBBLING_PHASE);
            }
        }
    }

    event[s_Phase] = NONE;
    event[s_CurrentTarget] = null;
    event[s_Path] = null;
    event[s_Flags] &= ~(F_DISPATCH | F_STOP | F_STOP_IMMEDIATE);

    const canceled = (event[s_Flags] & F_CANCELED) != 0;

    if (activation !== null) {
        if (!canceled) {
            activation[s_Activation](event);
        } else if (typeof activation[s_CanceledActivation] == "function") {
            activation[s_CanceledActivation](event);
        }
    }

    return !canceled;
}

/* Dispatches an event made by nidium itself (isTrusted is true) */
function fire(target, event) {
    event[s_Trusted] = true;

    return dispatch(target, event);
}

/* An event of document.createEvent() : it has to be given a type by initEvent() */
function createUninitialized(constructor) {
    const event = new constructor("");

    event[s_Flags] &= ~F_INITIALIZED;

    return event;
}

/*
    Defines the "on<type>" attribute of an interface : its value is a
    listener that keeps the place it got when it was first set
*/
function defineEventHandler(proto, type) {
    Object.defineProperty(proto, "on" + type, {
        enumerable: true,
        configurable: true,
        get() {
            const handlers = this[s_Handlers];
            const handler = handlers ? handlers.get(type) : undefined;

            return handler ? handler.value : null;
        },
        set(value) {
            if (typeof value != "function" && (typeof value != "object" || value === null)) {
                value = null;
            } else if (typeof value != "function") {
                /* An object that isn't callable is ignored, as null */
                value = null;
            }

            let handlers = this[s_Handlers];

            if (!handlers) {
                handlers = this[s_Handlers] = new Map();
            }

            let handler = handlers.get(type);

            if (handler) {
                handler.value = value;

                if (this[s_Sources]) {
                    holdDependent(this);
                }
                return;
            }

            if (value === null) {
                return;
            }

            handler = { value };
            handlers.set(type, handler);

            let all = this[s_Listeners];

            if (all === null || all === undefined) {
                all = this[s_Listeners] = new Map();
            }

            const list = all.get(type);
            const listener = { callback: handler, capture: false, once: false, passive: false, handler: true,
                               removed: false };

            /* A new list : see invoke() */
            all.set(type, list ? list.concat(listener) : [listener]);

            if (this[s_Sources]) {
                holdDependent(this);
            }
        }
    });
}
/* }}} */

/* {{{ AbortController, AbortSignal */
const s_AddAlgorithm = Symbol("addAbortAlgorithm");
const s_Aborted = Symbol("aborted");
const s_Reason = Symbol("reason");
const s_Algorithms = Symbol("algorithms");
const s_Sources = Symbol("sources");
const s_Dependents = Symbol("dependents");
const s_Held = Symbol("held");
const s_Signal = Symbol("signal");

let g_Constructing = false;

/* What a signal that lives long has of the ones that followed it goes with them */
const g_Dependents = new FinalizationRegistry(({ source, ref }) => source.deref()?.[s_Dependents].delete(ref));

function createSignal() {
    g_Constructing = true;

    try {
        return new AbortSignal();
    } finally {
        g_Constructing = false;
    }
}

/*
    The signals AbortSignal.any() follows only have a weak reference to the one it gives, which goes when nobody
    uses it. One that has something to do when it aborts (a listener, "onabort", an algorithm) can't: nothing else
    may refer to it, and its listeners would never be told. They keep it as long as it has.
*/
function holdDependent(signal) {
    const abort = signal[s_Listeners]?.get("abort");
    const held = !signal[s_Aborted]
        && (!!signal[s_Algorithms] || !!abort?.some((listener) => !listener.handler || listener.callback.value !== null));

    for (const source of signal[s_Sources]) {
        if (held) {
            (source[s_Held] ??= new Set()).add(signal);
        } else {
            source[s_Held]?.delete(signal);
        }
    }
}

function signalAbort(signal, reason) {
    if (signal[s_Aborted]) {
        return;
    }

    /* The signals that follow this one are aborted before any event is fired */
    const toFire = [];
    const mark = (target) => {
        target[s_Aborted] = true;
        target[s_Reason] = reason;
        toFire.push(target);

        if (target[s_Sources]) {
            holdDependent(target);
        }
    };

    mark(signal);

    if (signal[s_Dependents]) {
        for (const ref of signal[s_Dependents]) {
            const dependent = ref.deref();

            if (dependent && !dependent[s_Aborted]) {
                mark(dependent);
            }
        }
    }

    for (const target of toFire) {
        const algorithms = target[s_Algorithms];

        target[s_Algorithms] = null;

        if (algorithms) {
            for (const algorithm of algorithms) {
                algorithm();
            }
        }

        fire(target, new Event("abort"));
    }
}

class AbortSignal extends EventTarget {
    constructor() {
        if (!g_Constructing) {
            throw new TypeError("Illegal constructor");
        }

        super();

        this[s_Aborted] = false;
        this[s_Reason] = undefined;
        this[s_Algorithms] = null;
        this[s_Sources] = null;
        this[s_Dependents] = null;
        this[s_Held] = null;
    }

    static abort(reason = undefined) {
        const signal = createSignal();

        signal[s_Aborted] = true;
        signal[s_Reason] = reason !== undefined ? reason : new DOMException("The operation was aborted", "AbortError");

        return signal;
    }

    static timeout(milliseconds) {
        if (arguments.length == 0) {
            throw new TypeError("AbortSignal.timeout: At least 1 argument required, but only 0 passed");
        }

        milliseconds = Number(milliseconds);

        if (!Number.isFinite(milliseconds) || milliseconds < 0 || milliseconds > Number.MAX_SAFE_INTEGER) {
            throw new TypeError("AbortSignal.timeout: Argument 1 is out of range");
        }

        const signal = createSignal();

        /* The timer keeps the signal until then */
        setTimeout(() => {
            signalAbort(signal, new DOMException("The operation timed out", "TimeoutError"));
        }, milliseconds);

        return signal;
    }

    static any(signals) {
        if (signals === null || signals === undefined || typeof signals[Symbol.iterator] != "function") {
            throw new TypeError("AbortSignal.any: Argument 1 can't be converted to a sequence");
        }

        const list = Array.from(signals);

        for (const signal of list) {
            if (signal === null || typeof signal != "object" || signal[s_Aborted] === undefined) {
                throw new TypeError("AbortSignal.any: Element of argument 1 does not implement interface AbortSignal");
            }
        }

        const result = createSignal();

        for (const signal of list) {
            if (signal[s_Aborted]) {
                result[s_Aborted] = true;
                result[s_Reason] = signal[s_Reason];

                return result;
            }
        }

        /* Follows the signals that can abort by themselves, not other dependent ones */
        const sources = new Set();

        for (const signal of list) {
            if (signal[s_Sources]) {
                for (const source of signal[s_Sources]) {
                    sources.add(source);
                }
            } else {
                sources.add(signal);
            }
        }

        result[s_Sources] = sources;

        const ref = new WeakRef(result);

        for (const source of sources) {
            source[s_Dependents] ??= new Set();
            source[s_Dependents].add(ref);
            g_Dependents.register(result, { source: new WeakRef(source), ref });
        }

        return result;
    }

    get aborted() {
        return this[s_Aborted];
    }

    get reason() {
        return this[s_Reason];
    }

    throwIfAborted() {
        if (this[s_Aborted]) {
            throw this[s_Reason];
        }
    }

    /* What has to be done when the signal aborts, before its listeners are told. Gives what forgets it. */
    [s_AddAlgorithm](algorithm) {
        if (this[s_Aborted]) {
            return null;
        }

        if (!this[s_Algorithms]) {
            this[s_Algorithms] = new Set();
        }

        this[s_Algorithms].add(algorithm);

        if (this[s_Sources]) {
            holdDependent(this);
        }

        return () => {
            const algorithms = this[s_Algorithms];

            if (algorithms !== null && algorithms.delete(algorithm) && algorithms.size === 0) {
                this[s_Algorithms] = null;

                if (this[s_Sources]) {
                    holdDependent(this);
                }
            }
        };
    }
}

defineEventHandler(AbortSignal.prototype, "abort");
finishInterface(AbortSignal, "AbortSignal");

class AbortController {
    constructor() {
        this[s_Signal] = createSignal();
    }

    get signal() {
        return this[s_Signal];
    }

    abort(reason = undefined) {
        signalAbort(this[s_Signal],
            reason !== undefined ? reason : new DOMException("The operation was aborted", "AbortError"));
    }
}

finishInterface(AbortController, "AbortController");
/* }}} */

const currentEvent = () => g_CurrentEvent;
const symbols = {
    s_Listeners, s_Handlers, s_GetParent, s_Activation, s_PreActivation, s_CanceledActivation, s_IsMouseEvent, s_Type, s_Target, s_CurrentTarget, s_Flags, s_Trusted,
    s_AddAlgorithm
};

export { Event, CustomEvent, EventTarget, AbortController, AbortSignal, dispatch, fire, defineEventHandler,
    finishInterface, report, createUninitialized, currentEvent, symbols };
