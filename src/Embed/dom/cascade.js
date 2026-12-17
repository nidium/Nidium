/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The styles of the elements (https://drafts.csswg.org/css-cascade) : which
    rules of the sheets of a document apply to an element, in which order,
    what is inherited, and the computed value of each property.

    A StyleEngine belongs to a document. Computed styles are shared : two
    elements that match the same rules, with the same style attribute and
    parents that give them the same inherited values, have the same object.
    That object being another one is how a change is seen.
*/

import * as events from "./events.js";
import * as tree from "./tree.js";
import * as html from "./html.js";
import * as documents from "./document.js";
import * as selectors from "./selectors.js";
import * as styles from "./style.js";
import * as css from "./css.js";
import * as values from "./cssvalues.js";

const { s_NodeType, s_Parent, s_First, s_Next, s_Local, s_NS, s_Doc, s_Observer, s_Attrs, s_IsHTML, s_Data }
    = tree.symbols;
const { getAttr } = tree.internals;
const { s_Rules, s_Parsed, s_Style, s_Media, s_Matches, s_Name, s_Disabled, s_Condition, s_Resolved } = css.symbols;
const { s_URL } = documents.symbols;
const { DESCENDANT, CHILD } = selectors;

const ELEMENT_NODE = 1;
const HTML_NS = "http://www.w3.org/1999/xhtml";

const s_Engine = Symbol("styleEngine");
const s_Cached = Symbol("computedStyle");
/* What the last style of an element was computed from : see StyleEngine.compute() */
const s_Last = Symbol("lastStyle");
const s_SheetOf = Symbol("sheet");
const s_Adopted = Symbol("adoptedStyleSheets");

const UA = 0, AUTHOR = 1;

/* {{{ The style engine of nidium */
/*
    The rules an element matches are asked to the style engine of nidium (src/Style : StyleRules,
    and a StyleNode for each element), which knows nothing of this DOM : it's given the rules, a
    tree of nodes that follows the one of the elements, and what the states of HTML are.

    NIDIUM_STYLE_MATCH chooses : "native", "js" (matched here, by selectors.js), "check" (both, and
    what differs is told : "[style] MISMATCH"). Without it : "native" where the engine of JS has no
    JIT (NIDIUM_NO_JIT), where matching here costs much more, and "js" otherwise : with
    the JIT the two cost the same for now, the nodes that have to follow the elements take what
    the matching gives back.
*/
/*
    Where nidium has Stylo (DisplayTree.canStyle() : on macOS), its display tree computes the styles itself,
    from the stylesheets and what display-stylo.js tells it of each element. The engine below is then
    passive : it keeps the stylesheets, tells who displays the document what it's told, and neither matches,
    queues nor keeps nodes.

    It's what a document gets. NIDIUM_DISPLAY=js gives it the engine below and display.js instead, as where
    there is no Stylo, and so does asking for a way to match (NIDIUM_STYLE_MATCH) or NIDIUM_DISPLAY=native.
*/
const passive = (() => {
    const env = typeof process == "object" && process.env ? process.env : {};
    const asked = env.NIDIUM_DISPLAY || (env.NIDIUM_STYLE_MATCH ? "js" : "stylo");

    return asked === "stylo" && typeof DisplayTree == "function" && DisplayTree.canStyle();
})();

const matching = (() => {
    if (typeof StyleRules != "function" || typeof StyleNode != "function" || passive) {
        return "js";
    }

    const env = typeof process == "object" && process.env ? process.env : {};
    const asked = env.NIDIUM_STYLE_MATCH;

    if (asked === "js" || asked === "check" || asked === "native") {
        return asked;
    }

    /*
        To measure and compare : Stylo, the style engine of Servo, is given the same
        nodes and the stylesheets as text, and styles them once a frame, next to the styles made
        here, which are the ones displayed.
    */
    if (asked === "stylo" && typeof Stylo == "function") {
        return "stylo";
    }

    return env.NIDIUM_NO_JIT ? "native" : "js";
})();

/* The node of an element (its "data" is the element), and the tree it was made for */
const s_Node = Symbol("styleNode");
const s_Mirror = Symbol("mirror");
/* An element that was told a state once : asked again when its node is made */
const s_Stateful = Symbol("stateful");

/* The states the engine is told, which are set on the nodes; the others are asked when a selector wants them */
const toldStates = ["hover", "active", "focus", "focus-visible"];
const askedStates = ["focus-within", "link", "any-link", "checked", "indeterminate", "default", "disabled", "enabled", "required",
                     "optional", "read-write", "read-only", "placeholder-shown", "valid", "defined", "lang", "dir"];

if (matching !== "js") {
    StyleNode.setInsensitiveAttributes(selectors.insensitiveValues);
}

/* What a selector has that the native engine reads another way : such a rule is matched here */
function nativeComplex(complex) {
    for (const compound of complex.compounds) {
        if (compound.ns !== undefined) {
            return false;
        }

        if (compound.attrs !== null) {
            for (const attr of compound.attrs) {
                /* null : no prefix, which is for the attributes without namespace */
                if (attr.ns !== null) {
                    return false;
                }
            }
        }

        if (compound.pseudos !== null) {
            for (const pseudo of compound.pseudos) {
                if (pseudo.type === "state" || pseudo.type === "id" || pseudo.type === "anchor") {
                    return false;
                }

                if (pseudo.list !== null && pseudo.list !== undefined && !pseudo.list.every(nativeComplex)) {
                    return false;
                }
            }
        }
    }

    return true;
}

function nativeRule(rule) {
    return rule[s_Parsed].every(nativeComplex);
}

/* NIDIUM_STYLO_COMPARE=1 : what Stylo computes is compared with what is computed here */
const styloCompare = matching === "stylo" && !!process.env.NIDIUM_STYLO_COMPARE;
const styloProperties = ["display", "position", "color", "background-color", "font-size", "font-weight", "font-style",
                         "margin-top", "margin-left", "padding-top", "padding-left", "border-top-width",
                         "flex-direction", "flex-grow", "opacity", "text-align", "cursor", "overflow-x"];
const styloStates = ["link", "disabled", "enabled", "checked"];
const styloStateful = new Set(["a", "area", "button", "input", "select", "textarea", "option", "optgroup", "fieldset"]);
const styloTally = {};
const styloSeen = new Set();

function nextElement(element) {
    let node = element;

    for (;;) {
        if (node[s_First] !== null && node[s_NodeType] === ELEMENT_NODE) {
            node = node[s_First];
        } else {
            while (node[s_Next] === null) {
                node = node[s_Parent];

                if (node === null || node[s_NodeType] !== ELEMENT_NODE) {
                    return null;
                }
            }

            node = node[s_Next];
        }

        if (node[s_NodeType] === ELEMENT_NODE) {
            return node;
        }
    }
}

/* The same value written two ways : spaces, "0px" and "0", a number and its decimals */
function sameValue(a, b) {
    if (a === b) {
        return true;
    }

    const plain = (text) => text.replace(/\s+/g, "").replace(/\b0px\b/g, "0").toLowerCase();

    if (plain(a) === plain(b)) {
        return true;
    }

    const x = parseFloat(a), y = parseFloat(b);

    return !Number.isNaN(x) && !Number.isNaN(y) && Math.abs(x - y) < 0.01
        && a.replace(/^[-\d.]+/, "") === b.replace(/^[-\d.]+/, "");
}

function hasText(element) {
    for (let node = element[s_First]; node !== null; node = node[s_Next]) {
        const type = node[s_NodeType];

        if ((type === 3 || type === 4) && node[s_Data].length > 0) {
            return true;
        }
    }

    return false;
}
/* }}} */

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

let defaultSheet = null;
/* }}} */

/* {{{ The rules of a document, ready to be matched */
let entryId = 0;

const classListCache = new Map();

/* The class names of a "class" attribute */
function classesOf(text) {
    let list = classListCache.get(text);

    if (list === undefined) {
        list = text.split(/[\t\n\f\r ]+/).filter((name) => name !== "");

        if (classListCache.size >= 5000) {
            classListCache.clear();
        }

        classListCache.set(text, list);
    }

    return list;
}

function addTo(map, key, entry) {
    const list = map.get(key);

    if (list === undefined) {
        map.set(key, [entry]);
    } else {
        list.push(entry);
    }
}

/* What a change of an attribute or of a state can do, in increasing order of what has to be looked at again */
const SELF = 1, SUBTREE = 2, SIBLINGS = 3, EVERYTHING = 4;

function note(map, key, level) {
    const current = map.get(key);

    if (current === undefined || current < level) {
        map.set(key, level);
    }
}

/* The attributes the pseudo-classes read */
const pseudoAttributes = {
    "disabled": ["disabled"], "enabled": ["disabled"], "checked": ["checked", "selected"],
    "default": ["checked", "selected"], "link": ["href"], "any-link": ["href"], "read-only": ["readonly", "disabled",
    "contenteditable", "type"], "read-write": ["readonly", "disabled", "contenteditable", "type"],
    "required": ["required"], "optional": ["required"], "placeholder-shown": ["placeholder"], "open": ["open"],
    "lang": ["lang"], "dir": ["dir"], "popover-open": ["popover"], "defined": ["is"]
};

const structuralPseudos = new Set(["first-child", "last-child", "only-child", "nth-child", "nth-last-child",
                               "first-of-type", "last-of-type", "only-of-type", "nth-of-type",
                               "nth-last-of-type", "empty"]);

class Index {
    constructor() {
    this.ids = new Map();
    this.classes = new Map();
    this.tags = new Map();
    this.universal = [];
    this.pseudoElements = [];
    /* What the selectors look at : name -> SELF, SUBTREE... */
    this.classFeatures = new Map();
    this.idFeatures = new Map();
    this.attributeFeatures = new Map();
    this.pseudoFeatures = new Map();
    this.structural = false;
    this.siblings = false;
    this.hasMedia = false;
    /* The media queries the rules were chosen with, and their result : { text, matches } */
    this.queries = [];
    /* The custom properties declared by @property and CSS.registerProperty() */
    this.properties = new Map(css.registered);
    this.keyframes = new Map();
    this.fontFaces = [];
    this.layers = { name: "", children: new Map(), rank: 0 };
    this.anonymous = 0;
    this.order = 0;
    this.declarations = new Map();
    /* The rules in their order, each with the entries of its selectors : { rule, origin, layer, entries } */
    this.natives = [];
    /* The names of the attributes the selectors read, as written and in lowercase */
    this.selected = new Set();
    }

    layer(parent, name) {
    let node = parent;

    for (const part of name.split(".")) {
        const key = part.trim() === "" ? `(anonymous ${++this.anonymous})` : part.trim();
        let child = node.children.get(key);

        if (child === undefined) {
            child = { name: key, children: new Map(), rank: 0 };
            node.children.set(key, child);
        }

        node = child;
    }

    return node;
    }

    /* The layers that come first give way to the next ones, and all of them to what is in no layer */
    rankLayers() {
    let rank = 0;

    const visit = (node) => {
        for (const child of node.children.values()) {
            visit(child);
        }

        node.rank = ++rank;
    };

    visit(this.layers);
    }

    /* The declarations of a rule : { normal, important }, lists of name, value, name, value... */
    declarationsOf(rule) {
    let lists = this.declarations.get(rule);

    if (lists === undefined) {
        lists = expandDeclarations(rule[s_Style][styles.symbols.s_Declarations]);
        this.declarations.set(rule, lists);
    }

    return lists;
    }

    addSheet(sheet, origin, layer, env) {
    if (sheet[s_Disabled] || !this.media(sheet[s_Media].mediaText, env)) {
        return;
    }

    this.addRules(sheet[s_Rules], origin, layer, env);
    }

    media(text, env) {
    if (text === "") {
        return true;
    }

    const matches = css.matchMedia(text, env);

    this.hasMedia = true;
    this.queries.push({ text, matches });

    return matches;
    }

    addRules(rules, origin, layer, env) {
    const { CSSStyleRule, CSSMediaRule, CSSSupportsRule, CSSLayerBlockRule, CSSLayerStatementRule,
            CSSImportRule, CSSPropertyRule, CSSKeyframesRule, CSSFontFaceRule } = css.interfaces;

    for (const rule of rules) {
        if (rule instanceof CSSStyleRule) {
            this.addStyleRule(rule, origin, layer);

            if (rule[s_Rules].length > 0) {
                this.addRules(rule[s_Rules], origin, layer, env);
            }
        } else if (rule instanceof CSSMediaRule) {
            if (this.media(rule[s_Media].mediaText, env)) {
                this.addRules(rule[s_Rules], origin, layer, env);
            }
        } else if (rule instanceof CSSSupportsRule) {
            if (rule[s_Matches]) {
                this.addRules(rule[s_Rules], origin, layer, env);
            }
        } else if (rule instanceof CSSLayerBlockRule) {
            this.addRules(rule[s_Rules], origin, this.layer(layer, rule[s_Name]), env);
        } else if (rule instanceof CSSLayerStatementRule) {
            for (const name of rule[s_Name]) {
                this.layer(layer, name);
            }
        } else if (rule instanceof CSSImportRule) {
            if (rule[s_Condition] !== null && !css.supportsCondition(rule[s_Condition])) {
                continue;
            }

            if (!this.media(rule[s_Media].mediaText, env)) {
                continue;
            }

            const sheet = css.importedSheet(rule);

            if (sheet !== null) {
                this.addSheet(sheet, origin, rule[s_Name] === null ? layer : this.layer(layer, rule[s_Name]), env);
            }
        } else if (rule instanceof CSSPropertyRule) {
            this.properties.set(rule[s_Name], { inherits: rule.inherits, initialValue: rule.initialValue });
        } else if (rule instanceof CSSKeyframesRule) {
            this.keyframes.set(rule[s_Name], rule);
        } else if (rule instanceof CSSFontFaceRule) {
            this.fontFaces.push(rule);
        }
    }
    }

    addStyleRule(rule, origin, layer) {
    const list = rule[s_Parsed];
    const entries = [];

    this.natives.push({ rule, origin, layer, entries });

    for (let i = 0; i < list.length; i++) {
        const complex = list[i];
        const entry = {
            id: ++entryId, complex, specificity: complex.specificity, order: ++this.order, layer, origin, rule,
            lists: null,
            /* The selectors of one rule, where it is : a sheet that is there twice has its rules twice */
            group: entries
        };
        const subject = complex.compounds[complex.compounds.length - 1];

        entries.push(entry);
        this.features(complex);

        if (complex.pseudoElement !== null) {
            this.pseudoElements.push(entry);
        } else if (subject.id !== null) {
            addTo(this.ids, subject.id, entry);
        } else if (subject.classes !== null) {
            addTo(this.classes, subject.classes[0], entry);
        } else if (subject.tagLower !== null && subject.tagLower !== "*") {
            addTo(this.tags, subject.tagLower, entry);
        } else {
            this.universal.push(entry);
        }
    }
    }

    features(complex) {
    const compounds = complex.compounds;
    let level = SELF;

    /* From the subject to its ancestors : what is on the other side of a sibling combinator concerns siblings */
    for (let i = compounds.length - 1; i >= 0; i--) {
        this.compoundFeatures(compounds[i], level);

        if (i > 0) {
            const combinator = complex.combinators[i - 1];

            if (combinator !== DESCENDANT && combinator !== CHILD) {
                this.siblings = true;
                level = Math.max(level, SIBLINGS);
            } else {
                level = Math.max(level, SUBTREE);
            }
        }
    }
    }

    compoundFeatures(compound, level) {
    if (compound.id !== null) {
        note(this.idFeatures, compound.id, level);
    }

    if (compound.classes !== null) {
        for (const name of compound.classes) {
            note(this.classFeatures, name, level);
        }
    }

    if (compound.attrs !== null) {
        for (const attr of compound.attrs) {
            note(this.attributeFeatures, `${attr.name}`.toLowerCase(), level);
            this.selected.add(`${attr.name}`);
            this.selected.add(`${attr.name}`.toLowerCase());
        }
    }

    if (compound.pseudos === null) {
        return;
    }

    for (const pseudo of compound.pseudos) {
        if (pseudo.type === "id") {
            note(this.idFeatures, pseudo.id, level);
            continue;
        }

        note(this.pseudoFeatures, pseudo.type, level);

        if (structuralPseudos.has(pseudo.type)) {
            this.structural = true;
        }

        const attributes = pseudoAttributes[pseudo.type];

        if (attributes !== undefined) {
            for (const name of attributes) {
                note(this.attributeFeatures, name, level);
            }
        }

        if (pseudo.list !== null && pseudo.list !== undefined) {
            /* :has() looks anywhere around the element : whatever it reads concerns everything */
            const inner = pseudo.type === "has" ? EVERYTHING : level;

            for (const complex of pseudo.list) {
                const compounds = complex.compounds;

                for (let i = compounds.length - 1; i >= 0; i--) {
                    this.compoundFeatures(compounds[i], i == compounds.length - 1
                                                         ? inner : Math.max(inner, SUBTREE));

                    if (i > 0 && complex.combinators[i - 1] !== DESCENDANT
                        && complex.combinators[i - 1] !== CHILD) {
                        this.siblings = true;
                    }
                }
            }
        }
    }
    }
}

/*
    The declarations of a rule or of a style attribute as longhands. A
    shorthand whose value has var() can't be expanded yet : each of its
    longhands gets the same { shorthand, value } object, expanded when the
    style is computed.
*/
function expandDeclarations(declarations) {
    const normal = [], important = [];

    for (let i = 0; i < declarations.length; i++) {
    const declaration = declarations[i];
    const out = declaration.important ? important : normal;
    const name = declaration.name;

    if (name.charCodeAt(0) == 0x2d && name.charCodeAt(1) == 0x2d) {
        out.push(name, declaration.value);
        continue;
    }

    if (name === "all") {
        out.push(name, declaration.value.toLowerCase());
        continue;
    }

    if (declaration.value.includes("var(") && values.isShorthand(name)) {
        const pending = { shorthand: values.aliases.get(name) || name, value: declaration.value };

        for (const longhand of values.shorthands.get(pending.shorthand).names) {
            out.push(longhand, pending);
        }

        continue;
    }

    values.expand(name, declaration.value, out);
    }

    return { normal, important };
}

function compareEntries(a, b) {
    if (a.origin !== b.origin) {
    return a.origin - b.origin;
    }

    if (a.layer !== b.layer) {
    return a.layer.rank - b.layer.rank;
    }

    if (a.specificity !== b.specificity) {
    return a.specificity - b.specificity;
    }

    return a.order - b.order;
}
/* }}} */

/* {{{ Computing values */
const fontSizeKeywords = {
    "xx-small": 9, "x-small": 10, "small": 13, "medium": 16, "large": 18, "x-large": 24, "xx-large": 32,
    "xxx-large": 48, "math": 16
};

const borderWidths = { thin: "1px", medium: "3px", thick: "5px" };

const blockified = {
    "inline": "block", "inline-block": "block", "inline-flex": "flex", "inline-grid": "grid",
    "inline-table": "table", "table-row-group": "block", "table-column": "block", "table-column-group": "block",
    "table-header-group": "block", "table-footer-group": "block", "table-row": "block", "table-cell": "block",
    "table-caption": "block"
};

/* The styles before any element : what the root inherits */
function createRootContext(engine) {
    const inherited = Object.create(null);

    return {
    values: inherited, custom: Object.create(null), fontSize: 16, color: "rgb(0, 0, 0)", children: new Map(),
    derived: new Map(), engine
};
}

/*
    Replaces the var() of |text|. Returns null when a variable has no value
    and no fallback : the declaration is then invalid at computed-value time.
*/
function substitute(text, lookup, depth) {
    let result = "";
    let pos = 0;

    for (;;) {
        const start = text.indexOf("var(", pos);

        if (start == -1) {
            return result + text.substring(pos);
        }

        /* Not the end of another name ("env(" isn't one, "--var(" can't be) */
        if (start > 0 && /[\w-]/.test(text[start - 1])) {
            result += text.substring(pos, start + 4);
            pos = start + 4;
            continue;
        }

        let level = 1, end = start + 4;

        for (; end < text.length && level > 0; end++) {
            const c = text.charCodeAt(end);

            if (c == 0x28) {
                level++;
            } else if (c == 0x29) {
                level--;
            } else if (c == 0x22 || c == 0x27) {
                end++;

                while (end < text.length && text.charCodeAt(end) != c) {
                    end += text.charCodeAt(end) == 0x5c ? 2 : 1;
                }
            }
        }

        if (level > 0) {
            return null;
        }

        const inside = text.substring(start + 4, end - 1);
        const comma = inside.indexOf(",");
        const name = (comma == -1 ? inside : inside.substring(0, comma)).trim();
        let value = depth > 32 ? undefined : lookup(name);

        if (value === undefined || value === null) {
            if (comma == -1) {
                return null;
            }

            value = substitute(inside.substring(comma + 1).trim(), lookup, depth + 1);

            if (value === null) {
                return null;
            }
        }

        result += text.substring(pos, start) + value;
        pos = end;
    }
}

function computeFontSize(value, parentSize, ctx) {
    const lower = value.toLowerCase();
    const keyword = fontSizeKeywords[lower];

    if (keyword !== undefined) {
        return keyword;
    }

    if (lower === "larger") {
        return parentSize * 1.2;
    }

    if (lower === "smaller") {
        return parentSize / 1.2;
    }

    const computed = values.computeLength(lower, ctx);
    const parts = values.lengthParts(computed);

    if (parts === null) {
        return parentSize;
    }

    return Math.max(0, parts.px + parts.percent * parentSize / 100);
}

function computeFontWeight(value, parentWeight) {
    switch (value.toLowerCase()) {
        case "normal": return 400;
        case "bold": return 700;
        case "bolder": return parentWeight < 350 ? 400 : parentWeight < 550 ? 700 : 900;
        case "lighter": return parentWeight < 550 ? 100 : parentWeight < 750 ? 400 : 700;
        default: {
            const number = Number(value);

            return number >= 1 && number <= 1000 ? number : parentWeight;
        }
    }
}

function computeColor(value, current) {
    const color = values.parseColor(value);

    if (color === null) {
        return null;
    }

    return color === values.CURRENT ? current : values.serializeColor(color);
}

/* The lengths of a value that has several parts ("10px 2em") */
function computeLengths(value, ctx) {
    if (!value.includes(" ") && !value.includes(",")) {
        return values.computeLength(value, ctx);
    }

    if (/^(calc|min|max|clamp)\([^]*\)$/i.test(value) && values.tokens(value).length == 1) {
        return values.computeLength(value, ctx);
    }

    return values.tokens(value).map((token) => (token === "," ? "," : values.computeLength(token, ctx)))
        .join(" ").replace(/ , /g, ", ");
}

let styleId = 0;

/* A custom property declared "initial" : it has no value, and hides the one of the parent */
const HIDDEN = { value: undefined };

/*
    The computed style of an element. |context| is what it inherits from (the
    "inh" of its parent, or the root context), |lists| the declarations that
    apply to it from the weakest to the strongest.
*/
/*
    The computed value of a property that is declared with |text| : undefined when it isn't one of its values.
    |color| is the color of the element, |parent| what it inherits.
*/
function computeValue(name, text, property, lengthContext, color, parent) {
    switch (property === undefined ? values.RAW : property.kind) {
        case values.LENGTH: {
            const lower = text.toLowerCase();

            if (name.endsWith("-width") && borderWidths[lower] !== undefined) {
                return borderWidths[lower];
            }

            return computeLengths(lower, lengthContext);
        }
        case values.COLOR: {
            const computed = computeColor(text, color);

            return computed === null ? (text.toLowerCase() === "auto" ? "auto" : undefined) : computed;
        }
        case values.KEYWORD:
            return text.toLowerCase();
        case values.NUMBER:
            if (text.endsWith("%")) {
                const number = Number(text.substring(0, text.length - 1));

                return isNaN(number) ? undefined : String(number / 100);
            }

            if (text.includes("(")) {
                const computed = values.calc(text, lengthContext);

                return computed !== null && computed.unit === "" ? String(computed.px) : undefined;
            }

            return isNaN(Number(text)) ? undefined : String(Number(text));
        default:
            switch (name) {
                case "font-weight":
                    return String(computeFontWeight(text, Number(parent["font-weight"]) || 400));
                case "line-height": {
                    const lower = text.toLowerCase();

                    if (lower === "normal" || /^[\d.]+$/.test(lower)) {
                        return lower;
                    }

                    const parts = values.lengthParts(values.computeLength(lower, lengthContext));

                    return parts === null ? undefined
                                          : Math.round((parts.px + parts.percent * lengthContext.fontSize / 100) * 10000) / 10000 + "px";
                }
                case "letter-spacing": case "word-spacing":
                    return values.computeLength(text.toLowerCase(), lengthContext);
                case "z-index": case "cursor": case "text-decoration-line": case "text-overflow":
                case "font-stretch": case "font-variant":
                    return text.toLowerCase();
                case "box-shadow": case "text-shadow": case "transform": case "translate": case "filter":
                case "backdrop-filter":
                    /* The lengths that depend on the font are replaced, the rest is kept as it is written */
                    return text.replace(/(-?[\d.]+)(r?em)\b/gi, (match, number, unit) =>
                        Math.round(Number(number) * values.unitToPx(unit.toLowerCase(), lengthContext) * 10000) / 10000 + "px");
                default:
                    return text;
            }
    }
}

function computeStyle(engine, context, lists, flags, defaults) {
    const index = engine.index;
    let specified = Object.create(null);
    let custom = null;
    let local = null;

    /* The cascade : the last declaration of a property wins */
    for (let l = 0; l < lists.length; l++) {
        const list = lists[l];

        for (let i = 0; i < list.length; i += 2) {
            const name = list[i];

            if (name.charCodeAt(0) == 0x2d && name.charCodeAt(1) == 0x2d) {
                const registered = index.properties.get(name);

                if (registered !== undefined && !registered.inherits) {
                    (local === null ? (local = Object.create(null)) : local)[name] = list[i + 1];
                } else {
                    (custom === null ? (custom = Object.create(null)) : custom)[name] = list[i + 1];
                }
            } else if (name === "all") {
                /* Everything declared so far is forgotten, and every property takes this value */
                specified = Object.create(null);

                if (list[i + 1].startsWith("revert")) {
                    /* But what the default stylesheet says, the first lists */
                    for (let u = 0; u < flags.defaults && u < l; u++) {
                        for (let j = 0; j < lists[u].length; j += 2) {
                            if (lists[u][j].charCodeAt(1) != 0x2d) {
                                specified[lists[u][j]] = lists[u][j + 1];
                            }
                        }
                    }
                } else {
                    specified.all = list[i + 1];
                }
            } else {
                specified[name] = list[i + 1];
            }
        }
    }

    /* The custom properties : the inherited ones in |variables|, on top of the ones of the parent */
    let variables = context.custom;
    const resolving = new Set();

    const lookup = (name) => {
        const registered = index.properties.get(name);

        if (registered !== undefined && !registered.inherits) {
            const value = local !== null && name in local ? resolveCustom(local, name) : undefined;

            return value === undefined ? registered.initialValue : value;
        }

        if (custom !== null && name in custom) {
            const value = resolveCustom(custom, name);

            if (value !== undefined || custom[name] === HIDDEN) {
                return value;
            }
        }

        const value = variables[name];

        if (value === undefined && registered !== undefined) {
            return registered.initialValue;
        }

        return value;
    };

    /*
        The value of a custom property declared here, the var() it has
        replaced. undefined if it has no value : the one of the parent is then
        used, unless the declaration says "initial" (HIDDEN).
    */
    const resolveCustom = (own, name) => {
        let value = own[name];

        if (typeof value != "string") {
            return value === null || value === HIDDEN ? undefined : value.value;
        }

        if (resolving.has(name)) {
            return undefined;
        }

        const lower = value.trim().toLowerCase();

        if (lower === "initial") {
            const registered = index.properties.get(name);

            if (registered === undefined || registered.initialValue === null) {
                own[name] = HIDDEN;

                return undefined;
            }

            value = registered.initialValue;
        } else if (lower === "inherit" || lower === "unset" || lower === "revert" || lower === "revert-layer") {
            value = undefined;
        } else if (value.includes("var(")) {
            resolving.add(name);
            value = substitute(value, lookup, 0);
            resolving.delete(name);
        }

        own[name] = value === null || value === undefined ? null : { value };

        return value === null ? undefined : value;
    };

    let customKey = "";

    if (custom !== null) {
        let merged = null;

        for (const name in custom) {
            const value = resolveCustom(custom, name);

            if (value !== undefined) {
                if (context.custom[name] !== value) {
                    (merged === null ? (merged = Object.create(context.custom)) : merged)[name] = value;
                    customKey += name + ":" + value + ";";
                }
            } else if (custom[name] === HIDDEN && context.custom[name] !== undefined) {
                (merged === null ? (merged = Object.create(context.custom)) : merged)[name] = undefined;
                customKey += name + ";";
            }
        }

        if (merged !== null) {
            variables = merged;
        }
    }

    if (local !== null) {
        for (const name in local) {
            resolveCustom(local, name);
        }
    }

    /* The values, with their var() replaced and their shorthands expanded */
    const expanded = new Map();
    const parent = context.values;
    const parentOwn = flags.parentOwn;
    const all = specified.all;

    const resolve = (name) => {
        let value = specified[name];

        if (value === undefined) {
            return undefined;
        }

        if (typeof value != "string") {
            /* A longhand of a shorthand that had var() */
            let longhands = expanded.get(value);

            if (longhands === undefined) {
                const text = substitute(value.value, lookup, 0);
                const list = [];

                longhands = Object.create(null);

                if (text !== null && values.expand(value.shorthand, text.trim(), list)) {
                    for (let i = 0; i < list.length; i += 2) {
                        longhands[list[i]] = list[i + 1];
                    }
                }

                expanded.set(value, longhands);
            }

            value = longhands[name];

            if (value === undefined) {
                return undefined;
            }
        } else if (value.includes("var(")) {
            value = substitute(value, lookup, 0);

            if (value === null) {
                return undefined;
            }

            value = value.trim();
        }

        return value;
    };

    /* What |value| means for the property when it's a keyword every property takes : undefined for "not set" */
    const wide = (name, value, inherits) => {
        switch (value.toLowerCase()) {
            case "inherit":
                if (inherits) {
                    return parent[name];
                }

                /* The style then depends on the parent itself, not only on what it lets inherit */
                flags.usedParent = true;

                return parentOwn === null ? undefined : parentOwn[name];
            case "initial": {
                const property = values.longhands.get(name);

                return property === undefined ? undefined : property.initial;
            }
            case "unset":
                return inherits ? parent[name] : undefined;
            case "revert": case "revert-layer": {
                /* Back to what the default stylesheet says */
                const fallback = defaults(name);

                return fallback === undefined || values.wide.has(fallback) ? (inherits ? parent[name] : undefined)
                                                                           : fallback;
            }
            default:
                return null;
        }
    };

    /* What is inherited, starting from the values of the parent */
    const inherited = Object.create(null);
    let inheritedKey = "";

    for (const name in parent) {
        inherited[name] = parent[name];
    }

    const own = Object.create(null);

    /* The size of the font first : the lengths in "em" need it */
    const lengthContext = {
        fontSize: context.fontSize, rootFontSize: flags.root ? 16 : engine.rootFontSize,
        viewportWidth: engine.environment.width, viewportHeight: engine.environment.height, lineHeight: 0
    };

    let fontSize = context.fontSize;
    let value = resolve("font-size");

    if (value !== undefined) {
        const lower = value.toLowerCase();

        if (lower === "initial") {
            fontSize = 16;
        } else if (lower.startsWith("revert")) {
            const fallback = defaults("font-size");

            if (fallback !== undefined && !values.wide.has(fallback)) {
                fontSize = computeFontSize(fallback, context.fontSize, lengthContext);
            }
        } else if (lower !== "inherit" && lower !== "unset") {
            fontSize = computeFontSize(value, context.fontSize, lengthContext);
        }
    } else if (all === "initial") {
        fontSize = 16;
    }

    fontSize = Math.round(fontSize * 10000) / 10000;
    lengthContext.fontSize = fontSize;

    if (flags.root) {
        lengthContext.rootFontSize = fontSize;
    }

    if (fontSize !== context.fontSize) {
        inherited["font-size"] = fontSize + "px";
        inheritedKey += "font-size:" + fontSize + ";";
    }

    /* Then the color, that "currentcolor" stands for */
    let color = context.color;

    value = resolve("color");

    if (value !== undefined) {
        const keyword = wide("color", value, true);
        const computed = keyword === null ? computeColor(value, context.color)
                       : keyword === undefined ? null : computeColor(keyword, context.color);

        if (computed !== null) {
            color = computed;
        }
    } else if (all === "initial") {
        color = "rgb(0, 0, 0)";
    }

    if (color !== context.color) {
        inherited.color = color;
        inheritedKey += "color:" + color + ";";
    }

    const compute = (name, text, property) => computeValue(name, text, property, lengthContext, color, parent);

    for (const name in specified) {
        if (name === "font-size" || name === "color" || name === "all") {
            continue;
        }

        value = resolve(name);

        if (value === undefined) {
            continue;
        }

        const property = values.longhands.get(name);
        const inherits = property !== undefined && property.inherited;
        const keyword = wide(name, value, inherits);
        let computed;

        if (keyword === null) {
            computed = compute(name, value, property);
        } else if (keyword === undefined) {
            computed = undefined;
        } else if (value.toLowerCase() === "initial" || value.toLowerCase().startsWith("revert")) {
            computed = compute(name, keyword, property);
        } else {
            /* Inherited : already a computed value */
            computed = keyword;
        }

        /* Not a value of the property, or one that says to do as if nothing was declared */
        if (computed === undefined) {
            continue;
        }

        if (inherits) {
            if (inherited[name] !== computed && !(inherited[name] === undefined && computed === property.initial)) {
                inherited[name] = computed;
                inheritedKey += name + ":" + computed + ";";
            }
        } else {
            own[name] = computed;
        }
    }

    if (all === "initial") {
        /* "all: initial" : the inherited properties that weren't declared after it go back to their initial value */
        for (const name of values.inheritedNames) {
            if (specified[name] === undefined && name !== "font-size" && name !== "color"
                && name !== "direction" && name !== "unicode-bidi" && inherited[name] !== undefined) {
                inherited[name] = undefined;
                inheritedKey += name + ";";
            }
        }
    }

    /* A border that isn't drawn has no width */
    for (const side of ["top", "right", "bottom", "left"]) {
        const style = own[`border-${side}-style`];

        if (style === undefined || style === "none" || style === "hidden") {
            if (own[`border-${side}-width`] !== undefined) {
                own[`border-${side}-width`] = "0px";
            }
        } else if (own[`border-${side}-width`] === undefined) {
            own[`border-${side}-width`] = "3px";
        }

        if (own[`border-${side}-color`] === undefined && style !== undefined) {
            own[`border-${side}-color`] = color;
        }
    }

    if (own["outline-style"] === undefined || own["outline-style"] === "none") {
        if (own["outline-width"] !== undefined) {
            own["outline-width"] = "0px";
        }
    }

    /* What is out of the flow, the root and the children of a flex container are blocks */
    let display = own.display === undefined ? "inline" : own.display;
    const position = own.position;

    if (display !== "none" && display !== "contents") {
        if (position === "absolute" || position === "fixed") {
            own.float = "none";
        }

        if (flags.root || flags.item || position === "absolute" || position === "fixed"
            || (own.float !== undefined && own.float !== "none")) {
            const block = blockified[display];

            if (block !== undefined) {
                display = block;
            }
        }
    }

    if (display !== "inline") {
        own.display = display;
    }

    /* What the children inherit : the object of the parent when nothing changes for them */
    let inh = context;

    if (inheritedKey !== "" || customKey !== "") {
        const key = inheritedKey + "|" + customKey;

        inh = context.derived.get(key);

        if (inh === undefined) {
            inh = {
                values: inherited, custom: variables, fontSize, color, children: new Map(), derived: new Map(),
                engine
            };
            context.derived.set(key, inh);
        }
    }

    return {
        id: ++styleId, values: own, inh, local, display,
        /* Its children are flex or grid items */
        container: display === "flex" || display === "inline-flex" || display === "grid" || display === "inline-grid",
        lookup, declarations: null
    };
}
/* }}} */

/* {{{ The engine of a document */
const inlineCache = new Map();

function inlineLists(text) {
    let lists = inlineCache.get(text);

    if (lists === undefined) {
        lists = expandDeclarations(styles.parseDeclarations(text));

        if (inlineCache.size >= 3000) {
            inlineCache.clear();
        }

        inlineCache.set(text, lists);
    }

    return lists;
}

const noMatch = [];

/* [name, value, name, value...] : null with a declaration that is important */
function flatDeclarations(declarations) {
    if (declarations === null) {
        return null;
    }

    const flat = [];

    for (let i = 0; i < declarations.length; i++) {
        if (declarations[i].important) {
            return null;
        }

        flat.push(declarations[i].name, declarations[i].value);
    }

    return flat;
}

/*
    The properties whose value can be replaced in a computed style : their computed value depends on nothing
    but the font and the color, and nothing is worked out from it (see the end of computeStyle())
*/
const derivable = new Map();
const underivable = new Set(["display", "position", "float", "outline-style", "outline-width"]);

for (const side of ["top", "right", "bottom", "left"]) {
    underivable.add(`border-${side}-style`).add(`border-${side}-width`).add(`border-${side}-color`);
}

function derivableProperty(name) {
    let property = derivable.get(name);

    if (property === undefined) {
        const found = values.longhands.get(name);

        property = found !== undefined && !found.inherited && !underivable.has(name) && !values.aliases.has(name)
                   && !values.shorthands.has(name) ? found : null;
        derivable.set(name, property);
    }

    return property;
}

/* For each declaration : is it the only one that sets what it sets */
function aloneDeclarations(declarations) {
    const sets = [], counts = new Map();
    let all = false;

    for (let i = 0; i < declarations.length; i++) {
        const name = declarations[i].name;
        const out = [];

        if (name === "all") {
            all = true;
        } else if (name.charCodeAt(0) != 0x2d || name.charCodeAt(1) != 0x2d) {
            const shorthand = values.shorthands.get(values.aliases.get(name) || name);

            if (shorthand !== undefined) {
                out.push(...shorthand.names);
            } else {
                out.push(values.aliases.get(name) || name);
            }
        }

        for (const longhand of out) {
            counts.set(longhand, (counts.get(longhand) || 0) + 1);
        }

        sets.push(out);
    }

    return sets.map((out) => !all && out.length == 1 && counts.get(out[0]) == 1);
}

class StyleEngine {
    constructor(doc) {
        this.doc = doc;
        this.index = null;
        /* Changes with anything a computed style may depend on : what getComputedStyle() remembers is checked with it */
        this.version = 1;
        /* Changes with anything but a style attribute : the rules an element matched are still the ones it matches */
        this.shape = 1;
        this.environment = css.hooks.environment();
        this.root = createRootContext(this);
        this.rootFontSize = 16;
        this.sheets = null;
        this.adopted = [];
        this.ctx = selectors.context(null);
        /* What displays the document : it's told what has to be looked at again */
        this.listener = null;
        /* The elements whose style may have changed : [element, level, element, level...] */
        this.pending = [];
        /* The level each of them is there with : an element isn't queued twice for the same thing */
        this.queued = new Map();
        this.everything = false;
        /* The rules given to the native engine : see buildNative() */
        this.native = null;
        /*
            The tree of nodes that follows the elements : an object that changes when every node has to
            be made again (null until the first rules), and what the nodes are given of the elements
        */
        this.mirror = null;
        this.mirrored = new Set();
        /* The document Stylo styles, with NIDIUM_STYLE_MATCH=stylo */
        this.stylo = null;
        /* "class" or "id" as attributes ([class~=a]) */
        this.mirrorsNames = false;
        this.contents = false;
        this.html = doc[s_IsHTML] === true;
        /* The states that were told and aren't on the nodes yet : [element, name, element, name...] */
        this.stale = [];
    }

    /* {{{ The native engine : its rules, and the nodes of the elements */
    /*
        Gives the rules of the index to a StyleRules. A rule is known there by a number : |entries| has
        the entries of its selectors. The rules it can't have are matched here (|fallback|).
    */
    buildNative(index) {
        const rules = new StyleRules();
        const native = { rules, entries: [], fallback: [], sets: [] };

        for (const item of index.natives) {
            let number = -1;

            if (nativeRule(item.rule)) {
                try {
                    /* The origins, then the layers : what the entries are sorted by first */
                    number = rules.add(item.rule[s_Resolved], item.origin * 0x100000 + item.layer.rank);
                } catch (e) {
                    number = -1;
                }
            }

            if (number < 0) {
                for (const entry of item.entries) {
                    if (entry.complex.pseudoElement === null) {
                        native.fallback.push(entry);
                    }
                }
            } else {
                native.entries[number] = item.entries;
            }
        }

        for (const name of askedStates) {
            rules.defineState(name, (node, argument) => selectors.state(node.data, name, argument));
        }

        this.native = native;

        /* What the nodes need to have for these rules : when it's more than they have, they are made again */
        let more = this.mirror === null;

        for (const name of index.selected) {
            if (!this.mirrored.has(name)) {
                this.mirrored.add(name);
                more = true;
            }
        }

        this.mirrorsNames = this.mirrored.has("class") || this.mirrored.has("id");

        if (index.pseudoFeatures.has("empty") && !this.contents) {
            this.contents = true;
            more = true;
        }

        if (more) {
            this.mirror = {};

            const root = this.doc.documentElement;

            if (root !== null) {
                this.nodesOf(root);
            }
        }
    }

    /* The text of each sheet of the author, in the order of the cascade : for an engine that reads CSS */
    sheetTexts() {
        const texts = [];

        for (const sheet of [...this.documentSheets(), ...this.adopted]) {
            let text = "";

            for (let i = 0; i < sheet.cssRules.length; i++) {
                text += sheet.cssRules[i].cssText + "\n";
            }

            texts.push(text);
        }

        return texts;
    }

    /*
        Stylo : a document of its own with the sheets of this one, and every node made again for it.
        It has the attributes the selectors read, and the style attributes.
    */
    buildStylo(index) {
        const env = this.environment;
        const stylo = new Stylo(env.width || 800, env.height || 600, env.resolution || 1);

        stylo.addSheet(defaultSheetText, true);

        for (const sheet of [...this.documentSheets(), ...this.adopted]) {
            let text = "";

            for (let i = 0; i < sheet.cssRules.length; i++) {
                text += sheet.cssRules[i].cssText + "\n";
            }

            stylo.addSheet(text, false);
        }

        this.stylo = stylo;
        this.mirrored = new Set(index.selected);
        this.mirrored.add("style");
        this.mirrorsNames = this.mirrored.has("class") || this.mirrored.has("id");
        this.contents = true;
        this.mirror = {};

        const root = this.doc.documentElement;

        if (root !== null) {
            stylo.setRoot(this.nodesOf(root));
        }
    }

    /* Stylo has no function to ask : the states of HTML that come from attributes are set when they can change */
    styloStates(element, node) {
        for (const name of styloStates) {
            node.setState(name, selectors.state(element, name));
        }
    }

    /* Once a frame : Stylo styles what changed */
    flushStylo() {
        if (this.stale.length > 0) {
            this.settle();
        }

        this.stylo.flush();

        /* NIDIUM_STYLO_COMPARE=<seconds> : the application ends then, with what was compared written */
        if (styloCompare && this.ending === undefined && Number(process.env.NIDIUM_STYLO_COMPARE) > 1) {
            this.ending = setTimeout(() => {
                try {
                    this.compareStylo();
                } catch (e) {
                    console.log("[stylo] the comparison failed: " + e + "\n" + e.stack);
                }

                process.exit(0);
            }, Number(process.env.NIDIUM_STYLO_COMPARE) * 1000);
        }

        if (styloCompare && !this.comparing) {
            this.comparing = true;
            setTimeout(() => {
                this.comparing = false;
                this.compareStylo();
            }, 300);
        }
    }

    /* What Stylo computed and what was computed here, for a few properties of every element of the document */
    compareStylo() {
        const seen = styloSeen;

        for (let element = this.doc.documentElement; element !== null; element = nextElement(element)) {
            const node = this.nodeOf(element);

            if (node === undefined) {
                continue;
            }

            const here = getComputedStyle(element);

            for (const name of styloProperties) {
                const theirs = node.computed(name);
                const ours = here.getPropertyValue(name);
                const key = element[s_Local] + "|" + getAttr(element, "class") + "|" + name + "|" + ours + "|" + theirs;

                if (theirs === "" || seen.has(key)) {
                    continue;
                }

                seen.add(key);

                const tally = styloTally[name] || (styloTally[name] = { same: 0, other: 0, examples: [] });

                if (sameValue(ours, theirs)) {
                    tally.same++;
                } else {
                    tally.other++;

                    if (tally.examples.length < 4) {
                        tally.examples.push(`<${element[s_Local]} class="${getAttr(element, "class") || ""}"> here ${ours}, Stylo ${theirs}`);
                    }
                }
            }
        }

        let line = "[stylo] distinct (element, value) pairs compared:";

        for (const name of styloProperties) {
            const tally = styloTally[name];

            if (tally !== undefined) {
                line += ` ${name} ${tally.same}/${tally.same + tally.other}`;
            }
        }

        console.log(line);

        for (const name of styloProperties) {
            const tally = styloTally[name];

            if (tally !== undefined && tally.examples.length > 0 && !tally.told) {
                tally.told = true;
                console.log(`[stylo]   ${name}: ${tally.examples.join("; ")}`);
            }
        }
    }

    /* The node of |element| if it has one of the current tree */
    nodeOf(element) {
        return element[s_Mirror] === this.mirror ? element[s_Node] : undefined;
    }

    /*
        Makes the node of |element|, with the ones of what it has, and returns it : a tree of its own
        until it's put somewhere. What already has a node of this tree keeps it, with what is under.
    */
    nodesOf(element) {
        const attrs = element[s_Attrs];
        const token = this.mirror;
        let id = null, classes = null, others = false;

        if (attrs !== null) {
            for (let i = 0; i < attrs.length; i++) {
                const attr = attrs[i];

                if (attr.ns === null) {
                    const name = attr.name;

                    if (name === "class") {
                        classes = attr.value;
                    } else if (name === "id") {
                        id = attr.value;
                    } else {
                        others = true;
                    }
                }
            }
        }

        const ns = element[s_NS];
        const node = this.stylo !== null ? this.stylo.createNode(element[s_Local], id, classes, element)
                                         : new StyleNode(element[s_Local], id, classes, ns === HTML_NS && this.html,
                                                         element);

        element[s_Node] = node;
        element[s_Mirror] = token;

        /* Elements of the same name aren't of the same type when they are from different namespaces */
        if (ns !== HTML_NS) {
            node.namespace = ns === null ? "(none)" : ns;
        }

        const mirrored = this.mirrored;

        if (attrs !== null && (others || this.mirrorsNames) && mirrored.size > 0) {
            for (let i = 0; i < attrs.length; i++) {
                const attr = attrs[i];

                if (attr.ns === null && mirrored.has(attr.local)) {
                    node.setAttribute(attr.local, attr.value);
                }
            }
        }

        if (element[s_Stateful] === true) {
            for (const name of toldStates) {
                this.stale.push(element, name);
            }
        }

        if (this.stylo !== null && styloStateful.has(element[s_Local])) {
            this.styloStates(element, node);
        }

        let child = element[s_First];

        if (child !== null) {
            let content = false;

            do {
                const type = child[s_NodeType];

                if (type === ELEMENT_NODE) {
                    node.appendChild(child[s_Mirror] === token ? child[s_Node] : this.nodesOf(child));
                } else if ((type === 3 || type === 4) && child[s_Data].length > 0) {
                    content = true;
                }

                child = child[s_Next];
            } while (child !== null);

            if (content && this.contents) {
                node.hasContent = true;
            }
        }

        return node;
    }

    /* |node| was put in |parent| : its node goes in the one of its parent, where it is among the elements */
    mirrorInserted(node, parent) {
        const token = this.mirror;

        if (node[s_NodeType] !== ELEMENT_NODE) {
            if (this.contents && parent[s_Mirror] === token) {
                parent[s_Node].hasContent = hasText(parent);
            }

            return;
        }

        if (parent[s_Mirror] !== token) {
            /* A parent that has no node yet gets it with everything it has, this one included */
            if (parent[s_NodeType] === ELEMENT_NODE) {
                this.nodesOf(parent);
            } else if (node[s_Mirror] !== token) {
                /* The root of a tree : of the document, of a fragment */
                this.nodesOf(node);
            }

            if (this.stylo !== null && parent[s_NodeType] === 9) {
                this.stylo.setRoot(node[s_Node]);
            }

            return;
        }

        const over = parent[s_Node];
        const own = node[s_Mirror] === token ? node[s_Node] : this.nodesOf(node);

        /* Before the next element that is already there : the ones that came with it are told after */
        for (let next = node[s_Next]; next !== null; next = next[s_Next]) {
            if (next[s_NodeType] === ELEMENT_NODE && next[s_Mirror] === token) {
                const before = next[s_Node];

                if (this.stylo !== null ? before.isChildOf(over) : before.parent === over) {
                    over.insertBefore(own, before);
                    return;
                }
            }
        }

        over.appendChild(own);
    }

    mirrorRemoved(node, parent) {
        const token = this.mirror;

        if (node[s_NodeType] !== ELEMENT_NODE) {
            if (this.contents && parent[s_Mirror] === token) {
                parent[s_Node].hasContent = hasText(parent);
            }

            return;
        }

        if (node[s_Mirror] === token) {
            node[s_Node].remove();
        }
    }

    mirrorAttribute(element, attr, value) {
        const node = this.nodeOf(element);

        if (node === undefined || attr.ns !== null) {
            return;
        }

        const name = attr.local;

        if (attr.name === "class") {
            node.className = value === null ? "" : value;
        } else if (attr.name === "id") {
            node.id = value === null ? "" : value;
        }

        if (this.mirrored.has(name)) {
            if (value === null) {
                node.removeAttribute(name);
            } else {
                node.setAttribute(name, value);
            }
        }

        if (this.stylo !== null && styloStateful.has(element[s_Local])) {
            this.styloStates(element, node);
        }
    }

    /* The states that were told since the last time : what they are now goes on the nodes */
    settle() {
        const stale = this.stale;

        this.stale = [];

        for (let i = 0; i < stale.length; i += 2) {
            const node = this.nodeOf(stale[i]);

            if (node !== undefined) {
                node.setState(stale[i + 1], selectors.state(stale[i], stale[i + 1]));
            }
        }
    }

    /* The entries |element| matches, asked to the native engine with its node */
    matchNative(element, node) {
        const native = this.native;

        if (this.stale.length > 0) {
            this.settle();
        }

        const signature = native.rules.signature(node);
        let matched = native.sets[signature];

        if (matched === undefined) {
            /* The first element that matches these rules : the entries they stand for, and their key */
            const pairs = native.rules.matched(signature);
            let key = "";

            matched = [];

            for (let i = 0; i < pairs.length; i += 2) {
                const entry = native.entries[pairs[i]][pairs[i + 1]];

                matched.push(entry);
                key += entry.id + ",";
            }

            matched.key = key;
            native.sets[signature] = matched;
        }

        const fallback = native.fallback;

        if (fallback.length == 0) {
            return matched;
        }

        /* The rules that are matched here, among the others */
        let all = null;

        for (let i = 0; i < fallback.length; i++) {
            const entry = fallback[i];

            if (!selectors.matchComplex(element, entry.complex, this.ctx)) {
                continue;
            }

            if (all === null) {
                all = matched.slice();
            }

            const at = all.findIndex((other) => other.group === entry.group);

            if (at < 0) {
                all.push(entry);
            } else if (entry.specificity > all[at].specificity) {
                all[at] = entry;
            }
        }

        return all === null ? matched : all.sort(compareEntries);
    }

    /* "check" : the two ways must give the same entries */
    compare(element, native, script) {
        if (native.length === script.length && native.every((entry, i) => entry === script[i])) {
            return;
        }

        this.mismatches = (this.mismatches || 0) + 1;

        if (this.mismatches <= 40) {
            const text = (list) => list.map((entry) => entry.rule.selectorText).join(" | ");
            let path = "";

            for (let node = element; node !== null && node[s_NodeType] === ELEMENT_NODE; node = node[s_Parent]) {
                path = node[s_Local] + (getAttr(node, "id") ? "#" + getAttr(node, "id") : "")
                       + (getAttr(node, "class") ? "." + getAttr(node, "class").split(/\s+/).join(".") : "")
                       + (path ? " > " + path : "");
            }

            console.log(`[style] MISMATCH ${path}\n    native: ${text(native)}\n    js:     ${text(script)}`);
        }
    }
    /* }}} */

    /* {{{ Sheets */
    /* The sheets of the <style> and <link> elements of the document, in the order of the tree */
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

    ensureIndex() {
        if (this.index !== null) {
            return this.index;
        }

        const index = this.index = new Index();
        const env = this.environment;

        if (defaultSheet === null) {
            defaultSheet = css.parseSheet(defaultSheetText);
        }

        index.addSheet(defaultSheet, UA, index.layers, env);

        for (const sheet of this.documentSheets()) {
            index.addSheet(sheet, AUTHOR, index.layers, env);
        }

        for (const sheet of this.adopted) {
            index.addSheet(sheet, AUTHOR, index.layers, env);
        }

        index.rankLayers();

        if (matching === "stylo") {
            this.buildStylo(index);
        } else if (matching !== "js") {
            this.buildNative(index);
        }

        return index;
    }

    /*
        The window was resized. Only a media query whose result changed, or a length relative to the
        window, makes the styles computed again : otherwise every paragraph would be shaped again
    */
    resized() {
        const env = css.hooks.environment();
        const index = this.index;

        this.environment = env;

        if (values.usage.viewport
            || (index !== null && index.queries.some((query) => css.matchMedia(query.text, env) !== query.matches))) {
            this.reset();
        }
    }

    /* A sheet, the list of sheets or what depends on the size of the window changed : every style is computed again */
    reset() {
        /* Set again by the styles computed after, if one has such a length */
        values.usage.viewport = false;
        this.index = null;
        this.native = null;

        if (this.stylo !== null) {
            /* Its nodes are the ones of a document that isn't used anymore : none until the next one */
            this.stylo = null;
            this.mirror = null;
        }
        this.sheets = null;
        this.version++;
        this.shape++;
        this.root = createRootContext(this);
        this.environment = css.hooks.environment();
        this.invalidateAll();
    }

    invalidateAll() {
        this.version++;
        this.shape++;

        if (!this.everything) {
            this.everything = true;
            this.schedule();
        }
    }

    schedule() {
        if (this.listener !== null) {
            this.listener.stylesChanged();
        }
    }
    /* }}} */

    /* {{{ Matching and computing */
    /* The rules that apply to |element|, from the weakest to the strongest */
    match(element) {
        if (this.native !== null) {
            const node = this.nodeOf(element);

            if (node !== undefined) {
                const matched = this.matchNative(element, node);

                if (matching === "check") {
                    this.compare(element, matched, this.matchScript(element));
                }

                return matched;
            }
        }

        return this.matchScript(element);
    }

    /* The same, matched here */
    matchScript(element) {
        const index = this.index;
        const ctx = this.ctx;
        const isHTML = element[s_NS] === HTML_NS;
        const local = isHTML ? element[s_Local] : element[s_Local].toLowerCase();
        let matched = null;
        let seen = null;

        const add = (list) => {
            for (let i = 0; i < list.length; i++) {
                const entry = list[i];

                if (!selectors.matchComplex(element, entry.complex, ctx)) {
                    continue;
                }

                if (matched === null) {
                    matched = [entry];
                    continue;
                }

                /* A rule with several selectors applies once, with the most specific that matches */
                if (seen === null) {
                    seen = new Map();

                    for (let j = 0; j < matched.length; j++) {
                        seen.set(matched[j].group, j);
                    }
                }

                const at = seen.get(entry.group);

                if (at === undefined) {
                    seen.set(entry.group, matched.length);
                    matched.push(entry);
                } else if (entry.specificity > matched[at].specificity) {
                    matched[at] = entry;
                }
            }
        };

        let list;
        const id = getAttr(element, "id");

        if (id !== null && (list = index.ids.get(id)) !== undefined) {
            add(list);
        }

        const classes = getAttr(element, "class");

        if (classes !== null && classes !== "" && index.classes.size > 0) {
            const names = classesOf(classes);

            for (let i = 0; i < names.length; i++) {
                if ((list = index.classes.get(names[i])) !== undefined) {
                    add(list);
                }
            }
        }

        if ((list = index.tags.get(local)) !== undefined) {
            add(list);
        }

        if (index.universal.length > 0) {
            add(index.universal);
        }

        if (matched === null) {
            return noMatch;
        }

        if (matched.length > 1) {
            matched.sort(compareEntries);
        }

        return matched;
    }

    /* The computed style of |element| given the one of its parent element (null for the root) */
    compute(element, parentStyle) {
        const index = this.ensureIndex();
        const inline = getAttr(element, "style");
        const context = parentStyle === null ? this.root : parentStyle.inh;
        const item = parentStyle !== null && parentStyle.container;
        const root = parentStyle === null;
        const last = element[s_Last];
        let matched, rules;

        if (last !== undefined && last.shape === this.shape) {
            /* Nothing but style attributes changed since its last style : it matches the same rules */
            matched = last.matched;
            rules = last.rules;
        } else {
            matched = this.match(element);
            rules = matched.key;

            if (rules === undefined) {
                rules = "";

                for (let i = 0; i < matched.length; i++) {
                    rules += matched[i].id + ",";
                }
            }

            if (last !== undefined && last.rules === rules) {
                last.shape = this.shape;
            }
        }

        if (last !== undefined && last.shape === this.shape && !root && last.context === context
            && last.item === item && (last.parent === parentStyle || !last.usedParent)) {
            /* The same rules under the same parent : its last style, or this one with what its attribute changes */
            if (last.inline === inline) {
                return last.style;
            }

            const derived = this.derive(element, last, inline);

            if (derived !== null) {
                return derived;
            }
        }

        const inlined = inline !== null && inline !== "";
        let key = rules;

        if (inlined) {
            key += "|" + inline;
        }

        if (item) {
            key += "|item";
        }

        /*
            The styles of the elements that have a style attribute are kept apart, and not for ever : the
            ones of an element that is animated are all different
        */
        let cache = context.children;

        if (inlined) {
            cache = context.inlined;

            if (cache === undefined || cache.size >= 2048) {
                cache = context.inlined = new Map();
            }
        }

        const remember = (style, usedParent) => {
            element[s_Last] = {
                shape: this.shape, matched, rules, context, item, parent: parentStyle, usedParent, inline,
                declarations: inlined ? flatDeclarations(styles.inlineDeclarations(element)) : null,
                alone: null, blocked: undefined, style
            };

            return style;
        };

        let style = cache.get(key);

        if (style !== undefined) {
            return remember(style, false);
        }

        /* A style that takes values of its parent that aren't inherited ("inherit") is the one of this parent only */
        const parentKey = parentStyle === null ? "" : key + "|parent" + parentStyle.id;

        if (parentStyle !== null && (style = cache.get(parentKey)) !== undefined) {
            return remember(style, true);
        }

        /* The declarations in the order of the cascade */
        const lists = [];
        const importantLists = [];
        let uaImportant = null;

        let defaultCount = 0;

        for (let i = 0; i < matched.length; i++) {
            const entry = matched[i];
            const declarations = entry.lists === null ? (entry.lists = index.declarationsOf(entry.rule)) : entry.lists;

            if (declarations.normal.length > 0) {
                lists.push(declarations.normal);

                if (entry.origin === UA) {
                    defaultCount = lists.length;
                }
            }

            if (declarations.important.length > 0) {
                if (entry.origin === UA) {
                    (uaImportant === null ? (uaImportant = []) : uaImportant).push(declarations.important);
                } else {
                    importantLists.push(entry);
                }
            }
        }

        const inlineDeclarations = inline !== null && inline !== "" ? inlineLists(inline) : null;

        if (inlineDeclarations !== null && inlineDeclarations.normal.length > 0) {
            lists.push(inlineDeclarations.normal);
        }

        if (importantLists.length > 0) {
            /* Among the important declarations, the first layers win over the next ones */
            importantLists.sort((a, b) => (a.layer !== b.layer ? b.layer.rank - a.layer.rank : compareEntries(a, b)));

            for (const entry of importantLists) {
                lists.push(entry.lists.important);
            }
        }

        if (inlineDeclarations !== null && inlineDeclarations.important.length > 0) {
            lists.push(inlineDeclarations.important);
        }

        if (uaImportant !== null) {
            lists.push(...uaImportant);
        }

        /* What the default stylesheet alone says of a property, for "revert" */
        const defaults = (name) => {
            for (let i = matched.length - 1; i >= 0; i--) {
                if (matched[i].origin === UA) {
                    const list = matched[i].lists.normal;

                    for (let j = list.length - 2; j >= 0; j -= 2) {
                        if (list[j] === name && typeof list[j + 1] == "string") {
                            return list[j + 1];
                        }
                    }
                }
            }

            return undefined;
        };

        const flags = {
            root, item, parentOwn: parentStyle === null ? null : parentStyle.values, defaults: defaultCount,
            usedParent: false
        };

        style = computeStyle(this, context, lists, flags, defaults);

        if (root) {
            this.rootFontSize = style.inh.fontSize;
        }

        cache.set(flags.usedParent ? parentKey : key, style);

        return remember(style, flags.usedParent);
    }

    /*
        The style of an element whose style attribute alone changed, from its last one (|last|) : when the
        same declarations have other values, for properties that nothing else depends on, the style is the
        last one with these values. It's what an animation does at each frame : nothing is matched,
        parsed nor cascaded again. null when the style has to be computed.

        The new style says what it was made from (|delta| : the style and the names of what differs), for
        what displays the document to do the same. It's kept nowhere else.
    */
    derive(element, last, inline) {
        const before = last.declarations;

        if (before === null || inline === null || inline === "") {
            return null;
        }

        const declarations = styles.inlineDeclarations(element);

        if (declarations === null || declarations.length * 2 !== before.length) {
            return null;
        }

        if (last.blocked === undefined) {
            /* A rule that is important wins over the attribute */
            last.blocked = false;

            for (const entry of last.matched) {
                if (entry.lists === null) {
                    entry.lists = this.index.declarationsOf(entry.rule);
                }

                if (entry.lists.important.length > 0) {
                    last.blocked = true;
                }
            }
        }

        if (last.blocked) {
            return null;
        }

        const base = last.style;
        let own = null, names = null, lengthContext = null;

        for (let i = 0; i < declarations.length; i++) {
            const declaration = declarations[i];
            const name = declaration.name;

            if (declaration.important || name !== before[i * 2]) {
                return null;
            }

            const text = declaration.value;

            if (text === before[i * 2 + 1]) {
                continue;
            }

            const property = derivableProperty(name);

            if (property === null || text.includes("var(") || values.wide.has(text.toLowerCase())) {
                return null;
            }

            if (last.alone === null) {
                last.alone = aloneDeclarations(declarations);
            }

            if (!last.alone[i]) {
                return null;
            }

            if (lengthContext === null) {
                lengthContext = {
                    fontSize: base.inh.fontSize, rootFontSize: this.rootFontSize,
                    viewportWidth: this.environment.width, viewportHeight: this.environment.height, lineHeight: 0
                };
            }

            const computed = computeValue(name, text, property, lengthContext, base.inh.color, last.context.values);

            if (computed === undefined) {
                return null;
            }

            if (computed !== base.values[name]) {
                if (own === null) {
                    own = Object.create(null);
                    names = [];

                    for (const key in base.values) {
                        own[key] = base.values[key];
                    }
                }

                own[name] = computed;
                names.push(name);
            }
        }

        /* Nothing was given up : this is the style of these declarations */
        for (let i = 0; i < declarations.length; i++) {
            before[i * 2 + 1] = declarations[i].value;
        }

        last.inline = inline;

        if (own === null) {
            return base;
        }

        /* The one before isn't kept by the ones that follow it */
        base.delta = undefined;

        return last.style = {
            id: ++styleId, values: own, inh: base.inh, local: base.local, display: base.display,
            container: base.container, lookup: base.lookup, declarations: null, delta: { from: base, names }
        };
    }

    /* The computed style of an element of the document, as up to date as the document is */
    styleOf(element) {
        const cached = element[s_Cached];

        if (cached !== undefined && cached.version === this.version) {
            return cached.style;
        }

        const parent = element[s_Parent];
        const parentStyle = parent !== null && parent[s_NodeType] === ELEMENT_NODE ? this.styleOf(parent) : null;
        const style = this.compute(element, parentStyle);

        element[s_Cached] = { version: this.version, style };

        return style;
    }

    /* The style of a pseudo-element of |element| ("before", "after"...) : null if no rule is about it */
    pseudoStyle(element, name, parentStyle) {
        const index = this.ensureIndex();
        const ctx = { scope: null, anchor: null, pseudoElement: true };
        const matched = [];

        for (const entry of index.pseudoElements) {
            if (entry.complex.pseudoElement === name && selectors.matchComplex(element, entry.complex, ctx)) {
                matched.push(entry);
            }
        }

        if (matched.length == 0) {
            return null;
        }

        matched.sort(compareEntries);

        const lists = [];

        for (const entry of matched) {
            entry.lists = entry.lists || index.declarationsOf(entry.rule);
            lists.push(entry.lists.normal);
        }

        for (const entry of matched) {
            lists.push(entry.lists.important);
        }

        return computeStyle(this, parentStyle.inh, lists, {
            root: false, item: parentStyle.container, parentOwn: parentStyle.values, defaults: 0, usedParent: false
        }, () => undefined);
    }
    /* }}} */

    /* {{{ What changes in the document */
    /*
        The style of |element| may have changed, and at |level| the one of others around it.
        |inline| : only because of its style attribute.
    */
    invalidate(element, level, inline = false) {
        this.version++;

        if (!inline) {
            this.shape++;
        }

        if (passive) {
            /* Who styles knows what to style again */
            return;
        }

        if (this.everything) {
            return;
        }

        if (level >= EVERYTHING) {
            this.invalidateAll();
            return;
        }

        if (level == SIBLINGS) {
            const parent = element[s_Parent];

            if (parent !== null && parent[s_NodeType] === ELEMENT_NODE) {
                element = parent;
            }

            level = SUBTREE;
        }

        /*
            Each child added to an element may ask for all of them to be looked at again
            (":first-child") : once is enough
        */
        const queued = this.queued.get(element);

        if (queued !== undefined && queued >= level) {
            return;
        }

        this.queued.set(element, level);

        if (this.pending.length == 0) {
            this.schedule();
        }

        this.pending.push(element, level);
    }

    /* What is queued, for who looks at it : nothing is after */
    take() {
        if (matching === "stylo") {
            /* Its document is made with the index, which the first frame hasn't asked for yet */
            this.ensureIndex();
            this.flushStylo();
        }

        const pending = this.pending;

        this.pending = [];
        this.queued.clear();

        return pending;
    }

    attribute(element, attr, oldValue, value) {
        if (this.mirror !== null) {
            this.mirrorAttribute(element, attr, value);
        }

        if (this.listener !== null) {
            this.listener.attribute(element, attr, oldValue, value);
        }

        if (attr.ns !== null) {
            return;
        }

        const name = attr.local;
        const local = element[s_Local];

        if ((local === "style" || local === "link") && element[s_NS] === HTML_NS) {
            /* "media", "href", "rel", "disabled"... */
            element[s_SheetOf] = undefined;
            this.reset();
            return;
        }

        const index = this.index;

        if (index === null || passive) {
            /* Nothing was computed with the current sheets yet */
            this.version++;
            this.shape++;
            return;
        }

        let level = 0;

        if (name === "style") {
            level = SELF;
        } else if (name === "class") {
            const before = oldValue === null ? noMatch : classesOf(oldValue);
            const after = value === null ? noMatch : classesOf(value);

            for (const token of before) {
                if (!after.includes(token)) {
                    level = Math.max(level, index.classFeatures.get(token) || 0);
                }
            }

            for (const token of after) {
                if (!before.includes(token)) {
                    level = Math.max(level, index.classFeatures.get(token) || 0);
                }
            }
        } else if (name === "id") {
            level = Math.max(oldValue === null ? 0 : index.idFeatures.get(oldValue) || 0,
                             value === null ? 0 : index.idFeatures.get(value) || 0);
        }

        const selected = index.attributeFeatures.get(name) || 0;

        level = Math.max(level, selected);

        if (level > 0) {
            this.invalidate(element, level, name === "style" && selected === 0);
        } else {
            this.version++;
        }
    }

    inserted(node, parent) {
        if (this.mirror !== null) {
            this.mirrorInserted(node, parent);
        }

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
        if (this.mirror !== null) {
            this.mirrorRemoved(node, parent);
        }

        if (this.listener !== null) {
            this.listener.removed(node, parent);
        }

        this.treeChanged(node, parent);
    }

    treeChanged(node, parent) {
        this.version++;

        if (node[s_NodeType] !== ELEMENT_NODE) {
            if (parent[s_NodeType] === ELEMENT_NODE && parent[s_Local] === "style" && parent[s_NS] === HTML_NS) {
                parent[s_SheetOf] = undefined;
                this.reset();
            } else if (this.index !== null && this.index.pseudoFeatures.has("empty")
                       && parent[s_NodeType] === ELEMENT_NODE) {
                this.invalidate(parent, SUBTREE);
            }

            return;
        }

        /* Where an element is tells what it matches : a text doesn't (":empty" is asked above) */
        this.shape++;

        if (hasSheet(node)) {
            this.reset();
            return;
        }

        const index = this.index;

        if (passive) {
            return;
        }

        /* What depends on the place among the siblings : all of them are looked at again */
        if (index !== null && (index.structural || index.siblings) && parent[s_NodeType] === ELEMENT_NODE) {
            this.invalidate(parent, index.pseudoFeatures.get("has") ? EVERYTHING : SUBTREE);
        } else if (index !== null && index.pseudoFeatures.has("has")) {
            this.invalidateAll();
        }
    }

    text(node) {
        if (this.listener !== null) {
            this.listener.text(node);
        }

        const parent = node[s_Parent];

        if (this.contents && parent !== null && parent[s_NodeType] === ELEMENT_NODE) {
            const over = this.nodeOf(parent);

            if (over !== undefined) {
                over.hasContent = hasText(parent);
            }
        }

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

        this.state(element, "checked");
        this.state(element, "placeholder-shown");
        this.state(element, "indeterminate");
    }

    /* A <video> has another picture, of the same size */
    frame(element) {
        if (this.listener !== null && this.listener.frame !== undefined) {
            this.listener.frame(element);
        }
    }

    /* A state the selectors can ask about changed for |element| : "hover", "focus", "checked"... */
    state(element, pseudo) {
        if (passive) {
            if (this.listener !== null) {
                this.listener.state(element, pseudo);
            }

            this.version++;
            this.shape++;
            return;
        }

        if (toldStates.includes(pseudo) || (this.stylo !== null && pseudo === "checked")) {
            element[s_Stateful] = true;

            if (this.mirror !== null) {
                this.stale.push(element, pseudo);
            }
        }

        const index = this.index;

        if (index === null) {
            this.version++;
            this.shape++;
            return;
        }

        const level = index.pseudoFeatures.get(pseudo);

        if (level !== undefined) {
            this.invalidate(element, level);
        }
    }
    /* }}} */
}

const engines = new Set();

/* Is |node|, or something in it, an element that brings a sheet */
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

function engineOf(doc) {
    let engine = doc[s_Engine];

    if (engine === undefined) {
        engine = doc[s_Engine] = new StyleEngine(doc);
        engines.add(new WeakRef(engine));

        if (doc[s_Observer] === null || doc[s_Observer] === undefined) {
            doc[s_Observer] = engine;
        }
    }

    return engine;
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
                                                    () => engineOf(doc).documentSheets());
        }

        return list;
    },
    enumerable: true, configurable: true
});

