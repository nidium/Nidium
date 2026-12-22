/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The stylesheets of a document, and what a script asks about styles. The styles themselves are
    computed by nidium (Stylo, in the display tree : see display.js) : nothing here parses CSS,
    matches a selector nor computes a value. A sheet is its text, which nidium is given as it is.

    What is here is what belongs to HTML : the default stylesheet, the sheets of <style> and
    <link>, document.styleSheets and adoptedStyleSheets, getComputedStyle(), matchMedia() and
    CSS.supports(), which ask nidium.

    There are no rule objects (cssRules, insertRule()...) : a script changes the styles of a
    document with the text of a <style>, with classes, or with the style of an element.

    A DocumentStyles belongs to a document, and is its observer : it tells who displays the document
    (its listener) what the document is told, and that the sheets changed.
*/

import DOMException from "./DOMException.js";
import * as events from "./events.js";
import * as tree from "./tree.js";
import * as html from "./html.js";
import * as documents from "./document.js";
import * as styles from "./style.js";

const { s_NodeType, s_Parent, s_First, s_Next, s_Local, s_NS, s_Doc, s_Observer } = tree.symbols;
const { getAttr } = tree.internals;
const { Event, EventTarget, finishInterface } = events;
const { s_URL } = documents.symbols;

const ELEMENT_NODE = 1;
const HTML_NS = "http://www.w3.org/1999/xhtml";

const s_Styles = Symbol("documentStyles");
const s_SheetOf = Symbol("sheet");
const s_Adopted = Symbol("adoptedStyleSheets");

/* {{{ The default stylesheet : https://html.spec.whatwg.org/multipage/rendering.html */
const defaultSheetText = `
[hidden], area, base, basefont, datalist, head, link, meta, noembed, noframes, param, rp, script, style, template,
title, noscript, dialog:not([open]), [popover]:not(:popover-open), details:not([open]) > :not(summary) {
    display: none;
}
input[type=hidden i] { display: none !important; }
audio:not([controls]) { display: none !important; }
video { object-fit: contain; }

html, body, address, blockquote, center, dialog, div, figure, figcaption, footer, form, header, hr, legend, listing,
main, p, plaintext, pre, search, xmp, article, aside, h1, h2, h3, h4, h5, h6, hgroup, nav, section, dir, dd, dl, dt,
menu, ol, ul, fieldset, details, summary, optgroup, option {
    display: block;
}

body { margin: 8px; }
p, dl, blockquote, figure, listing, plaintext, pre, xmp, dir, menu, ol, ul { margin-block: 1em; }
blockquote, figure { margin-inline: 40px; }
:is(dir, menu, ol, ul) :is(dir, menu, ol, ul) { margin-block: 0; }
dd { margin-inline-start: 40px; }
dir, menu, ol, ul { padding-inline-start: 40px; }
li { display: list-item; }
ol { list-style-type: decimal; }
summary { cursor: default; }

h1 { margin-block: 0.67em; font-size: 2em; font-weight: bold; }
h2 { margin-block: 0.83em; font-size: 1.5em; font-weight: bold; }
h3 { margin-block: 1em; font-size: 1.17em; font-weight: bold; }
h4 { margin-block: 1.33em; font-size: 1em; font-weight: bold; }
h5 { margin-block: 1.67em; font-size: 0.83em; font-weight: bold; }
h6 { margin-block: 2.33em; font-size: 0.67em; font-weight: bold; }

address, cite, dfn, em, i, var { font-style: italic; }
b, strong { font-weight: bolder; }
code, kbd, samp, tt, pre, listing, plaintext, xmp { font-family: monospace; }
pre, listing, plaintext, xmp { white-space: pre; }
mark { background-color: mark; color: marktext; }
small, sub, sup { font-size: smaller; }
big { font-size: larger; }
sub { vertical-align: sub; }
sup { vertical-align: super; }
u, ins { text-decoration: underline; }
s, strike, del { text-decoration: line-through; }
abbr[title], acronym[title] { text-decoration: underline dotted; }
center { text-align: center; }
a:any-link { color: linktext; text-decoration: underline; cursor: pointer; }
/* What is pressed isn't what the window is dragged from, in a bar that drags it (app-region: drag) */
a:any-link, button, input, select, textarea { app-region: no-drag; }
hr { color: gray; border-style: inset; border-width: 1px; margin-block: 0.5em; margin-inline: auto; overflow: hidden; }

table { display: table; box-sizing: border-box; border-spacing: 2px; border-color: gray; text-indent: initial; }
caption { display: table-caption; text-align: center; }
colgroup { display: table-column-group; }
col { display: table-column; }
thead { display: table-header-group; }
tbody { display: table-row-group; }
tfoot { display: table-footer-group; }
tr { display: table-row; }
td, th { display: table-cell; padding: 1px; }
th { font-weight: bold; text-align: center; }

button, input, select, textarea {
    display: inline-block; margin: 0; font: 400 13.3333px system-ui; color: fieldtext; letter-spacing: normal;
    word-spacing: normal; line-height: normal; text-transform: none; text-indent: 0; text-shadow: none;
    text-align: start; box-sizing: border-box;
}
input, select, textarea {
    background-color: field; border: 1px solid buttonborder; padding: 1px 2px; cursor: text;
}
button, input:is([type=button i], [type=submit i], [type=reset i], [type=file i], [type=color i]), select {
    background-color: buttonface; color: buttontext; border: 1px solid buttonborder; padding: 1px 6px;
    text-align: center; align-content: center; cursor: default;
}
input:is([type=checkbox i], [type=radio i]) {
    margin: 3px 3px 3px 4px; padding: 0; width: 13px; height: 13px; cursor: default;
}
input[type=radio i] { border-radius: 50%; }
input[type=range i] { border: 0; padding: 0; background-color: transparent; cursor: default; }
textarea { font-family: monospace; white-space: pre-wrap; overflow-wrap: break-word; }
:is(button, input, select, textarea):disabled { color: graytext; }
fieldset { margin-inline: 2px; border: 2px groove silver; padding-block: 0.35em 0.625em; padding-inline: 0.75em; }
legend { padding-inline: 2px; }
:focus-visible { outline: 2px solid accentcolor; outline-offset: 1px; }
`;
/* }}} */

