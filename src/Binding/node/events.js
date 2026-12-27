'use strict';

// EventEmitter, as the one of Node.js

const {
    codes: { ERR_INVALID_ARG_TYPE, ERR_UNHANDLED_ERROR },
    AbortError, inspect, validateAbortSignal, validateBoolean, validateFunction, validateNumber, validateString
} = require('internal/errors');

const kCapture = Symbol('kCapture');
const kErrorMonitor = Symbol('events.errorMonitor');
const kRejection = Symbol.for('nodejs.rejection');

let defaultMaxListeners = 10;

function EventEmitter(opts) {
    EventEmitter.init.call(this, opts);
}

module.exports = EventEmitter;

EventEmitter.prototype._events = undefined;
EventEmitter.prototype._eventsCount = 0;
EventEmitter.prototype._maxListeners = undefined;

Object.defineProperty(EventEmitter.prototype, kCapture, { value: false, writable: true, enumerable: false });

EventEmitter.init = function(opts) {
    if (this._events === undefined || this._events === Object.getPrototypeOf(this)._events) {
        this._events = { __proto__: null };
        this._eventsCount = 0;
    }

    this._maxListeners = this._maxListeners || undefined;

    if (opts?.captureRejections) {
        validateBoolean(opts.captureRejections, 'options.captureRejections');
        this[kCapture] = true;
    } else {
        this[kCapture] = EventEmitter.prototype[kCapture];
    }
};

function checkListener(listener) {
    validateFunction(listener, 'listener');
}

function limitOf(emitter) {
    return emitter._maxListeners === undefined ? defaultMaxListeners : emitter._maxListeners;
}

EventEmitter.prototype.setMaxListeners = function setMaxListeners(n) {
    validateNumber(n, 'setMaxListeners', 0);
    this._maxListeners = n;

    return this;
};

EventEmitter.prototype.getMaxListeners = function getMaxListeners() {
    return limitOf(this);
};

// {{{ emit()
function onRejection(emitter, error, type, args) {
    if (typeof emitter[kRejection] == 'function') {
        emitter[kRejection](error, type, ...args);
        return;
    }

    // The listener of "error" may be async too : it isn't captured then
    const before = emitter[kCapture];

    try {
        emitter[kCapture] = false;
        emitter.emit('error', error);
    } finally {
        emitter[kCapture] = before;
    }
}

function capture(emitter, promise, type, args) {
    if (!emitter[kCapture] || promise === null || promise === undefined) {
        return;
    }

    try {
        const { then } = promise;

        if (typeof then == 'function') {
            then.call(promise, undefined, (error) => native.nextTick(onRejection, [emitter, error, type, args]));
        }
    } catch (error) {
        emitter.emit('error', error);
    }
}

EventEmitter.prototype.emit = function emit(type, ...args) {
    const events = this._events;

    if (type === 'error') {
        if (events !== undefined && events[kErrorMonitor] !== undefined) {
            this.emit(kErrorMonitor, ...args);
        }

        if (events === undefined || events.error === undefined) {
            const error = args[0];

            if (error instanceof Error) {
                throw error;
            }

            const unhandled = new ERR_UNHANDLED_ERROR(args.length > 0 ? inspect(error) : undefined);

            unhandled.context = error;
            throw unhandled;
        }
    } else if (events === undefined) {
        return false;
    }

    const handler = events[type];

    if (handler === undefined) {
        return false;
    }

    if (typeof handler == 'function') {
        const result = handler.apply(this, args);

        if (result !== undefined && result !== null) {
            capture(this, result, type, args);
        }
    } else {
        // The ones there are now, whatever they add or remove
        for (const listener of handler.slice()) {
            const result = listener.apply(this, args);

            if (result !== undefined && result !== null) {
                capture(this, result, type, args);
            }
        }
    }

    return true;
};
// }}}

