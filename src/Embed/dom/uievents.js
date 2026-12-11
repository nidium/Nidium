/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The events of the user interface (https://w3c.github.io/uievents) and the
    few others the frameworks make or listen to : classes that hold what their
    constructor is given. What fires them is elsewhere.
*/

const events = require("./events.js");

const { Event, finishInterface } = events;
const { s_Flags } = events.symbols;

const s_Values = Symbol("values");

/* {{{ Members of the dictionaries */
function toLong(value) {
    return value | 0;
}

function toDouble(value) {
    value = Number(value);

    if (!Number.isFinite(value)) {
        throw new TypeError("The value is not a finite number");
    }

    return value;
}

function toBoolean(value) {
    return Boolean(value);
}

function toString(value) {
    return `${value}`;
}

function toObject(value) {
    if (value === null || value === undefined) {
        return null;
    }

    if (typeof value != "object" && typeof value != "function") {
        throw new TypeError("The value is not an object");
    }

    return value;
}

function toNullableString(value) {
    return value === null || value === undefined ? null : `${value}`;
}

function toList(value) {
    return value === null || value === undefined ? [] : Array.from(value);
}

/*
    Defines the read-only attributes of an event class from what its
    constructor reads in its dictionary : { name: [default, conversion] }
*/
function attributes(cls, members) {
    const names = Object.keys(members);

    for (const name of names) {
        Object.defineProperty(cls.prototype, name, {
            get() {
                return this[s_Values][name];
            },
            enumerable: true, configurable: true
        });
    }

    return function read(event, init) {
        let values = event[s_Values];

        if (values === undefined) {
            values = event[s_Values] = {};
        }

        for (let i = 0; i < names.length; i++) {
            const name = names[i];
            const member = members[name];
            const given = init === undefined || init === null ? undefined : init[name];

            values[name] = given === undefined ? member[0] : member[1](given);
        }
    };
}

function need(count, name) {
    if (count == 0) {
        throw new TypeError(`${name} constructor: At least 1 argument required, but only 0 passed`);
    }
}
/* }}} */

/* {{{ UIEvent */
class UIEvent extends Event {
    constructor(type, init = undefined) {
        need(arguments.length, "UIEvent");
        super(type, init);
        readUI(this, init);
    }

    /* The button for a mouse event, the key for a keyboard event */
    get which() {
        const values = this[s_Values];

        if (values.button !== undefined) {
            return values.button + 1;
        }

        if (values.keyCode !== undefined) {
            return values.keyCode || values.charCode;
        }

        return 0;
    }

    initUIEvent(type, bubbles = false, cancelable = false, view = null, detail = 0) {
        if (this[s_Flags] & 256) {
            return;
        }

        this.initEvent(type, bubbles, cancelable);
        this[s_Values].view = view;
        this[s_Values].detail = detail | 0;
    }
}

const readUI = attributes(UIEvent, { view: [null, toObject], detail: [0, toLong] });

finishInterface(UIEvent, "UIEvent");
/* }}} */

/* {{{ Modifiers */
const modifiers = {
    ctrlKey: [false, toBoolean], shiftKey: [false, toBoolean], altKey: [false, toBoolean],
    metaKey: [false, toBoolean]
};

const modifierStates = {
    modifierAltGraph: "AltGraph", modifierCapsLock: "CapsLock", modifierFn: "Fn", modifierFnLock: "FnLock",
    modifierHyper: "Hyper", modifierNumLock: "NumLock", modifierScrollLock: "ScrollLock", modifierSuper: "Super",
    modifierSymbol: "Symbol", modifierSymbolLock: "SymbolLock"
};

const s_Modifiers = Symbol("modifiers");

function readModifiers(event, init) {
    const states = [];

    if (init !== undefined && init !== null) {
        for (const member of Object.keys(modifierStates)) {
            if (init[member]) {
                states.push(modifierStates[member]);
            }
        }
    }

    event[s_Modifiers] = states;
}

function getModifierState(key) {
    if (arguments.length == 0) {
        throw new TypeError("getModifierState: At least 1 argument required, but only 0 passed");
    }

    const values = this[s_Values];

    switch (`${key}`) {
        case "Control": return values.ctrlKey;
        case "Shift": return values.shiftKey;
        case "Alt": return values.altKey;
        case "Meta": return values.metaKey;
        default: return this[s_Modifiers].includes(`${key}`);
    }
}
/* }}} */

/* {{{ MouseEvent, WheelEvent, PointerEvent */
class MouseEvent extends UIEvent {
    constructor(type, init = undefined) {
        need(arguments.length, "MouseEvent");
        super(type, init);
        readMouse(this, init);
        readModifiers(this, init);
    }

    get pageX() {
        return this[s_Values].clientX;
    }

    get pageY() {
        return this[s_Values].clientY;
    }

    get x() {
        return this[s_Values].clientX;
    }

    get y() {
        return this[s_Values].clientY;
    }

    /* Relative to the target : set by what fires the event when it knows where the target is */
    get offsetX() {
        const offset = this[s_Values].offsetX;

        return offset === undefined ? this[s_Values].clientX : offset;
    }

    get offsetY() {
        const offset = this[s_Values].offsetY;

        return offset === undefined ? this[s_Values].clientY : offset;
    }

    get layerX() {
        return this.offsetX;
    }

    get layerY() {
        return this.offsetY;
    }

    initMouseEvent(type, bubbles = false, cancelable = false, view = null, detail = 0, screenX = 0, screenY = 0,
                   clientX = 0, clientY = 0, ctrlKey = false, altKey = false, shiftKey = false, metaKey = false,
                   button = 0, relatedTarget = null) {
        if (this[s_Flags] & 256) {
            return;
        }

        this.initUIEvent(type, bubbles, cancelable, view, detail);

        Object.assign(this[s_Values], {
            screenX: screenX | 0, screenY: screenY | 0, clientX: clientX | 0, clientY: clientY | 0,
            ctrlKey: Boolean(ctrlKey), altKey: Boolean(altKey), shiftKey: Boolean(shiftKey),
            metaKey: Boolean(metaKey), button: button | 0, relatedTarget
        });
    }
}

MouseEvent.prototype.getModifierState = getModifierState;
MouseEvent.prototype[events.symbols.s_IsMouseEvent] = true;

const readMouse = attributes(MouseEvent, {
    screenX: [0, toDouble], screenY: [0, toDouble], clientX: [0, toDouble], clientY: [0, toDouble],
    movementX: [0, toDouble], movementY: [0, toDouble], ...modifiers,
    button: [0, toLong], buttons: [0, toLong], relatedTarget: [null, toObject]
});

finishInterface(MouseEvent, "MouseEvent");

class WheelEvent extends MouseEvent {
    constructor(type, init = undefined) {
        need(arguments.length, "WheelEvent");
        super(type, init);
        readWheel(this, init);
    }
}

const readWheel = attributes(WheelEvent, {
    deltaX: [0, toDouble], deltaY: [0, toDouble], deltaZ: [0, toDouble], deltaMode: [0, toLong]
});

for (const [name, value] of [["DOM_DELTA_PIXEL", 0], ["DOM_DELTA_LINE", 1], ["DOM_DELTA_PAGE", 2]]) {
    Object.defineProperty(WheelEvent, name, { value, enumerable: true });
    Object.defineProperty(WheelEvent.prototype, name, { value, enumerable: true });
}

finishInterface(WheelEvent, "WheelEvent");

class PointerEvent extends MouseEvent {
    constructor(type, init = undefined) {
        need(arguments.length, "PointerEvent");
        super(type, init);
        readPointer(this, init);
    }

    getCoalescedEvents() {
        return [];
    }

    getPredictedEvents() {
        return [];
    }
}

const readPointer = attributes(PointerEvent, {
    pointerId: [0, toLong], width: [1, toDouble], height: [1, toDouble], pressure: [0, toDouble],
    tangentialPressure: [0, toDouble], tiltX: [0, toLong], tiltY: [0, toLong], twist: [0, toLong],
    altitudeAngle: [Math.PI / 2, toDouble], azimuthAngle: [0, toDouble], pointerType: ["", toString],
    isPrimary: [false, toBoolean]
});

finishInterface(PointerEvent, "PointerEvent");
/* }}} */

/* {{{ KeyboardEvent, InputEvent, CompositionEvent, FocusEvent */
class KeyboardEvent extends UIEvent {
    constructor(type, init = undefined) {
        need(arguments.length, "KeyboardEvent");
        super(type, init);
        readKeyboard(this, init);
        readModifiers(this, init);
    }

    initKeyboardEvent(type, bubbles = false, cancelable = false, view = null, key = "", location = 0,
                      ctrlKey = false, altKey = false, shiftKey = false, metaKey = false) {
        if (this[s_Flags] & 256) {
            return;
        }

        this.initUIEvent(type, bubbles, cancelable, view, 0);

        Object.assign(this[s_Values], {
            key: `${key}`, location: location >>> 0, ctrlKey: Boolean(ctrlKey), altKey: Boolean(altKey),
            shiftKey: Boolean(shiftKey), metaKey: Boolean(metaKey)
        });
    }
}

KeyboardEvent.prototype.getModifierState = getModifierState;

const readKeyboard = attributes(KeyboardEvent, {
    key: ["", toString], code: ["", toString], location: [0, toLong], repeat: [false, toBoolean],
    isComposing: [false, toBoolean], ...modifiers, keyCode: [0, toLong], charCode: [0, toLong]
});

for (const [name, value] of [["DOM_KEY_LOCATION_STANDARD", 0], ["DOM_KEY_LOCATION_LEFT", 1],
                             ["DOM_KEY_LOCATION_RIGHT", 2], ["DOM_KEY_LOCATION_NUMPAD", 3]]) {
    Object.defineProperty(KeyboardEvent, name, { value, enumerable: true });
    Object.defineProperty(KeyboardEvent.prototype, name, { value, enumerable: true });
}

finishInterface(KeyboardEvent, "KeyboardEvent");

class InputEvent extends UIEvent {
    constructor(type, init = undefined) {
        need(arguments.length, "InputEvent");
        super(type, init);
        readInput(this, init);
    }

    get dataTransfer() {
        return null;
    }

    getTargetRanges() {
        return [];
    }
}

const readInput = attributes(InputEvent, {
    data: [null, toNullableString], isComposing: [false, toBoolean], inputType: ["", toString]
});

finishInterface(InputEvent, "InputEvent");

class CompositionEvent extends UIEvent {
    constructor(type, init = undefined) {
        need(arguments.length, "CompositionEvent");
        super(type, init);
        readComposition(this, init);
    }

    initCompositionEvent(type, bubbles = false, cancelable = false, view = null, data = "") {
        if (this[s_Flags] & 256) {
            return;
        }

        this.initUIEvent(type, bubbles, cancelable, view, 0);
        this[s_Values].data = `${data}`;
    }
}

const readComposition = attributes(CompositionEvent, { data: ["", toString] });

finishInterface(CompositionEvent, "CompositionEvent");

class FocusEvent extends UIEvent {
    constructor(type, init = undefined) {
        need(arguments.length, "FocusEvent");
        super(type, init);
        readFocus(this, init);
    }
}

const readFocus = attributes(FocusEvent, { relatedTarget: [null, toObject] });

finishInterface(FocusEvent, "FocusEvent");
/* }}} */

/* {{{ ClipboardEvent */
const s_Data = Symbol("data");

function formatOf(format) {
    format = `${format}`.toLowerCase();

    return format == "text" ? "text/plain" : format;
}

/* What a "copy", "cut" or "paste" event carries : strings by their type, text is "text/plain" */
class DataTransfer {
    constructor() {
        this[s_Data] = new Map();
        this.dropEffect = "none";
        this.effectAllowed = "none";
    }

    get types() {
        return [...this[s_Data].keys()];
    }

    get files() {
        return [];
    }

    getData(format) {
        const data = this[s_Data].get(formatOf(format));

        return data === undefined ? "" : data;
    }

    setData(format, data) {
        this[s_Data].set(formatOf(format), `${data}`);
    }

    clearData(format = undefined) {
        if (format === undefined) {
            this[s_Data].clear();
        } else {
            this[s_Data].delete(formatOf(format));
        }
    }
}

finishInterface(DataTransfer, "DataTransfer");

class ClipboardEvent extends Event {
    constructor(type, init = undefined) {
        need(arguments.length, "ClipboardEvent");
        super(type, init);
        readClipboard(this, init);
    }
}

const readClipboard = attributes(ClipboardEvent, { clipboardData: [null, toObject] });

finishInterface(ClipboardEvent, "ClipboardEvent");
/* }}} */

/* {{{ Touches */
class Touch {
    constructor(init) {
        if (arguments.length == 0 || init === null || typeof init != "object") {
            throw new TypeError("Touch constructor: The argument is not a dictionary");
        }

        if (init.identifier === undefined || init.target === undefined) {
            throw new TypeError("Touch constructor: identifier and target are required");
        }

        readTouch(this, init);
    }

    get pageX() {
        return this[s_Values].clientX;
    }

    get pageY() {
        return this[s_Values].clientY;
    }
}

const readTouch = attributes(Touch, {
    identifier: [0, toLong], target: [null, toObject], clientX: [0, toDouble], clientY: [0, toDouble],
    screenX: [0, toDouble], screenY: [0, toDouble], radiusX: [0, toDouble], radiusY: [0, toDouble],
    rotationAngle: [0, toDouble], force: [0, toDouble]
});

finishInterface(Touch, "Touch");

class TouchEvent extends UIEvent {
    constructor(type, init = undefined) {
        need(arguments.length, "TouchEvent");
        super(type, init);
        readTouches(this, init);
        readModifiers(this, init);
    }
}

TouchEvent.prototype.getModifierState = getModifierState;

const readTouches = attributes(TouchEvent, {
    touches: [[], toList], targetTouches: [[], toList], changedTouches: [[], toList], ...modifiers
});

finishInterface(TouchEvent, "TouchEvent");
/* }}} */

/* {{{ Others */
class SubmitEvent extends Event {
    constructor(type, init = undefined) {
        need(arguments.length, "SubmitEvent");
        super(type, init);
        readSubmit(this, init);
    }
}

const readSubmit = attributes(SubmitEvent, { submitter: [null, toObject] });

finishInterface(SubmitEvent, "SubmitEvent");

class ProgressEvent extends Event {
    constructor(type, init = undefined) {
        need(arguments.length, "ProgressEvent");
        super(type, init);
        readProgress(this, init);
    }
}

const readProgress = attributes(ProgressEvent, {
    lengthComputable: [false, toBoolean], loaded: [0, toDouble], total: [0, toDouble]
});

finishInterface(ProgressEvent, "ProgressEvent");

class AnimationEvent extends Event {
    constructor(type, init = undefined) {
        need(arguments.length, "AnimationEvent");
        super(type, init);
        readAnimation(this, init);
    }
}

const readAnimation = attributes(AnimationEvent, {
    animationName: ["", toString], elapsedTime: [0, toDouble], pseudoElement: ["", toString]
});

finishInterface(AnimationEvent, "AnimationEvent");

/* The events of a <canvas> whose WebGL context is lost or restored */
class WebGLContextEvent extends Event {
    constructor(type, init = undefined) {
        need(arguments.length, "WebGLContextEvent");
        super(type, init);
        readContextEvent(this, init);
    }
}

const readContextEvent = attributes(WebGLContextEvent, { statusMessage: ["", toString] });

finishInterface(WebGLContextEvent, "WebGLContextEvent");

class TransitionEvent extends Event {
    constructor(type, init = undefined) {
        need(arguments.length, "TransitionEvent");
        super(type, init);
        readTransition(this, init);
    }
}

const readTransition = attributes(TransitionEvent, {
    propertyName: ["", toString], elapsedTime: [0, toDouble], pseudoElement: ["", toString]
});

finishInterface(TransitionEvent, "TransitionEvent");

class PromiseRejectionEvent extends Event {
    constructor(type, init) {
        if (arguments.length < 2 || init === null || typeof init != "object" || init.promise === undefined) {
            throw new TypeError("PromiseRejectionEvent constructor: A promise is required");
        }

        super(type, init);
        readRejection(this, init);
    }
}

const readRejection = attributes(PromiseRejectionEvent, {
    promise: [null, toObject], reason: [undefined, (value) => value]
});

finishInterface(PromiseRejectionEvent, "PromiseRejectionEvent");
/* }}} */

/* Sets what the constructor doesn't take : where the mouse is in the target */
function setOffset(event, x, y) {
    event[s_Values].offsetX = x;
    event[s_Values].offsetY = y;
}

module.exports = {
    interfaces: {
        UIEvent, MouseEvent, WheelEvent, PointerEvent, KeyboardEvent, InputEvent, CompositionEvent, FocusEvent,
        ClipboardEvent, DataTransfer,
        Touch, TouchEvent, SubmitEvent, ProgressEvent, AnimationEvent, TransitionEvent, PromiseRejectionEvent,
        WebGLContextEvent
    },
    setOffset
};
