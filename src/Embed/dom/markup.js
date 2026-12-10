/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    What the nodes do with text that is parsed : selectors (querySelector(),
    matches(), closest()) and markup (innerHTML, outerHTML...).
*/

const tree = require("./tree.js");
const html = require("./html.js");
const documents = require("./document.js");
const selectors = require("./selectors.js");

const { Element, DocumentFragment } = tree;
const { Document } = documents;
const { s_NodeType, s_Local, s_NS, s_Doc } = tree.symbols;
const { HTML_NS } = tree.constants;
const { need, staticList } = tree.internals;

function define(cls, members) {
    for (const key of Object.keys(members)) {
        const descriptor = Object.getOwnPropertyDescriptor(members, key);

        descriptor.enumerable = true;
        Object.defineProperty(cls.prototype, key, descriptor);
    }
}

/* {{{ Selectors */
const parentNode = {
    querySelector(selector) {
        need(arguments.length, 1, "querySelector");

        return selectors.querySelector(this, `${selector}`);
    },

    querySelectorAll(selector) {
        need(arguments.length, 1, "querySelectorAll");

        return staticList(selectors.querySelectorAll(this, `${selector}`));
    }
};

define(Document, parentNode);
define(DocumentFragment, parentNode);
define(Element, parentNode);

define(Element, {
    matches(selector) {
        need(arguments.length, 1, "Element.matches");

        return selectors.matches(this, `${selector}`);
    },

    closest(selector) {
        need(arguments.length, 1, "Element.closest");

        return selectors.closest(this, `${selector}`);
    }
});

Object.defineProperty(Element.prototype, "webkitMatchesSelector", {
    value: Element.prototype.matches, writable: true, enumerable: true, configurable: true
});

/* The states that aren't in the attributes */
selectors.hooks.isFocused = (element) => element[s_Doc][documents.symbols.s_Active] === element;

selectors.hooks.isChecked = (element) => {
    if (element[s_NS] !== HTML_NS) {
        return false;
    }

    switch (element[s_Local]) {
        case "input": {
            const type = element.type;

            return (type == "checkbox" || type == "radio") && element[html.symbols.s_Checked] === true;
        }
        case "option":
            return element.selected === true;
        default:
            return false;
    }
};
/* }}} */

module.exports = {};
