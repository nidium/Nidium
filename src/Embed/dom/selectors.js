/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    Selectors : querySelector(), matches() and closest() ask the native nodes, which answer with the engine that
    styles them (Stylo). What it can't know is told to the nodes : the states of the elements of HTML (state()),
    which come from their attributes and their value.
*/

import DOMException from "./DOMException.js";
import * as tree from "./tree.js";

const { s_NodeType, s_Parent, s_First, s_Next, s_Local, s_NS } = tree.symbols;
const { ELEMENT_NODE, HTML_NS } = tree.constants;
const { getAttr } = tree.internals;

/* Set by what knows it */
const hooks = {
    /* The native node of a node, whatever it's in, which was told all that changed (display.js) */
    nodeOf: null,
    isFocused: (element) => false,
    /* The element that has the focus in the document of |element|, null for none */
    focused: (element) => null,
    isFocusVisible: (element) => false,
    isHovered: (element) => false,
    isActive: (element) => false,
    isChecked: (element) => false
};

/* {{{ States */
const disableable = new Set(["button", "input", "select", "textarea", "optgroup", "option", "fieldset"]);
const fields = new Set(["input", "select", "textarea"]);
/* The types of <input> that aren't typed in : one that isn't known is a text */
const untyped = new Set(["hidden", "range", "color", "checkbox", "radio", "file", "submit", "image", "reset", "button"]);

function parentElement(element) {
    const parent = element[s_Parent];

    return parent !== null && parent[s_NodeType] === ELEMENT_NODE ? parent : null;
}

function isDisabled(element) {
    if (element[s_NS] !== HTML_NS || !disableable.has(element[s_Local])) {
        return false;
    }

    if (getAttr(element, "disabled") !== null) {
        return true;
    }

    const local = element[s_Local];

    if (local === "option") {
        const parent = parentElement(element);

        return parent !== null && parent[s_Local] === "optgroup" && getAttr(parent, "disabled") !== null;
    }

    if (local === "optgroup") {
        return false;
    }

    /* In a fieldset that is disabled, but in its first legend */
    let from = element;

    for (let parent = parentElement(element); parent !== null; from = parent, parent = parentElement(parent)) {
        if (parent[s_Local] === "fieldset" && parent[s_NS] === HTML_NS && getAttr(parent, "disabled") !== null) {
            let legend = parent[s_First];

            while (legend !== null && !(legend[s_NodeType] === ELEMENT_NODE && legend[s_Local] === "legend")) {
                legend = legend[s_Next];
            }

            if (legend !== from) {
                return true;
            }
        }
    }

    return false;
}

function inputType(element) {
    return (getAttr(element, "type") || "text").toLowerCase();
}

function isReadWrite(element) {
    const local = element[s_Local];

    if (local === "textarea" || (local === "input" && !untyped.has(inputType(element)))) {
        return getAttr(element, "readonly") === null && !isDisabled(element);
    }

    for (let node = element; node !== null; node = parentElement(node)) {
        const value = getAttr(node, "contenteditable");

        if (value !== null) {
            return value.toLowerCase() !== "false";
        }
    }

    return false;
}

/* Is |element| in a state, the name of a pseudo-class */
function state(element, name) {
    switch (name) {
        case "hover":
            return hooks.isHovered(element);
        case "active":
            return hooks.isActive(element);
        case "focus":
            return hooks.isFocused(element);
        case "focus-visible":
            return hooks.isFocusVisible(element);
        case "focus-within":
            /* From the one that has it, up : most of a document isn't around it */
            for (let node = hooks.focused(element); node !== null; node = parentElement(node)) {
                if (node === element) {
                    return true;
                }
            }

            return false;
    }

    if (element[s_NS] !== HTML_NS) {
        return false;
    }

    const local = element[s_Local];
    const checkable = local === "input" && (inputType(element) === "checkbox" || inputType(element) === "radio");

    switch (name) {
        case "link":
            return (local === "a" || local === "area") && getAttr(element, "href") !== null;
        case "disabled":
            return isDisabled(element);
        case "enabled":
            return disableable.has(local) && !isDisabled(element);
        case "checked":
            return hooks.isChecked(element);
        case "required":
            return fields.has(local) && getAttr(element, "required") !== null;
        case "optional":
            return fields.has(local) && getAttr(element, "required") === null;
        case "read-write":
            return isReadWrite(element);
        case "placeholder-shown":
            return (local === "input" || local === "textarea") && getAttr(element, "placeholder") !== null
                && element.value === "";
        case "indeterminate":
            return checkable && inputType(element) === "checkbox" && element.indeterminate === true;
        case "default":
            return (checkable && getAttr(element, "checked") !== null)
                || (local === "option" && getAttr(element, "selected") !== null);
        case "valid":
            return disableable.has(local) || local === "form";
        default:
            return false;
    }
}
/* }}} */

/* {{{ Queries */
/* What a native node throws for a text it can't read is a DOMException here */
function ask(node, method, text) {
    const native = hooks.nodeOf(node);

    try {
        return native[method](text);
    } catch (e) {
        throw new DOMException(`"${text}" is not a valid selector`, "SyntaxError");
    }
}

function matches(element, text) {
    return ask(element, "matches", text);
}

function closest(element, text) {
    const found = ask(element, "closest", text);

    return found === null ? null : found.data;
}

function querySelector(root, text) {
    const found = ask(root, "querySelector", text);

    return found === null ? null : found.data;
}

/* Returns an array */
function querySelectorAll(root, text) {
    const found = ask(root, "querySelectorAll", text);

    for (let i = 0; i < found.length; i++) {
        found[i] = found[i].data;
    }

    return found;
}
/* }}} */

export { matches, closest, querySelector, querySelectorAll, hooks, state, isDisabled };
