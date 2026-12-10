/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The window of a document of the web : the global object becomes a Window,
    the last target of the events of the document, and what nidium tells its
    window (keys, focus) becomes events of the DOM.
*/

const events = require("./events.js");
const tree = require("./tree.js");
const html = require("./html.js");
const uievents = require("./uievents.js");
const platform = require("./platform.js");

const { EventTarget, Event, defineEventHandler, finishInterface, fire } = events;
const { s_Listeners } = events.symbols;
const { KeyboardEvent } = uievents.interfaces;

class Window extends EventTarget {
    constructor() {
        throw new TypeError("Illegal constructor");
    }
}

for (const type of html.globalEvents) {
    defineEventHandler(Window.prototype, type);
}

for (const type of ["afterprint", "beforeprint", "beforeunload", "hashchange", "languagechange", "message",
                    "messageerror", "offline", "online", "pagehide", "pageshow", "popstate", "rejectionhandled",
                    "storage", "unhandledrejection", "unload"]) {
    defineEventHandler(Window.prototype, type);
}

finishInterface(Window, "Window");

/* {{{ Keys */
const keys = new Map([
    [8, ["Backspace", "Backspace"]], [9, ["Tab", "Tab"]], [13, ["Enter", "Enter"]], [16, ["Shift", "ShiftLeft"]],
    [17, ["Control", "ControlLeft"]], [18, ["Alt", "AltLeft"]], [19, ["Pause", "Pause"]],
    [20, ["CapsLock", "CapsLock"]], [27, ["Escape", "Escape"]], [32, [" ", "Space"]], [33, ["PageUp", "PageUp"]],
    [34, ["PageDown", "PageDown"]], [35, ["End", "End"]], [36, ["Home", "Home"]], [37, ["ArrowLeft", "ArrowLeft"]],
    [38, ["ArrowUp", "ArrowUp"]], [39, ["ArrowRight", "ArrowRight"]], [40, ["ArrowDown", "ArrowDown"]],
    [45, ["Insert", "Insert"]], [46, ["Delete", "Delete"]], [91, ["Meta", "MetaLeft"]], [93, ["Meta", "MetaRight"]],
    [186, [";", "Semicolon"]], [187, ["=", "Equal"]], [188, [",", "Comma"]], [189, ["-", "Minus"]],
    [190, [".", "Period"]], [191, ["/", "Slash"]], [192, ["`", "Backquote"]], [219, ["[", "BracketLeft"]],
    [220, ["\\", "Backslash"]], [221, ["]", "BracketRight"]], [222, ["'", "Quote"]]
]);

/* The names of a key code, as far as the code tells : the character typed comes with "keypress" */
function keyNames(code, shift) {
    const named = keys.get(code);

    if (named !== undefined) {
        return named;
    }

    if (code >= 65 && code <= 90) {
        const letter = String.fromCharCode(code);

        return [shift ? letter : letter.toLowerCase(), "Key" + letter];
    }

    if (code >= 48 && code <= 57) {
        return [String.fromCharCode(code), "Digit" + String.fromCharCode(code)];
    }

    if (code >= 112 && code <= 135) {
        return ["F" + (code - 111), "F" + (code - 111)];
    }

    return ["Unidentified", ""];
}

/* Keys go to the element that has the focus, or to the body */
function keyTarget(doc) {
    return doc.activeElement || doc.documentElement || doc;
}

function fireKey(doc, type, native) {
    const [key, code] = keyNames(native.keyCode, native.shiftKey);

    return fire(keyTarget(doc), new KeyboardEvent(type, {
        bubbles: true, cancelable: true, composed: true, view: globalThis,
        key, code, keyCode: native.keyCode, location: native.location | 0, repeat: Boolean(native.repeat),
        altKey: Boolean(native.altKey), ctrlKey: Boolean(native.ctrlKey), shiftKey: Boolean(native.shiftKey),
        metaKey: Boolean(native.metaKey)
    }));
}
/* }}} */

function expose(name, value) {
    Object.defineProperty(globalThis, name, { value, writable: true, configurable: true, enumerable: false });
}

/* Makes the global object the window of |doc| */
function install(doc) {
    const listen = globalThis.addEventListener;

    /* What nidium fires on its window, with its own events */
    listen.call(globalThis, "keydown", (native) => {
        if (!fireKey(doc, "keydown", native) && typeof native.preventDefault == "function") {
            native.preventDefault();
        }
    });

    listen.call(globalThis, "keyup", (native) => {
        fireKey(doc, "keyup", native);
    });

    listen.call(globalThis, "keypress", (native) => {
        const char = `${native.char}`;

        fire(keyTarget(doc), new KeyboardEvent("keypress", {
            bubbles: true, cancelable: true, composed: true, view: globalThis,
            key: char, charCode: char.codePointAt(0) || 0, keyCode: char.codePointAt(0) || 0
        }));
    });

    Object.setPrototypeOf(globalThis, Window.prototype);
    globalThis[s_Listeners] = null;

    /*
        The elements that have an id are properties of the window, when nothing
        else has their name : an object between Window.prototype and
        EventTarget.prototype has them (the "named properties object" of HTML)
    */
    const named = (key) => (typeof key == "string" && key !== "" ? tree.internals.elementById(doc, key) : null);

    Object.setPrototypeOf(Window.prototype, new Proxy(Object.create(EventTarget.prototype), {
        get(target, key, receiver) {
            if (!(key in target)) {
                const element = named(key);

                if (element !== null) {
                    return element;
                }
            }

            return Reflect.get(target, key, receiver);
        },
        has(target, key) {
            return key in target || named(key) !== null;
        },
        getOwnPropertyDescriptor(target, key) {
            const element = named(key);

            return element === null ? undefined
                                    : { value: element, writable: true, enumerable: false, configurable: true };
        },
        defineProperty() {
            return false;
        }
    }));

    for (const name of ["addEventListener", "removeEventListener", "dispatchEvent"]) {
        globalThis[name] = EventTarget.prototype[name];
    }

    globalThis._onfocus = () => {
        fire(globalThis, new Event("focus"));
    };

    globalThis._onblur = () => {
        fire(globalThis, new Event("blur"));
    };

    /* What nidium calls with the exceptions nobody caught, before it writes them on the console */
    expose("_onuncaught", (error, promise) => platform.fireError(error, promise));

    expose("Window", Window);

    for (const name of ["window", "frames", "parent"]) {
        if (!(name in globalThis) || name != "window") {
            expose(name, globalThis);
        }
    }

    /* Where the document is */
    const url = URL.parse(doc.URL);
    const location = {
        get href() {
            return doc.URL;
        },
        get origin() {
            return url === null ? "null" : url.origin;
        },
        get protocol() {
            return url === null ? "" : url.protocol;
        },
        get host() {
            return url === null ? "" : url.host;
        },
        get hostname() {
            return url === null ? "" : url.hostname;
        },
        get port() {
            return url === null ? "" : url.port;
        },
        get pathname() {
            return url === null ? "" : url.pathname;
        },
        get search() {
            return "";
        },
        get hash() {
            return "";
        },
        assign() {},
        replace() {},
        reload() {},
        toString() {
            return doc.URL;
        }
    };

    expose("location", location);
}

/* The document is complete : the events the scripts wait for */
function loaded(doc) {
    /* "ready" is the name nidium gave it */
    fire(globalThis, new Event("ready"));
    fire(globalThis, new Event("load"));
}

module.exports = { Window, install, loaded };
