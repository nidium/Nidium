/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    Document, the documents made by scripts (DOMImplementation), and what
    creates the nodes.
*/

const DOMException = require("./DOMException.js");
const events = require("./events.js");
const tree = require("./tree.js");
const html = require("./html.js");
const style = require("./style.js");

const { Node, Element, Text, CDATASection, Comment, ProcessingInstruction, Attr } = tree;
const { defineEventHandler, finishInterface } = events;
const { s_GetParent } = events.symbols;
const {
    s_NodeType, s_Doc, s_First, s_Last, s_Next, s_Local, s_NS, s_Name, s_Target, s_Record, s_Host, s_IsHTML, s_Ids,
    s_Observer, s_Cloned, s_CreateElement, s_Collection, s_Data
} = tree.symbols;
const {
    ELEMENT_NODE, TEXT_NODE, ATTRIBUTE_NODE, DOCUMENT_NODE, DOCUMENT_TYPE_NODE, DOCUMENT_FRAGMENT_NODE, HTML_NS,
    SVG_NS
} = tree.constants;
const {
    construct, begin, nameElement, illegal, need, nodeArg, mixin, parentNodeMembers, parentUnscopables, following, textOf,
    preInsert, adopt, clone, createText, createFragment, createDoctype, createCharacterData, createAttr,
    isValidElementName, isValidAttributeName, validateAndExtract, invalidCharacter, reDoctype, lower,
    elementsByTagName, elementsByTagNameNS, elementsByClassName, elementById, getAttr, liveList, treeVersion
} = tree.internals;

const s_ContentType = Symbol("contentType");
const s_URL = Symbol("URL");
const s_Window = Symbol("defaultView");
const s_Implementation = Symbol("implementation");
const s_ReadyState = Symbol("readyState");
const s_Inert = Symbol("templateDocument");
const s_IsInert = Symbol("isTemplateDocument");
const s_TemplateDocument = tree.symbols.s_TemplateDocument;

/* The element that has the focus : set by what handles it */
const s_Active = Symbol("activeElement");
/* Was the document written for the browsers of the 90s : only the parser says so */
const s_Quirks = Symbol("quirks");

/* {{{ Elements that aren't HTML */
class SVGElement extends Element {
    constructor() {
        super();
        this[style.symbols.s_Style] = null;
    }
}

finishInterface(SVGElement, "SVGElement");
style.inlineStyle(SVGElement);

for (const type of html.globalEvents) {
    defineEventHandler(SVGElement.prototype, type);
}
/* }}} */

/* The element |name| that is a child of |parent| */
function childElement(parent, name) {
    for (let child = parent[s_First]; child !== null; child = child[s_Next]) {
        if (child[s_NodeType] === ELEMENT_NODE && child[s_Local] === name && child[s_NS] === HTML_NS) {
            return child;
        }
    }

    return null;
}

function documentElement(doc) {
    for (let child = doc[s_First]; child !== null; child = child[s_Next]) {
        if (child[s_NodeType] === ELEMENT_NODE) {
            return child;
        }
    }

    return null;
}

function htmlElement(doc) {
    const root = documentElement(doc);

    return root !== null && root[s_Local] === "html" && root[s_NS] === HTML_NS ? root : null;
}

function bodyOf(doc) {
    const root = htmlElement(doc);

    if (root !== null) {
        for (let child = root[s_First]; child !== null; child = child[s_Next]) {
            if (child[s_NodeType] === ELEMENT_NODE && child[s_NS] === HTML_NS
                && (child[s_Local] === "body" || child[s_Local] === "frameset")) {
                return child;
            }
        }
    }

    return null;
}

function titleElement(doc) {
    for (let node = doc[s_First]; node !== null; node = following(node, doc)) {
        if (node[s_NodeType] === ELEMENT_NODE && node[s_Local] === "title" && node[s_NS] === HTML_NS) {
            return node;
        }
    }

    return null;
}

/* A name of XML : what the target of a processing instruction still has to be */
const xmlNameStart = ":A-Z_a-z\\u00C0-\\u00D6\\u00D8-\\u00F6\\u00F8-\\u02FF\\u0370-\\u037D\\u037F-\\u1FFF\\u200C-\\u200D"
    + "\\u2070-\\u218F\\u2C00-\\u2FEF\\u3001-\\uD7FF\\uF900-\\uFDCF\\uFDF0-\\uFFFD\\u{10000}-\\u{EFFFF}";
