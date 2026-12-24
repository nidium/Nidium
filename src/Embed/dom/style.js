/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    CSSStyleDeclaration (https://drafts.csswg.org/cssom) : a list of
    declarations, the "style" attribute of an element when it has an owner.
    The declarations are kept as they are written : what they mean (the
    shorthands, the values) is the business of what computes the styles,
    which is asked for the value of a property that isn't declared under
    its name (DisplayTree.declared()).
*/

import DOMException from "./DOMException.js";
import * as tree from "./tree.js";

const { getAttr, setAttr } = tree.internals;

const s_Owner = Symbol("owner");
const s_Declarations = Symbol("declarations");
const s_Seen = Symbol("attribute");
const s_Style = Symbol("style");
/* Called when the declarations of a style that isn't the one of an element change (the one of a rule) */
/* The style getComputedStyle() returns : a function that gives the value of a property, and the names it lists */
const s_Lookup = Symbol("lookup");
const s_Names = Symbol("names");

/* What Animate() looks at (blocks.js), when it has something to : called before a property of the style of an element is set */
const hooks = { write: null };

/* {{{ The properties of CSS that have an accessor */
const properties = `
accent-color align-content align-items align-self all animation animation-composition animation-delay
animation-direction animation-duration animation-fill-mode animation-iteration-count animation-name
animation-play-state animation-timing-function app-region appearance aspect-ratio backdrop-filter backface-visibility
background background-attachment background-blend-mode background-clip background-color background-image
background-origin background-position background-position-x background-position-y background-repeat
background-size block-size border border-block border-block-color border-block-end border-block-end-color
border-block-end-style border-block-end-width border-block-start border-block-start-color border-block-start-style
border-block-start-width border-block-style border-block-width border-bottom border-bottom-color
border-bottom-left-radius border-bottom-right-radius border-bottom-style border-bottom-width border-collapse
border-color border-end-end-radius border-end-start-radius border-image border-image-outset border-image-repeat
border-image-slice border-image-source border-image-width border-inline border-inline-color border-inline-end
border-inline-end-color border-inline-end-style border-inline-end-width border-inline-start
border-inline-start-color border-inline-start-style border-inline-start-width border-inline-style
border-inline-width border-left border-left-color border-left-style border-left-width border-radius border-right
border-right-color border-right-style border-right-width border-spacing border-start-end-radius
border-start-start-radius border-style border-top border-top-color border-top-left-radius border-top-right-radius
border-top-style border-top-width border-width bottom box-decoration-break box-shadow box-sizing break-after
break-before break-inside caption-side caret-color clear clip clip-path color color-scheme column-count
column-fill column-gap column-rule column-rule-color column-rule-style column-rule-width column-span column-width
columns contain container container-name container-type content content-visibility counter-increment
counter-reset counter-set cursor direction display empty-cells fill fill-opacity fill-rule filter flex flex-basis
flex-direction flex-flow flex-grow flex-shrink flex-wrap float font font-family font-feature-settings font-kerning
font-optical-sizing font-size font-size-adjust font-stretch font-style font-synthesis font-variant
font-variant-caps font-variant-ligatures font-variant-numeric font-variation-settings font-weight gap grid
grid-area grid-auto-columns grid-auto-flow grid-auto-rows grid-column grid-column-end grid-column-gap
grid-column-start grid-gap grid-row grid-row-end grid-row-gap grid-row-start grid-template grid-template-areas
grid-template-columns grid-template-rows height hyphens image-rendering inline-size inset inset-block
inset-block-end inset-block-start inset-inline inset-inline-end inset-inline-start isolation justify-content
justify-items justify-self left letter-spacing line-break line-clamp line-height list-style list-style-image
list-style-position list-style-type margin margin-block margin-block-end margin-block-start margin-bottom
margin-inline margin-inline-end margin-inline-start margin-left margin-right margin-top mask mask-image
mask-position mask-repeat mask-size max-block-size max-height max-inline-size max-width min-block-size min-height
min-inline-size min-width mix-blend-mode object-fit object-position offset opacity order orphans outline
outline-color outline-offset outline-style outline-width overflow overflow-anchor overflow-wrap overflow-x
overflow-y overscroll-behavior overscroll-behavior-x overscroll-behavior-y padding padding-block
padding-block-end padding-block-start padding-bottom padding-inline padding-inline-end padding-inline-start
padding-left padding-right padding-top page-break-after page-break-before page-break-inside paint-order
perspective perspective-origin place-content place-items place-self pointer-events position quotes resize right
rotate row-gap scale scroll-behavior scroll-margin scroll-padding scroll-snap-align scroll-snap-type
scrollbar-color scrollbar-gutter scrollbar-width shape-outside stroke stroke-dasharray stroke-dashoffset
stroke-linecap stroke-linejoin stroke-miterlimit stroke-opacity stroke-width tab-size table-layout text-align
text-align-last text-decoration text-decoration-color text-decoration-line text-decoration-style
text-decoration-thickness text-indent text-overflow text-rendering text-shadow text-transform
text-underline-offset top touch-action transform transform-box transform-origin transform-style transition
transition-behavior transition-delay transition-duration transition-property transition-timing-function
translate unicode-bidi user-select vertical-align view-transition-name visibility white-space widows width
will-change word-break word-spacing word-wrap writing-mode z-index zoom
-webkit-app-region -webkit-appearance -webkit-background-clip -webkit-box-orient -webkit-font-smoothing -webkit-line-clamp
-webkit-mask -webkit-mask-image -webkit-overflow-scrolling -webkit-tap-highlight-color -webkit-text-fill-color
-webkit-text-size-adjust -webkit-text-stroke -webkit-user-select -webkit-transform -webkit-transition
-webkit-animation -webkit-filter -webkit-backdrop-filter -moz-appearance -moz-osx-font-smoothing -moz-user-select
`.trim().split(/\s+/);

const supported = new Set(properties);
/* }}} */

/* {{{ Reading and writing declarations */
/* Splits "a: b; c: d !important" at the semicolons that aren't in a string, a block or a comment */
function parseDeclarations(text) {
    const declarations = [];
    const length = text.length;
    let start = 0, depth = 0, colon = -1, i = 0;

    const push = (end) => {
        if (colon == -1) {
            return;
        }

        let name = text.substring(start, colon).trim();
        let value = text.substring(colon + 1, end).trim();
        let important = false;

        if (name === "" || value === "" || !/^(--|-?[_a-zA-Z\u0080-￿])[\w\-\u0080-￿]*$/.test(name)) {
            return;
        }

        const bang = /!\s*important$/i.exec(value);

        if (bang !== null) {
            important = true;
            value = value.substring(0, bang.index).trim();

            if (value === "") {
                return;
            }
        }

        if (!name.startsWith("--")) {
            name = name.toLowerCase();
        }

        /* One that isn't important doesn't replace one that is, nor a part of it */
        if (important || !declarations.some((known) => known.important && (known.name === name
            || (Object.hasOwn(longhands, known.name) && longhands[known.name].test(name))))) {
            set(declarations, name, value, important);
        }
    };

    while (i < length) {
        const c = text.charCodeAt(i);

        if (c == 0x5c) {
            /* An escaped character */
            i += 2;
            continue;
        }

        if (c == 0x22 || c == 0x27) {
            /* A string, up to its quote */
            i++;

            while (i < length && text.charCodeAt(i) != c) {
                i += text.charCodeAt(i) == 0x5c ? 2 : 1;
            }
        } else if (c == 0x2f && text.charCodeAt(i + 1) == 0x2a) {
            /* A comment, replaced by spaces */
            const end = text.indexOf("*/", i + 2);
            const stop = end == -1 ? length : end + 2;

            text = text.substring(0, i) + " ".repeat(stop - i) + text.substring(stop);
            i = stop;
            continue;
        } else if (c == 0x28 || c == 0x5b || c == 0x7b) {
            depth++;
        } else if (c == 0x29 || c == 0x5d || c == 0x7d) {
            if (depth > 0) {
                depth--;
            }
        } else if (c == 0x3a && colon == -1 && depth == 0) {
            colon = i;
        } else if (c == 0x3b && depth == 0) {
            push(i);
            start = i + 1;
            colon = -1;
        }

        i++;
    }

    push(length);

    return declarations;
}

function find(declarations, name) {
    for (let i = 0; i < declarations.length; i++) {
        if (declarations[i].name === name) {
            return i;
        }
    }

    return -1;
}

/* One is a part of the other, as far as their names say : "margin" and "margin-top" */
function related(a, b) {
    return a.length > b.length ? a.charCodeAt(b.length) == 0x2d && a.startsWith(b)
                               : b.charCodeAt(a.length) == 0x2d && b.startsWith(a);
}

/* The longhands of a shorthand that is removed */
const sidesOf = "-(top|right|bottom|left)$";
const longhands = {
    margin: new RegExp(`^margin${sidesOf}`), padding: new RegExp(`^padding${sidesOf}`),
    inset: /^(top|right|bottom|left)$/, gap: /^(row|column)-gap$/, overflow: /^overflow-[xy]$/,
    background: /^background-(color|image|position(-[xy])?|size|repeat|origin|clip|attachment)$/,
    border: /^border-((top|right|bottom|left)(-(width|style|color))?|width|style|color)$/,
    "border-top": /^border-top-(width|style|color)$/, "border-right": /^border-right-(width|style|color)$/,
    "border-bottom": /^border-bottom-(width|style|color)$/, "border-left": /^border-left-(width|style|color)$/,
    "border-width": /^border-(top|right|bottom|left)-width$/, "border-style": /^border-(top|right|bottom|left)-style$/,
    "border-color": /^border-(top|right|bottom|left)-color$/,
    "border-radius": /^border-(top|bottom)-(left|right)-radius$/,
    outline: /^outline-(width|style|color)$/, flex: /^flex-(grow|shrink|basis)$/, "flex-flow": /^flex-(direction|wrap)$/,
    font: /^(font-(family|size|weight|style|stretch|variant)|line-height)$/,
    "text-decoration": /^text-decoration-(line|style|color|thickness)$/
};

/* Returns false when nothing changed */
function set(declarations, name, value, important) {
    const parts = Object.hasOwn(longhands, name) ? longhands[name] : null;

    if (parts !== null) {
        /* It says what its longhands said, but for the ones that are important when it isn't */
        for (let i = declarations.length - 1; i >= 0; i--) {
            if ((important || !declarations[i].important) && parts.test(declarations[i].name)) {
                declarations.splice(i, 1);
            }
        }
    }

    const index = find(declarations, name);

    if (index == -1) {
        declarations.push({ name, value, important });

        return true;
    }

    const declaration = declarations[index];

    /* One that follows would still win over it : it goes last */
    for (let i = index + 1; i < declarations.length; i++) {
        if (related(declarations[i].name, name)) {
            declarations.splice(index, 1);
            declarations.push({ name, value, important });

            return true;
        }
    }

    if (declaration.value === value && declaration.important === important) {
        return false;
    }

    declaration.value = value;
    declaration.important = important;

    return true;
}

function serialize(declarations) {
    let text = "";

    for (let i = 0; i < declarations.length; i++) {
        const declaration = declarations[i];

        text += (i ? " " : "") + declaration.name + ": " + declaration.value
              + (declaration.important ? " !important;" : ";");
    }

    return text;
}

/* The declarations of a style : the ones of the attribute, for the style of an element */
function declarationsOf(style) {
    const owner = style[s_Owner];

    if (owner !== null) {
        const attribute = getAttr(owner, "style");

        if (attribute !== style[s_Seen]) {
            style[s_Declarations] = attribute === null ? [] : parseDeclarations(attribute);
            style[s_Seen] = attribute;
        }
    }

    return style[s_Declarations];
}

function changed(style) {
    const owner = style[s_Owner];

    if (owner !== null) {
        const text = serialize(style[s_Declarations]);

        style[s_Seen] = text;
        setAttr(owner, "style", text);
    }
}

function writable(style) {
    if (style[s_Lookup] !== null) {
        throw new DOMException("A computed style can't be changed", "NoModificationAllowedError");
    }
}

/*
    The value of a property that isn't declared under its name : a longhand
    set by a shorthand ("margin-top" of "margin: 1px"), or a shorthand when
    all its longhands are set. Nidium knows what the declarations mean.
*/
function derivedValue(declarations, name) {
    if (declarations.length == 0 || typeof DisplayTree != "function") {
        return "";
    }

    return DisplayTree.declared(serialize(declarations), name);
}

function propertyName(name) {
    name = `${name}`;

    return name.startsWith("--") ? name : name.toLowerCase();
}
/* }}} */

class CSSStyleDeclaration {
    constructor() {
        throw new TypeError("Illegal constructor");
    }

    get cssText() {
        return serialize(declarationsOf(this));
    }

    set cssText(value) {
        writable(this);

        const declarations = parseDeclarations(`${value}`);

        if (hooks.write !== null && this[s_Owner] !== null) {
            const before = declarationsOf(this);
            const differs = (list, one) => !list.some((other) => other.name === one.name && other.value === one.value);

            for (const { name } of [...before.filter((one) => differs(declarations, one)),
                                    ...declarations.filter((one) => differs(before, one))]) {
                hooks.write(this[s_Owner], name, true);
            }
        }

        this[s_Declarations] = declarations;
        changed(this);
    }

    get length() {
        return this[s_Lookup] !== null ? this[s_Names].length : declarationsOf(this).length;
    }

    item(index) {
        index >>>= 0;

        if (this[s_Lookup] !== null) {
            return index < this[s_Names].length ? this[s_Names][index] : "";
        }

        const declarations = declarationsOf(this);

        return index < declarations.length ? declarations[index].name : "";
    }

    getPropertyValue(name) {
        name = propertyName(name);

        if (this[s_Lookup] !== null) {
            return this[s_Lookup](name);
        }

        const declarations = declarationsOf(this);
        const index = find(declarations, name);

        return index == -1 ? derivedValue(declarations, name) : declarations[index].value;
    }

    getPropertyPriority(name) {
        const declarations = declarationsOf(this);
        const index = find(declarations, propertyName(name));

        return index != -1 && declarations[index].important ? "important" : "";
    }

    setProperty(name, value, priority = "") {
        writable(this);
        name = propertyName(name);
        value = value === null ? "" : `${value}`.trim();
        priority = priority === null ? "" : `${priority}`.toLowerCase();

        if (!name.startsWith("--") && !supported.has(name)) {
            return;
        }

        if (value === "") {
            this.removeProperty(name);
            return;
        }

        if (priority !== "" && priority !== "important") {
            return;
        }

        /* What couldn't be written in a style attribute can't be set either */
        if (/!\s*important$/i.test(value) || parseDeclarations(`${name}: ${value}`).length != 1) {
            return;
        }

        if (hooks.write !== null && this[s_Owner] !== null) {
            const declarations = declarationsOf(this), index = find(declarations, name);

            hooks.write(this[s_Owner], name, index == -1 || declarations[index].value !== value);
        }

        if (set(declarationsOf(this), name, value, priority === "important")) {
            changed(this);
        }
    }

    removeProperty(name) {
        writable(this);

        const declarations = declarationsOf(this);

        name = propertyName(name);

        const parts = Object.hasOwn(longhands, name) ? longhands[name] : null;
        let value = "", removed = false;

        if (hooks.write !== null && this[s_Owner] !== null) {
            hooks.write(this[s_Owner], name, find(declarations, name) != -1
                        || (parts !== null && declarations.some((one) => parts.test(one.name))));
        }

        /* A shorthand goes with the longhands that were set apart */
        for (let i = declarations.length - 1; i >= 0; i--) {
            const own = declarations[i].name;

            if (own === name || (parts !== null && parts.test(own))) {
                value = own === name ? declarations[i].value : value;
                declarations.splice(i, 1);
                removed = true;
            }
        }

        if (removed) {
            changed(this);
        }

        return value;
    }

    get parentRule() {
        return null;
    }

    get cssFloat() {
        return this.getPropertyValue("float");
    }

    set cssFloat(value) {
        this.setProperty("float", value);
    }
}

for (const key of Object.getOwnPropertyNames(CSSStyleDeclaration.prototype)) {
    if (key != "constructor") {
        Object.defineProperty(CSSStyleDeclaration.prototype, key, { enumerable: true });
    }
}

Object.defineProperty(CSSStyleDeclaration.prototype, Symbol.toStringTag, {
    value: "CSSStyleDeclaration", configurable: true
});

/* "background-color", "backgroundColor", and "webkitTransform" with "WebkitTransform" for the prefixed ones */
for (const property of properties) {
    const descriptor = {
        get() {
            return this.getPropertyValue(property);
        },
        set(value) {
            this.setProperty(property, value);
        },
        enumerable: true, configurable: true
    };

    const camel = property.replace(/-([a-z])/g, (match, c) => c.toUpperCase());

    if (property.includes("-")) {
        Object.defineProperty(CSSStyleDeclaration.prototype, property, descriptor);
    }

    if (property.startsWith("-")) {
        Object.defineProperty(CSSStyleDeclaration.prototype, camel, descriptor);
        Object.defineProperty(CSSStyleDeclaration.prototype, camel[0].toLowerCase() + camel.substring(1), descriptor);
    } else {
        Object.defineProperty(CSSStyleDeclaration.prototype, camel, descriptor);
    }
}

function createStyle(owner) {
    const style = Object.create(CSSStyleDeclaration.prototype);

    style[s_Owner] = owner;
    style[s_Declarations] = [];
    style[s_Seen] = null;
    style[s_Lookup] = null;
    style[s_Names] = null;

    return style;
}

/* What getComputedStyle() returns : |lookup| gives the value of a property when it's asked */
function createComputedStyle(lookup, names) {
    const style = createStyle(null);

    style[s_Lookup] = lookup;
    style[s_Names] = names;

    return style;
}

/* The "style" property of the elements that have one */
function inlineStyle(cls) {
    Object.defineProperty(cls.prototype, "style", {
        get() {
            let style = this[s_Style];

            if (style === undefined || style === null) {
                style = this[s_Style] = createStyle(this);
            }

            return style;
        },
        set(value) {
            this.style.cssText = value;
        },
        enumerable: true, configurable: true
    });
}

const symbols = { s_Style, s_Declarations };

export { CSSStyleDeclaration, inlineStyle, supported, createComputedStyle, symbols, hooks };
