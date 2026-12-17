---
title: Style nodes
---

# Style nodes

A `StyleNode` is a node of a tree that CSS selectors are matched against: it has a name, an id, classes,
attributes and states, and nothing else. What a node stands for is yours to say: a canvas, a row of a
list, an item of a menu, an element of a document. This page covers the `StyleNode` global and the
selectors it understands.

It exists everywhere: in `nidium.app`, with or without the DOM (`<application dom="none">`), in
`nidium-server`, in threads. It is written in C++ (`src/Style`), needs no document, and is the first
part of a style engine that the DOM of nidium is meant to use, not the other way round. `StyleRules`
tells which rules apply to a node, in the order of the cascade; stylesheets and computed values aren't
there yet: what a rule declares is yours to keep.

- [A tree of nodes](#a-tree-of-nodes)
- [What a node is](#what-a-node-is)
- [States](#states)
- [Selectors](#selectors)
- [Rules](#rules)
- [What is supported](#what-is-supported)
- [Pitfalls](#pitfalls)

## A tree of nodes

```js
const menu = new StyleNode("menu");
const open = new StyleNode("item"), save = new StyleNode("item");

menu.className = "main wide";
menu.appendChild(open);
menu.appendChild(save);
save.className = "primary";

save.matches("menu.main > item:last-child");     // true
menu.querySelector(".primary") === save;         // true
menu.querySelectorAll("item").length;            // 2
save.closest("menu") === menu;                   // true
```

- `new StyleNode(name)`: a node that is nowhere. The name is what a type selector compares (`item`).
  What most nodes are given can come with it, all optional:
  `new StyleNode(name, id, className, foldsCase, data)`, which is one call instead of five.
- `appendChild(child)`, `insertBefore(child, before)`: put `child` in the node, at the end or before one of
  its children; both return `child`. A node that is somewhere leaves it first. Putting a node in itself or
  in something it has throws.
- `remove()`: out of what it's in.
- `parent`, `firstChild`, `lastChild`, `previousSibling`, `nextSibling`: read only, a `StyleNode` or `null`.

A tree lasts as long as you keep one of its nodes: each node keeps what it's in and what it has.

## What a node is

- `name`, `id`, `className` (classes separated by spaces, as in HTML): strings, read and written.
- `setAttribute(name, value)`, `getAttribute(name)` (`null` without it), `removeAttribute(name)`.
- `data`: anything, for you: what the node stands for (your object, a canvas), so that you find it from
  a node a query or a state function gives you.
- `namespace`: a string, empty by default. Two nodes with the same name and different namespaces aren't of
  the same type (`:first-of-type`, `:nth-of-type()`), as an `<a>` of HTML and one of SVG aren't. A type
  selector matches the name whatever the namespace.
- `hasContent`: say `true` when the node has something that isn't a node (text): it isn't `:empty` then.
- `foldsCase`: `true` makes the selectors compare the names of types and attributes in lowercase with the
  ones of this node, which is what an element of HTML wants (give it lowercase names). `false` by default:
  names are compared as they are. For such nodes, `StyleNode.setInsensitiveAttributes(["type", "dir"])`
  names the attributes whose values are compared whatever their case too (`[type=checkbox]` then matches
  `type="CheckBox"`): one list for the whole process, to give once.

## States

Every pseudo-class that isn't about the tree is a state, by its name: `:hover` asks for the state
`hover`, `:checked` for `checked`, `:whatever` for `whatever`. Nothing is built in: the states are the
ones you set.

```js
open.setState("hover", true);
open.matches(":hover");               // true
save.matches(":hover + item");        // true
open.setState("hover", false);        // it isn't
open.setState("hover", null);         // not known anymore: it isn't either
open.getState("hover");               // true, false, or null when it wasn't set
```

A state that was never set doesn't match, unless the rules were told who to ask (see
[`defineState()`](#rules)).

## Selectors

- `node.matches(selector)`: `true` when the node matches one of the selectors of the list.
- `node.closest(selector)`: the node or the closest of its parents that matches, or `null`.
- `node.querySelector(selector)`: the first node it has that matches, in the order of the tree, or `null`.
  `:scope` is the node itself (`:scope > item`).
- `node.querySelectorAll(selector)`: all of them, as an array.
- `StyleNode.specificity(selector)`: `[ids, classes, names]` of the first selector of the list.

What isn't a selector throws a `SyntaxError` (a `DOMException` where the class exists, a `TypeError`
elsewhere). Selectors are parsed once and kept.

## Rules

`StyleRules` is a list of rules: selectors, each known by the number it was added as. It answers which
ones a node matches, the one that wins last, as the cascade of CSS orders them. It doesn't know what a
rule declares: keep that next to it, by number.

```js
const rules = new StyleRules(), declared = [];
const rule = (selector, style, layer) => { declared[rules.add(selector, layer)] = style; };

rule("item", { color: "black", padding: 4 });
rule("item.primary", { color: "blue" });
rule("item:hover", { background: "#eee" });

function styleOf(node) {
    const style = {};

    for (const n of rules.match(node)) {
        Object.assign(style, declared[n]);       // the later ones win
    }

    return style;
}

styleOf(save);            // { color: "blue", padding: 4 }
```

- `rules.add(selector, layer = 0)`: adds a rule and returns its number: 0, then 1, and so on. A
  `SyntaxError` when the text isn't a selector (nothing is added).
- `rules.match(node, pseudoElement)`: an array of the numbers of the rules the node matches. The order:
  the rules of a higher `layer` after the others whatever they weigh, then the most specific selector, then
  the rule that was added last. A rule whose list of selectors matches several ways is there once, as
  specific as the heaviest that matched. With a pseudo-element (`"before"`), the rules that are for it
  (`item::before`) and only them; without, the ones that have none.
- `rules.clear()`: no rule anymore, the numbers start again from 0.
- `rules.length`: how many there are.

### The same rules, the same style

Most nodes of a tree match the same few sets of rules: a thousand rows, three sets. `signature()` gives
a number for what a node matches, the same number for every node that matches the same rules by the same
selectors, so what you work out of the rules (a style) is made once per number:

```js
const styles = [];                                   // by signature

function styleOf(node) {
    const signature = rules.signature(node);         // 0: no rule

    return styles[signature] ??= compute(rules.matched(signature));
}
```

- `rules.signature(node, pseudoElement)`: the number. It costs one call and makes no array.
- `rules.matched(signature)`: what a number stands for, `[rule, selector, rule, selector...]` in the
  order of the cascade: each rule with which selector of its list matched (the most specific; `0` for a
  rule that has one). An empty array for 0.

The numbers last until `clear()`.

### States that are asked

A state a node doesn't have set is false. `defineState()` gives a function to ask instead, for the states
that are worked out of something else and would be tedious to keep on every node:

```js
rules.defineState("enabled", (node) => !node.data.disabled);
rules.defineState("lang", (node, argument) => node.data.lang === argument);   // :lang(fr)

rules.add("item:enabled");
```

- `rules.defineState(name, fn)`: `fn(node, argument)` tells whether the node is in the state `name` when
  the node doesn't say; `argument` is what the pseudo-class has between its parentheses, `undefined`
  without. `null` instead of a function: nobody to ask anymore.
- It's only called by `match()` and `signature()` of these rules, and only for a node on which the state
  isn't set (`setState()` wins). `node.matches()` and the queries don't ask.
- It's called while a node is matched, maybe several times: it must not change the tree, and what it
  throws is thrown by `match()`.
- Set the states that change often and are read by many rules (`hover`), and ask for the ones that are
  rare: a call to JavaScript costs more than a state that is there.

A layer is any number: what CSS has of origins, `@layer` and `!important` is for you to turn into one.
A node is only tried against the rules that could be for it (the ones that end with its id, one of its
classes or its name, and the ones that end with none), so many rules cost little.

## What is supported

Selectors level 4, without what needs a document:

| | |
|---|---|
| types, `*` | `item`, `*`, `*\|item`, `\|item` |
| ids and classes | `#main`, `.wide.primary` |
| attributes | `[a]`, `[a=v]`, `[a~=v]`, `[a\|=v]`, `[a^=v]`, `[a$=v]`, `[a*=v]`, with `i` or `s` |
| combinators | `a b`, `a > b`, `a + b`, `a ~ b` |
| the tree | `:root` (a node without parent), `:empty`, `:first-child`, `:last-child`, `:only-child`, `:first-of-type`, `:last-of-type`, `:only-of-type`, `:nth-child(an+b of S)`, `:nth-last-child()`, `:nth-of-type()`, `:nth-last-of-type()`, `:scope` |
| logic | `:is()`, `:where()`, `:not()`, `:has()` (with `>`, `+`, `~` first) |
| states | any other name, `:lang(fr)` and the like included (the state `lang`) |
| pseudo-elements | parsed (`::before`, `a::after`), and never match a node |

The specificity is the one of CSS: `:is()`, `:not()` and `:has()` count as the most specific of what they
have, `:where()` for nothing.

## Pitfalls

- Names are compared as they are unless the node `foldsCase`: `Item` isn't `item`.
- Ids and classes always have a case.
- A namespace that would have to be declared (`svg|a`) isn't a selector: only `*|a` and `|a` are.
- `:root` is any node without a parent: a node that was just made, or removed, is one.
- Nothing tells you when what a node matches changes: ask again after you changed the tree or a state.
- Numbers in `an+b` are kept up to a billion.