const reXMLName = new RegExp(`^[${xmlNameStart}][${xmlNameStart}\\-.0-9\\u00B7\\u0300-\\u036F\\u203F-\\u2040]*$`, "u");

/* Marks what the constructor of a document was called for */
const SELF = {};
let creating = null;

function initDocument(doc, options) {
    doc[s_Doc] = doc;
    doc[s_Collection] = null;
    doc[s_IsHTML] = options.html;
    doc[s_ContentType] = options.contentType;
    doc[s_URL] = options.url;
    doc[s_Ids] = new Map();
    doc[s_Observer] = null;
    doc[s_Window] = null;
    doc[s_Implementation] = null;
    doc[s_ReadyState] = "complete";
    doc[s_Quirks] = false;
}

class Document extends Node {
    constructor() {
        const options = creating || { html: false, contentType: "application/xml", url: "about:blank" };

        creating = null;

        begin(SELF);
        super();
        initDocument(this, options);
    }

    get implementation() {
        let implementation = this[s_Implementation];

        if (implementation === null) {
            implementation = this[s_Implementation] = Object.create(DOMImplementation.prototype);
            implementation[s_Doc] = this;
        }

        return implementation;
    }

    get URL() {
        return this[s_URL];
    }

    get documentURI() {
        return this[s_URL];
    }

    get compatMode() {
        return this[s_Quirks] ? "BackCompat" : "CSS1Compat";
    }

    get characterSet() {
        return "UTF-8";
    }

    get charset() {
        return "UTF-8";
    }

    get inputEncoding() {
        return "UTF-8";
    }

    get contentType() {
        return this[s_ContentType];
    }

    get doctype() {
        for (let child = this[s_First]; child !== null; child = child[s_Next]) {
            if (child[s_NodeType] === DOCUMENT_TYPE_NODE) {
                return child;
            }
        }

        return null;
    }

    get documentElement() {
        return documentElement(this);
    }

    getElementsByTagName(name) {
        need(arguments.length, 1, "Document.getElementsByTagName");

        return elementsByTagName(this, `${name}`);
    }

    getElementsByTagNameNS(namespace, local) {
        need(arguments.length, 2, "Document.getElementsByTagNameNS");

        return elementsByTagNameNS(this, namespace, `${local}`);
    }

    getElementsByClassName(names) {
        need(arguments.length, 1, "Document.getElementsByClassName");

        return elementsByClassName(this, `${names}`);
    }

    getElementById(id) {
        need(arguments.length, 1, "Document.getElementById");

        return elementById(this, `${id}`);
    }

    createElement(localName, options = undefined) {
        need(arguments.length, 1, "Document.createElement");

        localName = `${localName}`;

        if (!isValidElementName(localName)) {
            throw invalidCharacter("element name", localName);
        }

        if (this[s_IsHTML]) {
            return this[s_CreateElement](lower(localName), HTML_NS, null);
        }

        return this[s_CreateElement](localName, this[s_ContentType] == "application/xhtml+xml" ? HTML_NS : null, null);
    }

    createElementNS(namespace, qualifiedName, options = undefined) {
        need(arguments.length, 2, "Document.createElementNS");

        const names = validateAndExtract(namespace, qualifiedName, true);

        return this[s_CreateElement](names.local, names.namespace, names.prefix);
    }

    createDocumentFragment() {
        return createFragment(this);
    }

    createTextNode(data) {
        need(arguments.length, 1, "Document.createTextNode");

        return createText(this, `${data}`);
    }

    createCDATASection(data) {
        need(arguments.length, 1, "Document.createCDATASection");

        if (this[s_IsHTML]) {
            throw new DOMException("An HTML document has no CDATA section", "NotSupportedError");
        }

        data = `${data}`;

        if (data.includes("]]>")) {
            throw new DOMException("A CDATA section can't contain \"]]>\"", "InvalidCharacterError");
        }

        return createCharacterData(CDATASection, this, data);
    }

    createComment(data) {
        need(arguments.length, 1, "Document.createComment");

        return createCharacterData(Comment, this, `${data}`);
    }

    createProcessingInstruction(target, data) {
        need(arguments.length, 2, "Document.createProcessingInstruction");

        target = `${target}`;
        data = `${data}`;

        if (!reXMLName.test(target)) {
            throw invalidCharacter("target of a processing instruction", target);
        }

        if (data.includes("?>")) {
            throw new DOMException("The data of a processing instruction can't contain \"?>\"",
                                   "InvalidCharacterError");
        }

        const node = createCharacterData(ProcessingInstruction, this, data);

        node[s_Target] = target;

        return node;
    }