/* {{{ The styles of a document */
/* {{{ Sheets */
/*
    A sheet is a text : nidium parses it when it's given (display.js), with what it imports. What a
    script sees of it is where it comes from and whether it's applied.
*/
const s_Text = Symbol("text");
const s_Base = Symbol("baseURL");
const s_Media = Symbol("media");
const s_Disabled = Symbol("disabled");
const s_Owner = Symbol("ownerNode");
const s_Href = Symbol("href");
const s_Title = Symbol("title");
const s_Constructed = Symbol("constructed");
/* Another number when what the sheet is given as changed : its text, its media */
const s_Version = Symbol("version");

/* What the module asks : |read| gives the text of a sheet from its URL (null if it can't) */
const hooks = {
    read(url) {
        return null;
    }
};

class MediaList {
    constructor() {
        throw new TypeError("Illegal constructor");
    }

    get mediaText() {
        return this[s_Text];
    }

    set mediaText(value) {
        this[s_Text] = value === null ? "" : `${value}`.trim();
        changed(this[s_Owner]);
    }

    toString() {
        return this[s_Text];
    }
}

class StyleSheet {
    constructor() {
        throw new TypeError("Illegal constructor");
    }

    get type() {
        return "text/css";
    }

    get href() {
        return this[s_Href];
    }

    get ownerNode() {
        return this[s_Owner];
    }

    get parentStyleSheet() {
        return null;
    }

    get title() {
        return this[s_Title];
    }

    get media() {
        return this[s_Media];
    }

    set media(value) {
        this[s_Media].mediaText = value;
    }

    get disabled() {
        return this[s_Disabled];
    }

    set disabled(value) {
        value = Boolean(value);

        if (value !== this[s_Disabled]) {
            this[s_Disabled] = value;
            changed(this);
        }
    }
}

function initSheet(sheet, text, options) {
    const media = Object.create(MediaList.prototype);

    media[s_Text] = options.media === undefined || options.media === null ? "" : `${options.media}`.trim();
    media[s_Owner] = sheet;

    sheet[s_Text] = text;
    sheet[s_Owner] = options.ownerNode || null;
    sheet[s_Href] = options.href || null;
    sheet[s_Title] = options.title || null;
    sheet[s_Base] = options.baseURL || null;
    sheet[s_Disabled] = Boolean(options.disabled);
    sheet[s_Constructed] = false;
    sheet[s_Media] = media;
    sheet[s_Version] = 0;

    return sheet;
}

