/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jswebgpuscript_h__
#define binding_jswebgpuscript_h__

/*
    The classes of WebGPU that are plain JS (its errors, and the event of the
    ones nobody caught) : the body of a function that defines them on the
    global object (|this|) and returns what JSWebGPU.cpp calls.
*/
static const char g_WebGPUScript[] = R"NIDIUMJS(
"use strict";

const global = this;

function expose(cls, name) {
    const proto = cls.prototype;

    for (const key of Object.getOwnPropertyNames(proto)) {
        if (key != "constructor") {
            Object.defineProperty(proto, key, { enumerable: true });
        }
    }

    Object.defineProperty(proto, Symbol.toStringTag, { value: name, configurable: true });
    Object.defineProperty(global, name, { value: cls, writable: true, configurable: true });
}

class GPUError {
    #message;

    constructor(message) {
        if (new.target === GPUError) {
            throw new TypeError("Illegal constructor");
        }

        if (arguments.length < 1) {
            throw new TypeError(`${new.target.name} constructor: 1 argument required, but only 0 given`);
        }

        this.#message = String(message);
    }

    get message() {
        return this.#message;
    }
}

class GPUValidationError extends GPUError {}
class GPUOutOfMemoryError extends GPUError {}
class GPUInternalError extends GPUError {}

// A DOMException on the web : an Error here, the DOM isn't always loaded
class GPUPipelineError extends Error {
    #reason;

    constructor(message = "", options) {
        if (options === null || typeof options != "object" || options.reason === undefined) {
            throw new TypeError("GPUPipelineError constructor: 'reason' is required");
        }

        const reason = String(options.reason);

        if (reason != "validation" && reason != "internal") {
            throw new TypeError(`GPUPipelineError constructor: '${reason}' is not a valid GPUPipelineErrorReason`);
        }

        super(String(message));
        this.#reason = reason;
    }

    get name() {
        return "GPUPipelineError";
    }

    get reason() {
        return this.#reason;
    }
}

class GPUUncapturedErrorEvent {
    #type;
    #error;
    #canceled = false;

    constructor(type, init) {
        if (arguments.length < 2) {
            throw new TypeError("GPUUncapturedErrorEvent constructor: 2 arguments required");
        }

        if (init === null || typeof init != "object" || !(init.error instanceof GPUError)) {
            throw new TypeError("GPUUncapturedErrorEvent constructor: 'error' is not a GPUError");
        }

        this.#type = String(type);
        this.#error = init.error;
    }

    get type() {
        return this.#type;
    }

    get error() {
        return this.#error;
    }

    get cancelable() {
        return true;
    }

    get defaultPrevented() {
        return this.#canceled;
    }

    preventDefault() {
        this.#canceled = true;
    }
}

expose(GPUError, "GPUError");
expose(GPUValidationError, "GPUValidationError");
expose(GPUOutOfMemoryError, "GPUOutOfMemoryError");
expose(GPUInternalError, "GPUInternalError");
expose(GPUPipelineError, "GPUPipelineError");
expose(GPUUncapturedErrorEvent, "GPUUncapturedErrorEvent");

// The values of WGPUErrorType
const VALIDATION = 2, OUT_OF_MEMORY = 3;

function error(type, message) {
    switch (type) {
        case VALIDATION: return new GPUValidationError(message);
        case OUT_OF_MEMORY: return new GPUOutOfMemoryError(message);
        default: return new GPUInternalError(message);
    }
}

return {
    error,

    pipelineError(message, reason) {
        return new GPUPipelineError(message, { reason });
    },

    // An error no scope of the device caught : an event, and a line on the console unless a listener cancels it
    uncaptured(device, type, message) {
        const event = new GPUUncapturedErrorEvent("uncapturederror", { error: error(type, message) });

        device.fireEvent("uncapturederror", event);

        if (!event.defaultPrevented) {
            console.warn(`WebGPU: ${message}`);
        }
    },
};
)NIDIUMJS";

#endif
