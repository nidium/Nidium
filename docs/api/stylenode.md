---
title: StyleNode
description: "A node of a tree that CSS selectors are matched against"
group: Style and display
products: [frontend, server]
---

# StyleNode

A node of a tree that CSS selectors are matched against.

It has a name, an id, classes, attributes and states, and nothing else: what it stands for (a canvas, a row of a list, an element of a document) is yours to say. It needs no document, and exists in the frontend, in the server and in the threads.

A tree lasts as long as one of its nodes is kept.

```js
const menu = new StyleNode("menu");
const open = new StyleNode("item"), save = new StyleNode("item");

menu.className = "main wide";
menu.appendChild(open);
menu.appendChild(save);
save.className = "primary";

console.log(save.matches("menu.main > item:last-child"));     // true
console.log(menu.querySelector(".primary") === save);         // true
```

## Constructor

### new StyleNode()

```ts
new StyleNode(name: string, id?: string, className?: string, foldsCase?: boolean, data?: any)
```

A node that is nowhere. Only the name is needed, the rest can be set later.

- `name`: What a type selector compares (`item`)
- `className`: The classes, separated by spaces
- `foldsCase`: See `StyleNode.foldsCase`. Default: `false`
- `data`: See `StyleNode.data`

See also: [`StyleRules`](stylerules.md)

## Properties

### className

```ts
className: string
```

The classes, separated by spaces as in HTML.

See also: [`StyleRules`](stylerules.md)

### data

```ts
data: any
```

Anything, for the application: what the node stands for, to find it from a node a query gives.

See also: [`StyleRules`](stylerules.md)

### firstChild

```ts
readonly firstChild: StyleNode
```

Its first child, or null.

See also: [`StyleRules`](stylerules.md)

### foldsCase

```ts
foldsCase: boolean
```

When true, selectors compare the names of types and attributes in lowercase with the ones of this node, which is what an element of HTML wants.

See also: [`StyleRules`](stylerules.md)

### hasContent

```ts
hasContent: boolean
```

Set to true when the node has something that isn't a node (text): it isn't `:empty` then.

See also: [`StyleRules`](stylerules.md)

### id

```ts
id: string
```

The id, what `#id` compares.

See also: [`StyleRules`](stylerules.md)

### lastChild

```ts
readonly lastChild: StyleNode
```

Its last child, or null.

See also: [`StyleRules`](stylerules.md)

### name

```ts
name: string
```

What a type selector compares.

See also: [`StyleRules`](stylerules.md)

### namespace

```ts
namespace: string
```

Two nodes with the same name and different namespaces aren't of the same type (`:first-of-type`, `:nth-of-type()`). A type selector matches the name whatever the namespace.

See also: [`StyleRules`](stylerules.md)

### nextSibling

```ts
readonly nextSibling: StyleNode
```

The node after it in its parent, or null.

See also: [`StyleRules`](stylerules.md)

### parent

```ts
readonly parent: StyleNode
```

The node it's in, or null.

See also: [`StyleRules`](stylerules.md)

### previousSibling

```ts
readonly previousSibling: StyleNode
```

The node before it in its parent, or null.

See also: [`StyleRules`](stylerules.md)

## Methods

### appendChild()

```ts
appendChild(child: StyleNode): StyleNode
```

Puts a node at the end of this one. A node that is somewhere leaves it first. Throws when a node would be in itself.

- `child`: The node to add

See also: [`insertBefore()`](#insertbefore), [`remove()`](#remove)

### closest()

```ts
closest(selector: string): StyleNode | null
```

The node, or the closest of its parents, that matches.

- `selector`: A list of CSS selectors. A `SyntaxError` is thrown when it isn't one
- Returns: the node found or null

See also: [`matches()`](#matches), [`querySelector()`](#queryselector), [`querySelectorAll()`](#queryselectorall)

### getAttribute()

```ts
getAttribute(name: string): string | null
```

The value of an attribute.

- `name`: Name of the attribute
- Returns: the value, or null without this attribute

See also: [`setAttribute()`](#setattribute), [`removeAttribute()`](#removeattribute)

### getState()

```ts
getState(name: string): boolean | null
```

What `setState()` said of a state.

- `name`: Name of the state
- Returns: true, false, or null when it wasn't set

See also: [`setState()`](#setstate)

### insertBefore()

```ts
insertBefore(child: StyleNode, before: StyleNode | null): StyleNode
```

Puts a node in this one, before one of its children.

- `child`: The node to add
- `before`: The child it goes before, null for the end

See also: [`appendChild()`](#appendchild), [`remove()`](#remove)

### matches()

```ts
matches(selector: string): boolean
```

Whether the node matches one of the selectors of a list.

- `selector`: A list of CSS selectors. A `SyntaxError` is thrown when it isn't one
- Returns: true when it does

See also: [`closest()`](#closest), [`querySelector()`](#queryselector), [`querySelectorAll()`](#queryselectorall)

### querySelector()

```ts
querySelector(selector: string): StyleNode | null
```

The first node under this one that matches, in the order of the tree. `:scope` is this node.

- `selector`: A list of CSS selectors. A `SyntaxError` is thrown when it isn't one
- Returns: the node found or null

See also: [`matches()`](#matches), [`closest()`](#closest), [`querySelectorAll()`](#queryselectorall)

### querySelectorAll()

```ts
querySelectorAll(selector: string): StyleNode[]
```

All the nodes under this one that match, in the order of the tree.

- `selector`: A list of CSS selectors. A `SyntaxError` is thrown when it isn't one

See also: [`matches()`](#matches), [`closest()`](#closest), [`querySelector()`](#queryselector)

### remove()

```ts
remove(): void
```

Takes the node out of what it's in.

See also: [`appendChild()`](#appendchild), [`insertBefore()`](#insertbefore)

### removeAttribute()

```ts
removeAttribute(name: string): void
```

Removes an attribute.

- `name`: Name of the attribute

See also: [`setAttribute()`](#setattribute), [`getAttribute()`](#getattribute)

### setAttribute()

```ts
setAttribute(name: string, value: string): void
```

Gives an attribute to the node, for the selectors like `[name=value]`.

- `name`: Name of the attribute
- `value`: Its value

See also: [`getAttribute()`](#getattribute), [`removeAttribute()`](#removeattribute), [`setInsensitiveAttributes()`](#setinsensitiveattributes)

### setState()

```ts
setState(name: string, value: boolean | null): void
```

Says whether the node is in a state.

Any pseudo-class that isn't about the tree is a state, by its name: `:hover` asks for the state `hover`. None is built in.

- `name`: Name of the state
- `value`: True, false, or null when it isn't known anymore

```js
const item = new StyleNode("item");
item.setState("hover", true);
console.log(item.matches(":hover"));     // true
```

See also: [`getState()`](#getstate), [`StyleRules.defineState()`](stylerules.md#definestate)

## Static methods

### setInsensitiveAttributes()

```ts
setInsensitiveAttributes(names: string[]): void
```

Names the attributes whose values are compared whatever their case, for the nodes that have `foldsCase`. One list for the whole process, to give once.

- `names`: Names of the attributes

```js
StyleNode.setInsensitiveAttributes(["type", "dir"]);
```

See also: [`foldsCase`](#foldscase)

### specificity()

```ts
specificity(selector: string): [ids: number, classes: number, names: number]
```

The specificity of the first selector of a list.

- `selector`: A list of CSS selectors. A `SyntaxError` is thrown when it isn't one
- Returns: how many ids, classes and names it has

```js
console.log(StyleNode.specificity("#main .wide item"));     // 1,1,1
```

See also: [`StyleRules`](stylerules.md)