class CSSStyleSheet extends StyleSheet {
    constructor(options = {}) {
        const sheet = initSheet(Object.create(new.target.prototype), "", {
            media: options && options.media instanceof MediaList ? options.media.mediaText : options && options.media,
            disabled: options && options.disabled, baseURL: options && options.baseURL
        });

        sheet[s_Constructed] = true;

        return sheet;
    }

    get ownerRule() {
        return null;
    }

    replaceSync(text) {
        if (!this[s_Constructed]) {
            throw new DOMException("Only a sheet made by a script can be replaced", "NotAllowedError");
        }

        this[s_Text] = `${text}`;
        changed(this);
    }

    replace(text) {
        try {
            this.replaceSync(text);
        } catch (e) {
            return Promise.reject(e);
        }

        return Promise.resolve(this);
    }
}

/* What nidium is given of a sheet : DisplayTree.addSheet(text, options) */
function given(sheet) {
    return {
        text: sheet[s_Text],
        /* A sheet made by a script imports nothing */
        options: { url: sheet[s_Base] || "", media: sheet[s_Media][s_Text], importer: sheet[s_Constructed] ? null : hooks.read }
    };
}

function versionOf(sheet) {
    return sheet[s_Version];
}

/* document.styleSheets : the sheets of the document, read by their index */
class StyleSheetList {
    constructor() {
        throw new TypeError("Illegal constructor");
    }

    get length() {
        return this[s_Text]().length;
    }

    item(index) {
        const items = this[s_Text]();

        index >>>= 0;

        return index < items.length ? items[index] : null;
    }

    [Symbol.iterator]() {
        return this[s_Text]()[Symbol.iterator]();
    }
}

const listHandler = {
    get(target, key, receiver) {
        if (typeof key == "string" && /^(0|[1-9]\d*)$/.test(key)) {
            return target[s_Text]()[Number(key)];
        }

        return Reflect.get(target, key, target);
    },
    has(target, key) {
        return typeof key == "string" && /^(0|[1-9]\d*)$/.test(key) ? Number(key) < target[s_Text]().length
                                                                    : Reflect.has(target, key);
    }
};
/* }}} */

class DocumentStyles {
    constructor(doc) {
        this.doc = doc;
        /* The sheets of its <style> and <link>, in their order : null until they are asked for */
        this.sheets = null;
        this.adopted = [];
        /* What displays the document : it's told what the document is told */
        this.listener = null;
        /* The sheets aren't the ones that were given to who styles : see sheetTexts() */
        this.changed = true;
    }

    /* The sheets that style the document, in their order : each once, where it's last */
    applied() {
        const list = [...this.documentSheets(), ...this.adopted].filter((sheet) => !sheet[s_Disabled]);

        return list.filter((sheet, index) => list.lastIndexOf(sheet) === index);
    }

    documentSheets() {
        if (this.sheets !== null) {
            return this.sheets;
        }

        const owners = [];

        for (const tag of ["style", "link"]) {
            const list = this.doc.getElementsByTagName(tag);

            for (let i = 0; i < list.length; i++) {
                if (list[i][s_NS] === HTML_NS) {
                    owners.push(list[i]);
                }
            }
        }

        owners.sort((a, b) => (a.compareDocumentPosition(b) & 4 ? -1 : 1));

        this.sheets = [];

        for (const owner of owners) {
            const sheet = sheetOf(owner);

            if (sheet !== null) {
                this.sheets.push(sheet);
            }
        }

        return this.sheets;
    }

    /* A sheet, or the list of the sheets, changed : they are given again before the next frame */
    reset() {
        this.sheets = null;
        this.changed = true;

        if (this.listener !== null) {
            this.listener.stylesChanged();
        }
    }

    /* {{{ What the document tells */
    attribute(element, attr, oldValue, value) {
        if (this.listener !== null) {
            this.listener.attribute(element, attr, oldValue, value);
        }

        if (attr.ns === null && (element[s_Local] === "style" || element[s_Local] === "link")
            && element[s_NS] === HTML_NS) {
            /* "media", "href", "rel", "disabled"... */
            element[s_SheetOf] = undefined;
            this.reset();
        }
    }