Object.defineProperty(documents.Document.prototype, "adoptedStyleSheets", {
    get() {
        const engine = engineOf(this);
        let list = this[s_Adopted];

        if (list === undefined) {
            /* An array whose changes are seen */
            list = this[s_Adopted] = new Proxy(engine.adopted, {
                set(target, key, value) {
                    if (key !== "length" && !(value instanceof css.interfaces.CSSStyleSheet)) {
                        throw new TypeError("Not a CSSStyleSheet");
                    }

                    target[key] = value;
                    engine.reset();

                    return true;
                },
                deleteProperty(target, key) {
                    delete target[key];
                    engine.reset();

                    return true;
                }
            });
        }

        return list;
    },
    set(sheets) {
        const engine = engineOf(this);
        const list = Array.from(sheets);

        for (const sheet of list) {
            if (!(sheet instanceof css.interfaces.CSSStyleSheet)) {
                throw new TypeError("Not a CSSStyleSheet");
            }
        }

        engine.adopted.length = 0;
        engine.adopted.push(...list);
        engine.reset();
    },
    enumerable: true, configurable: true
});

/* A sheet changed : the documents that use it compute their styles again */

css.hooks.changed = (sheet) => {
    for (const ref of engines) {
        const engine = ref.deref();

        if (engine === undefined) {
            engines.delete(ref);
        } else if (engine.index !== null || engine.listener !== null) {
            engine.reset();
        }
    }
};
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

