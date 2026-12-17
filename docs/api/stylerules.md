---
title: StyleRules
description: "A list of rules: selectors, each known by the number it was added as"
group: Style and display
products: [frontend, server]
---

# StyleRules

A list of rules: selectors, each known by the number it was added as. It tells which ones a node matches, in the order of the cascade of CSS.

What a rule declares isn't known here: keep it by number.

```js
const rules = new StyleRules(), declared = [];
const rule = (selector, style) => { declared[rules.add(selector)] = style; };

rule("item", { color: "black", padding: 4 });
rule("item.primary", { color: "blue" });

const node = new StyleNode("item");
node.className = "primary";

const style = {};
for (const n of rules.match(node)) {
    Object.assign(style, declared[n]);       // the later ones win
}
console.log(JSON.stringify(style));          // {"color":"blue","padding":4}
```

## Constructor

### new StyleRules()

```ts
new StyleRules()
```

An empty list of rules.

See also: [`StyleNode`](stylenode.md)

## Properties

### length

```ts
readonly length: number
```

How many rules there are.

See also: [`add()`](#add), [`clear()`](#clear)

## Methods

### add()

```ts
add(selector: string, layer?: number): number
```

Adds a rule. Throws a `SyntaxError`, and adds nothing, when the text isn't a selector.

- `selector`: A list of CSS selectors
- `layer`: The rules of a higher layer win over the others, whatever their specificity. Default: `0`
- Returns: the number of the rule: 0, then 1...

See also: [`match()`](#match), [`clear()`](#clear)

### clear()

```ts
clear(): void
```

Removes all the rules. The numbers start again from 0.

See also: [`add()`](#add)

### defineState()

```ts
defineState(name: string, fn: ((node: StyleNode, argument?: string) => boolean) | null): void
```

Gives a function to ask for a state that isn't set on a node.

It's called while a node is matched by `match()` or `signature()`, maybe several times: it must not change the tree.

- `name`: Name of the state
- `fn`: Tells whether the node is in the state. null: nobody to ask anymore
  - `node`: The node
  - `argument`: What the pseudo-class has between its parentheses (`:lang(fr)`)

```js
const rules = new StyleRules();
rules.defineState("enabled", (node) => !node.data.disabled);
rules.add("item:enabled");

console.log(rules.match(new StyleNode("item", "", "", false, { disabled: false })).length);     // 1
```

See also: [`StyleNode.setState()`](stylenode.md#setstate)

### match()

```ts
match(node: StyleNode, pseudoElement?: string): number[]
```

The rules a node matches, the one that wins last: by layer, then specificity, then order.

- `pseudoElement`: Only the rules for this pseudo-element (`"before"`)
- Returns: the numbers of the rules

See also: [`signature()`](#signature), [`matched()`](#matched)

### matched()

```ts
matched(signature: number): number[]
```

What a number given by `signature()` stands for.

- `signature`: What `signature()` returned
- Returns: `[rule, selector, rule, selector...]` in the order of the cascade: each rule, with which selector of its list matched

See also: [`signature()`](#signature)

### signature()

```ts
signature(node: StyleNode, pseudoElement?: string): number
```

A number for what a node matches: the same one for all the nodes that match the same rules by the same selectors.

What is worked out of the rules (a style) can then be made once per number. The numbers last until `clear()`.

- `pseudoElement`: Only the rules for this pseudo-element (`"before"`)
- Returns: the number, 0 when no rule matches

See also: [`match()`](#match), [`matched()`](#matched)
