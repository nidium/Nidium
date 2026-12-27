'use strict';

/*
    What stops the streams : the ones of the DOM. nidium-server and an application without DOM have none, and
    pipeline() and the async iterators need one that works : what they use of it, for them only
*/
class Signal {
    #listeners = new Set();
    aborted = false;
    reason = undefined;

    addEventListener(type, listener) {
        this.#listeners.add(listener);
    }

    removeEventListener(type, listener) {
        this.#listeners.delete(listener);
    }

    abort(reason) {
        if (this.aborted) {
            return;
        }

        const listeners = [...this.#listeners];

        this.aborted = true;
        this.reason = reason;
        this.#listeners.clear();

        for (const listener of listeners) {
            listener.call(this, { type: 'abort', target: this });
        }
    }
}

class Controller {
    signal = new Signal();

    abort(reason = Object.assign(new Error('This operation was aborted'), { name: 'AbortError', code: 'ABORT_ERR' })) {
        this.signal.abort(reason);
    }
}

const { AbortController = Controller, AbortSignal = Signal } = globalThis;

module.exports = { AbortController, AbortSignal };
