/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    XML : what DOMParser does with the types that aren't HTML, and
    XMLSerializer. The parser checks that a document is well-formed and
    knows the namespaces; it reads no DTD but the entities a document
    declares itself.
*/

const tree = require("./tree.js");
const documents = require("./document.js");

const {
    s_NodeType, s_Local, s_NS, s_Prefix, s_Name, s_First, s_Next, s_Attrs, s_Data, s_Target, s_PublicId, s_SystemId,
    s_CreateElement
} = tree.symbols;
const {
    ELEMENT_NODE, ATTRIBUTE_NODE, TEXT_NODE, CDATA_SECTION_NODE, PROCESSING_INSTRUCTION_NODE, COMMENT_NODE,
    DOCUMENT_NODE, DOCUMENT_TYPE_NODE, DOCUMENT_FRAGMENT_NODE, HTML_NS, XML_NS, XMLNS_NS
} = tree.constants;
const { insert, remove, createText, createDoctype, createCharacterData, appendAttr } = tree.internals;

/* {{{ Parser */
const nameStart = ":A-Z_a-z\\u00C0-\\u00D6\\u00D8-\\u00F6\\u00F8-\\u02FF\\u0370-\\u037D\\u037F-\\u1FFF\\u200C-\\u200D"
    + "\\u2070-\\u218F\\u2C00-\\u2FEF\\u3001-\\uD7FF\\uF900-\\uFDCF\\uFDF0-\\uFFFD\\u{10000}-\\u{EFFFF}";
const nameChars = nameStart + "\\-.0-9\\u00B7\\u0300-\\u036F\\u203F-\\u2040";
const reName = new RegExp(`[${nameStart}][${nameChars}]*`, "uy");
const reSpaces = /[ \t\n\r]*/y;
/* What a document can't contain : the controls, the surrogates alone, U+FFFE and U+FFFF */
const reForbidden = /[\0-\x08\x0b\x0c\x0e-\x1f￾￿]|[\ud800-\udbff](?![\udc00-\udfff])|(?<![\ud800-\udbff])[\udc00-\udfff]/;

const predefined = { lt: "<", gt: ">", amp: "&", quot: "\"", apos: "'" };

/* The doctypes whose DTD declares the entities of HTML */
const xhtmlDoctypes = new Set([
    "-//W3C//DTD XHTML 1.0 Transitional//EN", "-//W3C//DTD XHTML 1.1//EN", "-//W3C//DTD XHTML 1.0 Strict//EN",
    "-//W3C//DTD XHTML 1.0 Frameset//EN", "-//W3C//DTD XHTML Basic 1.0//EN",
    "-//W3C//DTD XHTML 1.1 plus MathML 2.0//EN", "-//W3C//DTD XHTML 1.1 plus MathML 2.0 plus SVG 1.1//EN",
    "-//W3C//DTD MathML 2.0//EN", "-//WAPFORUM//DTD XHTML Mobile 1.0//EN"
]);

class XMLError extends Error {}

class XMLParser {
    constructor(doc, text) {
        this.doc = doc;
        this.text = text.replace(/\r\n?/g, "\n");
        this.pos = 0;
        this.entities = { __proto__: null, ...predefined };
        this.htmlEntities = false;
    }

    fail(message) {
        const before = this.text.substring(0, this.pos);
        const line = before.split("\n").length;

        throw new XMLError(`${message} (line ${line}, column ${before.length - before.lastIndexOf("\n")})`);
    }

    spaces() {
        reSpaces.lastIndex = this.pos;
        reSpaces.exec(this.text);

        const skipped = reSpaces.lastIndex != this.pos;

        this.pos = reSpaces.lastIndex;

        return skipped;
    }

    name() {
        reName.lastIndex = this.pos;

        const match = reName.exec(this.text);

        if (match === null) {
            this.fail("A name is expected");
        }

        this.pos = reName.lastIndex;

        return match[0];
    }

    expect(text) {
        if (!this.text.startsWith(text, this.pos)) {
            this.fail(`"${text}" is expected`);
        }

        this.pos += text.length;
    }