    inserted(node, parent) {
        if (this.listener !== null) {
            this.listener.inserted(node, parent);
        }

        if (node[s_NodeType] === ELEMENT_NODE && (node[s_Local] === "style" || node[s_Local] === "link")) {
            /* Its text may have changed while it was out of the document */
            node[s_SheetOf] = undefined;
        }

        this.treeChanged(node, parent);
    }

    removed(node, parent) {
        if (this.listener !== null) {
            this.listener.removed(node, parent);
        }

        this.treeChanged(node, parent);
    }

    treeChanged(node, parent) {
        if (node[s_NodeType] !== ELEMENT_NODE) {
            /* The text of a <style> */
            if (parent[s_NodeType] === ELEMENT_NODE && parent[s_Local] === "style" && parent[s_NS] === HTML_NS) {
                parent[s_SheetOf] = undefined;
                this.reset();
            }
        } else if (hasSheet(node)) {
            this.reset();
        }
    }

    text(node) {
        if (this.listener !== null) {
            this.listener.text(node);
        }

        const parent = node[s_Parent];

        if (parent !== null && parent[s_NodeType] === ELEMENT_NODE && parent[s_Local] === "style"
            && parent[s_NS] === HTML_NS) {
            parent[s_SheetOf] = undefined;
            this.reset();
        }
    }

    /* The state of a form control changed : what it's checked, its value... */
    control(element) {
        if (this.listener !== null) {
            this.listener.control(element);
        }
    }

    /* A <video> has another picture, of the same size */
    frame(element) {
        if (this.listener !== null) {
            this.listener.frame(element);
        }
    }

    /* A state the selectors can ask about changed for |element| : "hover", "focus", "checked"... */
    state(element, pseudo) {
        if (this.listener !== null) {
            this.listener.state(element, pseudo);
        }
    }
    /* }}} */
}

const all = new Set();

/*
    Whether |node| is, or has, a <style> or a <link>. Asked for each element that comes or
    goes : the nodes are walked as they are linked, the lists of the DOM (getElementsByTagName(),
    twice) cost more than everything else an insertion did.
*/
function hasSheet(node) {
    let at = node;

    for (;;) {
        if (at[s_NodeType] === ELEMENT_NODE) {
            const local = at[s_Local];

            if ((local === "style" || local === "link") && at[s_NS] === HTML_NS) {
                return true;
            }

            const first = at[s_First];

            if (first !== null && first !== undefined) {
                at = first;
                continue;
            }
        }

        /* The next one in the order of the document, without leaving what |node| has */
        while (at !== node && (at[s_Next] === null || at[s_Next] === undefined)) {
            at = at[s_Parent];
        }

        if (at === node) {
            return false;
        }

        at = at[s_Next];
    }
}

function stylesOf(doc) {
    let found = doc[s_Styles];

    if (found === undefined) {
        found = doc[s_Styles] = new DocumentStyles(doc);
        all.add(new WeakRef(found));

        if (doc[s_Observer] === null || doc[s_Observer] === undefined) {
            doc[s_Observer] = found;
        }
    }

    return found;
}
/* }}} */

/* {{{ The sheets of <style> and <link> */
function isStyleSheetLink(element) {
    const rel = getAttr(element, "rel");

    return rel !== null && /(^|\s)stylesheet(\s|$)/i.test(rel) && !/(^|\s)alternate(\s|$)/i.test(rel)
        && getAttr(element, "href") !== null && getAttr(element, "disabled") === null;
}

/* The sheet of a <style> or <link> element in a document : null if it has none */
function sheetOf(element) {
    if (!element.isConnected || element[s_Doc][s_NodeType] !== 9) {
        return null;
    }

    let sheet = element[s_SheetOf];

    if (sheet !== undefined) {
        return sheet;
    }

    sheet = null;

    const doc = element[s_Doc];
    const base = doc[s_URL] || null;
    const options = { ownerNode: element, media: getAttr(element, "media"), title: getAttr(element, "title"), baseURL: base };

    if (element[s_Local] === "style") {
        const type = getAttr(element, "type");

        if (type === null || type.trim() === "" || type.trim().toLowerCase() === "text/css") {
            sheet = initSheet(Object.create(CSSStyleSheet.prototype), element.textContent, options);
        }
    } else if (isStyleSheetLink(element)) {
        try {
            const url = new URL(getAttr(element, "href"), base || undefined).href;
            const text = hooks.read(url);

            if (typeof text == "string") {
                options.baseURL = options.href = url;
                sheet = initSheet(Object.create(CSSStyleSheet.prototype), text, options);
            }
        } catch (e) {
            sheet = null;
        }

        /*
            Read at once, but what waits for a stylesheet waits for its event : the bundlers that
            add the styles of a part of an application before they import it (Vite)
        */
        const loaded = sheet !== null;

        setTimeout(() => events.fire(element, new events.Event(loaded ? "load" : "error")), 0);
    }

    element[s_SheetOf] = sheet;

    return sheet;
}

