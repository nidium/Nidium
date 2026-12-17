/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The stylesheets of a document, and what a script asks about styles. The styles themselves are
    computed by nidium (Stylo, in the display tree : see display.js) : nothing here matches a
    selector nor computes a value.

    What is here is what belongs to HTML : the default stylesheet, the sheets of <style> and
    <link>, document.styleSheets and adoptedStyleSheets, and getComputedStyle(), which asks who
    displays the document.

    A DocumentStyles belongs to a document, and is its observer : it tells who displays the document
    (its listener) what the document is told, and that the sheets changed.
*/

import * as events from "./events.js";
import * as tree from "./tree.js";
import * as html from "./html.js";
import * as documents from "./document.js";
import * as styles from "./style.js";
import * as css from "./css.js";
import * as values from "./cssvalues.js";

const { s_NodeType, s_Parent, s_First, s_Next, s_Local, s_NS, s_Doc, s_Observer } = tree.symbols;
const { getAttr } = tree.internals;
const { s_Disabled } = css.symbols;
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

    /* The text of each sheet, as it is now (a script may have changed its rules) */
    sheetTexts() {
        return [...this.documentSheets(), ...this.adopted].map((sheet) => textOf(sheet, 0));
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

/*
    The rules of a sheet as text. The sheets it imports are a part of it : who styles is given text, and reads
    no file. Each is in what its rule says of it : a layer, a condition, a media query.
*/
function textOf(sheet, depth) {
    if (depth === 0) {
        /* Written once, until the sheet changes : the same text is the same sheet for who styles */
        let known = texts.get(sheet);

        if (known === undefined) {
            texts.set(sheet, known = writeSheet(sheet, 0));
        }

        return known;
    }

    imported.add(sheet);

    return writeSheet(sheet, depth);
}

/* The text of each sheet that is given as it is, and the sheets that are a part of the text of another */
let texts = new WeakMap();
const imported = new WeakSet();

function forgetText(sheet) {
    if (sheet === null || imported.has(sheet)) {
        texts = new WeakMap();
    } else {
        texts.delete(sheet);
    }
}

function writeSheet(sheet, depth) {
    let text = "";

    for (let i = 0; i < sheet.cssRules.length; i++) {
        const rule = sheet.cssRules[i];

        if (rule.type !== 3) {
            text += rule.cssText + "\n";
            continue;
        }

        const imported = depth < 8 ? rule.styleSheet : null;

        if (imported === null || imported === undefined) {
            continue;
        }

        let inner = textOf(imported, depth + 1);

        if (rule.media.mediaText) {
            inner = `@media ${rule.media.mediaText} {\n${inner}}\n`;
        }

        if (rule.supportsText !== null) {
            inner = `@supports (${rule.supportsText}) {\n${inner}}\n`;
        }

        if (rule.layerName !== null) {
            inner = `@layer ${rule.layerName} {\n${inner}}\n`;
        }

        text += inner;
    }

    return text;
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

    if (element[s_Local] === "style") {
        const type = getAttr(element, "type");

        if (type === null || type.trim() === "" || type.trim().toLowerCase() === "text/css") {
            sheet = css.parseSheet(element.textContent, {
                ownerNode: element, media: getAttr(element, "media"), title: getAttr(element, "title"), baseURL: base
            });
        }
    } else if (isStyleSheetLink(element)) {
        try {
            const url = new URL(getAttr(element, "href"), base || undefined).href;
            const text = css.hooks.read(url);

            if (typeof text == "string") {
                sheet = css.parseSheet(text, {
                    ownerNode: element, media: getAttr(element, "media"), title: getAttr(element, "title"),
                    baseURL: url, href: url
                });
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
            list = doc[s_SheetOf] = css.createList(css.interfaces.StyleSheetList,
                                                    () => stylesOf(doc).documentSheets());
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
                    if (key !== "length" && !(value instanceof css.interfaces.CSSStyleSheet)) {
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
            if (!(sheet instanceof css.interfaces.CSSStyleSheet)) {
                throw new TypeError("Not a CSSStyleSheet");
            }
        }

        own.adopted.length = 0;
        own.adopted.push(...list);
        own.reset();
    },
    enumerable: true, configurable: true
});

/* A sheet changed : the documents that use it compute their styles again */

css.hooks.changed = (sheet) => {
    forgetText(sheet);

    for (const ref of all) {
        const found = ref.deref();

        if (found === undefined) {
            all.delete(ref);
        } else {
            found.reset();
        }
    }
};
/* }}} */
/* }}} */

/* {{{ getComputedStyle() */
const computedNames = [...values.longhands.keys()].sort();

/* The value of a longhand in a computed style : the initial one when nothing set it */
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
        case "outline-width":
            return "0px";
    }

    const property = values.longhands.get(name);

    return property === undefined ? "" : property.initial;
}

const knownPseudoElements = new Set(["before", "after", "first-line", "first-letter", "marker", "placeholder",
                                     "selection", "backdrop", "file-selector-button", "details-content",
                                     "target-text", "spelling-error", "grammar-error", "checkmark", "picker-icon"]);

/*
    Who answers getComputedStyle() : (element, name, pseudo) gives the computed value of a longhand or
    of a custom property, "" for one it doesn't have. |pseudo| : of a pseudo-element of the element
    ("before"), null for the element. Given by who displays the document.
*/
let computedBy = null;

function setComputed(fn) {
    computedBy = fn;
}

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

    const lookup = (name) => {
        /* An element that isn't in a document that is displayed has no style */
        if (computedBy === null || !element.isConnected) {
            return "";
        }

        if (name.charCodeAt(0) == 0x2d && name.charCodeAt(1) == 0x2d) {
            return computedBy(element, name, pseudoName);
        }

        const asked = (longhand) => {
            const value = computedBy(element, longhand, pseudoName);

            if (value !== "") {
                return value;
            }

            /* A property who styles doesn't have */
            const property = values.longhands.get(longhand);

            return property === undefined ? "" : property.initial;
        };

        name = values.aliases.get(name) || name;

        return values.shorthands.has(name) ? values.serializeShorthand(name, asked) : asked(name);
    };

    return styles.createComputedStyle(lookup, computedNames);
}
/* }}} */

export { setComputed, defaultSheetText, stylesOf, getComputedStyle, valueOf };