    /* The text up to |end|, which is skipped */
    until(end, what) {
        const index = this.text.indexOf(end, this.pos);

        if (index == -1) {
            this.fail(`${what} isn't closed`);
        }

        const text = this.text.substring(this.pos, index);

        this.pos = index + end.length;

        return text;
    }

    /* Replaces the references of |text| : "&amp;", "&#38;", and the entities the document declares */
    decode(text, depth = 0) {
        if (!text.includes("&")) {
            return text;
        }

        return text.replace(/&([^;]*);?/g, (all, name) => {
            if (!all.endsWith(";")) {
                this.fail("A reference isn't closed");
            }

            if (name[0] == "#") {
                const hex = name[1] == "x";
                const digits = name.substring(hex ? 2 : 1);

                if (!(hex ? /^[0-9a-fA-F]+$/ : /^[0-9]+$/).test(digits)) {
                    this.fail(`"${all}" is not a character reference`);
                }

                const point = parseInt(digits, hex ? 16 : 10);

                if (point == 0 || point > 0x10ffff || (point >= 0xd800 && point <= 0xdfff) || point == 0xfffe
                    || point == 0xffff || (point < 0x20 && point != 9 && point != 10 && point != 13)) {
                    this.fail(`"${all}" is not a character of XML`);
                }

                return String.fromCodePoint(point);
            }

            if (name in this.entities) {
                const value = this.entities[name];

                if (depth > 16) {
                    this.fail(`The entity "${name}" contains itself`);
                }

                /* What an entity stands for can have references too, but not the five that are predefined */
                return name in predefined ? value : this.decode(value, depth + 1);
            }

            if (this.htmlEntities) {
                const names = require("./entities.js").names;

                if (Object.hasOwn(names, name)) {
                    return names[name];
                }
            }

            this.fail(`The entity "${name}" isn't declared`);
        });
    }

    comment(parent) {
        const data = this.until("-->", "A comment");

        if (data.includes("--") || data.endsWith("-")) {
            this.fail("A comment can't contain \"--\"");
        }

        insert(createCharacterData(tree.Comment, this.doc, data), parent, null);
    }

    instruction(parent) {
        const target = this.name();

        if (target.toLowerCase() == "xml") {
            this.fail("The XML declaration is only allowed at the start of the document");
        }

        let data = "";

        if (!this.text.startsWith("?>", this.pos)) {
            if (!this.spaces()) {
                this.fail("A space is expected after the target of a processing instruction");
            }

            data = this.until("?>", "A processing instruction");
        } else {
            this.pos += 2;
        }

        const node = createCharacterData(tree.ProcessingInstruction, this.doc, data);

        node[s_Target] = target;
        insert(node, parent, null);
    }

    quoted() {
        const quote = this.text[this.pos];

        if (quote != "\"" && quote != "'") {
            this.fail("A quoted value is expected");
        }

        this.pos++;

        return this.until(quote, "A quoted value");
    }

    doctype() {
        if (!this.spaces()) {
            this.fail("A space is expected after <!DOCTYPE");
        }

        const name = this.name();
        let publicId = "", systemId = "";

        this.spaces();

        if (this.text.startsWith("PUBLIC", this.pos)) {
            this.pos += 6;
            this.spaces();
            publicId = this.quoted();
            this.spaces();
            systemId = this.quoted();
        } else if (this.text.startsWith("SYSTEM", this.pos)) {
            this.pos += 6;
            this.spaces();
            systemId = this.quoted();
        }

        this.spaces();

        if (this.text[this.pos] == "[") {
            this.pos++;
            this.internalSubset();
            this.spaces();
        }

        this.expect(">");
        this.htmlEntities = xhtmlDoctypes.has(publicId);

        insert(createDoctype(this.doc, name, publicId, systemId), this.doc, null);
    }