for (const name of ["HTMLStyleElement", "HTMLLinkElement"]) {
    const proto = html.interfaces[name].prototype;

    Object.defineProperty(proto, "sheet", {
        get() {
            return sheetOf(this);
        },
        enumerable: true, configurable: true
    });

    Object.defineProperty(proto, "disabled", {
        get() {
            const sheet = sheetOf(this);

            return name === "HTMLLinkElement" ? getAttr(this, "disabled") !== null
                                              : sheet !== null && sheet[s_Disabled];
        },
        set(value) {
            if (name === "HTMLLinkElement") {
                this.toggleAttribute("disabled", Boolean(value));
            } else {
                const sheet = sheetOf(this);

                if (sheet !== null) {
                    sheet.disabled = value;
                }
            }
        },
        enumerable: true, configurable: true
    });
}

Object.defineProperty(documents.Document.prototype, "styleSheets", {
    get() {
        const doc = this;
        let list = doc[s_SheetOf];

        if (list === undefined) {
            const target = Object.create(StyleSheetList.prototype);

            target[s_Text] = () => stylesOf(doc).documentSheets();
            list = doc[s_SheetOf] = new Proxy(target, listHandler);
        }

        return list;
    },
    enumerable: true, configurable: true
});

Object.defineProperty(documents.Document.prototype, "adoptedStyleSheets", {
    get() {
        const own = stylesOf(this);
        let list = this[s_Adopted];

        if (list === undefined) {
            /* An array whose changes are seen */
            list = this[s_Adopted] = new Proxy(own.adopted, {
                set(target, key, value) {
                    if (key !== "length" && !(value instanceof CSSStyleSheet)) {
                        throw new TypeError("Not a CSSStyleSheet");
                    }

                    target[key] = value;
                    own.reset();

                    return true;
                },
                deleteProperty(target, key) {
                    delete target[key];
                    own.reset();

                    return true;
                }
            });
        }

        return list;
    },
    set(sheets) {
        const own = stylesOf(this);
        const list = Array.from(sheets);

        for (const sheet of list) {
            if (!(sheet instanceof CSSStyleSheet)) {
                throw new TypeError("Not a CSSStyleSheet");
            }
        }

        own.adopted.length = 0;
        own.adopted.push(...list);
        own.reset();
    },
    enumerable: true, configurable: true
});

/* A sheet changed : the documents give their sheets again, and this one is another one for who styles */
function changed(sheet) {
    sheet[s_Version]++;

    for (const ref of all) {
        const found = ref.deref();

        if (found === undefined) {
            all.delete(ref);
        } else {
            found.reset();
        }
    }
}
/* }}} */
/* }}} */

/* {{{ What is asked to who displays the document */
/*
    |computed| : (element, name, pseudo) gives the computed value of a property, "" for one it doesn't
    have. |pseudo| : of a pseudo-element of the element ("before"), null for the element.
    |matchMedia| : (queries) tells whether media queries are true of the window.
*/
const display = {
    computed: null,
    matchMedia: null
};

function setDisplay(computed, matchMedia) {
    display.computed = computed;
    display.matchMedia = matchMedia;
}
/* }}} */

/* {{{ getComputedStyle() */
/*
    The value of a property in a style of display.js (Display.styleOf()) : the initial one when the
    element has no style yet
*/
const initials = {
    "backdrop-filter": "none", "background-color": "rgba(0, 0, 0, 0)", "background-image": "none",
    "background-size": "auto", "background-position": "0% 0%", "background-repeat": "repeat",
    "background-origin": "padding-box", "background-clip": "border-box", "border-top-left-radius": "0px",
    "box-shadow": "none", "caret-color": "auto", "direction": "ltr", "font-family": "system-ui", "font-style": "normal",
    "font-weight": "400", "letter-spacing": "normal", "line-clamp": "none", "line-height": "normal",
    "object-fit": "fill", "object-position": "50% 50%", "outline-offset": "0px", "outline-style": "none",
    "overflow-x": "visible", "overflow-y": "visible", "text-align": "start", "text-overflow": "clip",
    "text-shadow": "none", "text-transform": "none", "visibility": "visible", "white-space": "normal",
    "word-spacing": "0px", "cursor": "auto", "opacity": "1"
};