// {{{ Listeners
function add(target, type, listener, prepend) {
    checkListener(listener);

    let events = target._events;

    if (events === undefined) {
        events = target._events = { __proto__: null };
        target._eventsCount = 0;
    } else if (events.newListener !== undefined) {
        // Before it's added : a listener of "newListener" may add another one before it
        target.emit('newListener', type, listener.listener ?? listener);
        events = target._events;
    }

    const existing = events[type];

    if (existing === undefined) {
        events[type] = listener;
        target._eventsCount++;
        return target;
    }

    if (typeof existing == 'function') {
        events[type] = prepend ? [listener, existing] : [existing, listener];
    } else if (prepend) {
        existing.unshift(listener);
    } else {
        existing.push(listener);
    }

    const all = events[type];
    const max = limitOf(target);

    if (max > 0 && all.length > max && !all.warned) {
        all.warned = true;

        const name = target.constructor?.name || 'EventEmitter';
        const warning = new Error(`Possible EventEmitter memory leak detected. ${all.length} ${String(type)} listeners `
            + `added to [${name}]. MaxListeners is ${max}. Use emitter.setMaxListeners() to increase limit`);

        warning.name = 'MaxListenersExceededWarning';
        warning.emitter = target;
        warning.type = type;
        warning.count = all.length;
        native.global.emitWarning(warning);
    }

    return target;
}

EventEmitter.prototype.addListener = function addListener(type, listener) {
    return add(this, type, listener, false);
};

EventEmitter.prototype.on = EventEmitter.prototype.addListener;

EventEmitter.prototype.prependListener = function prependListener(type, listener) {
    return add(this, type, listener, true);
};

function onceWrapper() {
    if (!this.fired) {
        this.target.removeListener(this.type, this.wrapped);
        this.fired = true;

        return this.listener.apply(this.target, arguments);
    }
}

function wrapOnce(target, type, listener) {
    const state = { fired: false, wrapped: undefined, target, type, listener };
    const wrapped = onceWrapper.bind(state);

    wrapped.listener = listener;
    state.wrapped = wrapped;

    return wrapped;
}

EventEmitter.prototype.once = function once(type, listener) {
    checkListener(listener);
    this.on(type, wrapOnce(this, type, listener));

    return this;
};

EventEmitter.prototype.prependOnceListener = function prependOnceListener(type, listener) {
    checkListener(listener);
    this.prependListener(type, wrapOnce(this, type, listener));

    return this;
};

EventEmitter.prototype.removeListener = function removeListener(type, listener) {
    checkListener(listener);

    const events = this._events;
    const list = events === undefined ? undefined : events[type];

    if (list === undefined) {
        return this;
    }

    if (list === listener || list.listener === listener) {
        this._eventsCount--;

        if (this._eventsCount === 0) {
            this._events = { __proto__: null };
        } else {
            delete events[type];
        }
        if (events.removeListener) {
            this.emit('removeListener', type, list.listener || listener);
        }
    } else if (typeof list != 'function') {
        const at = list.findLastIndex((item) => item === listener || item.listener === listener);

        if (at < 0) {
            return this;
        }

        list.splice(at, 1);

        if (list.length === 1) {
            events[type] = list[0];
        }
        if (events.removeListener !== undefined) {
            this.emit('removeListener', type, listener);
        }
    }

    return this;
};

EventEmitter.prototype.off = EventEmitter.prototype.removeListener;

EventEmitter.prototype.removeAllListeners = function removeAllListeners(type) {
    const events = this._events;

    if (events === undefined) {
        return this;
    }

    if (events.removeListener === undefined) {
        if (arguments.length === 0) {
            this._events = { __proto__: null };
            this._eventsCount = 0;
        } else if (events[type] !== undefined) {
            if (--this._eventsCount === 0) {
                this._events = { __proto__: null };
            } else {
                delete events[type];
            }
        }
        return this;
    }

    // Someone listens to what is removed
    if (arguments.length === 0) {
        for (const key of Reflect.ownKeys(events)) {
            if (key !== 'removeListener') {
                this.removeAllListeners(key);
            }
        }
        this.removeAllListeners('removeListener');
        this._events = { __proto__: null };
        this._eventsCount = 0;

        return this;
    }

    const listeners = events[type];

    if (typeof listeners == 'function') {
        this.removeListener(type, listeners);
    } else if (listeners !== undefined) {
        for (let i = listeners.length - 1; i >= 0; i--) {
            this.removeListener(type, listeners[i]);
        }
    }

    return this;
};

function listenersOf(emitter, type, unwrap) {
    const found = emitter._events?.[type];

    if (found === undefined) {
        return [];
    }

    const all = typeof found == 'function' ? [found] : found.slice();

    return unwrap ? all.map((listener) => listener.listener || listener) : all;
}

