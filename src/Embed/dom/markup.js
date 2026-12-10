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
const parser = require("./htmlparser.js");
const xml = require("./xml.js");
const DOMException = require("./DOMException.js");
const { finishInterface } = require("./events.js");

const { Element, DocumentFragment } = tree;
const { Document } = documents;
const {
    s_NodeType, s_Local, s_NS, s_Name, s_Doc, s_Parent, s_First, s_Next, s_Attrs, s_Data, s_Target, s_IsHTML,
    s_CreateElement
} = tree.symbols;
const {
    ELEMENT_NODE, TEXT_NODE, CDATA_SECTION_NODE, PROCESSING_INSTRUCTION_NODE, COMMENT_NODE, DOCUMENT_NODE,
    DOCUMENT_TYPE_NODE, DOCUMENT_FRAGMENT_NODE, HTML_NS, SVG_NS, MATHML_NS, XML_NS, XMLNS_NS
} = tree.constants;
const { need, staticList, replaceAll } = tree.internals;

const XLINK_NS = "http://www.w3.org/1999/xlink";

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

/* {{{ Serializing (https://html.spec.whatwg.org/multipage/parsing.html#serialising-html-fragments) */
const voidElements = new Set(["area", "base", "basefont", "bgsound", "br", "col", "embed", "frame", "hr", "img",
                              "input", "keygen", "link", "meta", "param", "source", "track", "wbr"]);
const rawTextElements = new Set(["style", "script", "xmp", "iframe", "noembed", "noframes", "plaintext"]);

function escapeText(text) {
    return /[& <>]/.test(text)
        ? text.replace(/[& <>]/g, (c) => (c == "&" ? "&amp;" : (c == "<" ? "&lt;" : (c == ">" ? "&gt;" : "&nbsp;"))))
        : text;
}

function escapeAttribute(text) {
    return /[& "<>]/.test(text)
        ? text.replace(/[& "<>]/g, (c) => (c == "&" ? "&amp;" : (c == "\"" ? "&quot;"
                                                : (c == "<" ? "&lt;" : (c == ">" ? "&gt;" : "&nbsp;")))))
        : text;
}

function hasScripting(doc) {
    return doc[documents.symbols.s_Window] !== null;
}

function serializedName(element) {
    const ns = element[s_NS];

    return ns === HTML_NS || ns === SVG_NS || ns === MATHML_NS ? element[s_Local] : element[s_Name];
}

function serializeNode(node, parent) {
    switch (node[s_NodeType]) {
        case ELEMENT_NODE: {
            const name = serializedName(node);
            const attrs = node[s_Attrs];
            let out = "<" + name;

            if (attrs !== null) {
                for (let i = 0; i < attrs.length; i++) {
                    const attr = attrs[i];
                    let attribute = attr.name;

                    if (attr.ns === null) {
                        attribute = attr.local;
                    } else if (attr.ns === XML_NS) {
                        attribute = "xml:" + attr.local;
                    } else if (attr.ns === XMLNS_NS) {
                        attribute = attr.local === "xmlns" ? "xmlns" : "xmlns:" + attr.local;
                    } else if (attr.ns === XLINK_NS) {
                        attribute = "xlink:" + attr.local;
                    }

                    out += " " + attribute + "=\"" + escapeAttribute(attr.value) + "\"";
                }
            }

            out += ">";

            if (node[s_NS] === HTML_NS && voidElements.has(node[s_Local])) {
                return out;
            }

            return out + serializeChildren(node) + "</" + name + ">";
        }
        case TEXT_NODE:
            if (parent[s_NodeType] === ELEMENT_NODE && parent[s_NS] === HTML_NS
                && (rawTextElements.has(parent[s_Local])
                    || (parent[s_Local] === "noscript" && hasScripting(parent[s_Doc])))) {
                return node[s_Data];
            }

            return escapeText(node[s_Data]);
        case CDATA_SECTION_NODE:
            return escapeText(node[s_Data]);
        case COMMENT_NODE:
            return "<!--" + node[s_Data] + "-->";
        case PROCESSING_INSTRUCTION_NODE:
            return "<?" + node[s_Target] + " " + node[s_Data] + ">";
        case DOCUMENT_TYPE_NODE:
            return "<!DOCTYPE " + node[s_Name] + ">";
        default:
            return "";
    }
}

/* The markup of what |node| contains */
function serializeChildren(node) {
    if (node[s_NodeType] === ELEMENT_NODE && node[s_NS] === HTML_NS) {
        if (voidElements.has(node[s_Local])) {
            return "";
        }

        if (node[s_Local] === "template") {
            node = node.content;
        }
    }

    let out = "";

    for (let child = node[s_First]; child !== null; child = child[s_Next]) {
        out += serializeNode(child, node);
    }

    return out;
}
/* }}} */