    /* Only the entities are read : <!ENTITY name "value"> */
    internalSubset() {
        const text = this.text;

        for (;;) {
            this.spaces();

            if (this.pos >= text.length) {
                this.fail("The doctype isn't closed");
            }

            if (text[this.pos] == "]") {
                this.pos++;
                return;
            }

            if (text.startsWith("<!--", this.pos)) {
                this.pos += 4;
                this.until("-->", "A comment");
            } else if (text.startsWith("<?", this.pos)) {
                this.pos += 2;
                this.until("?>", "A processing instruction");
            } else if (text.startsWith("<!ENTITY", this.pos)) {
                this.pos += 8;
                this.spaces();

                if (text[this.pos] == "%") {
                    /* A parameter entity : not used */
                    this.declaration();
                    continue;
                }

                const name = this.name();

                this.spaces();

                if (text[this.pos] == "\"" || text[this.pos] == "'") {
                    const value = this.quoted();

                    if (!(name in this.entities)) {
                        this.entities[name] = value;
                    }
                }

                this.declaration();
            } else if (text.startsWith("<!", this.pos)) {
                this.declaration();
            } else if (text[this.pos] == "%") {
                this.until(";", "A reference");
            } else {
                this.fail("A declaration is expected");
            }
        }
    }

    /* Skips to the ">" that ends a declaration : there can be some in its strings */
    declaration() {
        const text = this.text;

        for (; this.pos < text.length; this.pos++) {
            const c = text[this.pos];

            if (c == ">") {
                this.pos++;
                return;
            }

            if (c == "\"" || c == "'") {
                const end = text.indexOf(c, this.pos + 1);

                if (end == -1) {
                    break;
                }

                this.pos = end;
            }
        }

        this.fail("A declaration isn't closed");
    }

    run() {
        const text = this.text;
        const doc = this.doc;
        /* The open elements, with what their children are added to and their namespaces */
        const stack = [];
        let parent = doc;
        let scope = { __proto__: null, xml: XML_NS, xmlns: XMLNS_NS, "": null };
        let hasRoot = false, hasDoctype = false;

        if (text.charCodeAt(0) == 0xfeff) {
            this.pos = 1;
        }

        const forbidden = reForbidden.exec(text);

        if (forbidden !== null) {
            this.pos = forbidden.index;
            this.fail("A character that XML doesn't allow");
        }

        if (text.startsWith("<?xml", this.pos) && /[ \t\n]/.test(text[this.pos + 5] || "")) {
            this.pos += 5;

            const declaration = this.until("?>", "The XML declaration");

            if (!/^\s+version\s*=\s*(["'])1\.[0-9]+\1(\s+encoding\s*=\s*(["'])[A-Za-z][A-Za-z0-9._-]*\3)?(\s+standalone\s*=\s*(["'])(yes|no)\5)?\s*$/.test(declaration)) {
                this.fail("The XML declaration isn't valid");
            }
        }

