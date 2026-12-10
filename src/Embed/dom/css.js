/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    Stylesheets (https://drafts.csswg.org/cssom, css-syntax, css-nesting,
    css-conditional, mediaqueries) : the parser of rules, the objects
    scripts see (CSSStyleSheet, CSSStyleRule...), media queries and
    @supports conditions. What the rules do to the elements is in cascade.js.
*/

const DOMException = require("./DOMException.js");
const { EventTarget, Event, finishInterface } = require("./events.js");
const selectors = require("./selectors.js");
const styles = require("./style.js");
const values = require("./cssvalues.js");

const s_Rules = Symbol("rules");
const s_List = Symbol("list");
const s_Items = Symbol("items");
const s_Sheet = Symbol("sheet");
const s_Parent = Symbol("parentRule");
const s_Selector = Symbol("selector");
const s_Resolved = Symbol("resolvedSelector");
const s_Parsed = Symbol("parsedSelector");
const s_Style = Symbol("style");
const s_Condition = Symbol("condition");
const s_Name = Symbol("name");
const s_Text = Symbol("text");
const s_Owner = Symbol("ownerNode");
const s_Disabled = Symbol("disabled");
const s_Media = Symbol("media");
const s_Base = Symbol("baseURL");
const s_Imported = Symbol("importedSheet");
const s_Query = Symbol("query");
const s_Matches = Symbol("matches");

/*
    What the module asks to what uses it : |changed| is called when a sheet
    or one of its rules changes, |read| gives the text of an imported sheet
    (null if it can't), |environment| what media queries are evaluated with
*/
const hooks = {
    changed(sheet) {},
    read(url) {
        return null;
    },
    environment() {
        return { width: 0, height: 0, resolution: 1, dark: false };
    }
};

/* {{{ Lists scripts read by index */
function toIndex(key) {
    const code = key.charCodeAt(0);

    if (!(code >= 48 && code <= 57) || (code == 48 && key.length > 1)) {
        return -1;
    }

    const index = Number(key);

    return Number.isInteger(index) ? index : -1;
}

const listHandler = {
    get(target, key) {
        if (typeof key == "string") {
            const index = toIndex(key);

            if (index != -1) {
                return target[s_Items]()[index];
            }
        }

        return Reflect.get(target, key, target);
    },

    has(target, key) {
        if (typeof key == "string") {
            const index = toIndex(key);

            if (index != -1) {
                return index < target[s_Items]().length;
            }
        }

        return Reflect.has(target, key);
    },

    ownKeys(target) {
        return target[s_Items]().map((item, index) => String(index)).concat(Reflect.ownKeys(target));
    },

    getOwnPropertyDescriptor(target, key) {
        if (typeof key == "string") {
            const index = toIndex(key);

            if (index != -1) {
                const items = target[s_Items]();

                return index < items.length
                    ? { value: items[index], writable: false, enumerable: true, configurable: true } : undefined;
            }
        }

        return Reflect.getOwnPropertyDescriptor(target, key);
    }
};

/* An object of |cls| whose indexes read the array |items()| returns */
function createList(cls, items) {
    const target = Object.create(cls.prototype);

    target[s_Items] = items;

    return new Proxy(target, listHandler);
}

function listClass(name) {
    const cls = {
        [name]: class {
            constructor() {
                throw new TypeError("Illegal constructor");
            }

            get length() {
                return this[s_Items]().length;
            }

            item(index) {
                const items = this[s_Items]();

                index >>>= 0;

                return index < items.length ? items[index] : null;
            }

            [Symbol.iterator]() {
                return this[s_Items]()[Symbol.iterator]();
            }
        }
    }[name];

    return cls;
}

const CSSRuleList = listClass("CSSRuleList");
const StyleSheetList = listClass("StyleSheetList");
/* }}} */

/* {{{ Media queries */
const mediaContext = { fontSize: 16, rootFontSize: 16, viewportWidth: 0, viewportHeight: 0, lineHeight: 0 };

/* A value of a media feature as a number : px for lengths, dppx for resolutions, a quotient for ratios */
function mediaValue(text) {
    text = text.trim().toLowerCase();

    const ratio = /^([\d.]+)\s*\/\s*([\d.]+)$/.exec(text);

    if (ratio !== null) {
        return Number(ratio[1]) / Number(ratio[2]);
    }

    const match = /^([-+]?(?:\d+\.?\d*|\.\d+)(?:e[-+]?\d+)?)([a-z]*)$/.exec(text);

    if (match === null) {
        const computed = values.calc(text, mediaContext);

        return computed === null ? NaN : computed.px;
    }

    const number = Number(match[1]);

    switch (match[2]) {
        case "": return number;
        case "dppx": case "x": return number;
        case "dpi": return number / 96;
        case "dpcm": return number * 2.54 / 96;
        default: return number * values.unitToPx(match[2], mediaContext);
    }
}

function featureNumber(name, env) {
    switch (name) {
        case "width": case "device-width": return env.width;
        case "height": case "device-height": return env.height;
        case "aspect-ratio": case "device-aspect-ratio": return env.height > 0 ? env.width / env.height : 0;
        case "resolution": case "-webkit-device-pixel-ratio": return env.resolution;
        case "color": return 8;
        case "color-index": case "monochrome": return 0;
        default: return NaN;
    }
}

function featureKeyword(name, env) {
    switch (name) {
        case "orientation": return env.height >= env.width ? "portrait" : "landscape";
        case "prefers-color-scheme": return env.dark ? "dark" : "light";
        case "prefers-reduced-motion": case "prefers-contrast": case "prefers-reduced-transparency":
        case "prefers-reduced-data":
            return "no-preference";
        case "hover": case "any-hover": return "hover";
        case "pointer": case "any-pointer": return "fine";
        case "display-mode": return "standalone";
        case "forced-colors": case "inverted-colors": return "none";
        case "scripting": return "enabled";
        case "update": return "fast";
        case "overflow-block": case "overflow-inline": return "scroll";
        case "color-gamut": return "srgb";
        case "dynamic-range": case "video-dynamic-range": return "standard";
        default: return null;
    }
}

