/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    What the nodes do with text that is parsed : selectors (querySelector(),
    matches(), closest()) and markup (innerHTML, outerHTML...).
*/

import * as tree from "./tree.js";
import * as html from "./html.js";
import * as documents from "./document.js";
import * as selectors from "./selectors.js";
import * as focus from "./focus.js";
import DOMException from "./DOMException.js";
import { finishInterface } from "./events.js";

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
selectors.hooks.isFocused = (element) => element[s_Doc][focus.symbols.s_Active] === element;
selectors.hooks.focused = (element) => element[s_Doc][focus.symbols.s_Active] || null;
selectors.hooks.isFocusVisible = (element) => {
    const doc = element[s_Doc];

    return doc[focus.symbols.s_Active] === element && doc[focus.symbols.s_Visible] === true;
};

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

/* {{{ Serializing */
const voidElements = new Set(["area", "base", "basefont", "bgsound", "br", "col", "embed", "frame", "hr", "img",
                              "input", "keygen", "link", "meta", "param", "source", "track", "wbr"]);
const rawTextElements = new Set(["style", "script", "xmp", "iframe", "noembed", "noframes", "plaintext"]);

function escapeText(text) {
    return /[&<>]/.test(text)
        ? text.replace(/[&<>]/g, (c) => (c == "&" ? "&amp;" : (c == "<" ? "&lt;" : "&gt;")))
        : text;
}

function escapeAttribute(text) {
    return /[&"<>]/.test(text)
        ? text.replace(/[&"<>]/g, (c) => (c == "&" ? "&amp;" : (c == "\"" ? "&quot;" : (c == "<" ? "&lt;" : "&gt;"))))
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

            /* What is written can be read again : by the parser of XML */
            if (node[s_NS] === HTML_NS && voidElements.has(node[s_Local])) {
                return out + "/>";
            }

            out += ">";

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

/* {{{ Reading markup */
/*
    Markup is read by the XML parser of nidium, the one of the NML files
    (NML.parse()) : it has to be well formed (<br/>, quoted attributes, a
    value for each attribute, and no other entity than &amp; &lt; &gt; &quot;
    &apos; and &#...;). Nothing of what the parser of HTML does for the pages
    of the web is done here : React and Vue create their nodes one by one,
    markup is only what an application gives itself (v-html,
    dangerouslySetInnerHTML).

    The compiler of Vue writes the static parts of a template as HTML
    (<br>, <input disabled>) and gives them to innerHTML : its "hoistStatic"
    option has to be false.
*/

/* Adds to |parent| the tree NML.parse() gives : { type, attributes, children } and { type: "textNode", text } */
function build(items, parent, ns = HTML_NS) {
    const doc = parent[s_NodeType] === DOCUMENT_NODE ? parent : parent[s_Doc];

    for (let i = 0; i < items.length; i++) {
        const item = items[i];

        if (item.type === "textNode") {
            if (item.text !== "") {
                parent.appendChild(doc.createTextNode(item.text));
            }

            continue;
        }

        const childNS = item.type === "svg" ? SVG_NS : (item.type === "math" ? MATHML_NS : ns);
        const element = childNS === HTML_NS ? doc.createElement(item.type) : doc.createElementNS(childNS, item.type);
        const attributes = item.attributes;

        if (attributes) {
            for (const name in attributes) {
                element.setAttribute(name, attributes[name]);
            }
        }

        parent.appendChild(element);

        if (item.children && item.children.length > 0) {
            build(item.children, childNS === HTML_NS && element[s_Local] === "template" ? element.content : element,
                  item.type === "foreignObject" ? HTML_NS : childNS);
        }
    }
}

function fragmentFor(context, markup) {
    const doc = context[s_Doc];
    const fragment = doc.createDocumentFragment();

    if (markup === "") {
        return fragment;
    }

    /* Only text */
    if (markup.indexOf("<") == -1 && markup.indexOf("&") == -1) {
        fragment.appendChild(doc.createTextNode(markup));
        return fragment;
    }

    /* The parser wants elements : the markup can start with text */
    const parsed = NML.parse("<x>" + markup + "</x>");

    if (!parsed || parsed.length != 1) {
        throw new DOMException("The markup isn't well formed XML", "SyntaxError");
    }

    const ns = context[s_NodeType] === ELEMENT_NODE ? context[s_NS] : HTML_NS;

    build(parsed[0].children || [], fragment,
          (ns === SVG_NS && context[s_Local] !== "foreignObject") || ns === MATHML_NS ? ns : HTML_NS);

    return fragment;
}
/* }}} */

/* {{{ innerHTML, outerHTML, insertAdjacentHTML() */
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
    }
});
/* }}} */

export { serializeChildren, serializeNode, build };