        while (this.pos < text.length) {
            if (text.charCodeAt(this.pos) != 0x3c) {
                let end = text.indexOf("<", this.pos);

                if (end == -1) {
                    end = text.length;
                }

                const data = text.substring(this.pos, end);

                if (stack.length == 0) {
                    if (/[^ \t\n]/.test(data)) {
                        this.fail("Text outside of the root element");
                    }
                } else {
                    if (data.includes("]]>")) {
                        this.fail("\"]]>\" isn't allowed in text");
                    }

                    insert(createText(doc, this.decode(data)), parent, null);
                }

                this.pos = end;
                continue;
            }

            if (text.startsWith("<!--", this.pos)) {
                this.pos += 4;
                this.comment(parent);
            } else if (text.startsWith("<![CDATA[", this.pos)) {
                if (stack.length == 0) {
                    this.fail("A CDATA section outside of the root element");
                }

                this.pos += 9;
                insert(createCharacterData(tree.CDATASection, doc, this.until("]]>", "A CDATA section")), parent, null);
            } else if (text.startsWith("<?", this.pos)) {
                this.pos += 2;
                this.instruction(parent);
            } else if (text.startsWith("<!DOCTYPE", this.pos)) {
                if (hasRoot || hasDoctype) {
                    this.fail("A doctype is only allowed before the root element");
                }

                this.pos += 9;
                hasDoctype = true;
                this.doctype();
            } else if (text.startsWith("</", this.pos)) {
                this.pos += 2;

                const name = this.name();

                if (stack.length == 0 || stack[stack.length - 1].name !== name) {
                    this.fail(`"</${name}>" doesn't close the element that is open`);
                }

                this.spaces();
                this.expect(">");

                const closed = stack.pop();

                parent = closed.parent;
                scope = closed.scope;
            } else {
                if (stack.length == 0 && hasRoot) {
                    this.fail("A document has only one root element");
                }

                this.pos++;

                const name = this.name();
                const attrs = [];
                const seen = new Set();
                let inner = scope;
                let empty = false;

                for (;;) {
                    const spaced = this.spaces();

                    if (text.startsWith("/>", this.pos)) {
                        this.pos += 2;
                        empty = true;
                        break;
                    }

                    if (text[this.pos] == ">") {
                        this.pos++;
                        break;
                    }

                    if (!spaced) {
                        this.fail("A space is expected between attributes");
                    }

                    const attribute = this.name();

                    if (seen.has(attribute)) {
                        this.fail(`The attribute "${attribute}" is written twice`);
                    }

                    seen.add(attribute);
                    this.spaces();
                    this.expect("=");
                    this.spaces();

                    const raw = this.quoted();

                    if (raw.includes("<")) {
                        this.fail("\"<\" isn't allowed in the value of an attribute");
                    }

                    /* The spaces of a value are all read as a space, but the ones written as references */
                    const value = this.decode(raw.replace(/[\t\n]/g, " "));

                    if (attribute == "xmlns" || attribute.startsWith("xmlns:")) {
                        const prefix = attribute == "xmlns" ? "" : attribute.substring(6);

                        if (prefix == "xmlns" || (prefix == "xml") != (value === XML_NS) || value === XMLNS_NS
                            || (prefix !== "" && value === "")) {
                            this.fail(`"${attribute}" can't be declared so`);
                        }

                        if (inner === scope) {
                            inner = { __proto__: scope };
                        }

                        inner[prefix] = value === "" ? null : value;
                    }

                    attrs.push({ name: attribute, value });
                }

                const resolve = (qualified, isAttribute) => {
                    const colon = qualified.indexOf(":");

                    if (colon == -1) {
                        return { prefix: null, local: qualified,
                                 ns: isAttribute ? (qualified == "xmlns" ? XMLNS_NS : null) : inner[""] };
                    }

                    const prefix = qualified.substring(0, colon);
                    const local = qualified.substring(colon + 1);

                    if (prefix === "" || local === "" || local.includes(":") || !(prefix in inner)
                        || (!isAttribute && prefix == "xmlns")) {
                        this.fail(`The prefix of "${qualified}" isn't declared`);
                    }

                    return { prefix, local, ns: inner[prefix] };
                };

                const names = resolve(name, false);
                const element = doc[s_CreateElement](names.local, names.ns, names.prefix);
                const expanded = new Set();

                for (const attr of attrs) {
                    const resolved = resolve(attr.name, true);
                    const key = `${resolved.ns} ${resolved.local}`;

                    if (expanded.has(key)) {
                        this.fail(`The attribute "${attr.name}" is written twice`);
                    }

                    expanded.add(key);
                    appendAttr(element, { ns: resolved.ns, prefix: resolved.prefix, local: resolved.local,
                                          name: attr.name, value: attr.value, owner: null, node: null });
                }

                insert(element, parent, null);
                hasRoot = true;

                if (!empty) {
                    stack.push({ name, parent, scope });
                    parent = names.ns === HTML_NS && names.local == "template" ? element.content : element;
                    scope = inner;
                }
            }
        }

        if (stack.length) {
            this.fail(`The element "${stack[stack.length - 1].name}" isn't closed`);
        }

        if (!hasRoot) {
            this.fail("The document has no element");
        }
    }
}

