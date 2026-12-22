/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The focus : which element of a document gets the keys.

    focus() and blur() change document.activeElement, fire the focus events
    ("blur" and "focusout" on what loses it, "focus" and "focusin" on what
    gets it) and tell the style engine (:focus, :focus-visible,
    :focus-within). The Tab key goes through what can have it, in the order
    of the document.
*/

import * as tree from "./tree.js";
import * as events from "./events.js";
import * as uievents from "./uievents.js";
import * as selectors from "./selectors.js";

const { s_NodeType, s_Doc, s_Parent, s_Local, s_NS, s_Observer } = tree.symbols;
const { ELEMENT_NODE, HTML_NS } = tree.constants;
const { getAttr, following, isConnected } = tree.internals;
const { FocusEvent } = uievents.interfaces;

/* The element of a document that has the focus : undefined or null when none has */
const s_Active = Symbol("activeElement");
/* True when its focus is shown (:focus-visible) */
const s_Visible = Symbol("focusVisible");

/* What the other parts are told and asked */
const hooks = {
    /* |element| is about to lose the focus, or just got it */
    leaving: (element) => {},
    /* The element that had it isn't in the document anymore : nothing of it can be asked */
    gone: (element) => {},
    entered: (element, source) => {},
    /* True when |element| is displayed : the Tab key skips what isn't */
    rendered: (element) => true
};

/* The last thing the user did was with the keyboard : a focus given by a script is then shown */
let keyboard = true;

/* What has the focus without a tabindex attribute */
const natural = new Set(["button", "input", "select", "textarea", "summary", "iframe"]);
/* The inputs that are text : their focus is always shown */
const textTypes = new Set(["text", "search", "url", "tel", "email", "password", "number"]);

function inputType(element) {
    const type = getAttr(element, "type");

    return type === null ? "text" : type.toLowerCase();
}

/* An element in which text is typed */
function isTextField(element) {
    if (element[s_NS] !== HTML_NS) {
        return false;
    }

    const local = element[s_Local];

    return local === "textarea" || (local === "input" && textTypes.has(inputType(element)));
}

/* The value of the tabindex attribute, NaN without one */
function tabIndexOf(element) {
    const value = getAttr(element, "tabindex");

    return value === null || !/^\s*[-+]?\d+/.test(value) ? NaN : parseInt(value, 10);
}

function isFocusable(element) {
    if (element[s_NodeType] !== ELEMENT_NODE || !isConnected(element) || selectors.isDisabled(element)) {
        return false;
    }

    if (!Number.isNaN(tabIndexOf(element))) {
        return true;
    }

    if (element[s_NS] !== HTML_NS) {
        return false;
    }

    const local = element[s_Local];

    if (local === "a" || local === "area") {
        return getAttr(element, "href") !== null;
    }

    if (local === "input") {
        return inputType(element) !== "hidden";
    }

    return natural.has(local);
}

/* The element of |doc| that has the focus, null when none has */
function activeOf(doc) {
    const active = doc[s_Active];

    if (active === undefined || active === null) {
        return null;
    }

    if (active[s_Doc] !== doc || !isConnected(active)) {
        /* It was taken out of the document : it lost the focus without anything being asked */
        doc[s_Active] = null;
        changed(active);
        hooks.gone(active);
        return null;
    }

    return active;
}

/* Tells the style engine that the focus of |element| changed */
function changed(element) {
    const observer = element[s_Doc][s_Observer];

    if (observer === null || observer === undefined || observer.state === undefined) {
        return;
    }

    observer.state(element, "focus");
    observer.state(element, "focus-visible");

    for (let node = element; node !== null && node[s_NodeType] === ELEMENT_NODE; node = node[s_Parent]) {
        observer.state(node, "focus-within");
    }
}

function fire(target, type, bubbles, relatedTarget) {
    events.fire(target, new FocusEvent(type, { bubbles, composed: true, view: globalThis, relatedTarget }));
}

/*
    Gives the focus to |element| (to nothing when it's null). |source| tells
    what asked : "key", "mouse" or "script".
*/
function move(doc, element, source) {
    const old = activeOf(doc);

    if (old === element) {
        return;
    }

    if (old !== null) {
        hooks.leaving(old);

        doc[s_Active] = null;
        changed(old);

        fire(old, "blur", false, element);
        fire(old, "focusout", true, element);
    }

    /* What the listeners did : another focus, or the element is gone */
    if (element === null || activeOf(doc) !== null || !isFocusable(element)) {
        return;
    }

    doc[s_Active] = element;
    doc[s_Visible] = source === "key" || (source === "script" && keyboard) || isTextField(element);
    changed(element);

    hooks.entered(element, source);

    fire(element, "focus", false, old);

    if (activeOf(doc) === element) {
        fire(element, "focusin", true, old);
    }
}

function focus(element, source = "script") {
    if (isFocusable(element)) {
        move(element[s_Doc], element, source);
    }
}

function blur(element) {
    const doc = element[s_Doc];

    if (activeOf(doc) === element) {
        move(doc, null, "script");
    }
}

/* What the user uses : a focus given by a script is shown after a key, not after a click */
function usingKeyboard(value) {
    keyboard = value;
}

/* What a press on |element| gives the focus to : itself or the closest parent that can have it */
function focusableFrom(element) {
    for (let node = element; node !== null && node[s_NodeType] === ELEMENT_NODE; node = node[s_Parent]) {
        if (isFocusable(node)) {
            return node;
        }
    }

    return null;
}

/* The elements the Tab key goes through, in its order */
function sequence(doc) {
    const first = [], rest = [];

    for (let node = doc.documentElement; node !== null; node = following(node, doc)) {
        if (node[s_NodeType] !== ELEMENT_NODE || !isFocusable(node)) {
            continue;
        }

        const index = tabIndexOf(node);

        if (index < 0 || !hooks.rendered(node)) {
            continue;
        }

        if (index > 0) {
            first.push(node);
        } else {
            rest.push(node);
        }
    }

    /* The positive ones first, by their value (the sort keeps the order of the document) */
    first.sort((a, b) => tabIndexOf(a) - tabIndexOf(b));

    return first.concat(rest);
}

/* The Tab key : the focus goes to the next element (the one before with |backward|), true when it moved */
function next(doc, backward) {
    const list = sequence(doc);

    if (list.length === 0) {
        return false;
    }

    const active = activeOf(doc);
    let index = active === null ? -1 : list.indexOf(active);

    if (index < 0 && active !== null) {
        /* Not in the list (tabindex="-1") : from its place in the document */
        index = backward ? list.length : -1;

        for (let i = 0; i < list.length; i++) {
            if (active.compareDocumentPosition(list[i]) & 4) {
                index = backward ? i : i - 1;
                break;
            }
        }
    } else if (index < 0 && backward) {
        index = list.length;
    }

    index = (index + (backward ? -1 : 1) + list.length) % list.length;

    move(doc, list[index], "key");

    return true;
}

const symbols = { s_Active, s_Visible };

export { focus, blur, move, activeOf, isFocusable, isTextField, focusableFrom, next, usingKeyboard, hooks,
    textTypes, symbols };
