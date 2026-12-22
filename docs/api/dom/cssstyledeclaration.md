---
title: CSSStyleDeclaration
description: "CSS properties and their values: element.style, or the read-only result of getComputedStyle()."
---

# CSSStyleDeclaration

CSS properties and their values: `element.style`, or the result of `getComputedStyle()`, which is read-only (changing it throws a `NoModificationAllowedError`).

You can use the camel case name of a property, or its CSS name in brackets:

```js
box.style.backgroundColor = "teal";
box.style["background-color"] = "teal";
box.style.setProperty("--accent", "#3fbdb9");
```

The properties nidium applies are listed in [CSS properties](css-properties.md).

## Methods

### getPropertyValue()

```ts
getPropertyValue(name: string): string
```

Returns the value of a property, as it was written, or an empty string if it isn't set.

### setProperty()

```ts
setProperty(name: string, value: string, priority?: "" | "important"): void
```

Sets a property. It's the only way to set a custom property (`--accent`) or an `!important` value.

### removeProperty()

```ts
removeProperty(name: string): string
```

Removes a property, and returns its value.

### getPropertyPriority()

```ts
getPropertyPriority(name: string): string
```

Returns `"important"`, or an empty string.

### item()

```ts
item(index: number): string
readonly length: number
```

The names of the properties that are set, by index, and how many there are.

## Properties

### cssText

```ts
cssText: string
```

The whole declaration, as text.

### cssFloat

```ts
cssFloat: string
```

The `float` property, whose name is a reserved word in JavaScript. Floats aren't laid out.

### parentRule

```ts
readonly parentRule: CSSRule | null
```

Always null.