/* Returns a document, which only has a <parsererror> if |text| isn't well-formed */
function parse(text, type, url) {
    const doc = documents.createDocument(documents.Document, { html: false, contentType: type, url });

    try {
        new XMLParser(doc, text).run();
    } catch (e) {
        if (!(e instanceof XMLError)) {
            throw e;
        }

        while (doc[s_First] !== null) {
            remove(doc[s_First], true);
        }

        const error = doc[s_CreateElement]("parsererror", "http://www.mozilla.org/newlayout/xml/parsererror.xml", null);

        appendAttr(error, { ns: XMLNS_NS, prefix: null, local: "xmlns", name: "xmlns",
                            value: "http://www.mozilla.org/newlayout/xml/parsererror.xml", owner: null, node: null });
        insert(createText(doc, `XML Parsing Error: ${e.message}`), error, null);
        insert(error, doc, null);
    }

    return doc;
}
/* }}} */

/* {{{ Serializer (https://w3c.github.io/DOM-Parsing/#xml-serialization) */
const voidElements = new Set(["area", "base", "basefont", "bgsound", "br", "col", "embed", "frame", "hr", "img",
                              "input", "keygen", "link", "meta", "param", "source", "track", "wbr"]);

function escapeValue(value) {
    return value === null ? "" : value.replace(/[&"<>\t\n\r]/g, (c) => {
        switch (c) {
            case "&": return "&amp;";
            case "\"": return "&quot;";
            case "<": return "&lt;";
            case ">": return "&gt;";
            case "\t": return "&#9;";
            case "\n": return "&#10;";
            default: return "&#13;";
        }
    });
}

function escapeText(text) {
    return text.replace(/[&<>]/g, (c) => (c == "&" ? "&amp;" : (c == "<" ? "&lt;" : "&gt;")));
}

/* The prefixes of each namespace, the last declared last : Map(namespace or "" -> [prefix]) */
function addPrefix(map, prefix, ns) {
    const key = ns === null ? "" : ns;
    const list = map.get(key);

    if (list === undefined) {
        map.set(key, [prefix]);
    } else {
        list.push(prefix);
    }
}

function hasPrefix(map, prefix, ns) {
    const list = map.get(ns === null ? "" : ns);

    return list !== undefined && list.includes(prefix);
}

function preferredPrefix(map, ns, preferred) {
    const list = map.get(ns === null ? "" : ns);

    if (list === undefined || list.length == 0) {
        return null;
    }

    return list.includes(preferred) ? preferred : list[list.length - 1];
}

function generatePrefix(map, ns, state) {
    const prefix = "ns" + state.index++;

    addPrefix(map, prefix, ns);

    return prefix;
}