/* What |resolve| is asked for : the properties whose value getComputedStyle() gives after the layout */
let resolver = null;

/*
    Who answers getComputedStyle() when the styles aren't computed here : (element, name, pseudo) gives
    the computed value of a longhand or of a custom property, "" for one it doesn't have. |pseudo| : of
    a pseudo-element of the element ("before"), null for the element.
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

    const current = () => {
        const doc = element[s_Doc];

        /* An element that isn't in a document has no style */
        if (!element.isConnected || doc[s_NodeType] !== 9) {
            return null;
        }

        const engine = engineOf(doc);
        const style = engine.styleOf(element);

        if (pseudoName === null) {
            return style;
        }

        /* A pseudo-element no rule is about only has what it inherits */
        return engine.pseudoStyle(element, pseudoName, style) || emptyChild(engine, style);
    };

    const lookup = (name) => {
        if (computedBy !== null) {
            /* Who styles the document answers (NIDIUM_DISPLAY=stylo) : nothing is computed here */
            if (!element.isConnected) {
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

                /* A property it doesn't have */
                const property = values.longhands.get(longhand);

                return property === undefined ? "" : property.initial;
            };

            name = values.aliases.get(name) || name;

            return values.shorthands.has(name) ? values.serializeShorthand(name, asked) : asked(name);
        }

        const style = current();

        if (style === null) {
            return "";
        }

        if (name.charCodeAt(0) == 0x2d && name.charCodeAt(1) == 0x2d) {
            const value = style.lookup(name);

            return value === undefined || value === null ? "" : value;
        }

        name = values.aliases.get(name) || name;

        if (values.shorthands.has(name)) {
            return values.serializeShorthand(name, (longhand) => resolved(element, style, longhand, pseudoName));
        }

        return resolved(element, style, name, pseudoName);
    };

    return styles.createComputedStyle(lookup, computedNames);
}

/* The style of something in an element that no rule is about : only what it inherits */
function emptyChild(engine, style) {
    let child = style.inh.children.get("");

    if (child === undefined) {
        child = computeStyle(engine, style.inh, [], {
            root: false, item: style.container, parentOwn: style.values, defaults: 0, usedParent: false
        }, () => undefined);
        style.inh.children.set("", child);
    }

    return child;
}

function resolved(element, style, name, pseudoName) {
    const value = valueOf(style, name);

    if (resolver !== null && pseudoName === null) {
        const used = resolver(element, style, name, value);

        if (used !== undefined) {
            return used;
        }
    }

    return value;
}
/* }}} */

function setResolver(fn) {
        resolver = fn;
    }

export { passive, setComputed, defaultSheetText, StyleEngine, engineOf, getComputedStyle, valueOf, sheetOf, computedNames, setResolver, SELF, SUBTREE,
    SIBLINGS, EVERYTHING };