function valueOf(style, name) {
    let value = style.values[name];

    if (value !== undefined) {
        return value;
    }

    value = style.inh.values[name];

    if (value !== undefined) {
        return value;
    }

    switch (name) {
        case "font-size":
            return style.inh.fontSize + "px";
        case "color":
            return style.inh.color;
        case "display":
            return style.display;
        case "border-top-color": case "border-right-color": case "border-bottom-color": case "border-left-color":
        case "outline-color": case "text-decoration-color": case "-webkit-text-fill-color":
            return style.inh.color;
        case "border-top-width": case "border-right-width": case "border-bottom-width": case "border-left-width":
        case "outline-width": case "padding-top": case "padding-right": case "padding-bottom": case "padding-left":
            return "0px";
        case "border-top-style": case "border-right-style": case "border-bottom-style": case "border-left-style":
            return "none";
    }

    return initials[name] || "";
}

const knownPseudoElements = new Set(["before", "after", "first-line", "first-letter", "marker", "placeholder",
                                     "selection", "backdrop", "file-selector-button", "details-content",
                                     "target-text", "spelling-error", "grammar-error", "checkmark", "picker-icon"]);

/* The names a computed style lists : the longhands nidium has */
let computedNames = null;

function getComputedStyle(element, pseudo = null) {
    if (arguments.length < 1 || element === null || typeof element != "object" || element[s_NodeType] !== ELEMENT_NODE) {
        throw new TypeError("getComputedStyle: the argument isn't an element");
    }

    let pseudoName = null;

    if (pseudo !== null && pseudo !== undefined && `${pseudo}`.startsWith(":")) {
        const match = /^::?([a-z-]+)$/i.exec(`${pseudo}`);

        /* What starts with ":" and isn't a pseudo-element gives a style without any property */
        if (match === null || (!`${pseudo}`.startsWith("::") && !/^(before|after|first-line|first-letter)$/i.test(match[1]))
            || !knownPseudoElements.has(match[1].toLowerCase())) {
            return styles.createComputedStyle(() => "", []);
        }

        pseudoName = match[1].toLowerCase();
    }

    if (computedNames === null) {
        computedNames = typeof DisplayTree == "function" ? DisplayTree.longhands() : [];
    }

    /* An element that isn't in a document that is displayed has no style */
    const lookup = (name) => (display.computed === null || !element.isConnected ? "" : display.computed(element, name, pseudoName));

    return styles.createComputedStyle(lookup, computedNames);
}
/* }}} */

/* {{{ Media queries */
const { s_Listeners } = events.symbols;
const s_Query = Symbol("query");
const s_Matches = Symbol("matches");

function matches(query) {
    return display.matchMedia !== null && display.matchMedia(query);
}

/* What window.matchMedia() returns : updateMediaQueryLists() fires "change" when the answer is another one */
class MediaQueryList extends EventTarget {
    constructor() {
        throw new TypeError("Illegal constructor");
    }

    get media() {
        return this[s_Query];
    }

    get matches() {
        return matches(this[s_Query]);
    }

    /* A list that is listened to stays alive (a script may keep only its listener), as in browsers */
    addEventListener(type, listener, options) {
        if (`${type}` === "change" && listener !== null && listener !== undefined) {
            listened.add(this);
        }

        return super.addEventListener(type, listener, options);
    }

    removeEventListener(type, listener, options) {
        super.removeEventListener(type, listener, options);
        letGo(this);
    }

    addListener(listener) {
        this.addEventListener("change", listener);
    }

    removeListener(listener) {
        this.removeEventListener("change", listener);
    }
}

const eventHandlers = new WeakMap();

Object.defineProperty(MediaQueryList.prototype, "onchange", {
    get() {
        return eventHandlers.get(this) || null;
    },
    set(value) {
        const previous = eventHandlers.get(this);

        if (previous) {
            this.removeEventListener("change", previous);
        }

        if (typeof value == "function") {
            eventHandlers.set(this, value);
            this.addEventListener("change", value);
        } else {
            eventHandlers.delete(this);
        }
    },
    enumerable: true, configurable: true
});

