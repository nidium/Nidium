/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    Do the styles follow the document : random elements, a stylesheet of random selectors, then random
    changes. After each one, every element has to have the value of the rules whose selector matches() it,
    and no other. matches() looks at the element as it is, and what styles only looks again at what a change can
    be about : a change that isn't followed shows as a difference between them. (Both are Stylo.)

        SEED=<number> ROUNDS=<documents>       another series, a longer one
*/
const rounds = +(process.env.ROUNDS || 40);
let seed = +(process.env.SEED || 7);

const random = (max) => {
    seed = (seed * 1103515245 + 12345) & 0x7fffffff;

    return (seed >> 8) % max;
};
const pick = (list) => list[random(list.length)];

/* {{{ Selectors */
/* A property for each rule : none is inherited, and none has this value otherwise */
const properties = {
    "z-index": "7", "order": "7", "flex-grow": "7", "flex-shrink": "7", "top": "7px", "left": "7px", "right": "7px",
    "bottom": "7px"
};
const names = Object.keys(properties);
const tags = ["div", "span", "p", "ul", "li", "a", "input", "textarea", "select", "option", "button", "fieldset"];
const classes = ["a", "b", "c", "a-b"];
const nth = ["odd", "2", "3n+1", "-n+2", "2 of .a", "even of .b, li", "2 of [title]", "odd of :checked, #i1"];
const states = [":first-child", ":last-child", ":only-child", ":empty", ":not(:empty)", ":first-of-type", ":last-of-type",
                ":only-of-type", ":checked", ":disabled", ":enabled", ":required", ":optional", ":read-only", ":read-write",
                ":placeholder-shown", ":indeterminate", ":default", ":link", ":any-link", ":lang(fr)", ":lang(en)",
                ":defined", ":root", ":focus", ":focus-within"];
const attributes = ["[title]", "[data-k=x]", "[title~=y]", "[title|=x]", "[class*=a-]", "[class~=b]", "[class]", "[id^=i]",
                    "[id]"];

/* :has() can't be in :has() */
let inHas = false;

function simple() {
    return pick(["." + pick(classes), "." + pick(classes), pick(tags), "#i1", pick(attributes), pick(attributes)]);
}

function pseudo(depth) {
    const functions = [
        () => `:nth-child(${pick(nth)})`, () => `:nth-last-child(${pick(["odd", "2", "n+2", "2 of .a"])})`,
        () => `:nth-of-type(${pick(["odd", "2"])})`, () => `:not(${complex(depth + 1)})`,
        () => `:is(${complex(depth + 1)}, ${simple()})`, () => `:where(${complex(depth + 1)})`
    ];

    if (!inHas) {
        functions.push(() => {
            inHas = true;

            const inside = pick(["", "", "> ", "+ ", "~ "]) + complex(depth + 1);

            inHas = false;

            return `:has(${inside})`;
        });
    }

    return random(2) ? pick(states) : pick(functions)();
}

