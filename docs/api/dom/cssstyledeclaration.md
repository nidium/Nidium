---
title: CSSStyleDeclaration
description: "Properties of CSS and their values: element.style, the style of a rule, and what getComputedStyle() gives (read only)."
---

# CSSStyleDeclaration

Properties of CSS and their values: `element.style`, the `style` of a [rule](cssstylesheet.md#cssstylerule), and what `getComputedStyle()` gives (read only).

Each property has a name in camel case, and its own name in brackets:

```js
box.style.backgroundColor = "teal";
box.style["background-color"] = "teal";
box.style.setProperty("--accent", "#3fbdb9");
```

The ones nidium applies are in [CSS properties](css-properties.md).

## Methods

### getPropertyValue()

```ts
getPropertyValue(name: string): string
```

The value of a property, as it was written. An empty text when it isn't there.

### setProperty()

```ts
setProperty(name: string, value: string, priority?: "" | "important"): void
```

Sets a property. It's the only way to set a custom one (`--accent`), or an `!important`.

### removeProperty()

```ts
removeProperty(name: string): string
```

Removes a property, and returns its value.

### getPropertyPriority()

```ts
getPropertyPriority(name: string): string
```

`"important"`, or an empty text.

### item()

```ts
item(index: number): string
readonly length: number
```

The names of the properties that are there.

## Properties

### cssText

```ts
cssText: string
```

All of it, as text.

### cssFloat

```ts
cssFloat: string
```

The `float` property, whose name is a word of JavaScript. Floats aren't laid out.

### parentRule

```ts
readonly parentRule: CSSRule | null
```

Always null, also for the style of a rule.