/* {{{ innerHTML, outerHTML, insertAdjacentHTML() */
function fragmentFor(context, markup) {
    const doc = context[s_Doc];

    return parser.parseFragment(doc, context, markup, hasScripting(doc));
}

function setInner(element, markup) {
    const fragment = fragmentFor(element, markup);

    replaceAll(fragment, element[s_NS] === HTML_NS && element[s_Local] === "template" ? element.content : element);
}

function noModification(what) {
    return new DOMException(what, "NoModificationAllowedError");
}

define(Element, {
    get innerHTML() {
        return serializeChildren(this);
    },

    set innerHTML(value) {
        setInner(this, value === null ? "" : `${value}`);
    },

    get outerHTML() {
        return serializeNode(this, this);
    },

    set outerHTML(value) {
        let parent = this[s_Parent];

        value = value === null ? "" : `${value}`;

        if (parent === null) {
            return;
        }

        if (parent[s_NodeType] === DOCUMENT_NODE) {
            throw noModification("The element of a document can't be replaced by markup");
        }

        const context = parent[s_NodeType] === DOCUMENT_FRAGMENT_NODE
            ? this[s_Doc][s_CreateElement]("body", HTML_NS, null) : parent;

        parent.replaceChild(fragmentFor(context, value), this);
    },

    insertAdjacentHTML(position, text) {
        need(arguments.length, 2, "Element.insertAdjacentHTML");

        position = `${position}`.toLowerCase();
        text = `${text}`;

        let context;

        switch (position) {
            case "beforebegin":
            case "afterend":
                context = this[s_Parent];

                if (context === null || context[s_NodeType] === DOCUMENT_NODE) {
                    throw noModification("The element has no parent the markup could be added to");
                }
                break;
            case "afterbegin":
            case "beforeend":
                context = this;
                break;
            default:
                throw new DOMException(`"${position}" is not a position`, "SyntaxError");
        }

        if (context[s_NodeType] !== ELEMENT_NODE
            || (context[s_Doc][s_IsHTML] && context[s_Local] === "html" && context[s_NS] === HTML_NS)) {
            context = this[s_Doc][s_CreateElement]("body", HTML_NS, null);
        }

        const fragment = fragmentFor(context, text);

        switch (position) {
            case "beforebegin":
                this[s_Parent].insertBefore(fragment, this);
                break;
            case "afterbegin":
                this.insertBefore(fragment, this[s_First]);
                break;
            case "beforeend":
                this.appendChild(fragment);
                break;
            case "afterend":
                this[s_Parent].insertBefore(fragment, this[s_Next]);
                break;
        }
    },

    setHTMLUnsafe(markup) {
        need(arguments.length, 1, "Element.setHTMLUnsafe");
        setInner(this, `${markup}`);
    },

    getHTML(options = undefined) {
        return serializeChildren(this);
    }
});
/* }}} */

/* {{{ DOMParser */
function parseHTMLDocument(markup, url) {
    const doc = documents.createDocument(documents.HTMLDocument, { html: true, contentType: "text/html", url });

    doc[documents.symbols.s_Quirks] = parser.parseDocument(doc, markup, false);

    return doc;
}

const supportedTypes = ["text/html", "text/xml", "application/xml", "application/xhtml+xml", "image/svg+xml"];

class DOMParser {
    parseFromString(string, type) {
        need(arguments.length, 2, "DOMParser.parseFromString");

        string = `${string}`;
        type = `${type}`;

        if (!supportedTypes.includes(type)) {
            throw new TypeError(`DOMParser.parseFromString: "${type}" is not a type of document that is parsed`);
        }

        const url = typeof document == "object" && document !== null ? `${document.URL}` : "about:blank";

        if (type == "text/html") {
            return parseHTMLDocument(string, url);
        }

        return xml.parse(string, type, url);
    }
}

finishInterface(DOMParser, "DOMParser");

Object.defineProperty(Document, "parseHTMLUnsafe", {
    value: function parseHTMLUnsafe(markup) {
        need(arguments.length, 1, "Document.parseHTMLUnsafe");

        return parseHTMLDocument(`${markup}`, "about:blank");
    },
    writable: true, enumerable: true, configurable: true
});

class XMLSerializer {
    serializeToString(root) {
        need(arguments.length, 1, "XMLSerializer.serializeToString");

        if (root === null || typeof root != "object" || root[s_NodeType] === undefined) {
            throw new TypeError("XMLSerializer.serializeToString: The argument is not a node");
        }

        return xml.serialize(root);
    }
}

finishInterface(XMLSerializer, "XMLSerializer");
/* }}} */

module.exports = { DOMParser, XMLSerializer, serializeChildren, serializeNode, parseHTMLDocument };