function compare(left, operator, right) {
    switch (operator) {
        case "<": return left < right;
        case "<=": return left <= right;
        case ">": return left > right;
        case ">=": return left >= right;
        default: return left == right;
    }
}

/* "(...)" without its parentheses : a feature alone, "name: value" or a range ("400px <= width < 800px") */
function mediaFeature(text, env) {
    text = text.trim().toLowerCase();

    const range = /^(.*?)\s*(<=|>=|<|>|=)\s*(.*?)(?:\s*(<=|>=|<|>)\s*(.*))?$/.exec(text);

    if (range !== null && !text.includes(":")) {
        let number = featureNumber(range[1].trim(), env);

        if (!isNaN(number)) {
            /* "width >= 600px" */
            return range[4] === undefined && compare(number, range[2], mediaValue(range[3]));
        }

        number = featureNumber(range[3].trim(), env);

        if (isNaN(number)) {
            return false;
        }

        /* "600px <= width", "400px <= width <= 800px" */
        return compare(mediaValue(range[1]), range[2], number)
            && (range[4] === undefined || compare(number, range[4], mediaValue(range[5])));
    }

    const colon = text.indexOf(":");
    let name = colon == -1 ? text : text.substring(0, colon).trim();
    const value = colon == -1 ? null : text.substring(colon + 1).trim();
    let bound = "";

    if (name.startsWith("min-") || name.startsWith("max-")) {
        bound = name.substring(0, 3);
        name = name.substring(4);
    } else if (name.startsWith("-webkit-min-") || name.startsWith("-webkit-max-")) {
        bound = name.substring(8, 11);
        name = "-webkit-" + name.substring(12);
    }

    const number = featureNumber(name, env);

    if (!isNaN(number)) {
        if (value === null) {
            return bound === "" && number != 0;
        }

        const wanted = mediaValue(value);

        return bound === "min" ? number >= wanted : bound === "max" ? number <= wanted : number == wanted;
    }

    const keyword = featureKeyword(name, env);

    if (keyword === null || bound !== "") {
        return false;
    }

    return value === null ? keyword !== "none" && keyword !== "no-preference" : keyword === value;
}

/*
    A boolean expression of "(...)" groups joined by "and", "or" and "not" :
    the grammar media queries, @supports and @container conditions share.
    |leaf| tells what the text of a group that isn't such an expression is
    worth, and |call| what a function ("selector(...)") is.
*/
function condition(text, leaf, call) {
    const parser = { text, pos: 0, leaf, call, failed: false };
    const result = conditionList(parser);

    conditionSpaces(parser);

    return !parser.failed && parser.pos >= text.length && result;
}

function conditionSpaces(parser) {
    while (parser.pos < parser.text.length && parser.text.charCodeAt(parser.pos) <= 0x20) {
        parser.pos++;
    }
}

function conditionWord(parser, word) {
    conditionSpaces(parser);

    const end = parser.pos + word.length;

    if (parser.text.substring(parser.pos, end).toLowerCase() === word
        && !/[\w-]/.test(parser.text[end] || "")) {
        parser.pos = end;

        return true;
    }

    return false;
}

function conditionList(parser) {
    if (conditionWord(parser, "not")) {
        return !conditionGroup(parser);
    }

    let result = conditionGroup(parser);

    for (;;) {
        if (conditionWord(parser, "and")) {
            /* Both sides are read, whatever the first one is */
            const right = conditionGroup(parser);

            result = result && right;
        } else if (conditionWord(parser, "or")) {
            const right = conditionGroup(parser);

            result = result || right;
        } else {
            return result;
        }
    }
}

