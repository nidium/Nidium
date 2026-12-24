/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    WebSocket as the web has it (an EventTarget, readyState, "error"), over the native one, which only calls
    onopen, onmessage and onclose. nidium's own : ping(), and the options (headers, rejectUnauthorized) as the
    last argument.
*/

import DOMException from "../dom/DOMException.js";
import { Event, EventTarget, fire, defineEventHandler, finishInterface } from "../dom/events.js";
import { MessageEvent } from "../dom/platform.js";

const Native = globalThis.WebSocket;

const CONNECTING = 0, OPEN = 1, CLOSING = 2, CLOSED = 3;
const s_Socket = Symbol("socket");

class CloseEvent extends Event {
    #code;
    #reason;
    #wasClean;

    constructor(type, init = undefined) {
        super(type, init);

        this.#code = init?.code === undefined ? 0 : init.code & 0xffff;
        this.#reason = init?.reason === undefined ? "" : String(init.reason);
        this.#wasClean = !!init?.wasClean;
    }

    get code() { return this.#code; }
    get reason() { return this.#reason; }
    get wasClean() { return this.#wasClean; }
}

finishInterface(CloseEvent, "CloseEvent");

class WebSocket extends EventTarget {
    constructor(url, protocols = undefined, options = undefined) {
        if (arguments.length == 0) {
            throw new TypeError("WebSocket constructor: At least 1 argument required, but only 0 passed");
        }

        super();

        if (typeof protocols == "object" && protocols !== null && !Array.isArray(protocols)) {
            options = protocols;
            protocols = undefined;
        }

        const list = protocols === undefined || protocols === null ? [] : [protocols].flat().map(String);
        const native = new Native(`${url}`, list.join(", "), options ?? {});
        const state = { native, readyState: CONNECTING, url: URL.parse(`${url}`)?.href ?? `${url}`, protocol: "" };

        this[s_Socket] = state;

        native.onopen = () => {
            /* close() was called before it was connected */
            if (state.readyState !== CONNECTING) {
                native.close();
                return;
            }

            state.readyState = OPEN;
            state.protocol = native.protocol;
            fire(this, new Event("open"));
        };

        native.onmessage = ({ data }) => {
            if (state.readyState === OPEN) {
                fire(this, new MessageEvent("message", { data }));
            }
        };

        native.onclose = () => {
            const failed = state.readyState === CONNECTING, asked = state.readyState === CLOSING;

            state.readyState = CLOSED;

            if (failed) {
                fire(this, new Event("error"));
            }

            /* The code the server gave isn't known : 1005 is "none was given", 1006 a connection that was lost */
            fire(this, new CloseEvent("close", { code: asked ? 1005 : 1006, wasClean: asked }));
        };
    }

    get url() { return this[s_Socket].url; }
    get readyState() { return this[s_Socket].readyState; }
    get protocol() { return this[s_Socket].protocol; }
    get extensions() { return ""; }
    get bufferedAmount() { return 0; }
    get binaryType() { return "arraybuffer"; }

    send(data) {
        const { native, readyState } = this[s_Socket];

        if (readyState === CONNECTING) {
            throw new DOMException("WebSocket.send: the connection isn't open yet", "InvalidStateError");
        }

        if (readyState !== OPEN) {
            return;
        }

        if (ArrayBuffer.isView(data)) {
            data = data.buffer.slice(data.byteOffset, data.byteOffset + data.byteLength);
        }

        native.send(data instanceof ArrayBuffer ? data : `${data}`);
    }

    ping() {
        const { native, readyState } = this[s_Socket];

        if (readyState === OPEN) {
            native.ping();
        }
    }

    close() {
        const state = this[s_Socket], { readyState } = state;

        if (readyState === CLOSING || readyState === CLOSED) {
            return;
        }

        state.readyState = CLOSING;

        /* While it connects there is nothing to say to the server : onopen closes it */
        if (readyState === OPEN) {
            state.native.close();
        }
    }
}

for (const [name, value] of Object.entries({ CONNECTING, OPEN, CLOSING, CLOSED })) {
    Object.defineProperty(WebSocket, name, { value, enumerable: true });
    Object.defineProperty(WebSocket.prototype, name, { value, enumerable: true });
}

for (const type of ["open", "message", "error", "close"]) {
    defineEventHandler(WebSocket.prototype, type);
}

finishInterface(WebSocket, "WebSocket");

for (const [name, value] of Object.entries({ WebSocket, CloseEvent })) {
    Object.defineProperty(globalThis, name, { value, writable: true, configurable: true, enumerable: false });
}