    importNode(node, options = false) {
        need(arguments.length, 1, "Document.importNode");
        nodeArg(node, "Document.importNode");

        if (node[s_NodeType] === DOCUMENT_NODE) {
            throw new DOMException("A document can't be imported", "NotSupportedError");
        }

        const deep = options !== null && typeof options == "object" ? !options.selfOnly : Boolean(options);

        return clone(node, this, deep);
    }

    adoptNode(node) {
        need(arguments.length, 1, "Document.adoptNode");
        nodeArg(node, "Document.adoptNode");

        if (node[s_NodeType] === DOCUMENT_NODE) {
            throw new DOMException("A document can't be adopted", "NotSupportedError");
        }

        if (node[s_NodeType] === ATTRIBUTE_NODE) {
            node[s_Doc] = this;

            return node;
        }

        adopt(node, this);

        return node;
    }

    createAttribute(localName) {
        need(arguments.length, 1, "Document.createAttribute");

        localName = `${localName}`;

        if (!isValidAttributeName(localName)) {
            throw invalidCharacter("attribute name", localName);
        }

        if (this[s_IsHTML]) {
            localName = lower(localName);
        }

        return createAttr(this, { ns: null, prefix: null, local: localName, name: localName, value: "", owner: null,
                                  node: null });
    }

    createAttributeNS(namespace, qualifiedName) {
        need(arguments.length, 2, "Document.createAttributeNS");

        const names = validateAndExtract(namespace, qualifiedName, false);

        return createAttr(this, { ns: names.namespace, prefix: names.prefix, local: names.local, name: names.name,
                                  value: "", owner: null, node: null });
    }

    /* Events as they were created before they had constructors */
    createEvent(name) {
        need(arguments.length, 1, "Document.createEvent");

        const cls = legacyEvents[lower(`${name}`)];
        const constructor = cls === undefined ? undefined : (globalThis[cls] || (cls == "Event" ? events.Event : undefined));

        if (typeof constructor != "function") {
            throw new DOMException(`"${name}" is not a kind of event`, "NotSupportedError");
        }

        return events.createUninitialized(constructor);
    }

    /* {{{ What HTML adds */
    get location() {
        return this[s_Window] === null ? null : this[s_Window].location;
    }

    get domain() {
        return "";
    }

    get referrer() {
        return "";
    }

    get cookie() {
        return "";
    }

    set cookie(value) {}

    get lastModified() {
        return "";
    }

    get readyState() {
        return this[s_ReadyState];
    }

    get title() {
        const root = documentElement(this);

        if (root !== null && root[s_Local] === "svg" && root[s_NS] === SVG_NS) {
            for (let child = root[s_First]; child !== null; child = child[s_Next]) {
                if (child[s_NodeType] === ELEMENT_NODE && child[s_Local] === "title" && child[s_NS] === SVG_NS) {
                    return textOf(child).replace(/[\t\n\f\r ]+/g, " ").replace(/^ | $/g, "");
                }
            }

            return "";
        }

        const title = titleElement(this);

        return title === null ? "" : textOf(title).replace(/[\t\n\f\r ]+/g, " ").replace(/^ | $/g, "");
    }

    set title(value) {
        const root = documentElement(this);

        value = `${value}`;

        if (root === null || root[s_NS] !== HTML_NS) {
            return;
        }

        let title = titleElement(this);

        if (title === null) {
            const head = childElement(root, "head");

            if (head === null) {
                return;
            }

            title = head.appendChild(this[s_CreateElement]("title", HTML_NS, null));
        }

        title.textContent = value;
    }

    get dir() {
        const root = htmlElement(this);

        return root === null ? "" : root.dir;
    }

    set dir(value) {
        const root = htmlElement(this);

        if (root !== null) {
            root.dir = value;
        }
    }

    get body() {
        return bodyOf(this);
    }