function serializeElement(element, namespace, parentMap, state) {
    const map = new Map();

    for (const [key, list] of parentMap) {
        map.set(key, list.slice());
    }

    const local = element[s_Local];
    const ns = element[s_NS];
    const attrs = element[s_Attrs] === null ? [] : element[s_Attrs];
    /* The prefixes this element declares itself */
    const localPrefixes = new Map();
    let localDefault = null;
    let ignoreDefault = false;
    let inherited = namespace;
    let qualified;
    let markup = "<";

    for (const attr of attrs) {
        if (attr.ns !== XMLNS_NS) {
            continue;
        }

        if (attr.prefix === null) {
            localDefault = attr.value;
            continue;
        }

        const declared = attr.value === "" ? null : attr.value;

        if (declared === XML_NS || hasPrefix(map, attr.local, declared)) {
            continue;
        }

        addPrefix(map, attr.local, declared);
        localPrefixes.set(attr.local, attr.value);
    }

    if (inherited === ns) {
        if (localDefault !== null) {
            ignoreDefault = true;
        }

        qualified = ns === XML_NS ? "xml:" + local : local;
        markup += qualified;
    } else {
        let prefix = element[s_Prefix];
        let candidate = preferredPrefix(map, ns, prefix);

        if (prefix === "xmlns") {
            candidate = "xmlns";
        }

        if (candidate !== null) {
            qualified = candidate + ":" + local;

            if (localDefault !== null && localDefault !== XML_NS) {
                inherited = localDefault === "" ? null : localDefault;
            }

            markup += qualified;
        } else if (prefix !== null) {
            if (localPrefixes.has(prefix)) {
                prefix = generatePrefix(map, ns, state);
            } else {
                addPrefix(map, prefix, ns);
            }

            qualified = prefix + ":" + local;
            markup += qualified + " xmlns:" + prefix + "=\"" + escapeValue(ns) + "\"";

            if (localDefault !== null) {
                inherited = localDefault === "" ? null : localDefault;
            }
        } else if (localDefault === null || localDefault !== (ns === null ? "" : ns)) {
            ignoreDefault = true;
            qualified = local;
            inherited = ns;
            markup += qualified + " xmlns=\"" + escapeValue(ns) + "\"";
        } else {
            qualified = local;
            inherited = ns;
            markup += qualified;
        }
    }

    for (const attr of attrs) {
        const attributeNS = attr.ns;
        let candidate = null;

        if (attributeNS !== null) {
            candidate = preferredPrefix(map, attributeNS, attr.prefix);

            if (attributeNS === XMLNS_NS) {
                if (attr.value === XML_NS || (attr.prefix === null && ignoreDefault)
                    || (attr.prefix !== null && localPrefixes.get(attr.local) !== attr.value
                        && hasPrefix(map, attr.local, attr.value === "" ? null : attr.value))) {
                    continue;
                }

                if (attr.prefix === "xmlns") {
                    candidate = "xmlns";
                }
            } else if (candidate === null) {
                /* A namespace no prefix was declared for gets a new one : "ns1", "ns2"... */
                candidate = generatePrefix(map, attributeNS, state);
                markup += " xmlns:" + candidate + "=\"" + escapeValue(attributeNS) + "\"";
            }
        }

        markup += " " + (candidate !== null ? candidate + ":" : "") + attr.local + "=\"" + escapeValue(attr.value) + "\"";
    }

    const first = ns === HTML_NS && local == "template" ? element.content[s_First] : element[s_First];

    if (first === null && (ns !== HTML_NS || voidElements.has(local))) {
        return markup + (ns === HTML_NS ? " />" : "/>");
    }

    markup += ">";

    for (let child = first; child !== null; child = child[s_Next]) {
        markup += serializeNode(child, inherited, map, state);
    }

    return markup + "</" + qualified + ">";
}

function serializeNode(node, namespace, map, state) {
    switch (node[s_NodeType]) {
        case ELEMENT_NODE:
            return serializeElement(node, namespace, map, state);
        case DOCUMENT_NODE:
        case DOCUMENT_FRAGMENT_NODE: {
            let markup = "";

            for (let child = node[s_First]; child !== null; child = child[s_Next]) {
                markup += serializeNode(child, namespace, map, state);
            }

            return markup;
        }
        case TEXT_NODE:
            return escapeText(node[s_Data]);
        case CDATA_SECTION_NODE:
            return "<![CDATA[" + node[s_Data] + "]]>";
        case COMMENT_NODE:
            return "<!--" + node[s_Data] + "-->";
        case PROCESSING_INSTRUCTION_NODE:
            return "<?" + node[s_Target] + " " + node[s_Data] + "?>";
        case DOCUMENT_TYPE_NODE: {
            const publicId = node[s_PublicId], systemId = node[s_SystemId];
            let markup = "<!DOCTYPE " + node[s_Name];

            if (publicId !== "") {
                markup += " PUBLIC \"" + publicId + "\"";
            }

            if (systemId !== "") {
                markup += (publicId === "" ? " SYSTEM" : "") + " \"" + systemId + "\"";
            }

            return markup + ">";
        }
        case ATTRIBUTE_NODE:
        default:
            return "";
    }
}

function serialize(root) {
    return serializeNode(root, null, new Map([[XML_NS, ["xml"]]]), { index: 1 });
}
/* }}} */

module.exports = { parse, serialize };