function conditionGroup(parser) {
    conditionSpaces(parser);

    const text = parser.text;
    const start = parser.pos;
    const open = text.indexOf("(", start);

    if (open == -1 || !/^[\w-]*$/.test(text.substring(start, open))) {
        parser.failed = true;
        parser.pos = text.length;

        return false;
    }

    /* The matching parenthesis */
    let depth = 0, end = open;

    for (; end < text.length; end++) {
        const c = text.charCodeAt(end);

        if (c == 0x22 || c == 0x27) {
            end++;

            while (end < text.length && text.charCodeAt(end) != c) {
                end += text.charCodeAt(end) == 0x5c ? 2 : 1;
            }
        } else if (c == 0x28) {
            depth++;
        } else if (c == 0x29 && --depth == 0) {
            break;
        }
    }

    if (end >= text.length) {
        parser.failed = true;
        parser.pos = text.length;

        return false;
    }

    parser.pos = end + 1;

    const inside = text.substring(open + 1, end);

    if (open > start) {
        return parser.call(text.substring(start, open).toLowerCase(), inside);
    }

    /* Another expression in parentheses, or what the caller knows about */
    if (/^\s*(\(|not\s*\()/i.test(inside)) {
        const inner = { text: inside, pos: 0, leaf: parser.leaf, call: parser.call, failed: false };
        const result = conditionList(inner);

        conditionSpaces(inner);

        return !inner.failed && inner.pos >= inside.length && result;
    }

    return parser.leaf(inside);
}

function matchQuery(text, env) {
    text = text.trim();

    let negate = false;
    const prefix = /^(not|only)\s+(?!\()/i.exec(text);

    if (prefix !== null) {
        negate = prefix[1].toLowerCase() === "not";
        text = text.substring(prefix[0].length);
    }

    let result = true;
    const type = /^([a-z][\w-]*)\s*(?:and\s+(?=\(|not)|$)/i.exec(text);

    if (type !== null) {
        const name = type[1].toLowerCase();

        if (name !== "not" && name !== "only") {
            result = name === "all" || name === "screen";
            text = text.substring(type[0].length);
        }
    }

    if (text !== "") {
        const rest = condition(text, (feature) => mediaFeature(feature, env), () => false);

        result = result && rest;
    }

    return negate ? !result : result;
}

/* Does the media query list |text| match : an empty one does */
function matchMedia(text, env = hooks.environment()) {
    if (text.trim() === "") {
        return true;
    }

    for (const query of values.split(text, ",")) {
        if (matchQuery(query, env)) {
            return true;
        }
    }

    return false;
}

class MediaList {
    constructor() {
        throw new TypeError("Illegal constructor");
    }

    get mediaText() {
        return this[s_Text];
    }

    set mediaText(value) {
        this[s_Text] = value === null ? "" : `${value}`.trim();
        this[s_Sheet]();
    }

    get length() {
        return this[s_Text] === "" ? 0 : values.split(this[s_Text], ",").length;
    }

    item(index) {
        const queries = this[s_Text] === "" ? [] : values.split(this[s_Text], ",");

        index >>>= 0;

        return index < queries.length ? queries[index] : null;
    }

    appendMedium(medium) {
        medium = `${medium}`.trim();

        if (!values.split(this[s_Text], ",").includes(medium)) {
            this.mediaText = this[s_Text] === "" ? medium : this[s_Text] + ", " + medium;
        }
    }

    deleteMedium(medium) {
        const queries = values.split(this[s_Text], ",");
        const index = queries.indexOf(`${medium}`.trim());

        if (index == -1) {
            throw new DOMException("No such medium", "NotFoundError");
        }

        queries.splice(index, 1);
        this.mediaText = queries.join(", ");
    }

    toString() {
        return this[s_Text];
    }
}

function createMediaList(text, changed) {
    const list = Object.create(MediaList.prototype);

    list[s_Text] = text.trim();
    list[s_Sheet] = changed;

    return list;
}

/* What window.matchMedia() returns : update() fires "change" when the answer is another one */
class MediaQueryList extends EventTarget {
    constructor() {
        throw new TypeError("Illegal constructor");
    }

    get media() {
        return this[s_Query];
    }

    get matches() {
        return matchMedia(this[s_Query]);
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

/* The lists that have listeners must stay alive, the others are only reached while a script has them */
const queryLists = new Set();

function createMediaQueryList(query) {
    const list = Reflect.construct(EventTarget, [], MediaQueryList);

    list[s_Query] = `${query}`.trim();
    list[s_Matches] = matchMedia(list[s_Query]);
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

        const matches = matchMedia(list[s_Query]);

        if (matches !== list[s_Matches]) {
            list[s_Matches] = matches;
            list.dispatchEvent(new MediaQueryListEvent("change", { media: list[s_Query], matches }));
        }
    }
}
/* }}} */

/* {{{ @supports */
function supportsDeclaration(text) {
    const colon = text.indexOf(":");

    if (colon == -1) {
        return false;
    }

    return supportsProperty(text.substring(0, colon).trim(), text.substring(colon + 1).trim());
}

function supportsProperty(name, value) {
    value = value.replace(/\s*!\s*important\s*$/i, "");

    if (name === "" || value === "") {
        return false;
    }

    if (name.startsWith("--")) {
        return true;
    }

    name = name.toLowerCase();

    if (!styles.supported.has(name)) {
        return false;
    }

    if (/\bvar\(/i.test(value) || values.wide.has(value.toLowerCase())) {
        return true;
    }

    const longhands = [];

    if (!values.expand(name, value, longhands)) {
        return false;
    }

    /* Colors are the values a sheet asks about (color-mix(), oklch()...) */
    for (let i = 0; i < longhands.length; i += 2) {
        const property = values.longhands.get(longhands[i]);

        if (property !== undefined && property.kind === values.COLOR && longhands[i + 1] !== "auto"
            && values.parseColor(longhands[i + 1]) === null) {
            return false;
        }
    }

    return true;
}

function supportsSelector(text) {
    try {
        selectors.parse(text);

        return true;
    } catch (e) {
        return false;
    }
}

function supportsCondition(text) {
    return condition(text, supportsDeclaration, (name, inside) => name === "selector" && supportsSelector(inside));
}
/* }}} */

/* {{{ The parser */
/* |text| with a space in place of each comment */
function stripComments(text) {
    if (!text.includes("/*")) {
        return text;
    }

    let result = "";
    let start = 0;
    const length = text.length;

    for (let i = 0; i < length; i++) {
        const c = text.charCodeAt(i);

        if (c == 0x5c) {
            i++;
        } else if (c == 0x22 || c == 0x27) {
            i++;

            while (i < length && text.charCodeAt(i) != c && text.charCodeAt(i) != 0x0a) {
                i += text.charCodeAt(i) == 0x5c ? 2 : 1;
            }
        } else if (c == 0x2f && text.charCodeAt(i + 1) == 0x2a) {
            const end = text.indexOf("*/", i + 2);

            result += text.substring(start, i) + " ";
            i = end == -1 ? length : end + 1;
            start = i + 1;
        }
    }

    return result + text.substring(start);
}

/* The first ";", "{" or "}" from |pos| that isn't in a string, parentheses or brackets (|end| if none) */
function scan(text, pos, end) {
    let depth = 0;

    for (; pos < end; pos++) {
        const c = text.charCodeAt(pos);

        if (c == 0x5c) {
            pos++;
        } else if (c == 0x22 || c == 0x27) {
            pos++;

            while (pos < end && text.charCodeAt(pos) != c && text.charCodeAt(pos) != 0x0a) {
                pos += text.charCodeAt(pos) == 0x5c ? 2 : 1;
            }
        } else if (c == 0x28 || c == 0x5b) {
            depth++;
        } else if (c == 0x29 || c == 0x5d) {
            if (depth > 0) {
                depth--;
            }
        } else if (depth == 0 && (c == 0x3b || c == 0x7b || c == 0x7d)) {
            return pos;
        }
    }

    return end;
}

/* The "}" that closes the "{" at |pos| (|end| if the block isn't closed) */
function blockEnd(text, pos, end) {
    let depth = 0;

    for (; pos < end; pos++) {
        const c = text.charCodeAt(pos);

        if (c == 0x5c) {
            pos++;
        } else if (c == 0x22 || c == 0x27) {
            pos++;

            while (pos < end && text.charCodeAt(pos) != c && text.charCodeAt(pos) != 0x0a) {
                pos += text.charCodeAt(pos) == 0x5c ? 2 : 1;
            }
        } else if (c == 0x7b) {
            depth++;
        } else if (c == 0x7d && --depth == 0) {
            return pos;
        }
    }

    return end;
}

/*
    The rules of text[start, end). |style| is true for the content of a
    style rule (or of a group in one) : declarations are then allowed
    between the rules, and returned as one text.
*/
function parseRules(text, start, end, sheet, parent, style) {
    const rules = [];
    let declarations = "";
    let pos = start;

    while (pos < end) {
        const c = text.charCodeAt(pos);

        if (c <= 0x20 || c == 0x3b || c == 0x7d) {
            pos++;
            continue;
        }

        /* "<!--" and "-->" are ignored between the rules of a sheet */
        if (!style && (text.startsWith("<!--", pos) || text.startsWith("-->", pos))) {
            pos += c == 0x3c ? 4 : 3;
            continue;
        }

        let stop = scan(text, pos, end);

        if (c == 0x40) {
            const prelude = text.substring(pos, stop);
            let rule = null;

            if (text.charCodeAt(stop) == 0x7b) {
                const close = blockEnd(text, stop, end);

                rule = blockAtRule(prelude, text, stop + 1, close, sheet, parent, style);
                pos = close + 1;
            } else {
                rule = statementAtRule(prelude, sheet, parent, rules);
                pos = stop + 1;
            }

            if (rule !== null) {
                rules.push(rule);
            }

            continue;
        }

        if (text.charCodeAt(stop) == 0x7b) {
            if (style && /^--[\w-]*\s*:/.test(text.substring(pos, pos + 80))) {
                /* A custom property whose value has a block */
                let close = blockEnd(text, stop, end);

                while (close < end && text.charCodeAt(close) != 0x3b) {
                    close = scan(text, close + 1, end);

                    if (text.charCodeAt(close) == 0x7b) {
                        close = blockEnd(text, close, end);
                    } else {
                        break;
                    }
                }

                declarations += text.substring(pos, close) + ";";
                pos = close + 1;
                continue;
            }

            const close = blockEnd(text, stop, end);
            const rule = createStyleRule(text.substring(pos, stop).trim(), text, stop + 1, close, sheet, parent);

            if (rule !== null) {
                rules.push(rule);
            }

            pos = close + 1;
            continue;
        }

        if (style) {
            declarations += text.substring(pos, stop) + ";";
        }

        pos = stop + (text.charCodeAt(stop) == 0x3b ? 1 : 0);

        if (stop >= end) {
            break;
        }

        if (text.charCodeAt(stop) == 0x7d) {
            pos = stop + 1;
        }
    }

    return { rules, declarations };
}

/* The selector of a nested rule, with "&" replaced by what it stands for */
function resolveSelector(selector, parent) {
    while (parent !== null && !(parent instanceof CSSStyleRule)) {
        parent = parent[s_Parent];
    }

    if (parent === null) {
        return selector.includes("&") ? selector.replace(/&/g, ":scope") : selector;
    }

    const scope = `:is(${parent[s_Resolved]})`;

    return values.split(selector, ",").map((part) => {
        if (part.includes("&")) {
            return part.replace(/&/g, scope);
        }

        /* Without "&" the rule is about descendants, unless it starts with a combinator */
        return scope + " " + part;
    }).join(", ");
}

function setSelector(rule, selector) {
    const resolved = resolveSelector(selector, rule[s_Parent]);
    let parsed;

    try {
        parsed = selectors.parse(resolved);
    } catch (e) {
        return false;
    }

    rule[s_Selector] = selector;
    rule[s_Resolved] = resolved;
    rule[s_Parsed] = parsed;

    return true;
}

function ruleChanged(rule) {
    const sheet = rule[s_Sheet];

    if (sheet !== null) {
        hooks.changed(sheet);
    }
}

function createRule(cls, sheet, parent) {
    const rule = Object.create(cls.prototype);

    rule[s_Sheet] = sheet;
    rule[s_Parent] = parent;
    rule[s_Rules] = null;
    rule[s_List] = null;

    return rule;
}

function createStyleRule(selector, text, start, end, sheet, parent) {
    const rule = createRule(CSSStyleRule, sheet, parent);

    if (selector === "" || !setSelector(rule, selector)) {
        return null;
    }

    const content = parseRules(text, start, end, sheet, rule, true);

    rule[s_Rules] = content.rules;
    rule[s_Style] = styles.createRuleStyle(styles.parseDeclarations(content.declarations), () => ruleChanged(rule));

    return rule;
}

/* The rules of a group : in a style rule, the declarations it has directly are a rule of their own ("&") */
function groupContent(rule, text, start, end, sheet, style) {
    const content = parseRules(text, start, end, sheet, rule, style);

    rule[s_Rules] = content.rules;

    if (style && content.declarations.trim() !== "") {
        const nested = createRule(CSSStyleRule, sheet, rule);

        if (setSelector(nested, "&")) {
            nested[s_Rules] = [];
            nested[s_Style] = styles.createRuleStyle(styles.parseDeclarations(content.declarations),
                                                    () => ruleChanged(nested));
            content.rules.unshift(nested);
        }
    }
}

function blockAtRule(prelude, text, start, end, sheet, parent, style) {
    const match = /^@([\w-]+)\s*([^]*)$/.exec(prelude.trim());

    if (match === null) {
        return null;
    }

    const name = match[1].toLowerCase();
    const condition = match[2].trim();
    let rule = null;

    switch (name) {
        case "media":
            rule = createRule(CSSMediaRule, sheet, parent);
            rule[s_Media] = createMediaList(condition, () => ruleChanged(rule));
            groupContent(rule, text, start, end, sheet, style);
            break;
        case "supports":
            rule = createRule(CSSSupportsRule, sheet, parent);
            rule[s_Condition] = condition;
            rule[s_Matches] = supportsCondition(condition);
            groupContent(rule, text, start, end, sheet, style);
            break;
        case "layer":
            if (condition.includes(",")) {
                return null;
            }

            rule = createRule(CSSLayerBlockRule, sheet, parent);
            rule[s_Name] = condition;
            groupContent(rule, text, start, end, sheet, style);
            break;
        case "container":
            rule = createRule(CSSContainerRule, sheet, parent);
            rule[s_Condition] = condition;
            groupContent(rule, text, start, end, sheet, style);
            break;
        case "scope":
            rule = createRule(CSSScopeRule, sheet, parent);
            rule[s_Condition] = condition;
            groupContent(rule, text, start, end, sheet, style);
            break;
        case "starting-style":
            rule = createRule(CSSStartingStyleRule, sheet, parent);
            groupContent(rule, text, start, end, sheet, style);
            break;
        case "keyframes": case "-webkit-keyframes": {
            rule = createRule(CSSKeyframesRule, sheet, parent);
            rule[s_Name] = condition.replace(/^["']|["']$/g, "");
            rule[s_Rules] = [];

            let pos = start;

            while (pos < end) {
                const open = scan(text, pos, end);

                if (text.charCodeAt(open) != 0x7b) {
                    pos = open + 1;
                    continue;
                }

                const close = blockEnd(text, open, end);
                const frame = createRule(CSSKeyframeRule, sheet, rule);

                frame[s_Selector] = text.substring(pos, open).trim().replace(/\bfrom\b/i, "0%").replace(/\bto\b/i, "100%");
                frame[s_Style] = styles.createRuleStyle(styles.parseDeclarations(text.substring(open + 1, close)),
                                                       () => ruleChanged(frame));
                rule[s_Rules].push(frame);
                pos = close + 1;
            }
            break;
        }
        case "font-face":
            rule = createRule(CSSFontFaceRule, sheet, parent);
            rule[s_Style] = styles.createRuleStyle(parseDescriptors(text.substring(start, end)), () => ruleChanged(rule));
            break;
        case "property":
            if (!condition.startsWith("--")) {
                return null;
            }

            rule = createRule(CSSPropertyRule, sheet, parent);
            rule[s_Name] = condition;
            rule[s_Style] = styles.createRuleStyle(parseDescriptors(text.substring(start, end)), null);
            break;
        case "page": case "counter-style": case "font-feature-values": case "font-palette-values":
        case "view-transition": case "position-try":
            rule = createRule(CSSOtherRule, sheet, parent);
            rule[s_Name] = name;
            rule[s_Condition] = condition;
            rule[s_Text] = text.substring(start, end).trim();
            break;
    }

    return rule;
}

/* The descriptors of @font-face and @property : declarations whose names aren't properties */
function parseDescriptors(text) {
    return styles.parseDeclarations(text);
}

function statementAtRule(prelude, sheet, parent, before) {
    const match = /^@([\w-]+)\s*([^]*)$/.exec(prelude.trim());

    if (match === null) {
        return null;
    }

    const name = match[1].toLowerCase();
    const rest = match[2].trim();

    if (name === "layer" && rest !== "") {
        const rule = createRule(CSSLayerStatementRule, sheet, parent);

        rule[s_Name] = values.split(rest, ",");

        return rule;
    }

    if (name === "import" && parent === null) {
        /* Only before the other rules, but @layer statements */
        if (before.some((rule) => !(rule instanceof CSSImportRule) && !(rule instanceof CSSLayerStatementRule))) {
            return null;
        }

        const parts = /^(?:url\(\s*(?:"([^"]*)"|'([^']*)'|([^)]*?))\s*\)|"([^"]*)"|'([^']*)')\s*([^]*)$/i.exec(rest);

        if (parts === null) {
            return null;
        }

        const rule = createRule(CSSImportRule, sheet, parent);
        let conditions = parts[6].trim();
        const layer = /^layer(?:\(\s*([^)]*)\s*\))?\s*/i.exec(conditions);

        rule[s_Text] = parts[1] || parts[2] || parts[3] || parts[4] || parts[5] || "";
        rule[s_Name] = null;

        if (layer !== null) {
            rule[s_Name] = layer[1] || "";
            conditions = conditions.substring(layer[0].length);
        }

        const supports = /^supports\(\s*([^]*?)\s*\)\s*(?=$|[^)])/i.exec(conditions);

        rule[s_Condition] = null;

        if (supports !== null) {
            rule[s_Condition] = supports[1];
            conditions = conditions.substring(supports[0].length);
        }

        rule[s_Media] = createMediaList(conditions, () => ruleChanged(rule));
        rule[s_Imported] = undefined;

        return rule;
    }

    return null;
}

/* The sheet of an @import rule, read the first time it's needed : null if it can't be */
function importedSheet(rule) {
    if (rule[s_Imported] !== undefined) {
        return rule[s_Imported];
    }

    const parent = rule[s_Sheet];
    let sheet = null;

    /* A sheet that imports itself, even through others, stops there */
    let depth = 0;

    for (let s = parent; s !== null && s !== undefined; s = s[s_Parent] ? s[s_Parent][s_Sheet] : null) {
        depth++;
    }

    try {
        const url = parent[s_Base] ? new URL(rule[s_Text], parent[s_Base]).href : rule[s_Text];
        const text = depth > 8 ? null : hooks.read(url);

        if (typeof text == "string") {
            sheet = createSheet({ baseURL: url });
            sheet[s_Parent] = rule;
            sheet[s_Href] = url;
            setText(sheet, text);
        }
    } catch (e) {
        sheet = null;
    }

    rule[s_Imported] = sheet;

    return sheet;
}
/* }}} */

/* {{{ Rules */
function serializeRules(rules, indent) {
    let text = "";

    for (const rule of rules) {
        text += indent + rule.cssText.replace(/\n/g, "\n" + indent) + "\n";
    }

    return text;
}

function rulesOf(owner) {
    let list = owner[s_List];

    if (list === null || list === undefined) {
        list = owner[s_List] = createList(CSSRuleList, () => owner[s_Rules] || []);
    }

    return list;
}

/* Parses one rule to insert in |owner| (a sheet or a rule that has rules) */
function parseOneRule(text, sheet, parent) {
    text = stripComments(`${text}`);

    const content = parseRules(text, 0, text.length, sheet, parent, parent !== null && inStyleRule(parent));

    if (content.rules.length != 1) {
        throw new DOMException("Not a rule", "SyntaxError");
    }

    return content.rules[0];
}

function inStyleRule(rule) {
    for (; rule !== null; rule = rule[s_Parent]) {
        if (rule instanceof CSSStyleRule) {
            return true;
        }
    }

    return false;
}

function insertRule(owner, sheet, parent, text, index) {
    const rules = owner[s_Rules];

    index >>>= 0;

    if (index > rules.length) {
        throw new DOMException("The index is after the last rule", "IndexSizeError");
    }

    const rule = parseOneRule(text, sheet, parent);

    if (rule instanceof CSSImportRule && rules.slice(0, index).some((other) => !(other instanceof CSSImportRule)
                                                                          && !(other instanceof CSSLayerStatementRule))) {
        throw new DOMException("@import must come before the other rules", "HierarchyRequestError");
    }

    rules.splice(index, 0, rule);

    if (sheet !== null) {
        hooks.changed(sheet);
    }

    return index;
}

function deleteRule(owner, sheet, index) {
    const rules = owner[s_Rules];

    index >>>= 0;

    if (index >= rules.length) {
        throw new DOMException("No rule at this index", "IndexSizeError");
    }

    const rule = rules[index];

    rules.splice(index, 1);
    rule[s_Parent] = null;
    rule[s_Sheet] = null;

    if (sheet !== null) {
        hooks.changed(sheet);
    }
}

class CSSRule {
    constructor() {
        throw new TypeError("Illegal constructor");
    }

    get type() {
        return 0;
    }

    get cssText() {
        return "";
    }

    set cssText(value) {}

    get parentRule() {
        return this[s_Parent];
    }

    get parentStyleSheet() {
        return this[s_Sheet];
    }
}

for (const [name, value] of Object.entries({
    STYLE_RULE: 1, CHARSET_RULE: 2, IMPORT_RULE: 3, MEDIA_RULE: 4, FONT_FACE_RULE: 5, PAGE_RULE: 6,
    KEYFRAMES_RULE: 7, KEYFRAME_RULE: 8, MARGIN_RULE: 9, NAMESPACE_RULE: 10, COUNTER_STYLE_RULE: 11,
    SUPPORTS_RULE: 12, FONT_FEATURE_VALUES_RULE: 14
})) {
    Object.defineProperty(CSSRule, name, { value, enumerable: true });
    Object.defineProperty(CSSRule.prototype, name, { value, enumerable: true });
}

/* A rule that has rules */
class CSSGroupingRule extends CSSRule {
    get cssRules() {
        return rulesOf(this);
    }

    insertRule(text, index = 0) {
        return insertRule(this, this[s_Sheet], this, text, index);
    }

    deleteRule(index) {
        deleteRule(this, this[s_Sheet], index);
    }
}

class CSSStyleRule extends CSSGroupingRule {
    get type() {
        return 1;
    }

    get selectorText() {
        return this[s_Selector];
    }

    set selectorText(value) {
        /* A selector that isn't valid leaves the rule as it is */
        if (setSelector(this, `${value}`.trim())) {
            for (const rule of this[s_Rules]) {
                resolveAgain(rule);
            }

            ruleChanged(this);
        }
    }

    get style() {
        return this[s_Style];
    }

    set style(value) {
        this[s_Style].cssText = value;
    }

    get cssText() {
        const declarations = this[s_Style].cssText;

        if (this[s_Rules].length == 0) {
            return `${this[s_Selector]} {${declarations === "" ? " " : " " + declarations + " "}}`;
        }

        return `${this[s_Selector]} {\n${declarations === "" ? "" : "  " + declarations + "\n"}`
             + `${serializeRules(this[s_Rules], "  ")}}`;
    }
}

/* The selectors of the rules nested in one whose selector changed */
function resolveAgain(rule) {
    if (rule instanceof CSSStyleRule) {
        setSelector(rule, rule[s_Selector]);
    }

    if (rule[s_Rules] !== null) {
        for (const child of rule[s_Rules]) {
            resolveAgain(child);
        }
    }
}

class CSSConditionRule extends CSSGroupingRule {
    get conditionText() {
        return this[s_Condition];
    }
}

class CSSMediaRule extends CSSConditionRule {
    get type() {
        return 4;
    }

    get media() {
        return this[s_Media];
    }

    set media(value) {
        this[s_Media].mediaText = value;
    }

    get conditionText() {
        return this[s_Media].mediaText;
    }

    get matches() {
        return matchMedia(this[s_Media].mediaText);
    }

    get cssText() {
        return `@media ${this[s_Media].mediaText} {\n${serializeRules(this[s_Rules], "  ")}}`;
    }
}

class CSSSupportsRule extends CSSConditionRule {
    get type() {
        return 12;
    }

    get matches() {
        return this[s_Matches];
    }

    get cssText() {
        return `@supports ${this[s_Condition]} {\n${serializeRules(this[s_Rules], "  ")}}`;
    }
}

class CSSContainerRule extends CSSConditionRule {
    get containerName() {
        const match = /^([\w-]+)\s+\(/.exec(this[s_Condition]);

        return match === null ? "" : match[1];
    }

    get containerQuery() {
        return this[s_Condition].replace(/^[\w-]+\s+(?=\()/, "");
    }

    get cssText() {
        return `@container ${this[s_Condition]} {\n${serializeRules(this[s_Rules], "  ")}}`;
    }
}

class CSSScopeRule extends CSSGroupingRule {
    get start() {
        const match = /^\(\s*([^)]*?)\s*\)/.exec(this[s_Condition]);

        return match === null ? null : match[1];
    }

    get end() {
        const match = /\bto\s*\(\s*([^)]*?)\s*\)\s*$/.exec(this[s_Condition]);

        return match === null ? null : match[1];
    }

    get cssText() {
        return `@scope ${this[s_Condition]} {\n${serializeRules(this[s_Rules], "  ")}}`;
    }
}

class CSSStartingStyleRule extends CSSGroupingRule {
    get cssText() {
        return `@starting-style {\n${serializeRules(this[s_Rules], "  ")}}`;
    }
}

class CSSLayerBlockRule extends CSSGroupingRule {
    get name() {
        return this[s_Name];
    }

    get cssText() {
        return `@layer ${this[s_Name]}${this[s_Name] ? " " : ""}{\n${serializeRules(this[s_Rules], "  ")}}`;
    }
}

class CSSLayerStatementRule extends CSSRule {
    get nameList() {
        return Object.freeze(this[s_Name].slice());
    }

    get cssText() {
        return `@layer ${this[s_Name].join(", ")};`;
    }
}

class CSSImportRule extends CSSRule {
    get type() {
        return 3;
    }

    get href() {
        return this[s_Text];
    }

    get media() {
        return this[s_Media];
    }

    set media(value) {
        this[s_Media].mediaText = value;
    }

    get layerName() {
        return this[s_Name];
    }

    get supportsText() {
        return this[s_Condition];
    }

    get styleSheet() {
        return importedSheet(this);
    }

    get cssText() {
        return `@import url("${this[s_Text]}")${this[s_Name] === null ? "" : this[s_Name] ? ` layer(${this[s_Name]})` : " layer"}`
             + `${this[s_Condition] === null ? "" : ` supports(${this[s_Condition]})`}`
             + `${this[s_Media].mediaText ? " " + this[s_Media].mediaText : ""};`;
    }
}

class CSSKeyframesRule extends CSSRule {
    get type() {
        return 7;
    }

    get name() {
        return this[s_Name];
    }

    set name(value) {
        this[s_Name] = `${value}`;
        ruleChanged(this);
    }

    get cssRules() {
        return rulesOf(this);
    }

    get length() {
        return this[s_Rules].length;
    }

    appendRule(text) {
        text = stripComments(`${text}`);

        const open = text.indexOf("{");
        const close = text.lastIndexOf("}");

        if (open == -1 || close < open) {
            return;
        }

        const frame = createRule(CSSKeyframeRule, this[s_Sheet], this);

        frame[s_Selector] = text.substring(0, open).trim().replace(/\bfrom\b/i, "0%").replace(/\bto\b/i, "100%");
        frame[s_Style] = styles.createRuleStyle(styles.parseDeclarations(text.substring(open + 1, close)),
                                               () => ruleChanged(frame));
        this[s_Rules].push(frame);
        ruleChanged(this);
    }

    deleteRule(select) {
        const rule = this.findRule(select);

        if (rule !== null) {
            this[s_Rules].splice(this[s_Rules].indexOf(rule), 1);
            ruleChanged(this);
        }
    }

    findRule(select) {
        const key = `${select}`.trim().replace(/\bfrom\b/i, "0%").replace(/\bto\b/i, "100%").replace(/\s+/g, "");

        for (let i = this[s_Rules].length - 1; i >= 0; i--) {
            if (this[s_Rules][i][s_Selector].replace(/\s+/g, "") === key) {
                return this[s_Rules][i];
            }
        }

        return null;
    }

    get cssText() {
        return `@keyframes ${this[s_Name]} {\n${serializeRules(this[s_Rules], "  ")}}`;
    }
}

class CSSKeyframeRule extends CSSRule {
    get type() {
        return 8;
    }

    get keyText() {
        return this[s_Selector];
    }

    set keyText(value) {
        this[s_Selector] = `${value}`.trim();
        ruleChanged(this);
    }

    get style() {
        return this[s_Style];
    }

    get cssText() {
        return `${this[s_Selector]} { ${this[s_Style].cssText} }`;
    }
}

class CSSFontFaceRule extends CSSRule {
    get type() {
        return 5;
    }

    get style() {
        return this[s_Style];
    }

    get cssText() {
        return `@font-face { ${this[s_Style].cssText} }`;
    }
}

class CSSPropertyRule extends CSSRule {
    get name() {
        return this[s_Name];
    }

    get syntax() {
        return this[s_Style].getPropertyValue("syntax").replace(/^["']|["']$/g, "");
    }

    get inherits() {
        return this[s_Style].getPropertyValue("inherits").toLowerCase() !== "false";
    }

    get initialValue() {
        const value = this[s_Style].getPropertyValue("initial-value");

        return value === "" ? null : value;
    }

    get cssText() {
        return `@property ${this[s_Name]} { ${this[s_Style].cssText} }`;
    }
}

/* The rules that are kept as they are written, nothing uses them */
class CSSOtherRule extends CSSRule {
    get cssText() {
        return `@${this[s_Name]}${this[s_Condition] ? " " + this[s_Condition] : ""} { ${this[s_Text]} }`;
    }
}
/* }}} */

/* {{{ Sheets */
const s_Href = Symbol("href");
const s_Title = Symbol("title");
const s_Constructed = Symbol("constructed");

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
        return this[s_Parent] === null ? null : this[s_Parent][s_Sheet];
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
            hooks.changed(this);
        }
    }
}

function initSheet(sheet, options) {
    sheet[s_Rules] = [];
    sheet[s_List] = null;
    sheet[s_Owner] = options.ownerNode || null;
    sheet[s_Parent] = null;
    sheet[s_Href] = options.href || null;
    sheet[s_Title] = options.title || null;
    sheet[s_Base] = options.baseURL || null;
    sheet[s_Disabled] = Boolean(options.disabled);
    sheet[s_Constructed] = false;
    sheet[s_Media] = createMediaList(options.media === undefined || options.media === null ? "" : `${options.media}`,
                                     () => hooks.changed(sheet));
}

function setText(sheet, text) {
    text = stripComments(text);
    sheet[s_Rules] = parseRules(text, 0, text.length, sheet, null, false).rules;
}

class CSSStyleSheet extends StyleSheet {
    constructor(options = {}) {
        const sheet = Object.create(new.target.prototype);

        initSheet(sheet, {
            media: options && options.media instanceof MediaList ? options.media.mediaText : options && options.media,
            disabled: options && options.disabled, baseURL: options && options.baseURL
        });
        sheet[s_Constructed] = true;

        return sheet;
    }

    get ownerRule() {
        return this[s_Parent];
    }

    get cssRules() {
        return rulesOf(this);
    }

    get rules() {
        return rulesOf(this);
    }

    insertRule(text, index = 0) {
        if (arguments.length < 1) {
            throw new TypeError("CSSStyleSheet.insertRule: 1 argument required");
        }

        return insertRule(this, this, null, text, index);
    }

    deleteRule(index) {
        if (arguments.length < 1) {
            throw new TypeError("CSSStyleSheet.deleteRule: 1 argument required");
        }

        deleteRule(this, this, index);
    }

    addRule(selector = "undefined", block = "undefined", index = undefined) {
        this.insertRule(`${selector} { ${block} }`, index === undefined ? this[s_Rules].length : index);

        return -1;
    }

    removeRule(index = 0) {
        this.deleteRule(index);
    }

    replaceSync(text) {
        if (!this[s_Constructed]) {
            throw new DOMException("Only a sheet made by a script can be replaced", "NotAllowedError");
        }

        setText(this, `${text}`);

        /* Imports aren't followed in a sheet made by a script */
        this[s_Rules] = this[s_Rules].filter((rule) => !(rule instanceof CSSImportRule));
        hooks.changed(this);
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

/* A sheet that isn't made by a script : the one of a <style> element... */
function createSheet(options = {}) {
    const sheet = Object.create(CSSStyleSheet.prototype);

    initSheet(sheet, options);

    return sheet;
}

function parseSheet(text, options = {}) {
    const sheet = createSheet(options);

    setText(sheet, `${text}`);

    return sheet;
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

    if (arguments.length >= 2) {
        return supportsProperty(`${property}`.trim(), `${value}`.trim());
    }

    const text = `${property}`.trim();

    /* A declaration alone may be written without its parentheses */
    return supportsCondition(text) || (!text.startsWith("(") && supportsDeclaration(text));
});

/* The custom properties registered by scripts : name -> { inherits, initialValue } */
const registered = new Map();

namespaceFunction("registerProperty", function registerProperty(definition) {
    if (definition === null || typeof definition != "object" || !`${definition.name}`.startsWith("--")) {
        throw new DOMException("Not the name of a custom property", "SyntaxError");
    }

    const name = `${definition.name}`;

    if (registered.has(name)) {
        throw new DOMException(`${name} is already registered`, "InvalidModificationError");
    }

    registered.set(name, {
        inherits: Boolean(definition.inherits),
        initialValue: definition.initialValue === undefined ? null : `${definition.initialValue}`
    });
    hooks.changed(null);
});

for (const unit of ["px", "em", "rem", "vw", "vh", "vmin", "vmax", "percent", "number", "deg", "rad", "turn", "s",
                    "ms", "fr", "pt", "pc", "cm", "mm", "in", "ch", "ex"]) {
    /* Without the typed values of CSS, what these functions make is the text a property takes */
    namespaceFunction(unit, (value) => {
        const text = `${Number(value)}${unit === "percent" ? "%" : unit === "number" ? "" : unit}`;

        return { value: Number(value), unit, toString: () => text };
    });
}
/* }}} */

for (const [name, cls] of Object.entries({
    CSSRuleList, StyleSheetList, MediaList, MediaQueryList, MediaQueryListEvent, StyleSheet, CSSStyleSheet, CSSRule,
    CSSGroupingRule, CSSStyleRule, CSSConditionRule, CSSMediaRule, CSSSupportsRule, CSSContainerRule, CSSScopeRule,
    CSSStartingStyleRule, CSSLayerBlockRule, CSSLayerStatementRule, CSSImportRule, CSSKeyframesRule,
    CSSKeyframeRule, CSSFontFaceRule, CSSPropertyRule
})) {
    finishInterface(cls, name);
}

const interfaces = {
    CSS, CSSRuleList, StyleSheetList, MediaList, MediaQueryList, MediaQueryListEvent, StyleSheet, CSSStyleSheet,
    CSSRule, CSSGroupingRule, CSSStyleRule, CSSConditionRule, CSSMediaRule, CSSSupportsRule, CSSContainerRule,
    CSSScopeRule, CSSStartingStyleRule, CSSLayerBlockRule, CSSLayerStatementRule, CSSImportRule, CSSKeyframesRule,
    CSSKeyframeRule, CSSFontFaceRule, CSSPropertyRule
};

module.exports = {
    interfaces, hooks, parseSheet, createSheet, setText, createList, matchMedia, createMediaQueryList,
    updateMediaQueryLists, importedSheet, registered, supportsCondition, escapeIdent,
    symbols: {
        s_Rules, s_Parsed, s_Style, s_Media, s_Matches, s_Name, s_Disabled, s_Owner, s_Condition, s_Parent, s_Sheet
    }
};