    set body(value) {
        if (value === null || typeof value != "object" || value[s_NodeType] !== ELEMENT_NODE
            || value[s_NS] !== HTML_NS || (value[s_Local] !== "body" && value[s_Local] !== "frameset")) {
            throw new DOMException("The body of a document is a <body> or a <frameset>", "HierarchyRequestError");
        }

        const body = bodyOf(this);

        if (body === value) {
            return;
        }

        if (body !== null) {
            body.parentNode.replaceChild(value, body);
            return;
        }

        const root = documentElement(this);

        if (root === null) {
            throw new DOMException("The document has no element", "HierarchyRequestError");
        }

        root.appendChild(value);
    }

    get head() {
        const root = htmlElement(this);

        return root === null ? null : childElement(root, "head");
    }

    get images() {
        return namedElements(this, ["img"]);
    }

    get embeds() {
        return namedElements(this, ["embed"]);
    }

    get plugins() {
        return namedElements(this, ["embed"]);
    }

    get links() {
        return liveList(tree.HTMLCollection, treeVersion, (items) => {
            for (let node = this[s_First]; node !== null; node = following(node, this)) {
                if (node[s_NodeType] === ELEMENT_NODE && node[s_NS] === HTML_NS
                    && (node[s_Local] === "a" || node[s_Local] === "area") && getAttr(node, "href") !== null) {
                    items.push(node);
                }
            }
        });
    }

    get forms() {
        return namedElements(this, ["form"]);
    }

    get scripts() {
        return namedElements(this, ["script"]);
    }

    getElementsByName(name) {
        need(arguments.length, 1, "Document.getElementsByName");

        name = `${name}`;

        return liveList(tree.NodeList, treeVersion, (items) => {
            for (let node = this[s_First]; node !== null; node = following(node, this)) {
                if (node[s_NodeType] === ELEMENT_NODE && node[s_NS] === HTML_NS && getAttr(node, "name") === name) {
                    items.push(node);
                }
            }
        });
    }

    get currentScript() {
        return null;
    }

    get defaultView() {
        return this[s_Window];
    }

    get activeElement() {
        const active = this[s_Active];

        return active !== undefined && active !== null && tree.internals.rootOf(active) === this ? active : bodyOf(this);
    }

    hasFocus() {
        return this[s_Window] !== null;
    }

    get hidden() {
        return false;
    }

    get visibilityState() {
        return "visible";
    }

    get designMode() {
        return "off";
    }

    set designMode(value) {}

    get fullscreenElement() {
        return null;
    }

    get pictureInPictureElement() {
        return null;
    }

    get pointerLockElement() {
        return null;
    }
    /* }}} */

    /*
        The document of what the templates of this one contain : the content
        of a <template> isn't in the document of the template
    */
    [s_TemplateDocument]() {
        let doc = this[s_Inert];

        if (doc === undefined) {
            if (this[s_IsInert] === true) {
                doc = this;
            } else {
                doc = createDocument(this[s_IsHTML] ? HTMLDocument : XMLDocument, {
                    html: this[s_IsHTML], contentType: this[s_ContentType], url: "about:blank"
                });
                doc[s_IsInert] = true;
            }

            this[s_Inert] = doc;
        }

        return doc;
    }

    /* The class of an element is the one of its names */
    [s_CreateElement](local, namespace, prefix) {
        let cls = Element;

        if (namespace === HTML_NS) {
            cls = html.classOf(local);
        } else if (namespace === SVG_NS) {
            cls = SVGElement;
        }

        return nameElement(construct(cls, this), local, namespace, prefix);
    }

    /* The events of a document go on to its window, but "load" */
    [s_GetParent](event) {
        return event.type == "load" ? null : this[s_Window];
    }

    /* A document of the same kind, for cloneNode() */
    [s_Cloned](copy, deep) {
        return createDocument(Object.getPrototypeOf(this).constructor, {
            html: this[s_IsHTML], contentType: this[s_ContentType], url: this[s_URL]
        });
    }
}

Document.prototype[s_NodeType] = DOCUMENT_NODE;
mixin(Document, parentNodeMembers);
finishInterface(Document, "Document");
Object.defineProperty(Document.prototype, Symbol.unscopables, { value: parentUnscopables, configurable: true });

for (const type of html.globalEvents) {
    defineEventHandler(Document.prototype, type);
}

defineEventHandler(Document.prototype, "readystatechange");
defineEventHandler(Document.prototype, "visibilitychange");