EventEmitter.prototype.listeners = function listeners(type) {
    return listenersOf(this, type, true);
};

EventEmitter.prototype.rawListeners = function rawListeners(type) {
    return listenersOf(this, type, false);
};

EventEmitter.prototype.listenerCount = function listenerCount(type, listener) {
    const found = this._events?.[type];

    if (found === undefined) {
        return 0;
    }
    if (listener !== undefined && listener !== null) {
        return listenersOf(this, type, false).filter((item) => item === listener || item.listener === listener).length;
    }

    return typeof found == 'function' ? 1 : found.length;
};

EventEmitter.prototype.eventNames = function eventNames() {
    return this._eventsCount > 0 ? Reflect.ownKeys(this._events) : [];
};
// }}}

// {{{ Of the module
function isEventTarget(emitter) {
    return typeof emitter?.addEventListener == 'function';
}

function listen(emitter, name, listener, flags) {
    if (typeof emitter.on == 'function') {
        if (flags?.once) {
            emitter.once(name, listener);
        } else {
            emitter.on(name, listener);
        }
    } else if (isEventTarget(emitter)) {
        emitter.addEventListener(name, listener, flags);
    } else {
        throw new ERR_INVALID_ARG_TYPE('emitter', 'EventEmitter', emitter);
    }
}

function unlisten(emitter, name, listener, flags) {
    if (typeof emitter.removeListener == 'function') {
        emitter.removeListener(name, listener);
    } else if (isEventTarget(emitter)) {
        emitter.removeEventListener(name, listener, flags);
    } else {
        throw new ERR_INVALID_ARG_TYPE('emitter', 'EventEmitter', emitter);
    }
}

async function once(emitter, name, options = {}) {
    const signal = options?.signal;

    validateAbortSignal(signal, 'options.signal');

    if (signal?.aborted) {
        throw new AbortError(undefined, { cause: signal.reason });
    }

    return new Promise((resolve, reject) => {
        const done = () => {
            if (typeof emitter.removeListener == 'function') {
                emitter.removeListener('error', onError);
            }
            signal?.removeEventListener('abort', onAbort);
        };
        const onError = (error) => {
            emitter.removeListener(name, resolver);
            done();
            reject(error);
        };
        const resolver = (...args) => {
            done();
            resolve(args);
        };
        const onAbort = () => {
            unlisten(emitter, name, resolver);
            done();
            reject(new AbortError(undefined, { cause: signal.reason }));
        };

        listen(emitter, name, resolver, { once: true });

        if (name !== 'error' && typeof emitter.once == 'function') {
            // Only the ones of an EventEmitter : an EventTarget has no such meaning for it
            emitter.once('error', onError);
        }
        signal?.addEventListener('abort', onAbort, { once: true });
    });
}

function on(emitter, event, options = {}) {
    const signal = options?.signal;

    validateAbortSignal(signal, 'options.signal');

    if (signal?.aborted) {
        throw new AbortError(undefined, { cause: signal.reason });
    }

    const closeOn = options?.close ?? [];
    const high = options?.highWaterMark ?? options?.highWatermark ?? Number.MAX_SAFE_INTEGER;
    const low = options?.lowWaterMark ?? options?.lowWatermark ?? 1;
    const events = [], promises = [];
    let error = null, finished = false, paused = false;

    const onEvent = (...args) => {
        const promise = promises.shift();

        if (promise !== undefined) {
            promise.resolve({ value: args, done: false });
            return;
        }

        events.push(args);

        if (!paused && events.length > high) {
            paused = true;
            emitter.pause?.();
        }
    };
    const stop = () => {
        unlisten(emitter, event, onEvent);
        if (event !== 'error' && typeof emitter.on == 'function') {
            emitter.removeListener('error', onError);
        }
        for (const name of closeOn) {
            unlisten(emitter, name, close);
        }
        signal?.removeEventListener('abort', onAbort);
    };
    const close = () => {
        stop();
        finished = true;

        for (const promise of promises.splice(0)) {
            promise.resolve({ value: undefined, done: true });
        }

        return Promise.resolve({ value: undefined, done: true });
    };
    const onError = (err) => {
        const promise = promises.shift();

        if (promise === undefined) {
            error = err;
        } else {
            promise.reject(err);
        }
        close();
    };
    const onAbort = () => onError(new AbortError(undefined, { cause: signal?.reason }));

    listen(emitter, event, onEvent);
    if (event !== 'error' && typeof emitter.on == 'function') {
        emitter.on('error', onError);
    }
    for (const name of closeOn) {
        listen(emitter, name, close);
    }
    signal?.addEventListener('abort', onAbort, { once: true });

    return Object.setPrototypeOf({
        next() {
            if (events.length > 0) {
                const value = events.shift();

                if (paused && events.length < low) {
                    paused = false;
                    emitter.resume?.();
                }

                return Promise.resolve({ value, done: false });
            }
            if (error !== null) {
                const failed = Promise.reject(error);

                error = null;

                return failed;
            }
            if (finished) {
                return Promise.resolve({ value: undefined, done: true });
            }

            return new Promise((resolve, reject) => promises.push({ resolve, reject }));
        },
        return() {
            return close();
        },
        throw(err) {
            if (!(err instanceof Error)) {
                throw new ERR_INVALID_ARG_TYPE('EventEmitter.AsyncIterator', 'Error', err);
            }
            onError(err);
        },
        [Symbol.asyncIterator]() {
            return this;
        }
    }, Object.getPrototypeOf(Object.getPrototypeOf(async function* () {}.prototype)));
}

