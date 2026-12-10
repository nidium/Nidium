/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    Selectors (https://drafts.csswg.org/selectors-4) : what querySelector(),
    matches() and closest() take, and the rules of the stylesheets.

    A selector is parsed once (parse(), kept in a cache) into a list of
    complex selectors : compounds linked by combinators, matched from the
    last compound, the one of the element itself, to the first.
*/

const DOMException = require("./DOMException.js");
const tree = require("./tree.js");

const {
    s_NodeType, s_Doc, s_Parent, s_First, s_Prev, s_Next, s_Local, s_NS, s_Attrs, s_IsHTML, s_Data
} = tree.symbols;
const { ELEMENT_NODE, TEXT_NODE, CDATA_SECTION_NODE, DOCUMENT_NODE, HTML_NS } = tree.constants;
const { following, followingSkip, elementById, isConnected } = tree.internals;

/* Combinators : what links a compound to the one before it */
const DESCENDANT = 1;
const CHILD = 2;
const NEXT = 3;
const SUBSEQUENT = 4;

/* What tells the state of an element that isn't in the tree : set by what knows it */
const hooks = {
    isFocused: (element) => false,
    isHovered: (element) => false,
    isActive: (element) => false,
    isChecked: (element) => false
};

/* The attributes of HTML whose values are compared whatever their case */
const insensitiveValues = new Set([
    "accept", "accept-charset", "align", "alink", "axis", "bgcolor", "charset", "checked", "clear", "codetype",
    "color", "compact", "declare", "defer", "dir", "direction", "disabled", "enctype", "face", "frame", "hreflang",
    "http-equiv", "lang", "language", "link", "media", "method", "multiple", "nohref", "noresize", "noshade",
    "nowrap", "readonly", "rel", "rev", "rules", "scope", "scrolling", "selected", "shape", "target", "text", "type",
    "valign", "valuetype", "vlink"
]);

const pseudoElements = new Set([
    "before", "after", "first-line", "first-letter", "placeholder", "selection", "marker", "backdrop",
    "file-selector-button", "cue", "target-text", "spelling-error", "grammar-error", "highlight",
    "view-transition", "details-content"
]);

/* The ones that can be written with one colon */
const legacyPseudoElements = new Set(["before", "after", "first-line", "first-letter"]);

/* Pseudo-classes without argument : the ones that are known, and never match for the last ones */
const simplePseudos = new Set([
    "root", "empty", "first-child", "last-child", "only-child", "first-of-type", "last-of-type", "only-of-type",
    "scope", "link", "any-link", "visited", "hover", "active", "focus", "focus-within", "focus-visible", "target",
    "target-within", "checked", "disabled", "enabled", "required", "optional", "read-only", "read-write",
    "placeholder-shown", "indeterminate", "default", "valid", "invalid", "in-range", "out-of-range", "defined",
    "user-valid", "user-invalid", "autofill", "fullscreen", "modal", "popover-open", "open", "playing", "paused",
    "picture-in-picture", "host", "heading"
]);

/* {{{ Parser */
function syntaxError(text) {
    return new DOMException(`"${text}" is not a valid selector`, "SyntaxError");
}

function isSpace(c) {
    return c == 0x20 || c == 0x09 || c == 0x0a || c == 0x0d || c == 0x0c;
}

function isIdentStart(c) {
    return (c >= 0x61 && c <= 0x7a) || (c >= 0x41 && c <= 0x5a) || c == 0x5f || c >= 0x80;
}

function isIdentChar(c) {
    return isIdentStart(c) || (c >= 0x30 && c <= 0x39) || c == 0x2d;
}

function isHex(c) {
    return (c >= 0x30 && c <= 0x39) || (c >= 0x61 && c <= 0x66) || (c >= 0x41 && c <= 0x46);
}

class Parser {
    constructor(text) {
        this.text = text;
        this.pos = 0;
    }

    fail() {
        throw syntaxError(this.text);
    }

    peek() {
        return this.pos < this.text.length ? this.text.charCodeAt(this.pos) : -1;
    }

    /* Returns true if something was skipped */
    skipSpaces() {
        const start = this.pos;
        const text = this.text;

        for (;;) {
            const c = text.charCodeAt(this.pos);

            if (isSpace(c)) {
                this.pos++;
            } else if (c == 0x2f && text.charCodeAt(this.pos + 1) == 0x2a) {
                const end = text.indexOf("*/", this.pos + 2);

                this.pos = end == -1 ? text.length : end + 2;
            } else {
                break;
            }
        }

        return this.pos != start;
    }

    /* A backslash was read : the character it stands for */
    escape() {
        const text = this.text;

        if (this.pos >= text.length) {
            return "�";
        }

        let c = text.charCodeAt(this.pos);

        if (c == 0x0a || c == 0x0d || c == 0x0c) {
            this.fail();
        }

        if (!isHex(c)) {
            const point = text.codePointAt(this.pos);

            this.pos += point > 0xffff ? 2 : 1;

            return String.fromCodePoint(point);
        }

        let value = 0, digits = 0;

        while (digits < 6 && this.pos < text.length && isHex(c = text.charCodeAt(this.pos))) {
            value = value * 16 + parseInt(text[this.pos], 16);
            this.pos++;
            digits++;
        }

        /* One space ends the number */
        c = text.charCodeAt(this.pos);

        if (isSpace(c)) {
            this.pos++;

            if (c == 0x0d && text.charCodeAt(this.pos) == 0x0a) {
                this.pos++;
            }
        }

        return value == 0 || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)
            ? "�" : String.fromCodePoint(value);
    }

    startsIdent() {
        const text = this.text;
        let c = text.charCodeAt(this.pos);

        if (c == 0x2d) {
            c = text.charCodeAt(this.pos + 1);

            return isIdentStart(c) || c == 0x2d
                || (c == 0x5c && this.pos + 2 < text.length && text.charCodeAt(this.pos + 2) != 0x0a);
        }

        return isIdentStart(c) || (c == 0x5c && this.pos + 1 < text.length && text.charCodeAt(this.pos + 1) != 0x0a);
    }

    /* The characters of a name : an identifier when it starts as one */
    name() {
        const text = this.text;
        const start = this.pos;
        let c;

        /* Most names have nothing to unescape */
        while (isIdentChar(c = text.charCodeAt(this.pos))) {
            this.pos++;
        }

        if (c != 0x5c && c != 0) {
            return text.substring(start, this.pos);
        }

        let name = text.substring(start, this.pos);

        for (;;) {
            c = text.charCodeAt(this.pos);

            if (isIdentChar(c)) {
                name += text[this.pos++];
            } else if (c == 0x5c) {
                this.pos++;
                name += this.escape();
            } else if (c == 0 && this.pos < text.length) {
                name += "�";
                this.pos++;
            } else {
                break;
            }
        }

        return name;
    }

    ident() {
        if (!this.startsIdent()) {
            this.fail();
        }

        return this.name();
    }

    string() {
        const text = this.text;
        const quote = text.charCodeAt(this.pos++);
        let value = "";

        for (;;) {
            if (this.pos >= text.length) {
                /* A string that isn't closed ends with the selector */
                return value;
            }

            const c = text.charCodeAt(this.pos);

            if (c == quote) {
                this.pos++;
                return value;
            }

            if (c == 0x0a || c == 0x0d || c == 0x0c) {
                this.fail();
            }

            if (c == 0x5c) {
                this.pos++;

                const next = text.charCodeAt(this.pos);

                if (next == 0x0a || next == 0x0c) {
                    this.pos++;
                } else if (next == 0x0d) {
                    this.pos += text.charCodeAt(this.pos + 1) == 0x0a ? 2 : 1;
                } else if (this.pos < text.length) {
                    value += this.escape();
                }
            } else {
                value += text[this.pos++];
            }
        }
    }

    /* selector, selector... up to the end or to the ")" that closes a function */
    list(nested, relative = false) {
        const list = [];

        for (;;) {
            this.skipSpaces();
            list.push(this.complex(nested, relative));
            this.skipSpaces();

            const c = this.peek();

            if (c == 0x2c) {
                this.pos++;
            } else if (c == -1 || (nested && c == 0x29)) {
                return list;
            } else {
                this.fail();
            }
        }
    }

    /* The same, where a selector that isn't valid is left out instead of being an error */
    forgivingList() {
        const list = [];
        const text = this.text;

        for (;;) {
            /* Where this selector ends : a comma or the parenthesis of the function */
            let end = this.pos, depth = 0;

            for (; end < text.length; end++) {
                const c = text.charCodeAt(end);

                if (c == 0x5c) {
                    end++;
                } else if (c == 0x22 || c == 0x27) {
                    for (end++; end < text.length && text.charCodeAt(end) != c; end++) {
                        if (text.charCodeAt(end) == 0x5c) {
                            end++;
                        }
                    }
                } else if (c == 0x28 || c == 0x5b) {
                    depth++;
                } else if (c == 0x29 || c == 0x5d) {
                    if (depth == 0) {
                        break;
                    }
                    depth--;
                } else if (c == 0x2c && depth == 0) {
                    break;
                }
            }

            const item = new Parser(text.substring(this.pos, end));

            try {
                item.skipSpaces();

                if (item.pos < item.text.length) {
                    const complex = item.complex(false, false);

                    item.skipSpaces();

                    if (item.pos == item.text.length) {
                        list.push(complex);
                    }
                }
            } catch (e) {
            }

            this.pos = end;

            if (this.peek() == 0x2c) {
                this.pos++;
            } else {
                return list;
            }
        }
    }

    complex(nested, relative) {
        const compounds = [];
        const combinators = [];
        let pseudoElement = null;

        if (relative) {
            /* What :has() takes starts at the element : "> a", "+ a", or "a" for a descendant */
            let combinator = DESCENDANT;

            switch (this.peek()) {
                case 0x3e: combinator = CHILD; this.pos++; break;
                case 0x2b: combinator = NEXT; this.pos++; break;
                case 0x7e: combinator = SUBSEQUENT; this.pos++; break;
            }

            this.skipSpaces();
            compounds.push(anchorCompound);
            combinators.push(combinator);
        }

        for (;;) {
            const compound = this.compound();

            if (pseudoElement !== null) {
                /* Nothing comes after a pseudo-element */
                this.fail();
            }

            pseudoElement = compound.pseudoElement;
            compounds.push(compound);

            const spaces = this.skipSpaces();
            const c = this.peek();

            if (c == -1 || c == 0x2c || (nested && c == 0x29)) {
                break;
            }

            if (c == 0x3e) {
                combinators.push(CHILD);
                this.pos++;
            } else if (c == 0x2b) {
                combinators.push(NEXT);
                this.pos++;
            } else if (c == 0x7e) {
                combinators.push(SUBSEQUENT);
                this.pos++;
            } else if (spaces) {
                combinators.push(DESCENDANT);
            } else {
                this.fail();
            }

            this.skipSpaces();
        }

        let specificity = 0;

        for (let i = 0; i < compounds.length; i++) {
            specificity += compounds[i].specificity;
        }

        return { compounds, combinators, specificity, pseudoElement };
    }

    compound() {
        const text = this.text;
        const compound = {
            /* null : any name. |tag| as written, |tagLower| for the HTML elements of an HTML document */
            tag: null, tagLower: null,
            /* undefined : any namespace (no prefix), null : no namespace ("|a") */
            ns: undefined,
            id: null, classes: null, attrs: null, pseudos: null, pseudoElement: null,
            /* ids << 16 | classes << 8 | types */
            specificity: 0
        };
        let c = this.peek();
        let any = false;

        /* A type selector, with its namespace : a, *, *|a, |a */
        if (c == 0x2a || c == 0x7c || this.startsIdent()) {
            let name = null;

            if (c == 0x2a) {
                this.pos++;
                name = "*";
            } else if (c != 0x7c) {
                name = this.name();
            }

            if (this.peek() == 0x7c && text.charCodeAt(this.pos + 1) != 0x3d) {
                this.pos++;

                if (name === null) {
                    compound.ns = null;
                } else if (name !== "*") {
                    /* A prefix nobody declared */
                    this.fail();
                }

                if (this.peek() == 0x2a) {
                    this.pos++;
                    name = "*";
                } else {
                    name = this.ident();
                }
            } else if (name === null) {
                this.fail();
            }

            if (name !== "*") {
                compound.tag = name;
                compound.tagLower = name.toLowerCase();
                compound.specificity += 1;
            }

            any = true;
        }

        for (;;) {
            c = this.peek();

            if (c == 0x23) {
                this.pos++;

                /* An id selector is an identifier : "#1" isn't one */
                const id = this.ident();

                if (compound.id === null) {
                    compound.id = id;
                } else {
                    (compound.pseudos === null ? (compound.pseudos = []) : compound.pseudos).push({ type: "id", id });
                }

                compound.specificity += 0x10000;
            } else if (c == 0x2e) {
                this.pos++;
                (compound.classes === null ? (compound.classes = []) : compound.classes).push(this.ident());
                compound.specificity += 0x100;
            } else if (c == 0x5b) {
                this.pos++;
                (compound.attrs === null ? (compound.attrs = []) : compound.attrs).push(this.attribute());
                compound.specificity += 0x100;
            } else if (c == 0x3a) {
                this.pos++;

                if (compound.pseudoElement !== null) {
                    /* Only the states of the user can follow a pseudo-element, and they don't match here */
                    this.fail();
                }

                this.pseudo(compound);
            } else {
                break;
            }

            any = true;
        }

        if (!any) {
            this.fail();
        }

        return compound;
    }

    attribute() {
        const text = this.text;
        const attr = { name: null, nameLower: null, ns: undefined, op: "", value: "", insensitive: null };

        this.skipSpaces();

        let c = this.peek();
        let name = null;

        if (c == 0x2a) {
            this.pos++;
            name = "*";
        } else if (c != 0x7c) {
            name = this.ident();
        }

        if (this.peek() == 0x7c && text.charCodeAt(this.pos + 1) != 0x3d) {
            this.pos++;

            if (name === null) {
                attr.ns = null;
            } else if (name !== "*") {
                this.fail();
            }

            name = this.ident();
        } else if (name === null || name === "*") {
            this.fail();
        } else {
            /* Without prefix, an attribute selector is for the attributes without namespace */
            attr.ns = null;
        }

        attr.name = name;
        attr.nameLower = name.toLowerCase();

        this.skipSpaces();
        c = this.peek();

        if (c == 0x5d) {
            this.pos++;
            return attr;
        }

        if (c == 0x3d) {
            attr.op = "=";
            this.pos++;
        } else if ((c == 0x7e || c == 0x7c || c == 0x5e || c == 0x24 || c == 0x2a)
                   && text.charCodeAt(this.pos + 1) == 0x3d) {
            attr.op = text[this.pos];
            this.pos += 2;
        } else {
            this.fail();
        }

        this.skipSpaces();
        c = this.peek();

        if (c == 0x22 || c == 0x27) {
            attr.value = this.string();
        } else {
            attr.value = this.ident();
        }

        this.skipSpaces();
        c = this.peek();

        /* [a=b i] and [a=b s] */
        if (c == 0x69 || c == 0x49) {
            attr.insensitive = true;
            this.pos++;
            this.skipSpaces();
        } else if (c == 0x73 || c == 0x53) {
            attr.insensitive = false;
            this.pos++;
            this.skipSpaces();
        }

        if (this.peek() != 0x5d && this.peek() != -1) {
            this.fail();
        }

        this.pos++;

        if (attr.insensitive === true) {
            attr.value = attr.value.toLowerCase();
        }

        return attr;
    }

    /* What follows a colon */
    pseudo(compound) {
        const text = this.text;
        let isElement = false;

        if (this.peek() == 0x3a) {
            this.pos++;
            isElement = true;
        }

        const name = this.ident().toLowerCase();
        const isFunction = this.peek() == 0x28;

        if (isElement || (!isFunction && legacyPseudoElements.has(name))) {
            if (!pseudoElements.has(name) && !name.startsWith("-webkit-")) {
                this.fail();
            }

            if (isFunction) {
                /* ::highlight(name), ::cue(selector) : skipped */
                const end = text.indexOf(")", this.pos);

                if (end == -1) {
                    this.fail();
                }

                this.pos = end + 1;
            }

            compound.pseudoElement = name;
            compound.specificity += 1;

            return;
        }

        const pseudos = compound.pseudos === null ? (compound.pseudos = []) : compound.pseudos;

        if (!isFunction) {
            if (!simplePseudos.has(name)) {
                this.fail();
            }

            pseudos.push({ type: name });
            compound.specificity += 0x100;

            return;
        }

        this.pos++;

        const pseudo = { type: name, list: null, a: 0, b: 0, value: null };
        let specificity = 0x100;

        switch (name) {
            case "is":
            case "where":
            case "matches":
            case "-webkit-any":
            case "-moz-any":
                pseudo.type = "is";
                pseudo.list = this.forgivingList();
                specificity = name == "where" ? 0 : mostSpecific(pseudo.list);
                break;
            case "not":
                pseudo.list = this.list(true);
                specificity = mostSpecific(pseudo.list);
                break;
            case "has":
                pseudo.list = this.list(true, true);
                specificity = mostSpecific(pseudo.list);

                for (const complex of pseudo.list) {
                    if (complex.pseudoElement !== null) {
                        this.fail();
                    }
                }
                break;
            case "nth-child":
            case "nth-last-child":
            case "nth-of-type":
            case "nth-last-of-type":
                this.nth(pseudo);

                if (pseudo.list !== null) {
                    if (name != "nth-child" && name != "nth-last-child") {
                        this.fail();
                    }

                    specificity += mostSpecific(pseudo.list);
                }
                break;
            case "heading": {
                /* The levels of the headings : integers separated by commas */
                const levels = [];

                for (;;) {
                    this.skipSpaces();

                    const start = this.pos;

                    while (this.peek() >= 0x30 && this.peek() <= 0x39) {
                        this.pos++;
                    }

                    if (this.pos == start) {
                        this.fail();
                    }

                    levels.push(Number(this.text.substring(start, this.pos)));
                    this.skipSpaces();

                    if (this.peek() != 0x2c) {
                        break;
                    }

                    this.pos++;
                }

                pseudo.value = levels;
                break;
            }
            case "lang":
            case "dir":
            case "state": {
                this.skipSpaces();

                const values = [];

                for (;;) {
                    const c = this.peek();

                    values.push((c == 0x22 || c == 0x27 ? this.string() : this.ident()).toLowerCase());
                    this.skipSpaces();

                    if (name == "lang" && this.peek() == 0x2c) {
                        this.pos++;
                        this.skipSpaces();
                    } else {
                        break;
                    }
                }

                pseudo.value = values;
                break;
            }
            default:
                this.fail();
        }

        this.skipSpaces();

        if (this.peek() == 0x29) {
            this.pos++;
        } else if (this.peek() != -1) {
            this.fail();
        }

        pseudos.push(pseudo);
        compound.specificity += specificity;
    }

    /* an+b, even, odd, and "of selector" */
    nth(pseudo) {
        const text = this.text;

        this.skipSpaces();

        const match = /^(?:(even|odd)|([+-]?\d*)n(?:\s*([+-])\s*(\d+)|([+-]\d+))?|([+-]?\d+))(?![\w-])/i
            .exec(text.substring(this.pos, this.pos + 64));

        if (match === null) {
            this.fail();
        }

        this.pos += match[0].length;

        if (match[1] !== undefined) {
            pseudo.a = 2;
            pseudo.b = match[1].toLowerCase() == "odd" ? 1 : 0;
        } else if (match[6] !== undefined) {
            pseudo.a = 0;
            pseudo.b = parseInt(match[6], 10);
        } else {
            const a = match[2];

            pseudo.a = a === "" || a === "+" ? 1 : (a === "-" ? -1 : parseInt(a, 10));

            if (match[4] !== undefined) {
                pseudo.b = parseInt(match[4], 10) * (match[3] == "-" ? -1 : 1);
            } else if (match[5] !== undefined) {
                pseudo.b = parseInt(match[5], 10);
            }
        }

        const spaces = this.skipSpaces();

        if (spaces && /^of[\s(]/i.test(text.substring(this.pos, this.pos + 3))) {
            this.pos += 2;

            if (!this.skipSpaces()) {
                this.fail();
            }

            pseudo.list = this.list(true);
        }
    }
}

/* The compound of the element :has() is asked about */
const anchorCompound = {
    tag: null, tagLower: null, ns: undefined, id: null, classes: null, attrs: null,
    pseudos: [{ type: "anchor" }], pseudoElement: null, specificity: 0
};

function mostSpecific(list) {
    let specificity = 0;

    for (let i = 0; i < list.length; i++) {
        if (list[i].specificity > specificity) {
            specificity = list[i].specificity;
        }
    }

    return specificity;
}

const cache = new Map();

/* Returns the complex selectors of |text| : [{ compounds, combinators, specificity, pseudoElement }] */
function parse(text) {
    let list = cache.get(text);

    if (list !== undefined) {
        return list;
    }

    const parser = new Parser(text);

    list = parser.list(false);

    if (cache.size >= 2000) {
        cache.clear();
    }

    cache.set(text, list);

    return list;
}
/* }}} */

/* {{{ Matching */
/*
    What a match is done for : |scope| is what :scope stands for (an element,
    or the fragment querySelector() is called on), |anchor| the element of
    the :has() being checked
*/
function context(scope) {
    return { scope, anchor: null };
}

function isHTML(element) {
    return element[s_NS] === HTML_NS && element[s_Doc][s_IsHTML];
}

function parentElement(element) {
    const parent = element[s_Parent];

    return parent !== null && parent[s_NodeType] === ELEMENT_NODE ? parent : null;
}

function previousElement(element) {
    let node = element[s_Prev];

    while (node !== null && node[s_NodeType] !== ELEMENT_NODE) {
        node = node[s_Prev];
    }

    return node;
}

function nextElement(element) {
    let node = element[s_Next];

    while (node !== null && node[s_NodeType] !== ELEMENT_NODE) {
        node = node[s_Next];
    }

    return node;
}

function hasClass(value, name) {
    let from = 0;

    for (;;) {
        const index = value.indexOf(name, from);

        if (index == -1) {
            return false;
        }

        const end = index + name.length;

        if ((index == 0 || isSpace(value.charCodeAt(index - 1)))
            && (end == value.length || isSpace(value.charCodeAt(end)))) {
            return true;
        }

        from = index + 1;
    }
}

function attributeValue(element, name) {
    const attrs = element[s_Attrs];

    if (attrs !== null) {
        for (let i = 0; i < attrs.length; i++) {
            if (attrs[i].name === name) {
                return attrs[i].value;
            }
        }
    }

    return null;
}

function matchAttribute(element, selector, html) {
    const attrs = element[s_Attrs];

    if (attrs === null) {
        return false;
    }

    const name = html ? selector.nameLower : selector.name;

    for (let i = 0; i < attrs.length; i++) {
        const attr = attrs[i];

        if (attr.local !== name || (selector.ns === null && attr.ns !== null)) {
            continue;
        }

        if (selector.op === "") {
            return true;
        }

        let value = attr.value;
        let expected = selector.value;

        if (selector.insensitive === true) {
            value = value.toLowerCase();
        } else if (selector.insensitive === null && html && insensitiveValues.has(name)) {
            value = value.toLowerCase();
            expected = expected.toLowerCase();
        }

        let matched = false;

        switch (selector.op) {
            case "=":
                matched = value === expected;
                break;
            case "~":
                matched = expected !== "" && !/\s/.test(expected) && hasClass(value, expected);
                break;
            case "|":
                matched = value === expected || value.startsWith(expected + "-");
                break;
            case "^":
                matched = expected !== "" && value.startsWith(expected);
                break;
            case "$":
                matched = expected !== "" && value.endsWith(expected);
                break;
            case "*":
                matched = expected !== "" && value.includes(expected);
                break;
        }

        if (matched) {
            return true;
        }
    }

    return false;
}

function sameType(a, b) {
    return a[s_Local] === b[s_Local] && a[s_NS] === b[s_NS];
}

/* The place of an element among the children of its parent, from 1 */
function indexAmong(element, pseudo, fromEnd, ofType, ctx) {
    let index = 1;

    for (let node = fromEnd ? element[s_Next] : element[s_Prev]; node !== null;
         node = fromEnd ? node[s_Next] : node[s_Prev]) {
        if (node[s_NodeType] !== ELEMENT_NODE || (ofType && !sameType(node, element))) {
            continue;
        }

        /* ":first-of-type" and the like have no list */
        if (pseudo.list === null || pseudo.list === undefined || matchList(node, pseudo.list, ctx)) {
            index++;
        }
    }

    return index;
}

function matchNth(index, a, b) {
    if (a == 0) {
        return index == b;
    }

    const n = (index - b) / a;

    return n >= 0 && Number.isInteger(n);
}

const disableable = new Set(["button", "input", "select", "textarea", "optgroup", "option", "fieldset"]);
const editable = new Set(["text", "search", "url", "tel", "email", "password", "date", "month", "week", "time",
                          "datetime-local", "number"]);

function isDisabled(element) {
    if (element[s_NS] !== HTML_NS || !disableable.has(element[s_Local])) {
        return false;
    }

    if (attributeValue(element, "disabled") !== null) {
        return true;
    }

    const local = element[s_Local];

    if (local == "option") {
        const parent = parentElement(element);

        return parent !== null && parent[s_Local] == "optgroup" && attributeValue(parent, "disabled") !== null;
    }

    if (local == "optgroup") {
        return false;
    }

    /* In a fieldset that is disabled, but in its first legend */
    let from = element;

    for (let parent = parentElement(element); parent !== null; from = parent, parent = parentElement(parent)) {
        if (parent[s_Local] == "fieldset" && parent[s_NS] === HTML_NS && attributeValue(parent, "disabled") !== null) {
            let legend = parent[s_First];

            while (legend !== null && !(legend[s_NodeType] === ELEMENT_NODE && legend[s_Local] == "legend")) {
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
    const type = attributeValue(element, "type");

    return type === null ? "text" : type.toLowerCase();
}

function isReadWrite(element) {
    if (element[s_NS] !== HTML_NS) {
        return false;
    }

    const local = element[s_Local];

    if (local == "textarea" || (local == "input" && (editable.has(inputType(element))
                                                     || !knownInputTypes.has(inputType(element))))) {
        return attributeValue(element, "readonly") === null && !isDisabled(element);
    }

    for (let node = element; node !== null; node = parentElement(node)) {
        const value = attributeValue(node, "contenteditable");

        if (value !== null) {
            return value.toLowerCase() != "false";
        }
    }

    return false;
}

const knownInputTypes = new Set(["hidden", "text", "search", "tel", "url", "email", "password", "date", "month", "week",
                                 "time", "datetime-local", "number", "range", "color", "checkbox", "radio", "file",
                                 "submit", "image", "reset", "button"]);

function matchPseudo(element, pseudo, ctx) {
    switch (pseudo.type) {
        case "id":
            return attributeValue(element, "id") === pseudo.id;
        case "anchor":
            return element === ctx.anchor;
        case "is":
            return matchList(element, pseudo.list, ctx);
        case "not":
            return !matchList(element, pseudo.list, ctx);
        case "has":
            return matchHas(element, pseudo.list, ctx);
        case "scope":
            return ctx.scope === null || ctx.scope[s_NodeType] === DOCUMENT_NODE
                ? element[s_Parent] !== null && element[s_Parent][s_NodeType] === DOCUMENT_NODE
                : element === ctx.scope;
        case "root": {
            const parent = element[s_Parent];

            return parent !== null && parent[s_NodeType] === DOCUMENT_NODE;
        }
        case "empty":
            for (let node = element[s_First]; node !== null; node = node[s_Next]) {
                const type = node[s_NodeType];

                if (type === ELEMENT_NODE || ((type === TEXT_NODE || type === CDATA_SECTION_NODE)
                                              && node[s_Data].length > 0)) {
                    return false;
                }
            }
            return true;
        case "first-child":
            return previousElement(element) === null;
        case "last-child":
            return nextElement(element) === null;
        case "only-child":
            return previousElement(element) === null && nextElement(element) === null;
        case "first-of-type":
            return indexAmong(element, pseudo, false, true, ctx) == 1;
        case "last-of-type":
            return indexAmong(element, pseudo, true, true, ctx) == 1;
        case "only-of-type":
            return indexAmong(element, pseudo, false, true, ctx) == 1
                && indexAmong(element, pseudo, true, true, ctx) == 1;
        case "nth-child":
            return (pseudo.list === null || matchList(element, pseudo.list, ctx))
                && matchNth(indexAmong(element, pseudo, false, false, ctx), pseudo.a, pseudo.b);
        case "nth-last-child":
            return (pseudo.list === null || matchList(element, pseudo.list, ctx))
                && matchNth(indexAmong(element, pseudo, true, false, ctx), pseudo.a, pseudo.b);
        case "nth-of-type":
            return matchNth(indexAmong(element, pseudo, false, true, ctx), pseudo.a, pseudo.b);
        case "nth-last-of-type":
            return matchNth(indexAmong(element, pseudo, true, true, ctx), pseudo.a, pseudo.b);
        case "link":
        case "any-link":
            return element[s_NS] === HTML_NS && (element[s_Local] == "a" || element[s_Local] == "area")
                && attributeValue(element, "href") !== null;
        case "hover":
            return hooks.isHovered(element);
        case "active":
            return hooks.isActive(element);
        case "focus":
        case "focus-visible":
            return hooks.isFocused(element);
        case "focus-within":
            for (let node = element[s_First]; node !== null; node = following(node, element)) {
                if (node[s_NodeType] === ELEMENT_NODE && hooks.isFocused(node)) {
                    return true;
                }
            }
            return hooks.isFocused(element);
        case "checked":
            return hooks.isChecked(element);
        case "indeterminate":
            return element[s_NS] === HTML_NS && element[s_Local] == "input" && element.indeterminate === true
                && inputType(element) == "checkbox";
        case "default":
            return element[s_NS] === HTML_NS
                && ((element[s_Local] == "input" && attributeValue(element, "checked") !== null
                     && (inputType(element) == "checkbox" || inputType(element) == "radio"))
                    || (element[s_Local] == "option" && attributeValue(element, "selected") !== null));
        case "disabled":
            return isDisabled(element);
        case "enabled":
            return element[s_NS] === HTML_NS && disableable.has(element[s_Local]) && !isDisabled(element);
        case "required":
            return element[s_NS] === HTML_NS && attributeValue(element, "required") !== null
                && (element[s_Local] == "input" || element[s_Local] == "select" || element[s_Local] == "textarea");
        case "optional":
            return element[s_NS] === HTML_NS && attributeValue(element, "required") === null
                && (element[s_Local] == "input" || element[s_Local] == "select" || element[s_Local] == "textarea");
        case "read-write":
            return isReadWrite(element);
        case "read-only":
            return !isReadWrite(element);
        case "placeholder-shown":
            return element[s_NS] === HTML_NS && (element[s_Local] == "input" || element[s_Local] == "textarea")
                && attributeValue(element, "placeholder") !== null && element.value === "";
        case "valid":
            return element[s_NS] === HTML_NS && (disableable.has(element[s_Local]) || element[s_Local] == "form");
        case "defined":
            return element[s_NS] !== HTML_NS || !element[s_Local].includes("-");
        case "heading": {
            const local = element[s_Local];

            if (element[s_NS] !== HTML_NS || local.length != 2 || local.charCodeAt(0) != 0x68
                || !(local.charCodeAt(1) >= 0x31 && local.charCodeAt(1) <= 0x36)) {
                return false;
            }

            return pseudo.value === undefined || pseudo.value === null
                || pseudo.value.includes(local.charCodeAt(1) - 0x30);
        }
        case "lang": {
            let lang = null;

            for (let node = element; node !== null && lang === null; node = parentElement(node)) {
                lang = attributeValue(node, "lang");
            }

            if (lang === null) {
                return false;
            }

            lang = lang.toLowerCase();

            for (const range of pseudo.value) {
                if (range === "*" ? lang !== "" : (lang === range || lang.startsWith(range + "-"))) {
                    return true;
                }
            }

            return false;
        }
        case "dir": {
            let dir = "ltr";

            for (let node = element; node !== null; node = parentElement(node)) {
                const value = attributeValue(node, "dir");

                if (value !== null && (value.toLowerCase() == "rtl" || value.toLowerCase() == "ltr")) {
                    dir = value.toLowerCase();
                    break;
                }
            }

            return pseudo.value[0] === dir;
        }
        default:
            /* What is known and never true here : :visited, :target, :fullscreen... */
            return false;
    }
}

function matchCompound(element, compound, ctx) {
    const html = isHTML(element);

    if (compound.tag !== null && element[s_Local] !== (html ? compound.tagLower : compound.tag)) {
        return false;
    }

    if (compound.ns === null && element[s_NS] !== null) {
        return false;
    }

    if (compound.pseudoElement !== null && ctx.pseudoElement !== true) {
        /* An element isn't one of its pseudo-elements */
        return false;
    }

    if (compound.id !== null && attributeValue(element, "id") !== compound.id) {
        return false;
    }

    const classes = compound.classes;

    if (classes !== null) {
        const value = attributeValue(element, "class");

        if (value === null) {
            return false;
        }

        for (let i = 0; i < classes.length; i++) {
            if (!hasClass(value, classes[i])) {
                return false;
            }
        }
    }

    const attrs = compound.attrs;

    if (attrs !== null) {
        for (let i = 0; i < attrs.length; i++) {
            if (!matchAttribute(element, attrs[i], html)) {
                return false;
            }
        }
    }

    const pseudos = compound.pseudos;

    if (pseudos !== null) {
        for (let i = 0; i < pseudos.length; i++) {
            if (!matchPseudo(element, pseudos[i], ctx)) {
                return false;
            }
        }
    }

    return true;
}

/* Is |compound| ":scope" alone : what the fragment querySelector() is called on can be */
function isScopeOnly(compound) {
    return compound.tag === null && compound.id === null && compound.classes === null && compound.attrs === null
        && compound.pseudos !== null && compound.pseudos.length == 1 && compound.pseudos[0].type == "scope";
}

/* Does |element| match the compounds of |complex| up to the one at |index| */
function matchFrom(element, complex, index, ctx) {
    if (!matchCompound(element, complex.compounds[index], ctx)) {
        return false;
    }

    if (index == 0) {
        return true;
    }

    const combinator = complex.combinators[index - 1];

    switch (combinator) {
        case CHILD:
        case DESCENDANT: {
            let parent = element[s_Parent];

            while (parent !== null) {
                if (parent[s_NodeType] !== ELEMENT_NODE) {
                    /* ":scope > a" in a fragment */
                    return index == 1 && parent === ctx.scope && parent[s_NodeType] !== DOCUMENT_NODE
                        && isScopeOnly(complex.compounds[0]);
                }

                if (matchFrom(parent, complex, index - 1, ctx)) {
                    return true;
                }

                if (combinator == CHILD) {
                    return false;
                }

                parent = parent[s_Parent];
            }

            return false;
        }
        case NEXT: {
            const previous = previousElement(element);

            return previous !== null && matchFrom(previous, complex, index - 1, ctx);
        }
        default:
            for (let previous = previousElement(element); previous !== null; previous = previousElement(previous)) {
                if (matchFrom(previous, complex, index - 1, ctx)) {
                    return true;
                }
            }

            return false;
    }
}

function matchComplex(element, complex, ctx) {
    return matchFrom(element, complex, complex.compounds.length - 1, ctx);
}

function matchList(element, list, ctx) {
    for (let i = 0; i < list.length; i++) {
        if (matchFrom(element, list[i], list[i].compounds.length - 1, ctx)) {
            return true;
        }
    }

    return false;
}

/* :has() : is there an element, where the relative selector looks, that matches it */
function matchHas(element, list, ctx) {
    const saved = ctx.anchor;
    let found = false;

    ctx.anchor = element;

    for (let i = 0; i < list.length && !found; i++) {
        const complex = list[i];
        const last = complex.compounds.length - 1;
        let siblings = false;

        for (let j = 0; j < complex.combinators.length; j++) {
            if (complex.combinators[j] == NEXT || complex.combinators[j] == SUBSEQUENT) {
                siblings = true;
            }
        }

        if (siblings) {
            /* What follows the element, in its parent, and what they contain */
            const parent = element[s_Parent];

            for (let node = followingSkip(element, parent); node !== null && !found; node = following(node, parent)) {
                found = node[s_NodeType] === ELEMENT_NODE && matchFrom(node, complex, last, ctx);
            }
        } else {
            for (let node = element[s_First]; node !== null && !found; node = following(node, element)) {
                found = node[s_NodeType] === ELEMENT_NODE && matchFrom(node, complex, last, ctx);
            }
        }
    }

    ctx.anchor = saved;

    return found;
}
/* }}} */

/* {{{ What the DOM calls */
function matches(element, text) {
    return matchList(element, parse(text), context(element));
}

function closest(element, text) {
    const list = parse(text);
    const ctx = context(element);

    for (let node = element; node !== null; node = parentElement(node)) {
        if (matchList(node, list, ctx)) {
            return node;
        }
    }

    return null;
}

/* The only compound of a selector made of one : what can be looked for directly */
function single(list) {
    return list.length == 1 && list[0].compounds.length == 1 ? list[0].compounds[0] : null;
}

function querySelector(root, text) {
    const list = parse(text);
    const ctx = context(root);
    const compound = single(list);

    /* "#id" in a document : the map of the ids tells */
    if (compound !== null && compound.id !== null && root[s_NodeType] === DOCUMENT_NODE) {
        const element = elementById(root, compound.id);

        return element === null || matchCompound(element, compound, ctx) ? element : scan(root, list, ctx);
    }

    return scan(root, list, ctx);
}

function scan(root, list, ctx) {
    if (list.length == 1) {
        const complex = list[0];
        const last = complex.compounds.length - 1;

        for (let node = root[s_First]; node !== null; node = following(node, root)) {
            if (node[s_NodeType] === ELEMENT_NODE && matchFrom(node, complex, last, ctx)) {
                return node;
            }
        }

        return null;
    }

    for (let node = root[s_First]; node !== null; node = following(node, root)) {
        if (node[s_NodeType] === ELEMENT_NODE && matchList(node, list, ctx)) {
            return node;
        }
    }

    return null;
}

/* Returns an array */
function querySelectorAll(root, text) {
    const list = parse(text);
    const ctx = context(root);
    const found = [];

    if (list.length == 1) {
        const complex = list[0];
        const last = complex.compounds.length - 1;

        for (let node = root[s_First]; node !== null; node = following(node, root)) {
            if (node[s_NodeType] === ELEMENT_NODE && matchFrom(node, complex, last, ctx)) {
                found.push(node);
            }
        }

        return found;
    }

    for (let node = root[s_First]; node !== null; node = following(node, root)) {
        if (node[s_NodeType] === ELEMENT_NODE && matchList(node, list, ctx)) {
            found.push(node);
        }
    }

    return found;
}
/* }}} */

module.exports = {
    parse, matches, closest, querySelector, querySelectorAll, matchComplex, matchList, context, hooks,
    DESCENDANT, CHILD, NEXT, SUBSEQUENT
};