class MediaQueryListEvent extends Event {
    constructor(type, init = {}) {
        super(type, init);

        this[s_Query] = init && init.media !== undefined ? `${init.media}` : "";
        this[s_Matches] = Boolean(init && init.matches);
    }

    get media() {
        return this[s_Query];
    }

    get matches() {
        return this[s_Matches];
    }
}

/* The lists, reached while a script has them ; and the ones that were listened to, kept alive */
const queryLists = new Set();
const listened = new Set();

/* Nobody listens to a list anymore : only a script that has it keeps it */
function letGo(list) {
    const all = list[s_Listeners];

    if (all === null || !all.has("change")) {
        listened.delete(list);
    }
}

function createMediaQueryList(query) {
    const list = Reflect.construct(EventTarget, [], MediaQueryList);

    list[s_Query] = `${query}`.trim();
    list[s_Matches] = matches(list[s_Query]);
    queryLists.add(new WeakRef(list));

    return list;
}

/* The window changed (its size...) : tells the lists whose answer isn't the same anymore */
function updateMediaQueryLists() {
    for (const ref of queryLists) {
        const list = ref.deref();

        if (list === undefined) {
            queryLists.delete(ref);
            continue;
        }

        const now = matches(list[s_Query]);

        if (now !== list[s_Matches]) {
            list[s_Matches] = now;
            list.dispatchEvent(new MediaQueryListEvent("change", { media: list[s_Query], matches: now }));
            /* (a listener that is told once) */
            letGo(list);
        }
    }
}
/* }}} */

/* {{{ The CSS namespace */
const reIdent = /[\0-\x1f\x7f]|^-?\d|^-$|[^\w\-\u0080-￿]/;

/* https://drafts.csswg.org/cssom/#serialize-an-identifier */
function escapeIdent(text) {
    text = `${text}`;

    if (!reIdent.test(text)) {
        return text;
    }

    let result = "";

    for (let i = 0; i < text.length; i++) {
        const c = text.charCodeAt(i);

        if (c == 0) {
            result += "�";
        } else if (c <= 0x1f || c == 0x7f || (c >= 0x30 && c <= 0x39 && (i == 0 || (i == 1 && text[0] === "-")))) {
            result += "\\" + c.toString(16) + " ";
        } else if (i == 0 && c == 0x2d && text.length == 1) {
            result += "\\-";
        } else if (c >= 0x80 || c == 0x2d || c == 0x5f || (c >= 0x30 && c <= 0x39) || (c >= 0x41 && c <= 0x5a)
                   || (c >= 0x61 && c <= 0x7a)) {
            result += text[i];
        } else {
            result += "\\" + text[i];
        }
    }

    return result;
}

const CSS = Object.create(Object.prototype, {
    [Symbol.toStringTag]: { value: "CSS", configurable: true }
});

function namespaceFunction(name, fn) {
    Object.defineProperty(CSS, name, { value: fn, writable: true, enumerable: true, configurable: true });
}

namespaceFunction("escape", function escape(ident) {
    if (arguments.length < 1) {
        throw new TypeError("CSS.escape: 1 argument required");
    }

    return escapeIdent(ident);
});

namespaceFunction("supports", function supports(property, value) {
    if (arguments.length < 1) {
        throw new TypeError("CSS.supports: 1 argument required");
    }

    if (typeof DisplayTree != "function") {
        return false;
    }

    /* A property and a value, or a condition as @supports has it (a declaration alone needs no parentheses) */
    return DisplayTree.supports(arguments.length >= 2 ? `(${`${property}`.trim()}: ${`${value}`.trim()})` : `${property}`.trim());
});
/* }}} */

for (const [name, cls] of Object.entries({ StyleSheetList, MediaList, MediaQueryList, MediaQueryListEvent, StyleSheet, CSSStyleSheet })) {
    finishInterface(cls, name);
}

const interfaces = { CSS, StyleSheetList, MediaList, MediaQueryList, MediaQueryListEvent, StyleSheet, CSSStyleSheet };

export { interfaces, hooks, setDisplay, defaultSheetText, stylesOf, getComputedStyle, valueOf, given, versionOf,
    createMediaQueryList, updateMediaQueryLists };