const legacyEvents = {
    beforeunloadevent: "BeforeUnloadEvent", compositionevent: "CompositionEvent", customevent: "CustomEvent",
    devicemotionevent: "DeviceMotionEvent", deviceorientationevent: "DeviceOrientationEvent",
    dragevent: "DragEvent", event: "Event", events: "Event", focusevent: "FocusEvent",
    hashchangeevent: "HashChangeEvent", htmlevents: "Event", keyboardevent: "KeyboardEvent",
    messageevent: "MessageEvent", mouseevent: "MouseEvent", mouseevents: "MouseEvent", storageevent: "StorageEvent",
    svgevents: "Event", textevent: "TextEvent", touchevent: "TouchEvent", uievent: "UIEvent", uievents: "UIEvent"
};

function namedElements(doc, names) {
    return liveList(tree.HTMLCollection, treeVersion, (items) => {
        for (let node = doc[s_First]; node !== null; node = following(node, doc)) {
            if (node[s_NodeType] === ELEMENT_NODE && node[s_NS] === HTML_NS && names.includes(node[s_Local])) {
                items.push(node);
            }
        }
    });
}

/* The class of the documents of the web, and the one of the others */
class HTMLDocument extends Document {
    constructor() {
        if (creating === null) {
            throw illegal();
        }

        super();
    }
}

class XMLDocument extends Document {
    constructor() {
        if (creating === null) {
            throw illegal();
        }

        super();
    }
}

finishInterface(HTMLDocument, "HTMLDocument");
finishInterface(XMLDocument, "XMLDocument");

function createDocument(cls, options) {
    creating = options;

    return new cls();
}

/* {{{ DOMImplementation */
class DOMImplementation {
    constructor() {
        throw illegal();
    }

    createDocumentType(qualifiedName, publicId, systemId) {
        need(arguments.length, 3, "DOMImplementation.createDocumentType");

        qualifiedName = `${qualifiedName}`;

        if (!reDoctype.test(qualifiedName)) {
            throw invalidCharacter("doctype name", qualifiedName);
        }

        return createDoctype(this[s_Doc], qualifiedName, `${publicId}`, `${systemId}`);
    }

    createDocument(namespace, qualifiedName, doctype = null) {
        need(arguments.length, 2, "DOMImplementation.createDocument");

        if (doctype !== null && doctype !== undefined
            && (typeof doctype != "object" || doctype[s_NodeType] !== DOCUMENT_TYPE_NODE)) {
            throw new TypeError("DOMImplementation.createDocument: The third argument is not a DocumentType");
        }

        namespace = namespace === undefined || namespace === null || namespace === "" ? null : `${namespace}`;
        qualifiedName = qualifiedName === null ? "" : `${qualifiedName}`;

        /* Checked before anything is created */
        const names = qualifiedName === "" ? null : validateAndExtract(namespace, qualifiedName, true);

        let contentType = "application/xml";

        if (namespace === HTML_NS) {
            contentType = "application/xhtml+xml";
        } else if (namespace === SVG_NS) {
            contentType = "image/svg+xml";
        }

        const doc = createDocument(XMLDocument, { html: false, contentType, url: "about:blank" });

        if (doctype !== null && doctype !== undefined) {
            preInsert(doctype, doc, null);
        }

        if (names !== null) {
            preInsert(doc[s_CreateElement](names.local, names.namespace, names.prefix), doc, null);
        }

        return doc;
    }

    createHTMLDocument(title = undefined) {
        const doc = createDocument(HTMLDocument, { html: true, contentType: "text/html", url: "about:blank" });

        populate(doc, title === undefined ? null : `${title}`);

        return doc;
    }

    hasFeature() {
        return true;
    }
}

finishInterface(DOMImplementation, "DOMImplementation");

/* <!DOCTYPE html><html><head><title></title></head><body></body></html> */
function populate(doc, title) {
    preInsert(createDoctype(doc, "html", "", ""), doc, null);

    const root = preInsert(doc[s_CreateElement]("html", HTML_NS, null), doc, null);
    const head = preInsert(doc[s_CreateElement]("head", HTML_NS, null), root, null);

    if (title !== null) {
        const element = preInsert(doc[s_CreateElement]("title", HTML_NS, null), head, null);

        preInsert(createText(doc, title), element, null);
    }

    preInsert(doc[s_CreateElement]("body", HTML_NS, null), root, null);
}
/* }}} */

module.exports = {
    Document, HTMLDocument, XMLDocument, DOMImplementation, SVGElement,
    createDocument, populate,
    symbols: { s_ContentType, s_URL, s_Window, s_ReadyState, s_Active, s_Quirks }
};