function getEventListeners(emitter, type) {
    if (typeof emitter?.listeners == 'function') {
        return emitter.listeners(type);
    }

    throw new ERR_INVALID_ARG_TYPE('emitter', ['EventEmitter'], emitter);
}

const targetLimits = new WeakMap();

function getMaxListeners(emitter) {
    if (typeof emitter?.getMaxListeners == 'function') {
        return limitOf(emitter);
    }
    if (isEventTarget(emitter)) {
        return targetLimits.get(emitter)
            ?? (typeof AbortSignal == 'function' && emitter instanceof AbortSignal ? 0 : defaultMaxListeners);
    }

    throw new ERR_INVALID_ARG_TYPE('emitter', ['EventEmitter', 'EventTarget'], emitter);
}

function setMaxListeners(n = defaultMaxListeners, ...targets) {
    validateNumber(n, 'setMaxListeners', 0);

    if (targets.length === 0) {
        defaultMaxListeners = n;
        return;
    }

    for (const target of targets) {
        if (typeof target?.setMaxListeners == 'function') {
            target.setMaxListeners(n);
        } else if (isEventTarget(target)) {
            targetLimits.set(target, n);
        } else {
            throw new ERR_INVALID_ARG_TYPE('eventTargets', ['EventEmitter', 'EventTarget'], target);
        }
    }
}

function addAbortListener(signal, listener) {
    if (signal === undefined) {
        throw new ERR_INVALID_ARG_TYPE('signal', 'AbortSignal', signal);
    }
    validateAbortSignal(signal, 'signal');
    validateFunction(listener, 'listener');

    let remove;

    if (signal.aborted) {
        queueMicrotask(() => listener());
    } else {
        signal.addEventListener('abort', listener, { once: true });
        remove = () => signal.removeEventListener('abort', listener);
    }

    return {
        [Symbol.dispose]() {
            remove?.();
        }
    };
}

Object.assign(EventEmitter, {
    EventEmitter, once, on, getEventListeners, getMaxListeners, setMaxListeners, addAbortListener,
    usingDomains: false,
    captureRejectionSymbol: kRejection,
    errorMonitor: kErrorMonitor,
    listenerCount(emitter, type) {
        return typeof emitter.listenerCount == 'function' ? emitter.listenerCount(type)
            : EventEmitter.prototype.listenerCount.call(emitter, type);
    }
});

Object.defineProperties(EventEmitter, {
    captureRejections: {
        enumerable: true,
        get: () => EventEmitter.prototype[kCapture],
        set(value) {
            validateBoolean(value, 'EventEmitter.captureRejections');
            EventEmitter.prototype[kCapture] = value;
        }
    },
    defaultMaxListeners: {
        enumerable: true,
        get: () => defaultMaxListeners,
        set(value) {
            validateNumber(value, 'defaultMaxListeners', 0);
            defaultMaxListeners = value;
        }
    }
});
// }}}
