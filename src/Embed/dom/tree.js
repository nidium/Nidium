/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The nodes of the DOM (https://dom.spec.whatwg.org) : Node, the character
    data, the fragments, the attributes, Element, and what changes the tree.

    A node is a plain object of the standard classes. Its state is behind
    symbols, set by the constructors always in the same order. The children of
    a node are a linked list (first, last, previous, next) : inserting and
    removing don't depend on their number. The lists the web exposes
    (childNodes, children, getElementsBy...) are built when they are read, and
    again once the tree changed.

    Nothing here knows how a node is displayed : what does registers an
    observer on the document (s_Observer), called when a tree, a text or an
    attribute changes.
*/

const DOMException = require("./DOMException.js");
const events = require("./events.js");

const { EventTarget, finishInterface } = events;
const { s_GetParent } = events.symbols;

/* {{{ State of the nodes */
const s_NodeType = Symbol("nodeType");
const s_Doc = Symbol("document");
const s_Parent = Symbol("parent");
const s_First = Symbol("firstChild");
const s_Last = Symbol("lastChild");
const s_Prev = Symbol("previousSibling");
const s_Next = Symbol("nextSibling");
const s_ChildList = Symbol("childNodes");
const s_ChildVersion = Symbol("childVersion");

/* Character data */
const s_Data = Symbol("data");
const s_Target = Symbol("target");

/* Elements */
const s_Local = Symbol("localName");
const s_NS = Symbol("namespace");
const s_Prefix = Symbol("prefix");
const s_Name = Symbol("qualifiedName");
const s_TagName = Symbol("tagName");
const s_Attrs = Symbol("attributes");
const s_AttrMap = Symbol("attributeMap");
const s_Lists = Symbol("tokenLists");
const s_Collection = Symbol("children");

/* Attr nodes */
const s_Record = Symbol("record");

/* Document types */
const s_PublicId = Symbol("publicId");
const s_SystemId = Symbol("systemId");

/* Fragments : the element a fragment is the content of (<template>) */
const s_Host = Symbol("host");

/* Documents */
const s_IsHTML = Symbol("isHTML");
const s_Ids = Symbol("ids");
const s_Observer = Symbol("observer");

/* What the classes of the elements override */
const s_AttrChanged = Symbol("attributeChanged");
const s_Inserted = Symbol("inserted");
const s_Removed = Symbol("removed");
const s_ChildrenChanged = Symbol("childrenChanged");
const s_Cloned = Symbol("cloned");
const s_CreateElement = Symbol("createElement");
const s_TemplateDocument = Symbol("templateDocument");
const s_Adopted = Symbol("adopted");

/* Lists */
const s_Items = Symbol("items");
const s_Update = Symbol("update");

const ELEMENT_NODE = 1, ATTRIBUTE_NODE = 2, TEXT_NODE = 3, CDATA_SECTION_NODE = 4, PROCESSING_INSTRUCTION_NODE = 7,
      COMMENT_NODE = 8, DOCUMENT_NODE = 9, DOCUMENT_TYPE_NODE = 10, DOCUMENT_FRAGMENT_NODE = 11;

const HTML_NS = "http://www.w3.org/1999/xhtml";
const SVG_NS = "http://www.w3.org/2000/svg";
const MATHML_NS = "http://www.w3.org/1998/Math/MathML";
const XML_NS = "http://www.w3.org/XML/1998/namespace";
const XMLNS_NS = "http://www.w3.org/2000/xmlns/";

/*
    Changes with every tree or attribute : what the lists built from a whole
    subtree compare to know if they are still right
*/
let treeVersion = 1;

/* The document of the node being created by the DOM itself, null otherwise */
let constructing = null;

/* The document of the window : the one of "new Text()" */
let mainDocument = null;

function illegal() {
    return new TypeError("Illegal constructor");
}

function need(count, min, what) {
    if (count < min) {
        throw new TypeError(`${what}: At least ${min} argument${min > 1 ? "s" : ""} required, but only ${count} passed`);
    }
}

function nodeArg(value, what) {
    if (value === null || typeof value != "object" || value[s_NodeType] === undefined) {
        throw new TypeError(`${what}: The argument is not a Node`);
    }

    return value;
}

function nodeOrNull(value, what) {
    return value === null || value === undefined ? null : nodeArg(value, what);
}
/* }}} */

/* {{{ Lists */
function toIndex(key) {
    const code = key.charCodeAt(0);

    if (!(code >= 48 && code <= 57) || (code == 48 && key.length > 1)) {
        return -1;
    }

    const index = Number(key);

    return Number.isInteger(index) && index < 4294967295 ? index : -1;
}

function itemsOf(list) {
    const update = list[s_Update];

    if (update !== undefined) {
        update();
    }

    return list[s_Items];
}

function listMembers(cls) {
    Object.defineProperties(cls.prototype, {
        length: {
            get() {
                return itemsOf(this).length;
            },
            configurable: true
        },
        item: {
            value: function item(index) {
                need(arguments.length, 1, "item");

                const items = itemsOf(this);

                index = index >>> 0;

                return index < items.length ? items[index] : null;
            },
            writable: true, configurable: true
        }
    });
}

class NodeList {
    constructor() {
        throw illegal();
    }
}

/* The lists are read as arrays are : the same functions, which only need a length and indexes */
function arrayIteration(cls, pairs) {
    const proto = cls.prototype;

    if (pairs) {
        for (const name of ["forEach", "keys", "values", "entries"]) {
            Object.defineProperty(proto, name, {
                value: Array.prototype[name], writable: true, enumerable: true, configurable: true
            });
        }
    }

    Object.defineProperty(proto, Symbol.iterator, {
        value: Array.prototype.values, writable: true, configurable: true
    });
}

listMembers(NodeList);
finishInterface(NodeList, "NodeList");
arrayIteration(NodeList, true);

class HTMLCollection {
    constructor() {
        throw illegal();
    }

    namedItem(name) {
        need(arguments.length, 1, "HTMLCollection.namedItem");

        name = String(name);

        if (name === "") {
            return null;
        }

        for (const element of itemsOf(this)) {
            if (getAttr(element, "id") === name
                || (element[s_NS] === HTML_NS && getAttr(element, "name") === name)) {
                return element;
            }
        }

        return null;
    }
}

listMembers(HTMLCollection);
finishInterface(HTMLCollection, "HTMLCollection");
arrayIteration(HTMLCollection, false);

/* The names an HTMLCollection has as properties */
function collectionNames(list) {
    const names = [];

    for (const element of itemsOf(list)) {
        const id = getAttr(element, "id");

        if (id !== null && id !== "" && !names.includes(id)) {
            names.push(id);
        }

        if (element[s_NS] === HTML_NS) {
            const name = getAttr(element, "name");

            if (name !== null && name !== "" && !names.includes(name)) {
                names.push(name);
            }
        }
    }

    return names;
}

/*
    The indexed (and named) properties of a list that follows the tree : the
    object the scripts get is a proxy of the list.
*/
const liveHandler = {
    get(target, key, receiver) {
        if (typeof key == "string") {
            const index = toIndex(key);

            if (index != -1) {
                return itemsOf(target)[index];
            }

            if (target instanceof HTMLCollection && !(key in target)) {
                const named = target.namedItem(key);

                return named === null ? undefined : named;
            }
        }

        return Reflect.get(target, key, target);
    },

    has(target, key) {
        if (typeof key == "string") {
            const index = toIndex(key);

            if (index != -1) {
                return index < itemsOf(target).length;
            }

            if (target instanceof HTMLCollection && target.namedItem(key) !== null) {
                return true;
            }
        }

        return Reflect.has(target, key);
    },

    ownKeys(target) {
        const keys = itemsOf(target).map((item, index) => String(index));

        if (target instanceof HTMLCollection) {
            for (const name of collectionNames(target)) {
                if (!keys.includes(name)) {
                    keys.push(name);
                }
            }
        }

        for (const key of Reflect.ownKeys(target)) {
            if (typeof key == "string" && !keys.includes(key)) {
                keys.push(key);
            }
        }

        return keys;
    },

    getOwnPropertyDescriptor(target, key) {
        if (typeof key == "string") {
            const index = toIndex(key);

            if (index != -1) {
                const items = itemsOf(target);

                return index < items.length
                    ? { value: items[index], writable: false, enumerable: true, configurable: true } : undefined;
            }

            if (target instanceof HTMLCollection && !Reflect.has(target, key)) {
                const named = target.namedItem(key);

                if (named !== null) {
                    return { value: named, writable: false, enumerable: false, configurable: true };
                }
            }
        }

        return typeof key == "symbol" ? undefined : Reflect.getOwnPropertyDescriptor(target, key);
    },

    set(target, key, value) {
        if (typeof key == "string" && toIndex(key) != -1) {
            return false;
        }

        if (typeof key == "string" && target instanceof HTMLCollection && !Reflect.has(target, key)
            && target.namedItem(key) !== null) {
            return false;
        }

        return Reflect.set(target, key, value, target);
    },

    defineProperty(target, key, descriptor) {
        if (typeof key == "string" && toIndex(key) != -1) {
            return false;
        }

        if (typeof key == "string" && target instanceof HTMLCollection && !Reflect.has(target, key)
            && target.namedItem(key) !== null) {
            return false;
        }

        return Reflect.defineProperty(target, key, descriptor);
    },

    deleteProperty(target, key) {
        if (typeof key == "string") {
            const index = toIndex(key);

            if (index != -1) {
                return index >= itemsOf(target).length;
            }

            if (target instanceof HTMLCollection && !Reflect.has(target, key) && target.namedItem(key) !== null) {
                return false;
            }
        }

        return Reflect.deleteProperty(target, key);
    }
};

/* A list whose items are given by |fill(items)| each time |version()| changed */
function liveList(cls, version, fill) {
    const target = Object.create(cls.prototype);
    let seen = -1;

    target[s_Items] = [];
    target[s_Update] = () => {
        const current = version();

        if (current !== seen) {
            const items = target[s_Items];

            items.length = 0;
            fill(items);
            seen = current;
        }
    };

    return new Proxy(target, liveHandler);
}

/* A list that doesn't change (querySelectorAll) */
function staticList(nodes) {
    const list = Object.create(NodeList.prototype);

    list[s_Items] = nodes;

    for (let i = 0; i < nodes.length; i++) {
        list[i] = nodes[i];
    }

    return list;
}
/* }}} */

/* {{{ Walking the tree */
/* The node after |node| in tree order, inside |root| */
function following(node, root) {
    const first = node[s_First];

    if (first !== null) {
        return first;
    }

    while (node !== root) {
        const next = node[s_Next];

        if (next !== null) {
            return next;
        }

        node = node[s_Parent];

        if (node === null) {
            return null;
        }
    }

    return null;
}

/* The node after |node| and its descendants */
function followingSkip(node, root) {
    while (node !== root && node !== null) {
        const next = node[s_Next];

        if (next !== null) {
            return next;
        }

        node = node[s_Parent];
    }

    return null;
}

function rootOf(node) {
    let parent = node[s_Parent];

    while (parent !== null) {
        node = parent;
        parent = node[s_Parent];
    }

    return node;
}

function isConnected(node) {
    return rootOf(node)[s_NodeType] === DOCUMENT_NODE;
}

function isInclusiveAncestor(ancestor, node) {
    for (; node !== null; node = node[s_Parent]) {
        if (node === ancestor) {
            return true;
        }
    }

    return false;
}

/* Through the hosts of the fragments too : a template can't be put in its own content */
function isHostIncludingInclusiveAncestor(ancestor, node) {
    while (node !== null) {
        if (node === ancestor) {
            return true;
        }

        const parent = node[s_Parent];

        node = parent !== null ? parent : (node[s_NodeType] === DOCUMENT_FRAGMENT_NODE ? node[s_Host] : null);
    }

    return false;
}

function indexOf(node) {
    let index = 0;

    for (let prev = node[s_Prev]; prev !== null; prev = prev[s_Prev]) {
        index++;
    }

    return index;
}

function countChildren(node) {
    let count = 0;

    for (let child = node[s_First]; child !== null; child = child[s_Next]) {
        count++;
    }

    return count;
}

function isCharacterData(type) {
    return type === TEXT_NODE || type === COMMENT_NODE || type === PROCESSING_INSTRUCTION_NODE
        || type === CDATA_SECTION_NODE;
}

function isText(type) {
    return type === TEXT_NODE || type === CDATA_SECTION_NODE;
}
/* }}} */

/* {{{ Node */
function initNode(node, doc) {
    node[s_Doc] = doc;
    node[s_Parent] = null;
    node[s_First] = null;
    node[s_Last] = null;
    node[s_Prev] = null;
    node[s_Next] = null;
    node[s_ChildList] = null;
    node[s_ChildVersion] = 0;
}

class Node extends EventTarget {
    constructor() {
        const doc = constructing;

        if (doc === null) {
            throw illegal();
        }

        constructing = null;

        super();
        initNode(this, doc);
    }

    get nodeType() {
        return this[s_NodeType];
    }

    get nodeName() {
        return nodeName(this);
    }

    get baseURI() {
        const doc = this[s_Doc];

        return typeof doc.URL == "string" ? doc.URL : "about:blank";
    }

    get isConnected() {
        return isConnected(this);
    }

    get ownerDocument() {
        return this[s_NodeType] === DOCUMENT_NODE ? null : this[s_Doc];
    }

    getRootNode(options = undefined) {
        return rootOf(this);
    }

    get parentNode() {
        return this[s_Parent];
    }

    get parentElement() {
        const parent = this[s_Parent];

        return parent !== null && parent[s_NodeType] === ELEMENT_NODE ? parent : null;
    }

    hasChildNodes() {
        return this[s_First] !== null;
    }

    get childNodes() {
        let list = this[s_ChildList];

        if (list === null) {
            list = liveList(NodeList, () => this[s_ChildVersion], (items) => {
                for (let child = this[s_First]; child !== null; child = child[s_Next]) {
                    items.push(child);
                }
            });

            this[s_ChildList] = list;
        }

        return list;
    }

    get firstChild() {
        return this[s_First];
    }

    get lastChild() {
        return this[s_Last];
    }

    get previousSibling() {
        return this[s_Prev];
    }

    get nextSibling() {
        return this[s_Next];
    }

    get nodeValue() {
        const type = this[s_NodeType];

        if (isCharacterData(type)) {
            return this[s_Data];
        }

        return type === ATTRIBUTE_NODE ? this[s_Record].value : null;
    }

    set nodeValue(value) {
        const type = this[s_NodeType];

        value = value === null || value === undefined ? "" : `${value}`;

        if (isCharacterData(type)) {
            replaceData(this, 0, this[s_Data].length, value);
        } else if (type === ATTRIBUTE_NODE) {
            setAttrNodeValue(this, value);
        }
    }

    get textContent() {
        const type = this[s_NodeType];

        if (type === ELEMENT_NODE || type === DOCUMENT_FRAGMENT_NODE) {
            return textOf(this);
        }

        if (isCharacterData(type)) {
            return this[s_Data];
        }

        return type === ATTRIBUTE_NODE ? this[s_Record].value : null;
    }

    set textContent(value) {
        const type = this[s_NodeType];

        value = value === null || value === undefined ? "" : `${value}`;

        if (type === ELEMENT_NODE || type === DOCUMENT_FRAGMENT_NODE) {
            replaceAll(value === "" ? null : createText(this[s_Doc], value), this);
        } else if (isCharacterData(type)) {
            replaceData(this, 0, this[s_Data].length, value);
        } else if (type === ATTRIBUTE_NODE) {
            setAttrNodeValue(this, value);
        }
    }

    normalize() {
        let node = this[s_First];

        while (node !== null) {
            if (node[s_NodeType] !== TEXT_NODE) {
                if (node[s_First] !== null) {
                    node.normalize();
                }

                node = node[s_Next];
                continue;
            }

            if (node[s_Data] === "") {
                const next = node[s_Next];

                remove(node);
                node = next;
                continue;
            }

            /* The text nodes that follow are added to this one */
            let data = "";
            let next = node[s_Next];

            while (next !== null && next[s_NodeType] === TEXT_NODE) {
                data += next[s_Data];
                next = next[s_Next];
            }

            if (data !== "") {
                replaceData(node, node[s_Data].length, 0, data);
            }

            let current = node[s_Next];

            while (current !== null && current[s_NodeType] === TEXT_NODE) {
                const after = current[s_Next];

                remove(current);
                current = after;
            }

            node = current;
        }
    }

    cloneNode(deep = false) {
        return clone(this, null, Boolean(deep));
    }

    isEqualNode(other) {
        need(arguments.length, 1, "Node.isEqualNode");

        other = nodeOrNull(other, "Node.isEqualNode");

        return other !== null && equals(this, other);
    }

    isSameNode(other) {
        need(arguments.length, 1, "Node.isSameNode");

        return this === nodeOrNull(other, "Node.isSameNode");
    }

    compareDocumentPosition(other) {
        need(arguments.length, 1, "Node.compareDocumentPosition");

        return comparePosition(this, nodeArg(other, "Node.compareDocumentPosition"));
    }

    contains(other) {
        need(arguments.length, 1, "Node.contains");

        other = nodeOrNull(other, "Node.contains");

        return other !== null && isInclusiveAncestor(this, other);
    }

    lookupPrefix(namespace) {
        need(arguments.length, 1, "Node.lookupPrefix");

        if (namespace === null || namespace === undefined || namespace === "") {
            return null;
        }

        const element = namespaceElement(this);

        return element === null ? null : locatePrefix(element, `${namespace}`);
    }

    lookupNamespaceURI(prefix) {
        need(arguments.length, 1, "Node.lookupNamespaceURI");

        return locateNamespace(this, prefix === null || prefix === undefined || prefix === "" ? null : `${prefix}`);
    }

    isDefaultNamespace(namespace) {
        need(arguments.length, 1, "Node.isDefaultNamespace");

        if (namespace === undefined || namespace === "") {
            namespace = null;
        }

        return locateNamespace(this, null) === (namespace === null ? null : `${namespace}`);
    }

    insertBefore(node, child) {
        need(arguments.length, 2, "Node.insertBefore");

        return preInsert(nodeArg(node, "Node.insertBefore"), this, nodeOrNull(child, "Node.insertBefore"));
    }

    appendChild(node) {
        need(arguments.length, 1, "Node.appendChild");

        return preInsert(nodeArg(node, "Node.appendChild"), this, null);
    }

    replaceChild(node, child) {
        need(arguments.length, 2, "Node.replaceChild");

        return replace(nodeArg(child, "Node.replaceChild"), nodeArg(node, "Node.replaceChild"), this);
    }

    removeChild(child) {
        need(arguments.length, 1, "Node.removeChild");

        return preRemove(nodeArg(child, "Node.removeChild"), this);
    }

    /* The path of an event goes up the tree */
    [s_GetParent](event) {
        return this[s_Parent];
    }

    /* What the classes of the nodes override. Called once the tree is as it will be */
    [s_Inserted]() {}
    [s_Removed](parent) {}
    [s_ChildrenChanged]() {}
    [s_Cloned](copy, deep) {}
    [s_Adopted](oldDocument) {}
}

const nodeConstants = {
    ELEMENT_NODE, ATTRIBUTE_NODE, TEXT_NODE, CDATA_SECTION_NODE, ENTITY_REFERENCE_NODE: 5, ENTITY_NODE: 6,
    PROCESSING_INSTRUCTION_NODE, COMMENT_NODE, DOCUMENT_NODE, DOCUMENT_TYPE_NODE, DOCUMENT_FRAGMENT_NODE,
    NOTATION_NODE: 12,
    DOCUMENT_POSITION_DISCONNECTED: 1, DOCUMENT_POSITION_PRECEDING: 2, DOCUMENT_POSITION_FOLLOWING: 4,
    DOCUMENT_POSITION_CONTAINS: 8, DOCUMENT_POSITION_CONTAINED_BY: 16, DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC: 32
};

for (const [name, value] of Object.entries(nodeConstants)) {
    Object.defineProperty(Node, name, { value, enumerable: true });
    Object.defineProperty(Node.prototype, name, { value, enumerable: true });
}

finishInterface(Node, "Node");

function nodeName(node) {
    switch (node[s_NodeType]) {
        case ELEMENT_NODE: return tagName(node);
        case ATTRIBUTE_NODE: return node[s_Record].name;
        case TEXT_NODE: return "#text";
        case CDATA_SECTION_NODE: return "#cdata-section";
        case PROCESSING_INSTRUCTION_NODE: return node[s_Target];
        case COMMENT_NODE: return "#comment";
        case DOCUMENT_NODE: return "#document";
        case DOCUMENT_TYPE_NODE: return node[s_Name];
        default: return "#document-fragment";
    }
}

function textOf(node) {
    /* Most elements have one text, or none */
    const first = node[s_First];

    if (first === null) {
        return "";
    }

    if (first === node[s_Last] && first[s_NodeType] === TEXT_NODE) {
        return first[s_Data];
    }

    let text = "";

    for (let current = first; current !== null; current = following(current, node)) {
        if (isText(current[s_NodeType])) {
            text += current[s_Data];
        }
    }

    return text;
}

function equals(a, b) {
    const type = a[s_NodeType];

    if (type !== b[s_NodeType]) {
        return false;
    }

    switch (type) {
        case DOCUMENT_TYPE_NODE:
            if (a[s_Name] !== b[s_Name] || a[s_PublicId] !== b[s_PublicId] || a[s_SystemId] !== b[s_SystemId]) {
                return false;
            }
            break;
        case ELEMENT_NODE: {
            if (a[s_NS] !== b[s_NS] || a[s_Prefix] !== b[s_Prefix] || a[s_Local] !== b[s_Local]) {
                return false;
            }

            const attrsA = a[s_Attrs] || [], attrsB = b[s_Attrs] || [];

            if (attrsA.length != attrsB.length) {
                return false;
            }

            for (const attr of attrsA) {
                if (!attrsB.some((o) => o.ns === attr.ns && o.local === attr.local && o.value === attr.value)) {
                    return false;
                }
            }
            break;
        }
        case ATTRIBUTE_NODE: {
            const ra = a[s_Record], rb = b[s_Record];

            return ra.ns === rb.ns && ra.local === rb.local && ra.value === rb.value;
        }
        case PROCESSING_INSTRUCTION_NODE:
            if (a[s_Target] !== b[s_Target] || a[s_Data] !== b[s_Data]) {
                return false;
            }
            break;
        case TEXT_NODE:
        case CDATA_SECTION_NODE:
        case COMMENT_NODE:
            if (a[s_Data] !== b[s_Data]) {
                return false;
            }
            break;
    }

    let childA = a[s_First], childB = b[s_First];

    while (childA !== null && childB !== null) {
        if (!equals(childA, childB)) {
            return false;
        }

        childA = childA[s_Next];
        childB = childB[s_Next];
    }

    return childA === null && childB === null;
}

function comparePosition(self, other) {
    if (self === other) {
        return 0;
    }

    let node1 = other, node2 = self;
    let attr1 = null, attr2 = null;

    if (node1[s_NodeType] === ATTRIBUTE_NODE) {
        attr1 = node1[s_Record];
        node1 = attr1.owner;
    }

    if (node2[s_NodeType] === ATTRIBUTE_NODE) {
        attr2 = node2[s_Record];
        node2 = attr2.owner;

        if (attr1 !== null && node1 !== null && node2 === node1) {
            for (const attr of node2[s_Attrs]) {
                if (attr === attr1) {
                    return 32 | 2;
                }

                if (attr === attr2) {
                    return 32 | 4;
                }
            }
        }
    }

    if (node1 === null || node2 === null || rootOf(node1) !== rootOf(node2)) {
        /* Any order, as long as it is always the same : here, the order of the first comparison */
        return 1 | 32 | (orderOf(other) < orderOf(self) ? 2 : 4);
    }

    if ((isInclusiveAncestor(node1, node2) && attr1 === null && node1 !== node2)
        || (node1 === node2 && attr2 !== null && attr1 === null)) {
        return 8 | 2;
    }

    if ((isInclusiveAncestor(node2, node1) && attr2 === null && node1 !== node2)
        || (node1 === node2 && attr1 !== null && attr2 === null)) {
        return 16 | 4;
    }

    /* Is node1 before node2 in tree order ? */
    const root = rootOf(node1);

    for (let node = root; node !== null; node = following(node, root)) {
        if (node === node1) {
            return 2;
        }

        if (node === node2) {
            return 4;
        }
    }

    return 4;
}

const orders = new WeakMap();
let lastOrder = 0;

function orderOf(node) {
    let order = orders.get(node);

    if (order === undefined) {
        order = ++lastOrder;
        orders.set(node, order);
    }

    return order;
}

/* The element whose namespaces are the ones of the node */
function namespaceElement(node) {
    switch (node[s_NodeType]) {
        case ELEMENT_NODE:
            return node;
        case DOCUMENT_NODE:
            for (let child = node[s_First]; child !== null; child = child[s_Next]) {
                if (child[s_NodeType] === ELEMENT_NODE) {
                    return child;
                }
            }
            return null;
        case DOCUMENT_TYPE_NODE:
        case DOCUMENT_FRAGMENT_NODE:
            return null;
        case ATTRIBUTE_NODE:
            return node[s_Record].owner;
        default: {
            const parent = node[s_Parent];

            return parent !== null && parent[s_NodeType] === ELEMENT_NODE ? parent : null;
        }
    }
}

function locatePrefix(element, namespace) {
    for (; element !== null; element = parentElementOf(element)) {
        if (element[s_NS] === namespace && element[s_Prefix] !== null) {
            return element[s_Prefix];
        }

        const attrs = element[s_Attrs];

        if (attrs !== null) {
            for (const attr of attrs) {
                if (attr.prefix === "xmlns" && attr.value === namespace) {
                    return attr.local;
                }
            }
        }
    }

    return null;
}

function parentElementOf(node) {
    const parent = node[s_Parent];

    return parent !== null && parent[s_NodeType] === ELEMENT_NODE ? parent : null;
}

function locateNamespace(node, prefix) {
    let element = namespaceElement(node);

    if (prefix === "xml") {
        return element === null ? null : XML_NS;
    }

    if (prefix === "xmlns") {
        return element === null ? null : XMLNS_NS;
    }

    for (; element !== null; element = parentElementOf(element)) {
        if (element[s_NS] !== null && element[s_Prefix] === prefix) {
            return element[s_NS];
        }

        const attrs = element[s_Attrs];

        if (attrs !== null) {
            for (const attr of attrs) {
                if (attr.ns === XMLNS_NS
                    && ((attr.prefix === "xmlns" && attr.local === prefix)
                        || (prefix === null && attr.prefix === null && attr.local === "xmlns"))) {
                    return attr.value === "" ? null : attr.value;
                }
            }
        }
    }

    return null;
}
/* }}} */

/* {{{ Changing the tree */
function hierarchy(message) {
    return new DOMException(message, "HierarchyRequestError");
}

function hasElementChild(parent, except) {
    for (let child = parent[s_First]; child !== null; child = child[s_Next]) {
        if (child[s_NodeType] === ELEMENT_NODE && child !== except) {
            return true;
        }
    }

    return false;
}

function hasDoctypeChild(parent, except) {
    for (let child = parent[s_First]; child !== null; child = child[s_Next]) {
        if (child[s_NodeType] === DOCUMENT_TYPE_NODE && child !== except) {
            return true;
        }
    }

    return false;
}

function hasFollowing(node, type) {
    for (node = node === null ? null : node[s_Next]; node !== null; node = node[s_Next]) {
        if (node[s_NodeType] === type) {
            return true;
        }
    }

    return false;
}

function hasPreceding(node, type) {
    for (node = node[s_Prev]; node !== null; node = node[s_Prev]) {
        if (node[s_NodeType] === type) {
            return true;
        }
    }

    return false;
}

/*
    What a document accepts : one element, one doctype, the doctype first.
    |child| is the node to insert before, or the one being replaced.
*/
function checkDocumentChild(node, parent, child, replacing, all) {
    const type = node[s_NodeType];

    if (type === DOCUMENT_FRAGMENT_NODE) {
        let elements = 0;

        for (let item = node[s_First]; item !== null; item = item[s_Next]) {
            if (isText(item[s_NodeType])) {
                throw hierarchy("A document can't have a text as child");
            }

            if (item[s_NodeType] === ELEMENT_NODE) {
                elements++;
            }
        }

        if (elements > 1) {
            throw hierarchy("A document can only have one element");
        }

        if (elements == 0) {
            return;
        }
    }

    /* Every child is replaced : nothing of what the document has is in the way */
    if (all) {
        return;
    }

    if (type === ELEMENT_NODE || type === DOCUMENT_FRAGMENT_NODE) {
        if (hasElementChild(parent, replacing ? child : null)) {
            throw hierarchy("A document can only have one element");
        }

        if (replacing ? hasFollowing(child, DOCUMENT_TYPE_NODE)
                      : child !== null && (child[s_NodeType] === DOCUMENT_TYPE_NODE
                                           || hasFollowing(child, DOCUMENT_TYPE_NODE))) {
            throw hierarchy("The element of a document comes after its doctype");
        }
    } else if (type === DOCUMENT_TYPE_NODE) {
        if (hasDoctypeChild(parent, replacing ? child : null)) {
            throw hierarchy("A document can only have one doctype");
        }

        if (replacing ? hasPreceding(child, ELEMENT_NODE)
                      : (child !== null ? hasPreceding(child, ELEMENT_NODE) : hasElementChild(parent, null))) {
            throw hierarchy("The doctype of a document comes before its element");
        }
    }
}

function ensureValid(node, parent, child, replacing, all = false) {
    const parentType = parent[s_NodeType];

    if (parentType !== ELEMENT_NODE && parentType !== DOCUMENT_FRAGMENT_NODE && parentType !== DOCUMENT_NODE) {
        throw hierarchy("This node can't have children");
    }

    /* A node without children is only an ancestor of itself */
    if (node === parent || (node[s_First] !== null && isHostIncludingInclusiveAncestor(node, parent))) {
        throw hierarchy("The new child is an ancestor of the parent");
    }

    if (child !== null && child[s_Parent] !== parent) {
        throw new DOMException("The reference node is not a child of this node", "NotFoundError");
    }

    const type = node[s_NodeType];

    if (type !== ELEMENT_NODE && type !== TEXT_NODE && type !== DOCUMENT_FRAGMENT_NODE && type !== COMMENT_NODE
        && type !== DOCUMENT_TYPE_NODE && type !== PROCESSING_INSTRUCTION_NODE && type !== CDATA_SECTION_NODE) {
        throw hierarchy("This node can't be the child of another");
    }

    if (parentType === DOCUMENT_NODE) {
        if (isText(type)) {
            throw hierarchy("A document can't have a text as child");
        }

        checkDocumentChild(node, parent, child, replacing, all);
    } else if (type === DOCUMENT_TYPE_NODE) {
        throw hierarchy("A doctype is the child of a document");
    }
}

function preInsert(node, parent, child) {
    ensureValid(node, parent, child, false);

    insert(node, parent, child === node ? node[s_Next] : child);

    return node;
}

/* Sets the document of a node and of what it contains */
function setDocument(node, doc) {
    for (let current = node; current !== null; current = following(current, node)) {
        current[s_Doc] = doc;

        if (current[s_NodeType] !== ELEMENT_NODE) {
            continue;
        }

        /* In uppercase in an HTML document only */
        current[s_TagName] = null;
        current[s_Adopted](doc);

        if (current[s_Attrs] !== null) {
            for (const attr of current[s_Attrs]) {
                if (attr.node !== null) {
                    attr.node[s_Doc] = doc;
                }
            }
        }
    }
}

function adopt(node, doc) {
    if (node[s_Parent] !== null) {
        remove(node);
    }

    if (node[s_Doc] !== doc) {
        setDocument(node, doc);
    }
}

function link(node, parent, child) {
    const prev = child === null ? parent[s_Last] : child[s_Prev];

    node[s_Parent] = parent;
    node[s_Prev] = prev;
    node[s_Next] = child;

    if (prev === null) {
        parent[s_First] = node;
    } else {
        prev[s_Next] = node;
    }

    if (child === null) {
        parent[s_Last] = node;
    } else {
        child[s_Prev] = node;
    }
}

function unlink(node, parent) {
    const prev = node[s_Prev], next = node[s_Next];

    if (prev === null) {
        parent[s_First] = next;
    } else {
        prev[s_Next] = next;
    }

    if (next === null) {
        parent[s_Last] = prev;
    } else {
        next[s_Prev] = prev;
    }

    node[s_Parent] = null;
    node[s_Prev] = null;
    node[s_Next] = null;
}

/* The nodes of a subtree learn that they are in a document, or not anymore */
function connect(node) {
    const doc = node[s_Doc];

    for (let current = node; current !== null; current = following(current, node)) {
        if (current[s_NodeType] === ELEMENT_NODE) {
            const id = getAttr(current, "id");

            if (id !== null && id !== "") {
                addId(doc, id, current);
            }
        }

        current[s_Inserted]();
    }
}

function disconnect(node, parent) {
    const doc = node[s_Doc];

    for (let current = node; current !== null; current = following(current, node)) {
        if (current[s_NodeType] === ELEMENT_NODE) {
            const id = getAttr(current, "id");

            if (id !== null && id !== "") {
                removeId(doc, id, current);
            }
        }

        current[s_Removed](current === node ? parent : current[s_Parent]);
    }
}

function insert(node, parent, child) {
    const doc = parent[s_Doc];
    const connected = isConnected(parent);
    const observer = doc[s_Observer];

    if (node[s_NodeType] !== DOCUMENT_FRAGMENT_NODE) {
        adopt(node, doc);
        link(node, parent, child);

        parent[s_ChildVersion]++;
        treeVersion++;

        if (connected) {
            connect(node);
        }

        if (observer !== null) {
            observer.inserted(node, parent);
        }

        parent[s_ChildrenChanged]();

        return true;
    }

    /* The children of a fragment, which is left empty */
    const first = node[s_First];

    if (first === null) {
        return false;
    }

    const nodes = [];

    for (let current = first; current !== null; current = current[s_Next]) {
        nodes.push(current);
    }

    for (const current of nodes) {
        unlink(current, node);
    }

    node[s_ChildVersion]++;
    node[s_ChildrenChanged]();

    for (const current of nodes) {
        if (current[s_Doc] !== doc) {
            setDocument(current, doc);
        }

        link(current, parent, child);
    }

    parent[s_ChildVersion]++;
    treeVersion++;

    for (const current of nodes) {
        if (connected) {
            connect(current);
        }

        if (observer !== null) {
            observer.inserted(current, parent);
        }
    }

    parent[s_ChildrenChanged]();

    return true;
}

function remove(node, silent = false) {
    const parent = node[s_Parent];
    const doc = parent[s_Doc];
    const connected = isConnected(parent);
    const observer = doc[s_Observer];

    unlink(node, parent);

    parent[s_ChildVersion]++;
    treeVersion++;

    if (connected) {
        disconnect(node, parent);
    }

    if (observer !== null) {
        observer.removed(node, parent);
    }

    if (!silent) {
        parent[s_ChildrenChanged]();
    }
}

function preRemove(child, parent) {
    if (child[s_Parent] !== parent) {
        throw new DOMException("The node to remove is not a child of this node", "NotFoundError");
    }

    remove(child);

    return child;
}

function replace(child, node, parent) {
    ensureValid(node, parent, child, true);

    let reference = child[s_Next];

    if (reference === node) {
        reference = node[s_Next];
    }

    remove(child, true);

    if (!insert(node, parent, reference)) {
        parent[s_ChildrenChanged]();
    }

    return child;
}

/* Replaces all the children of |parent| by |node|, or by nothing */
function replaceAll(node, parent) {
    let child = parent[s_First];

    while (child !== null) {
        const next = child[s_Next];

        remove(child, true);
        child = next;
    }

    if (node === null || !insert(node, parent, null)) {
        parent[s_ChildrenChanged]();
    }
}

/* The node that nodes and strings given to append(), before()... stand for */
function nodesToNode(doc, items, what) {
    if (items.length == 1) {
        const item = items[0];

        return item !== null && typeof item == "object" && item[s_NodeType] !== undefined
            ? item : createText(doc, `${item}`);
    }

    const fragment = createFragment(doc);

    for (const item of items) {
        preInsert(item !== null && typeof item == "object" && item[s_NodeType] !== undefined
                      ? item : createText(doc, `${item}`), fragment, null);
    }

    return fragment;
}
/* }}} */

/* {{{ Clones */
function clone(node, doc, deep) {
    if (doc === null) {
        doc = node[s_Doc];
    }

    let copy;

    switch (node[s_NodeType]) {
        case ELEMENT_NODE: {
            copy = doc[s_CreateElement](node[s_Local], node[s_NS], node[s_Prefix]);

            const attrs = node[s_Attrs];

            if (attrs !== null) {
                const copies = [];

                for (const attr of attrs) {
                    copies.push({ ns: attr.ns, prefix: attr.prefix, local: attr.local, name: attr.name,
                                  value: attr.value, owner: copy, node: null });
                }

                copy[s_Attrs] = copies;

                /* The attributes that a class keeps a state for */
                for (const attr of copies) {
                    if (attr.ns === null) {
                        copy[s_AttrChanged](attr.local, null, attr.value);
                    }
                }
            }
            break;
        }
        case TEXT_NODE:
            copy = createText(doc, node[s_Data]);
            break;
        case CDATA_SECTION_NODE:
            copy = createCharacterData(CDATASection, doc, node[s_Data]);
            break;
        case COMMENT_NODE:
            copy = createCharacterData(Comment, doc, node[s_Data]);
            break;
        case PROCESSING_INSTRUCTION_NODE:
            copy = createCharacterData(ProcessingInstruction, doc, node[s_Data]);
            copy[s_Target] = node[s_Target];
            break;
        case DOCUMENT_TYPE_NODE:
            copy = createDoctype(doc, node[s_Name], node[s_PublicId], node[s_SystemId]);
            break;
        case DOCUMENT_FRAGMENT_NODE:
            copy = createFragment(doc);
            break;
        case ATTRIBUTE_NODE: {
            const record = node[s_Record];

            copy = createAttr(doc, { ns: record.ns, prefix: record.prefix, local: record.local, name: record.name,
                                     value: record.value, owner: null, node: null });
            break;
        }
        case DOCUMENT_NODE:
            copy = node[s_Cloned](null, deep);
            doc = copy;
            break;
    }

    if (node[s_NodeType] !== DOCUMENT_NODE) {
        node[s_Cloned](copy, deep);
    }

    if (deep) {
        for (let child = node[s_First]; child !== null; child = child[s_Next]) {
            const childCopy = clone(child, doc, true);

            link(childCopy, copy, null);

            /* What a document contains is in a document */
            if (copy[s_NodeType] === DOCUMENT_NODE) {
                connect(childCopy);
            }
        }

        if (copy[s_First] !== null) {
            copy[s_ChildVersion]++;
            copy[s_ChildrenChanged]();
        }
    }

    return copy;
}
/* }}} */

/* {{{ ChildNode, ParentNode */
function viablePrevious(node, nodes) {
    for (let prev = node[s_Prev]; prev !== null; prev = prev[s_Prev]) {
        if (!nodes.includes(prev)) {
            return prev;
        }
    }

    return null;
}

function viableNext(node, nodes) {
    for (let next = node[s_Next]; next !== null; next = next[s_Next]) {
        if (!nodes.includes(next)) {
            return next;
        }
    }

    return null;
}

const childNodeMembers = {
    before(...nodes) {
        const parent = this[s_Parent];

        if (parent === null) {
            return;
        }

        const previous = viablePrevious(this, nodes);
        const node = nodesToNode(this[s_Doc], nodes);

        preInsert(node, parent, previous === null ? parent[s_First] : previous[s_Next]);
    },

    after(...nodes) {
        const parent = this[s_Parent];

        if (parent === null) {
            return;
        }

        const next = viableNext(this, nodes);

        preInsert(nodesToNode(this[s_Doc], nodes), parent, next);
    },

    replaceWith(...nodes) {
        const parent = this[s_Parent];

        if (parent === null) {
            return;
        }

        const next = viableNext(this, nodes);
        const node = nodesToNode(this[s_Doc], nodes);

        if (this[s_Parent] === parent) {
            replace(this, node, parent);
        } else {
            preInsert(node, parent, next);
        }
    },

    remove() {
        if (this[s_Parent] !== null) {
            remove(this);
        }
    }
};

function nextElement(node) {
    for (node = node[s_Next]; node !== null; node = node[s_Next]) {
        if (node[s_NodeType] === ELEMENT_NODE) {
            return node;
        }
    }

    return null;
}

function previousElement(node) {
    for (node = node[s_Prev]; node !== null; node = node[s_Prev]) {
        if (node[s_NodeType] === ELEMENT_NODE) {
            return node;
        }
    }

    return null;
}

const siblingMembers = {
    get previousElementSibling() {
        return previousElement(this);
    },

    get nextElementSibling() {
        return nextElement(this);
    }
};

const parentNodeMembers = {
    get children() {
        let list = this[s_Collection];

        if (list === undefined || list === null) {
            list = liveList(HTMLCollection, () => this[s_ChildVersion], (items) => {
                for (let child = this[s_First]; child !== null; child = child[s_Next]) {
                    if (child[s_NodeType] === ELEMENT_NODE) {
                        items.push(child);
                    }
                }
            });

            this[s_Collection] = list;
        }

        return list;
    },

    get firstElementChild() {
        const first = this[s_First];

        return first === null || first[s_NodeType] === ELEMENT_NODE ? first : nextElement(first);
    },

    get lastElementChild() {
        const last = this[s_Last];

        return last === null || last[s_NodeType] === ELEMENT_NODE ? last : previousElement(last);
    },

    get childElementCount() {
        let count = 0;

        for (let child = this[s_First]; child !== null; child = child[s_Next]) {
            if (child[s_NodeType] === ELEMENT_NODE) {
                count++;
            }
        }

        return count;
    },

    prepend(...nodes) {
        preInsert(nodesToNode(this[s_Doc], nodes), this, this[s_First]);
    },

    append(...nodes) {
        preInsert(nodesToNode(this[s_Doc], nodes), this, null);
    },

    replaceChildren(...nodes) {
        const node = nodesToNode(this[s_Doc], nodes);

        ensureValid(node, this, null, false, true);
        replaceAll(node, this);
    }
};

function mixin(cls, members) {
    for (const key of Object.keys(members)) {
        const descriptor = Object.getOwnPropertyDescriptor(members, key);

        descriptor.enumerable = false;
        Object.defineProperty(cls.prototype, key, descriptor);
    }
}

const unscopables = { __proto__: null, before: true, after: true, replaceWith: true, remove: true };
const parentUnscopables = { __proto__: null, prepend: true, append: true, replaceChildren: true };
/* }}} */

/* {{{ CharacterData, Text, Comment, ProcessingInstruction */
class CharacterData extends Node {
    constructor() {
        super();
        this[s_Data] = "";
    }

    get data() {
        return this[s_Data];
    }

    set data(value) {
        replaceData(this, 0, this[s_Data].length, value === null ? "" : `${value}`);
    }

    get length() {
        return this[s_Data].length;
    }

    substringData(offset, count) {
        need(arguments.length, 2, "CharacterData.substringData");

        const data = this[s_Data];

        offset >>>= 0;
        count >>>= 0;

        if (offset > data.length) {
            throw new DOMException("The offset is after the end of the data", "IndexSizeError");
        }

        return data.substring(offset, offset + count);
    }

    appendData(data) {
        need(arguments.length, 1, "CharacterData.appendData");
        replaceData(this, this[s_Data].length, 0, `${data}`);
    }

    insertData(offset, data) {
        need(arguments.length, 2, "CharacterData.insertData");
        replaceData(this, offset >>> 0, 0, `${data}`);
    }

    deleteData(offset, count) {
        need(arguments.length, 2, "CharacterData.deleteData");
        replaceData(this, offset >>> 0, count >>> 0, "");
    }

    replaceData(offset, count, data) {
        need(arguments.length, 3, "CharacterData.replaceData");
        replaceData(this, offset >>> 0, count >>> 0, `${data}`);
    }
}

function replaceData(node, offset, count, data) {
    const current = node[s_Data];
    const length = current.length;

    if (offset > length) {
        throw new DOMException("The offset is after the end of the data", "IndexSizeError");
    }

    if (offset + count > length) {
        count = length - offset;
    }

    node[s_Data] = offset == 0 && count == length ? data
                                                  : current.substring(0, offset) + data + current.substring(offset + count);

    const observer = node[s_Doc][s_Observer];

    if (observer !== null) {
        observer.text(node);
    }

    const parent = node[s_Parent];

    if (parent !== null) {
        parent[s_ChildrenChanged]();
    }
}

mixin(CharacterData, childNodeMembers);
mixin(CharacterData, siblingMembers);
finishInterface(CharacterData, "CharacterData");
Object.defineProperty(CharacterData.prototype, Symbol.unscopables, { value: unscopables, configurable: true });

function createCharacterData(cls, doc, data) {
    constructing = doc;

    const node = new cls(data);

    return node;
}

class Text extends CharacterData {
    constructor(data = "") {
        const internal = constructing !== null;

        if (!internal) {
            constructing = mainDocument;
        }

        super();
        this[s_Data] = internal ? data : `${data}`;
    }

    splitText(offset) {
        need(arguments.length, 1, "Text.splitText");

        offset >>>= 0;

        const data = this[s_Data];

        if (offset > data.length) {
            throw new DOMException("The offset is after the end of the text", "IndexSizeError");
        }

        const count = data.length - offset;
        const node = createCharacterData(this.constructor === CDATASection ? CDATASection : Text, this[s_Doc],
                                         data.substring(offset));
        const parent = this[s_Parent];

        if (parent !== null) {
            insert(node, parent, this[s_Next]);
        }

        replaceData(this, offset, count, "");

        return node;
    }

    get wholeText() {
        let first = this;

        while (first[s_Prev] !== null && isText(first[s_Prev][s_NodeType])) {
            first = first[s_Prev];
        }

        let text = "";

        for (let node = first; node !== null && isText(node[s_NodeType]); node = node[s_Next]) {
            text += node[s_Data];
        }

        return text;
    }
}

finishInterface(Text, "Text");

function createText(doc, data) {
    constructing = doc;

    return new Text(data);
}

class CDATASection extends Text {
    constructor() {
        if (constructing === null) {
            throw illegal();
        }

        super(arguments[0]);
    }
}

finishInterface(CDATASection, "CDATASection");

class Comment extends CharacterData {
    constructor(data = "") {
        const internal = constructing !== null;

        if (!internal) {
            constructing = mainDocument;
        }

        super();
        this[s_Data] = internal ? data : `${data}`;
    }
}

finishInterface(Comment, "Comment");

class ProcessingInstruction extends CharacterData {
    constructor(data) {
        super();
        this[s_Data] = data;
        this[s_Target] = "";
    }

    get target() {
        return this[s_Target];
    }
}

finishInterface(ProcessingInstruction, "ProcessingInstruction");

Text.prototype[s_NodeType] = TEXT_NODE;
CDATASection.prototype[s_NodeType] = CDATA_SECTION_NODE;
Comment.prototype[s_NodeType] = COMMENT_NODE;
ProcessingInstruction.prototype[s_NodeType] = PROCESSING_INSTRUCTION_NODE;
/* }}} */

/* {{{ DocumentFragment, DocumentType */
class DocumentFragment extends Node {
    constructor() {
        if (constructing === null) {
            constructing = mainDocument;
        }

        super();
        this[s_Host] = null;
        this[s_Collection] = null;
    }

    getElementById(id) {
        need(arguments.length, 1, "DocumentFragment.getElementById");

        id = `${id}`;

        if (id === "") {
            return null;
        }

        for (let node = this[s_First]; node !== null; node = following(node, this)) {
            if (node[s_NodeType] === ELEMENT_NODE && getAttr(node, "id") === id) {
                return node;
            }
        }

        return null;
    }
}

DocumentFragment.prototype[s_NodeType] = DOCUMENT_FRAGMENT_NODE;
mixin(DocumentFragment, parentNodeMembers);
finishInterface(DocumentFragment, "DocumentFragment");
Object.defineProperty(DocumentFragment.prototype, Symbol.unscopables, { value: parentUnscopables, configurable: true });

function createFragment(doc) {
    constructing = doc;

    return new DocumentFragment();
}

class DocumentType extends Node {
    constructor() {
        super();
        this[s_Name] = "";
        this[s_PublicId] = "";
        this[s_SystemId] = "";
    }

    get name() {
        return this[s_Name];
    }

    get publicId() {
        return this[s_PublicId];
    }

    get systemId() {
        return this[s_SystemId];
    }
}

DocumentType.prototype[s_NodeType] = DOCUMENT_TYPE_NODE;
mixin(DocumentType, childNodeMembers);
finishInterface(DocumentType, "DocumentType");
Object.defineProperty(DocumentType.prototype, Symbol.unscopables, { value: unscopables, configurable: true });

function createDoctype(doc, name, publicId, systemId) {
    constructing = doc;

    const doctype = new DocumentType();

    doctype[s_Name] = name;
    doctype[s_PublicId] = publicId;
    doctype[s_SystemId] = systemId;

    return doctype;
}
/* }}} */

/* {{{ Names */
function invalidCharacter(what, name) {
    return new DOMException(`"${name}" is not a valid ${what}`, "InvalidCharacterError");
}

const reAttributeName = /^[^\t\n\f\r \0/=>]+$/;
const reElementAlpha = /^[A-Za-z][^\t\n\f\r \0/>]*$/;
const reElementOther = /^[:_\u0080-\u{10FFFF}][A-Za-z0-9\-.:_\u0080-\u{10FFFF}]*$/u;
const rePrefix = /^[^\t\n\f\r \0/>]+$/;
const reDoctype = /^[^\t\n\f\r \0>]*$/;

function isValidElementName(name) {
    return reElementAlpha.test(name) || reElementOther.test(name);
}

function isValidAttributeName(name) {
    return reAttributeName.test(name);
}

/* The namespace, prefix and local name a qualified name stands for */
function validateAndExtract(namespace, qualifiedName, forElement) {
    if (namespace === "" || namespace === undefined) {
        namespace = null;
    } else if (namespace !== null) {
        namespace = `${namespace}`;
    }

    qualifiedName = qualifiedName === null && forElement ? "" : `${qualifiedName}`;

    let prefix = null, local = qualifiedName;
    const colon = qualifiedName.indexOf(":");

    if (colon != -1) {
        prefix = qualifiedName.substring(0, colon);
        local = qualifiedName.substring(colon + 1);

        if (!rePrefix.test(prefix)) {
            throw invalidCharacter("namespace prefix", prefix);
        }
    }

    if (forElement ? !isValidElementName(local) : !isValidAttributeName(local)) {
        throw invalidCharacter(forElement ? "element name" : "attribute name", qualifiedName);
    }

    if ((prefix !== null && namespace === null)
        || (prefix === "xml" && namespace !== XML_NS)
        || ((qualifiedName === "xmlns" || prefix === "xmlns") && namespace !== XMLNS_NS)
        || (namespace === XMLNS_NS && qualifiedName !== "xmlns" && prefix !== "xmlns")) {
        throw new DOMException(`The namespace of "${qualifiedName}" is not the one its prefix needs`, "NamespaceError");
    }

    return { namespace, prefix, local, name: qualifiedName };
}

const reUpper = /[A-Z]/;

function lower(name) {
    return reUpper.test(name) ? name.replace(/[A-Z]/g, (c) => c.toLowerCase()) : name;
}

function upper(name) {
    return name.replace(/[a-z]/g, (c) => c.toUpperCase());
}
/* }}} */

/* {{{ Attributes */
/*
    An attribute is a record of the list of its element :
    { ns, prefix, local, name, value, owner, node }. Its Attr node is only
    created for the scripts that ask for it.
*/
function findAttr(element, name) {
    const attrs = element[s_Attrs];

    if (attrs !== null) {
        for (let i = 0; i < attrs.length; i++) {
            if (attrs[i].name === name) {
                return attrs[i];
            }
        }
    }

    return null;
}

function findAttrNS(element, namespace, local) {
    const attrs = element[s_Attrs];

    if (attrs !== null) {
        for (let i = 0; i < attrs.length; i++) {
            if (attrs[i].local === local && attrs[i].ns === namespace) {
                return attrs[i];
            }
        }
    }

    return null;
}

/* The value of an attribute without namespace, by its exact name. null if it isn't set */
function getAttr(element, name) {
    const attrs = element[s_Attrs];

    if (attrs !== null) {
        for (let i = 0; i < attrs.length; i++) {
            const attr = attrs[i];

            if (attr.name === name && attr.ns === null) {
                return attr.value;
            }
        }
    }

    return null;
}

function attrChanged(element, attr, oldValue, value) {
    treeVersion++;

    if (attr.ns === null) {
        element[s_AttrChanged](attr.local, oldValue, value);
    }

    const observer = element[s_Doc][s_Observer];

    if (observer !== null) {
        observer.attribute(element, attr, oldValue, value);
    }
}

function appendAttr(element, attr) {
    const attrs = element[s_Attrs];

    if (attrs === null) {
        element[s_Attrs] = [attr];
    } else {
        attrs.push(attr);
    }

    attr.owner = element;
    attrChanged(element, attr, null, attr.value);
}

function changeAttr(element, attr, value) {
    const oldValue = attr.value;

    attr.value = value;
    attrChanged(element, attr, oldValue, value);
}

function removeAttr(element, attr) {
    const attrs = element[s_Attrs];

    attrs.splice(attrs.indexOf(attr), 1);
    attr.owner = null;
    attrChanged(element, attr, attr.value, null);
}

/* Sets an attribute without namespace, by its exact name (the reflected properties) */
function setAttr(element, name, value) {
    const attr = findAttr(element, name);

    if (attr === null) {
        appendAttr(element, { ns: null, prefix: null, local: name, name, value, owner: null, node: null });
    } else {
        changeAttr(element, attr, value);
    }
}

function dropAttr(element, name) {
    const attr = findAttr(element, name);

    if (attr !== null) {
        removeAttr(element, attr);
    }
}

class Attr extends Node {
    constructor() {
        super();
        this[s_Record] = null;
    }

    get namespaceURI() {
        return this[s_Record].ns;
    }

    get prefix() {
        return this[s_Record].prefix;
    }

    get localName() {
        return this[s_Record].local;
    }

    get name() {
        return this[s_Record].name;
    }

    get value() {
        return this[s_Record].value;
    }

    set value(value) {
        setAttrNodeValue(this, `${value}`);
    }

    get ownerElement() {
        return this[s_Record].owner;
    }

    get specified() {
        return true;
    }
}

Attr.prototype[s_NodeType] = ATTRIBUTE_NODE;
finishInterface(Attr, "Attr");

function setAttrNodeValue(node, value) {
    const record = node[s_Record];

    if (record.owner === null) {
        record.value = value;
    } else {
        changeAttr(record.owner, record, value);
    }
}

function createAttr(doc, record) {
    constructing = doc;

    const node = new Attr();

    node[s_Record] = record;
    record.node = node;

    return node;
}

function attrNode(element, record) {
    return record.node !== null ? record.node : createAttr(element[s_Doc], record);
}

function attrArg(value, what) {
    if (value === null || typeof value != "object" || value[s_NodeType] !== ATTRIBUTE_NODE) {
        throw new TypeError(`${what}: The argument is not an Attr`);
    }

    return value;
}

function setAttrNode(element, node) {
    const record = node[s_Record];

    if (record.owner !== null && record.owner !== element) {
        throw new DOMException("The attribute is the one of another element", "InUseAttributeError");
    }

    const old = findAttrNS(element, record.ns, record.local);

    if (old === record) {
        return node;
    }

    if (node[s_Doc] !== element[s_Doc]) {
        node[s_Doc] = element[s_Doc];
    }

    if (old === null) {
        appendAttr(element, record);

        return null;
    }

    /* Takes the place of the old one */
    const attrs = element[s_Attrs];
    const oldNode = attrNode(element, old);

    attrs[attrs.indexOf(old)] = record;
    old.owner = null;
    record.owner = element;
    attrChanged(element, record, old.value, record.value);

    return oldNode;
}

class NamedNodeMap {
    constructor() {
        throw illegal();
    }

    get length() {
        const attrs = this[s_Local][s_Attrs];

        return attrs === null ? 0 : attrs.length;
    }

    item(index) {
        need(arguments.length, 1, "NamedNodeMap.item");

        const element = this[s_Local];
        const attrs = element[s_Attrs];

        index >>>= 0;

        return attrs !== null && index < attrs.length ? attrNode(element, attrs[index]) : null;
    }

    getNamedItem(name) {
        need(arguments.length, 1, "NamedNodeMap.getNamedItem");

        return this[s_Local].getAttributeNode(name);
    }

    getNamedItemNS(namespace, local) {
        need(arguments.length, 2, "NamedNodeMap.getNamedItemNS");

        return this[s_Local].getAttributeNodeNS(namespace, local);
    }

    setNamedItem(attr) {
        need(arguments.length, 1, "NamedNodeMap.setNamedItem");

        return setAttrNode(this[s_Local], attrArg(attr, "NamedNodeMap.setNamedItem"));
    }

    setNamedItemNS(attr) {
        need(arguments.length, 1, "NamedNodeMap.setNamedItemNS");

        return setAttrNode(this[s_Local], attrArg(attr, "NamedNodeMap.setNamedItemNS"));
    }

    removeNamedItem(name) {
        need(arguments.length, 1, "NamedNodeMap.removeNamedItem");

        const element = this[s_Local];
        const attr = findAttr(element, attrName(element, `${name}`));

        if (attr === null) {
            throw new DOMException(`There is no "${name}" attribute`, "NotFoundError");
        }

        const node = attrNode(element, attr);

        removeAttr(element, attr);

        return node;
    }

    removeNamedItemNS(namespace, local) {
        need(arguments.length, 2, "NamedNodeMap.removeNamedItemNS");

        const element = this[s_Local];
        const attr = findAttrNS(element, namespace === "" || namespace === undefined ? null : namespace, `${local}`);

        if (attr === null) {
            throw new DOMException(`There is no "${local}" attribute`, "NotFoundError");
        }

        const node = attrNode(element, attr);

        removeAttr(element, attr);

        return node;
    }
}

finishInterface(NamedNodeMap, "NamedNodeMap");
arrayIteration(NamedNodeMap, false);

const attributesHandler = {
    get(target, key) {
        if (typeof key == "string") {
            const index = toIndex(key);

            if (index != -1) {
                const item = target.item(index);

                return item === null ? undefined : item;
            }

            if (!(key in target)) {
                const element = target[s_Local];
                const attr = findAttr(element, attrName(element, key));

                return attr === null ? undefined : attrNode(element, attr);
            }
        }

        return Reflect.get(target, key, target);
    },

    has(target, key) {
        if (typeof key == "string") {
            const index = toIndex(key);

            if (index != -1) {
                return index < target.length;
            }

            const element = target[s_Local];

            if (findAttr(element, attrName(element, key)) !== null) {
                return true;
            }
        }

        return Reflect.has(target, key);
    },

    ownKeys(target) {
        const element = target[s_Local];
        const attrs = element[s_Attrs] || [];
        const keys = attrs.map((attr, index) => String(index));
        const html = element[s_NS] === HTML_NS && element[s_Doc][s_IsHTML];

        for (const attr of attrs) {
            /* An attribute with an uppercase letter can't be found by its name */
            if (!keys.includes(attr.name) && !(html && reUpper.test(attr.name))) {
                keys.push(attr.name);
            }
        }

        for (const key of Reflect.ownKeys(target)) {
            if (typeof key == "string" && !keys.includes(key)) {
                keys.push(key);
            }
        }

        return keys;
    },

    getOwnPropertyDescriptor(target, key) {
        if (typeof key == "string") {
            const index = toIndex(key);

            if (index != -1) {
                const item = target.item(index);

                return item === null ? undefined
                                     : { value: item, writable: false, enumerable: true, configurable: true };
            }

            if (!Reflect.has(target, key)) {
                const element = target[s_Local];
                const attr = findAttr(element, attrName(element, key));

                if (attr !== null) {
                    return { value: attrNode(element, attr), writable: false, enumerable: false, configurable: true };
                }
            }
        }

        return typeof key == "symbol" ? undefined : Reflect.getOwnPropertyDescriptor(target, key);
    },

    set(target, key, value) {
        if (typeof key == "string" && toIndex(key) != -1) {
            return false;
        }

        return Reflect.set(target, key, value, target);
    },

    defineProperty(target, key, descriptor) {
        if (typeof key == "string" && toIndex(key) != -1) {
            return false;
        }

        if (typeof key == "string" && !Reflect.has(target, key)) {
            const element = target[s_Local];

            if (findAttr(element, attrName(element, key)) !== null) {
                return false;
            }
        }

        return Reflect.defineProperty(target, key, descriptor);
    },

    deleteProperty(target, key) {
        if (typeof key == "string") {
            const index = toIndex(key);

            if (index != -1) {
                return index >= target.length;
            }

            const element = target[s_Local];

            if (!Reflect.has(target, key) && findAttr(element, attrName(element, key)) !== null) {
                return false;
            }
        }

        return Reflect.deleteProperty(target, key);
    }
};

/* The name an attribute is looked for with : in lowercase for the HTML elements */
function attrName(element, name) {
    return element[s_NS] === HTML_NS && element[s_Doc][s_IsHTML] ? lower(name) : name;
}
/* }}} */

/* {{{ DOMTokenList */
const reSpaces = /[\t\n\f\r ]+/;
const reSpace = /[\t\n\f\r ]/;

function parseTokens(value) {
    const tokens = [];

    if (value !== null && value !== "") {
        for (const token of value.split(reSpaces)) {
            if (token !== "" && !tokens.includes(token)) {
                tokens.push(token);
            }
        }
    }

    return tokens;
}

function tokenArg(token) {
    token = `${token}`;

    if (token === "") {
        throw new DOMException("The token is empty", "SyntaxError");
    }

    if (reSpace.test(token)) {
        throw new DOMException("The token has spaces", "InvalidCharacterError");
    }

    return token;
}

class DOMTokenList {
    constructor() {
        throw illegal();
    }

    get length() {
        return itemsOf(this).length;
    }

    item(index) {
        need(arguments.length, 1, "DOMTokenList.item");

        const tokens = itemsOf(this);

        index >>>= 0;

        return index < tokens.length ? tokens[index] : null;
    }

    contains(token) {
        need(arguments.length, 1, "DOMTokenList.contains");

        return itemsOf(this).includes(`${token}`);
    }

    add(...tokens) {
        tokens = tokens.map(tokenArg);

        const current = itemsOf(this);

        for (const token of tokens) {
            if (!current.includes(token)) {
                current.push(token);
            }
        }

        updateTokens(this, current);
    }

    remove(...tokens) {
        tokens = tokens.map(tokenArg);

        updateTokens(this, itemsOf(this).filter((token) => !tokens.includes(token)));
    }

    toggle(token, force = undefined) {
        need(arguments.length, 1, "DOMTokenList.toggle");

        token = tokenArg(token);

        const current = itemsOf(this);
        const index = current.indexOf(token);

        if (index != -1) {
            if (force === undefined || !force) {
                current.splice(index, 1);
                updateTokens(this, current);

                return false;
            }

            return true;
        }

        if (force === undefined || force) {
            current.push(token);
            updateTokens(this, current);

            return true;
        }

        return false;
    }

    replace(token, newToken) {
        need(arguments.length, 2, "DOMTokenList.replace");

        token = `${token}`;
        newToken = `${newToken}`;

        if (token === "" || newToken === "") {
            throw new DOMException("The token is empty", "SyntaxError");
        }

        if (reSpace.test(token) || reSpace.test(newToken)) {
            throw new DOMException("The token has spaces", "InvalidCharacterError");
        }

        const current = itemsOf(this);
        const index = current.indexOf(token);

        if (index == -1) {
            return false;
        }

        const existing = current.indexOf(newToken);

        if (existing == index) {
            /* Replaced by itself */
        } else if (existing == -1) {
            current[index] = newToken;
        } else if (existing < index) {
            current.splice(index, 1);
        } else {
            current[index] = newToken;
            current.splice(existing, 1);
        }

        updateTokens(this, current);

        return true;
    }

    supports(token) {
        need(arguments.length, 1, "DOMTokenList.supports");

        throw new TypeError("DOMTokenList.supports: This attribute has no supported tokens");
    }

    get value() {
        const value = getAttr(this[s_Local], this[s_Name]);

        return value === null ? "" : value;
    }

    set value(value) {
        setAttr(this[s_Local], this[s_Name], `${value}`);
    }

    toString() {
        return this.value;
    }

}

finishInterface(DOMTokenList, "DOMTokenList");
arrayIteration(DOMTokenList, true);

function updateTokens(list, tokens) {
    const element = list[s_Local], name = list[s_Name];

    /* Nothing to remove from an attribute that isn't there */
    if (tokens.length == 0 && findAttr(element, name) === null) {
        return;
    }

    setAttr(element, name, tokens.join(" "));
}

/* The tokens of the attribute |name| of an element (classList, relList) */
function tokenList(element, name) {
    let lists = element[s_Lists];

    if (lists === null) {
        lists = element[s_Lists] = new Map();
    }

    let list = lists.get(name);

    if (list === undefined) {
        const target = Object.create(DOMTokenList.prototype);
        let seen;

        target[s_Local] = element;
        target[s_Name] = name;
        target[s_Items] = [];
        target[s_Update] = () => {
            const value = getAttr(element, name);

            if (value !== seen) {
                target[s_Items] = parseTokens(value);
                seen = value;
            }
        };

        list = new Proxy(target, liveHandler);
        lists.set(name, list);
    }

    return list;
}
/* }}} */

/* {{{ Element */
class Element extends Node {
    constructor() {
        super();

        this[s_Local] = "";
        this[s_NS] = null;
        this[s_Prefix] = null;
        this[s_Name] = "";
        this[s_TagName] = null;
        this[s_Attrs] = null;
        this[s_AttrMap] = null;
        this[s_Lists] = null;
        this[s_Collection] = null;
    }

    get namespaceURI() {
        return this[s_NS];
    }

    get prefix() {
        return this[s_Prefix];
    }

    get localName() {
        return this[s_Local];
    }

    get tagName() {
        return tagName(this);
    }

    get id() {
        const value = getAttr(this, "id");

        return value === null ? "" : value;
    }

    set id(value) {
        setAttr(this, "id", `${value}`);
    }

    get className() {
        const value = getAttr(this, "class");

        return value === null ? "" : value;
    }

    set className(value) {
        setAttr(this, "class", `${value}`);
    }

    get classList() {
        return tokenList(this, "class");
    }

    set classList(value) {
        setAttr(this, "class", `${value}`);
    }

    get slot() {
        const value = getAttr(this, "slot");

        return value === null ? "" : value;
    }

    set slot(value) {
        setAttr(this, "slot", `${value}`);
    }

    hasAttributes() {
        const attrs = this[s_Attrs];

        return attrs !== null && attrs.length > 0;
    }

    get attributes() {
        let map = this[s_AttrMap];

        if (map === null) {
            const target = Object.create(NamedNodeMap.prototype);

            target[s_Local] = this;
            map = this[s_AttrMap] = new Proxy(target, attributesHandler);
        }

        return map;
    }

    getAttributeNames() {
        const attrs = this[s_Attrs];

        return attrs === null ? [] : attrs.map((attr) => attr.name);
    }

    getAttribute(name) {
        need(arguments.length, 1, "Element.getAttribute");

        const attr = findAttr(this, attrName(this, `${name}`));

        return attr === null ? null : attr.value;
    }

    getAttributeNS(namespace, local) {
        need(arguments.length, 2, "Element.getAttributeNS");

        const attr = findAttrNS(this, namespace === "" || namespace === undefined || namespace === null
                                          ? null : `${namespace}`, `${local}`);

        return attr === null ? null : attr.value;
    }

    setAttribute(name, value) {
        need(arguments.length, 2, "Element.setAttribute");

        name = `${name}`;
        value = `${value}`;

        if (!isValidAttributeName(name)) {
            throw invalidCharacter("attribute name", name);
        }

        name = attrName(this, name);

        const attr = findAttr(this, name);

        if (attr === null) {
            appendAttr(this, { ns: null, prefix: null, local: name, name, value, owner: null, node: null });
        } else {
            changeAttr(this, attr, value);
        }
    }

    setAttributeNS(namespace, name, value) {
        need(arguments.length, 3, "Element.setAttributeNS");

        const names = validateAndExtract(namespace, name, false);

        value = `${value}`;

        const attr = findAttrNS(this, names.namespace, names.local);

        if (attr === null) {
            appendAttr(this, { ns: names.namespace, prefix: names.prefix, local: names.local, name: names.name,
                               value, owner: null, node: null });
        } else {
            changeAttr(this, attr, value);
        }
    }

    removeAttribute(name) {
        need(arguments.length, 1, "Element.removeAttribute");

        const attr = findAttr(this, attrName(this, `${name}`));

        if (attr !== null) {
            removeAttr(this, attr);
        }
    }

    removeAttributeNS(namespace, local) {
        need(arguments.length, 2, "Element.removeAttributeNS");

        const attr = findAttrNS(this, namespace === "" || namespace === undefined || namespace === null
                                          ? null : `${namespace}`, `${local}`);

        if (attr !== null) {
            removeAttr(this, attr);
        }
    }

    toggleAttribute(name, force = undefined) {
        need(arguments.length, 1, "Element.toggleAttribute");

        name = `${name}`;

        if (!isValidAttributeName(name)) {
            throw invalidCharacter("attribute name", name);
        }

        name = attrName(this, name);

        const attr = findAttr(this, name);

        if (attr === null) {
            if (force === undefined || force) {
                appendAttr(this, { ns: null, prefix: null, local: name, name, value: "", owner: null, node: null });

                return true;
            }

            return false;
        }

        if (force === undefined || !force) {
            removeAttr(this, attr);

            return false;
        }

        return true;
    }

    hasAttribute(name) {
        need(arguments.length, 1, "Element.hasAttribute");

        return findAttr(this, attrName(this, `${name}`)) !== null;
    }

    hasAttributeNS(namespace, local) {
        need(arguments.length, 2, "Element.hasAttributeNS");

        return findAttrNS(this, namespace === "" || namespace === undefined || namespace === null
                                    ? null : `${namespace}`, `${local}`) !== null;
    }

    getAttributeNode(name) {
        need(arguments.length, 1, "Element.getAttributeNode");

        const attr = findAttr(this, attrName(this, `${name}`));

        return attr === null ? null : attrNode(this, attr);
    }

    getAttributeNodeNS(namespace, local) {
        need(arguments.length, 2, "Element.getAttributeNodeNS");

        const attr = findAttrNS(this, namespace === "" || namespace === undefined || namespace === null
                                          ? null : `${namespace}`, `${local}`);

        return attr === null ? null : attrNode(this, attr);
    }

    setAttributeNode(attr) {
        need(arguments.length, 1, "Element.setAttributeNode");

        return setAttrNode(this, attrArg(attr, "Element.setAttributeNode"));
    }

    setAttributeNodeNS(attr) {
        need(arguments.length, 1, "Element.setAttributeNodeNS");

        return setAttrNode(this, attrArg(attr, "Element.setAttributeNodeNS"));
    }

    removeAttributeNode(attr) {
        need(arguments.length, 1, "Element.removeAttributeNode");

        const record = attrArg(attr, "Element.removeAttributeNode")[s_Record];

        if (record.owner !== this) {
            throw new DOMException("The attribute is not one of this element", "NotFoundError");
        }

        removeAttr(this, record);

        return attr;
    }

    getElementsByTagName(name) {
        need(arguments.length, 1, "Element.getElementsByTagName");

        return elementsByTagName(this, `${name}`);
    }

    getElementsByTagNameNS(namespace, local) {
        need(arguments.length, 2, "Element.getElementsByTagNameNS");

        return elementsByTagNameNS(this, namespace, `${local}`);
    }

    getElementsByClassName(names) {
        need(arguments.length, 1, "Element.getElementsByClassName");

        return elementsByClassName(this, `${names}`);
    }

    insertAdjacentElement(where, element) {
        need(arguments.length, 2, "Element.insertAdjacentElement");

        if (element === null || typeof element != "object" || element[s_NodeType] !== ELEMENT_NODE) {
            throw new TypeError("Element.insertAdjacentElement: The argument is not an Element");
        }

        return insertAdjacent(this, `${where}`, element);
    }

    insertAdjacentText(where, data) {
        need(arguments.length, 2, "Element.insertAdjacentText");

        insertAdjacent(this, `${where}`, createText(this[s_Doc], `${data}`));
    }

    /* An attribute without namespace was set (|value|), changed or removed (null) */
    [s_AttrChanged](name, oldValue, value) {
        if (name === "id" && oldValue !== value && isConnected(this)) {
            const doc = this[s_Doc];

            if (oldValue !== null && oldValue !== "") {
                removeId(doc, oldValue, this);
            }

            if (value !== null && value !== "") {
                addId(doc, value, this);
            }
        }
    }
}

Element.prototype[s_NodeType] = ELEMENT_NODE;
mixin(Element, childNodeMembers);
mixin(Element, siblingMembers);
mixin(Element, parentNodeMembers);
finishInterface(Element, "Element");
Object.defineProperty(Element.prototype, Symbol.unscopables, {
    value: { __proto__: null, ...unscopables, ...parentUnscopables, slot: true }, configurable: true
});

function tagName(element) {
    let name = element[s_TagName];

    if (name === null) {
        name = element[s_Name];

        if (element[s_NS] === HTML_NS && element[s_Doc][s_IsHTML]) {
            name = upper(name);
        }

        element[s_TagName] = name;
    }

    return name;
}

function insertAdjacent(element, where, node) {
    const parent = element[s_Parent];

    switch (lower(where)) {
        case "beforebegin":
            return parent === null ? null : preInsert(node, parent, element);
        case "afterbegin":
            return preInsert(node, element, element[s_First]);
        case "beforeend":
            return preInsert(node, element, null);
        case "afterend":
            return parent === null ? null : preInsert(node, parent, element[s_Next]);
        default:
            throw new DOMException(`"${where}" is not a position`, "SyntaxError");
    }
}

/* Gives an element made by the classes of a document its names */
function nameElement(element, local, namespace, prefix) {
    element[s_Local] = local;
    element[s_NS] = namespace;
    element[s_Prefix] = prefix;
    element[s_Name] = prefix === null ? local : prefix + ":" + local;

    return element;
}

function construct(cls, doc) {
    constructing = doc;

    return new cls();
}

function descendants(root, items, test) {
    for (let node = root[s_First]; node !== null; node = following(node, root)) {
        if (node[s_NodeType] === ELEMENT_NODE && test(node)) {
            items.push(node);
        }
    }
}

function subtreeList(root, test) {
    return liveList(HTMLCollection, () => treeVersion, (items) => descendants(root, items, test));
}

function elementsByTagName(root, name) {
    if (name === "*") {
        return subtreeList(root, () => true);
    }

    const lowered = lower(name);

    return subtreeList(root, (element) => {
        return element[s_Name] === (element[s_NS] === HTML_NS && element[s_Doc][s_IsHTML] ? lowered : name);
    });
}

function elementsByTagNameNS(root, namespace, local) {
    namespace = namespace === "" || namespace === null || namespace === undefined ? null : `${namespace}`;

    return subtreeList(root, (element) => {
        return (namespace === "*" || element[s_NS] === namespace) && (local === "*" || element[s_Local] === local);
    });
}

function elementsByClassName(root, names) {
    const classes = parseTokens(names);

    if (classes.length == 0) {
        return subtreeList(root, () => false);
    }

    return subtreeList(root, (element) => {
        const value = getAttr(element, "class");

        if (value === null) {
            return false;
        }

        const tokens = value.split(reSpaces);

        return classes.every((name) => tokens.includes(name));
    });
}
/* }}} */

/* {{{ Elements by id */
/* The elements of a document that have an id : one element, or the ones that share it */
function addId(doc, id, element) {
    const ids = doc[s_Ids];
    const current = ids.get(id);

    if (current === undefined) {
        ids.set(id, element);
    } else if (Array.isArray(current)) {
        if (!current.includes(element)) {
            current.push(element);
        }
    } else if (current !== element) {
        ids.set(id, [current, element]);
    }
}

function removeId(doc, id, element) {
    const ids = doc[s_Ids];
    const current = ids.get(id);

    if (current === element) {
        ids.delete(id);
    } else if (Array.isArray(current)) {
        const index = current.indexOf(element);

        if (index != -1) {
            current.splice(index, 1);
        }

        if (current.length == 1) {
            ids.set(id, current[0]);
        }
    }
}

function elementById(doc, id) {
    const current = doc[s_Ids].get(id);

    if (current === undefined) {
        return null;
    }

    if (!Array.isArray(current)) {
        return current;
    }

    /* The first one in the tree */
    let first = current[0];

    for (let i = 1; i < current.length; i++) {
        if (comparePosition(first, current[i]) & 2) {
            first = current[i];
        }
    }

    return first;
}
/* }}} */

module.exports = {
    Node, NodeList, HTMLCollection, CharacterData, Text, CDATASection, Comment, ProcessingInstruction,
    DocumentFragment, DocumentType, Attr, NamedNodeMap, DOMTokenList, Element,

    symbols: {
        s_NodeType, s_Doc, s_Parent, s_First, s_Last, s_Prev, s_Next, s_ChildVersion, s_Data, s_Target, s_Local, s_NS,
        s_Prefix, s_Name, s_TagName, s_Attrs, s_Record, s_PublicId, s_SystemId, s_Host, s_IsHTML, s_Ids, s_Observer,
        s_AttrChanged, s_Inserted, s_Removed, s_ChildrenChanged, s_Cloned, s_CreateElement, s_Collection, s_Items,
        s_TemplateDocument, s_Adopted
    },

    constants: {
        ELEMENT_NODE, ATTRIBUTE_NODE, TEXT_NODE, CDATA_SECTION_NODE, PROCESSING_INSTRUCTION_NODE, COMMENT_NODE,
        DOCUMENT_NODE, DOCUMENT_TYPE_NODE, DOCUMENT_FRAGMENT_NODE, HTML_NS, SVG_NS, MATHML_NS, XML_NS, XMLNS_NS
    },

    /* For the classes of the documents and of the elements */
    internals: {
        initNode, construct, nameElement, illegal, need, nodeArg, nodeOrNull, mixin, parentNodeMembers,
        parentUnscopables, liveList, staticList, itemsOf, liveHandler, toIndex,
        following, followingSkip, rootOf, isConnected, isInclusiveAncestor, indexOf, countChildren, textOf,
        preInsert, insert, remove, replace, replaceAll, adopt, clone, link, setDocument,
        createText, createFragment, createDoctype, createCharacterData, createAttr,
        isValidElementName, isValidAttributeName, validateAndExtract, invalidCharacter, reDoctype, lower, upper,
        findAttr, findAttrNS, getAttr, setAttr, dropAttr, appendAttr, tokenList, parseTokens,
        elementsByTagName, elementsByTagNameNS, elementsByClassName, elementById, descendants,
        /* The next node to be constructed is one of |doc| */
        begin(doc) {
            constructing = doc;
        },
        setMainDocument(doc) {
            mainDocument = doc;
        },
        treeVersion() {
            return treeVersion;
        },
        changed() {
            treeVersion++;
        }
    }
};
