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

import * as events from "./events.js";
import * as tree from "./tree.js";
import * as html from "./html.js";
import * as uievents from "./uievents.js";
import * as platform from "./platform.js";
import * as focusing from "./focus.js";
import * as editing from "./editing.js";

const { EventTarget, Event, defineEventHandler, finishInterface, fire } = events;
const { s_Listeners } = events.symbols;
const { KeyboardEvent } = uievents.interfaces;
const { s_Local, s_NS } = tree.symbols;
const { HTML_NS } = tree.constants;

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
    [44, ["PrintScreen", "PrintScreen"]], [45, ["Insert", "Insert"]], [46, ["Delete", "Delete"]],
    [91, ["Meta", "MetaLeft"]], [93, ["ContextMenu", "ContextMenu"]], [144, ["NumLock", "NumLock"]],
    [145, ["ScrollLock", "ScrollLock"]],
    [186, [";", "Semicolon"]], [187, ["=", "Equal"]], [188, [",", "Comma"]], [189, ["-", "Minus"]],
    [190, [".", "Period"]], [191, ["/", "Slash"]], [192, ["`", "Backquote"]], [219, ["[", "BracketLeft"]],
    [220, ["\\", "Backslash"]], [221, ["]", "BracketRight"]], [222, ["'", "Quote"]]
]);

/* The keys of the numeric keypad (location 3) */
const keypad = new Map([
    [13, ["Enter", "NumpadEnter"]], [106, ["*", "NumpadMultiply"]], [107, ["+", "NumpadAdd"]],
    [109, ["-", "NumpadSubtract"]], [110, [".", "NumpadDecimal"]], [111, ["/", "NumpadDivide"]]
]);