function compound(depth) {
    let text = random(3) ? simple() : "*";

    if (/^[.#[]/.test(text) && random(3) == 0) {
        text += "." + pick(classes);
    }

    return depth < 3 && random(3) == 0 ? text + pseudo(depth) : text;
}

function complex(depth) {
    let text = compound(depth);

    while (random(3) == 0) {
        text += pick([" ", " > ", " + ", " ~ "]) + compound(depth);
    }

    return text;
}
/* }}} */

/* {{{ Documents */
const root = document.getElementById("root");
const isField = (element) => /^(input|textarea|select)$/.test(element.localName);
const isControl = (element) => isField(element) || /^(button|fieldset|option)$/.test(element.localName);

function createElement(depth) {
    const element = document.createElement(pick(depth > 5 ? ["div", "span", "input"] : tags));

    if (random(3)) element.className = Array.from({ length: random(3) + 1 }, () => pick(classes)).join(" ");
    if (random(5) == 0) element.id = pick(["i1", "i2"]);
    if (random(5) == 0) element.setAttribute(pick(["title", "data-k"]), pick(["x", "x y", "x-y"]));
    if (random(9) == 0) element.lang = pick(["fr", "en-US", "fr-CA"]);

    if (element.localName == "a" && random(2)) {
        element.setAttribute("href", "#");
    } else if (element.localName == "input") {
        element.type = pick(["text", "checkbox", "radio", "submit", "number"]);
        if (random(2)) element.setAttribute("placeholder", "p");
    }

    if (isField(element) && random(3) == 0) element.required = true;
    if (isControl(element) && random(4) == 0) element.disabled = true;
    if (/^(input|textarea)$/.test(element.localName) && random(4) == 0) element.readOnly = true;
    if (!isField(element) && random(3) == 0) element.append("t");

    return element;
}

/* Each one returns false when it has nothing to do to this element */
const changes = {
    class: (element) => { element.className = random(4) ? pick(classes) + " " + pick(classes) : ""; },
    id: (element) => { element.id = pick(["i1", "i2", ""]); },
    attribute: (element) => {
        const name = pick(["title", "data-k", "href", "class"]);

        return random(2) ? element.setAttribute(name, pick(["x", "x y", "x-y"])) : element.removeAttribute(name);
    },
    insert: (element) => !isField(element) && element.insertBefore(createElement(3), random(2) ? element.firstChild : null),
    remove: (element) => { element.remove(); },
    move: (element) => element.parentNode !== root && root.insertBefore(element, root.firstChild),
    text: (element) => {
        if (isField(element)) return false;
        if (random(2)) element.append("more");
        else if (element.firstChild !== null) element.firstChild.remove();
    },
    lang: (element) => (random(2) ? element.setAttribute("lang", pick(["fr", "en"])) : element.removeAttribute("lang")),
    form: (element) => {
        const name = pick(["disabled", "readOnly", "required"]);

        if (!(name in element)) return false;
        element[name] = !element[name];
    },
    focus: (element) => {
        element.focus();
        if (random(4) == 0) element.blur();
    },
    check: (element) => {
        if (element.localName == "option") {
            element.selected = !element.selected;
        } else if (element.localName == "input") {
            element.checked = !element.checked;
            if (random(3) == 0) element.indeterminate = !element.indeterminate;
        } else {
            return false;
        }
    },
    value: (element) => {
        if (!/^(input|textarea)$/.test(element.localName)) return false;
        element.value = random(2) ? "v" : "";
    }
};
/* }}} */

/*
    A rule can be in @scope (from) to (to) : its selector is then about what is in a root, but for what is in
    a limit. Said here with querySelectorAll(), from each root there is.
*/
function createRule() {
    const rule = { selector: complex(0), from: null, to: null };

    if (random(3) == 0) {
        rule.from = complex(1);
        rule.to   = random(2) ? complex(1) : null;
    }

    rule.name = rule.from === null ? rule.selector
                : `@scope (${rule.from})${rule.to === null ? "" : ` to (${rule.to})`} { ${rule.selector} }`;

    return rule;
}

const everything = () => [document.documentElement, ...document.documentElement.querySelectorAll("*")];

/* What tells whether an element has a rule */
function matcher(rule) {
    if (rule.from === null) {
        return (element) => element.matches(rule.selector);
    }

    const matched = new Set();

    for (const from of everything()) {
        if (from.matches(rule.from)) {
            const limits = rule.to === null ? [] : [...from.querySelectorAll(`:scope ${rule.to}`)];

            for (const element of from.querySelectorAll(`:scope ${rule.selector}`)) {
                if (!limits.some((limit) => limit.contains(element))) {
                    matched.add(element);
                }
            }
        }
    }

    return (element) => matched.has(element);
}

const found = new Map();
const sheet = document.createElement("style");
let checks = 0, differences = 0;

function check(rules, what) {
    const matchers = rules.map(matcher);

    for (const element of [document.documentElement, document.body, root, ...root.querySelectorAll("*")]) {
        const style = getComputedStyle(element);

        rules.forEach((rule, i) => {
            const matches = matchers[i](element);
            const styled = style.getPropertyValue(names[i]) === properties[names[i]];

            checks++;

            if (matches !== styled) {
                const key = `${what}: ${rule.name}`;

                differences++;

                if (!found.has(key)) {
                    found.set(key, `matches() ${matches}, styled ${styled}, ${element.cloneNode().outerHTML}`);
                }
            }
        });
    }
}

document.head.append(sheet);

for (let round = 0; round < rounds; round++) {
    const nodes = [[root, 0]];

    root.textContent = "";

    for (let i = 0; i < 30; i++) {
        const [parent, depth] = pick(nodes);
        const element = createElement(depth);

        if (!isField(parent)) {
            parent.append(element);
            nodes.push([element, depth + 1]);
        }
    }

    const rules = names.map(createRule);

    sheet.textContent = rules.map((rule, i) => {
        const text = `${rule.selector} { ${names[i]}: ${properties[names[i]]} }`;

        return rule.from === null ? text : `@scope (${rule.from})${rule.to === null ? "" : ` to (${rule.to})`} { ${text} }`;
    }).join("\n");
    check(rules, "the first time");

    for (let i = 0; i < 12; i++) {
        const elements = root.querySelectorAll("*");
        const what = pick(Object.keys(changes));

        if (elements.length > 0 && changes[what](pick(elements)) !== false) {
            check(rules, `after ${what}`);
        }
    }
}

for (const [key, difference] of [...found].slice(0, 20)) {
    console.log(`  FAIL ${key}: ${difference}`);
}

console.log(`STYLES ${checks - differences}/${checks}`);
quit();