/* The names of a key code, as far as the code tells : the character typed comes with "keypress" */
function keyNames(code, shift, location) {
    if (location == 3) {
        if (code >= 96 && code <= 105) {
            return [String(code - 96), "Numpad" + (code - 96)];
        }

        const named = keypad.get(code);

        if (named !== undefined) {
            return named;
        }
    }

    const named = keys.get(code);

    if (named !== undefined) {
        /* The modifier on the right */
        return location == 2 && named[1].endsWith("Left") ? [named[0], named[0] + "Right"] : named;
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
    const [key, code] = keyNames(native.keyCode, native.shiftKey, native.location | 0);

    return fire(keyTarget(doc), new KeyboardEvent(type, {
        bubbles: true, cancelable: true, composed: true, view: globalThis,
        key, code, keyCode: native.keyCode, location: native.location | 0, repeat: Boolean(native.repeat),
        altKey: Boolean(native.altKey), ctrlKey: Boolean(native.ctrlKey), shiftKey: Boolean(native.shiftKey),
        metaKey: Boolean(native.metaKey)
    }));
}

/* True when a key pressed on |target| is a click on it : Enter, or the space bar */
function activates(target, space) {
    if (target[s_NS] !== HTML_NS) {
        return false;
    }

    switch (target[s_Local]) {
        case "button": case "summary":
            return true;
        case "a": case "area":
            return !space && target.hasAttribute("href");
        case "input": {
            const type = target.type;

            return ["button", "submit", "reset", "image", "file", "color"].includes(type)
                   || (space && (type == "checkbox" || type == "radio"));
        }
        default:
            return false;
    }
}

/* What is clicked when the space bar is released */
let pressed = null;

/* What a key does when no listener refused : true when it did something */
function keyDefault(doc, native) {
    const target = focusing.activeOf(doc);

    if (target !== null && editing.keydown(target, native)) {
        return true;
    }

    const plain = !native.ctrlKey && !native.metaKey && !native.altKey;
    const code = native.keyCode | 0;

    if (code == 9 && plain) {
        return focusing.next(doc, Boolean(native.shiftKey));
    }

    if (target === null || !plain) {
        return false;
    }

    if (code == 13 && activates(target, false)) {
        target.click();
        return true;
    }

    if (code == 32 && activates(target, true)) {
        pressed = target;
        return true;
    }

    return false;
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
        focusing.usingKeyboard(true);

        if ((!fireKey(doc, "keydown", native) || keyDefault(doc, native)) && typeof native.preventDefault == "function") {
            native.preventDefault();
        }

        editing.syncTextInput(focusing.activeOf(doc), true);
    });

    listen.call(globalThis, "keyup", (native) => {
        const target = pressed;

        pressed = null;

        if (fireKey(doc, "keyup", native) && native.keyCode == 32 && target !== null
            && focusing.activeOf(doc) === target) {
            target.click();
        }
    });

    /* Text that was typed : it goes in the field that has the focus */
    listen.call(globalThis, "keypress", (native) => {
        const char = `${native.char}`;
        const code = char.codePointAt(0) || 0;

        const allowed = fire(keyTarget(doc), new KeyboardEvent("keypress", {
            bubbles: true, cancelable: true, composed: true, view: globalThis,
            key: char, charCode: code, keyCode: code
        }));

        const target = focusing.activeOf(doc);

        if (allowed && target !== null && code >= 32 && code != 127) {
            editing.insert(target, char);
        }

        editing.syncTextInput(target, true);
    });

    /* Text that is being composed (see editing.js) */
    expose("_ontextedit", (native) => {
        const target = focusing.activeOf(doc);

        if (target !== null) {
            editing.compose(target, `${native.val}`, typeof native.start == "number" ? native.start : -1);
            editing.syncTextInput(target, true);
        }
    });

    /* The system selected in the field (a correction, the caret moved on the keyboard of the screen) */
    expose("_ontextselect", (native) => {
        const target = focusing.activeOf(doc);

        if (target !== null) {
            editing.selectRange(target, native.start, native.end);
            editing.syncTextInput(target, true);
        }
    });

    Object.setPrototypeOf(globalThis, Window.prototype);
    globalThis[s_Listeners] = null;

    for (const name of ["addEventListener", "removeEventListener", "dispatchEvent"]) {
        globalThis[name] = EventTarget.prototype[name];
    }

    /*
        Documents the system asked to open : nidium keeps them until somebody listens to its own event, which has to
        wait for a listener of the document then
    */
    const { addEventListener } = EventTarget.prototype;
    let openFiles = false;

    globalThis.addEventListener = function(type, ...args) {
        addEventListener.call(this, type, ...args);

        if (type == "openfiles" && !openFiles) {
            openFiles = true;
            listen.call(globalThis, "openfiles", (native) => {
                const event = new Event("openfiles");

                Object.defineProperty(event, "files", { value: native.files, enumerable: true });
                fire(globalThis, event);
            });
        }
    };

    /* The system became dark, or light : the media queries of the scripts are asked again (prefers-color-scheme) */
    listen.call(globalThis, "colorschemechange", () => {
        hooks.media();
        fire(globalThis, new Event("colorschemechange"));
    });

    /* A finger of a touch screen : its pointer and touch events ; kept when the document says so */
    listen.call(globalThis, "finger", (native) => {
        if (hooks.finger(native) && typeof native.preventDefault == "function") {
            native.preventDefault();
        }
    });

    /* What the system covers at the edges of the window changed : window.safeAreaInsets has it */
    listen.call(globalThis, "safeareachange", () => {
        fire(globalThis, new Event("safeareachange"));
    });

    /* The keyboard of the screen starts to move : window.keyboardRect is where it goes */
    listen.call(globalThis, "keyboardchange", (native) => {
        const event = new Event("keyboardchange");

        /* How long it takes to get there, in seconds */
        Object.defineProperty(event, "duration", { value: native.duration, enumerable: true });
        fire(globalThis, event);
    });

    globalThis._onfocus = () => {
        fire(globalThis, new Event("focus"));
    };

    globalThis._onblur = () => {
        fire(globalThis, new Event("blur"));
    };

    /* What nidium calls with the exceptions nobody caught, before it writes them on the console */
    expose("_onuncaught", (...args) => platform.fireError(...args));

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
        reload() {
            doc.reload();
        },
        toString() {
            return doc.URL;
        }
    };

    expose("location", location);

    /*
        There are no pages to go back to : the history only keeps the state it's given, which
        is what a router that keeps its own entries reads (createMemoryHistory() of Vue Router)
    */
    let state = null;
    const history = {
        get length() {
            return 1;
        },
        get state() {
            return state;
        },
        scrollRestoration: "auto",
        pushState(data) {
            state = data === undefined ? null : structuredClone(data);
        },
        replaceState(data) {
            state = data === undefined ? null : structuredClone(data);
        },
        back() {},
        forward() {},
        go() {}
    };

    expose("history", history);
}

/* The document is complete : the events the scripts wait for */
function loaded(doc) {
    /* "ready" is the name nidium gave it */
    fire(globalThis, new Event("ready"));
    fire(globalThis, new Event("load"));
}

/* What the display of the document does (display.js sets them) */
const hooks = {
    /* A finger of a touch screen : true when it's kept (Display.finger()) */
    finger: (native) => false,
    /* What the media queries of the scripts say may have changed (MediaQueryList) */
    media: () => {}
};

export { install, loaded, hooks };
