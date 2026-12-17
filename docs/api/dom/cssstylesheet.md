---
title: CSSStyleSheet
description: "A stylesheet: the one of a <style> or a <link> (their sheet), or one a script makes."
classes: CSSStyleSheet StyleSheet StyleSheetList MediaList CSSRuleList CSSRule CSSGroupingRule CSSStyleRule CSSConditionRule CSSMediaRule CSSSupportsRule CSSKeyframesRule CSSKeyframeRule CSSImportRule CSSLayerBlockRule CSSLayerStatementRule CSSPropertyRule CSSFontFaceRule CSSContainerRule CSSScopeRule CSSStartingStyleRule
---

# CSSStyleSheet

A stylesheet: the one of a `<style>` or a `<link>` (their `sheet`), or one a script makes. Changing its rules changes what is displayed.

```js
const theme = new CSSStyleSheet();
theme.replaceSync(":root { --accent: #3fbdb9; }");
document.adoptedStyleSheets = [theme];
```

## Constructor

### new CSSStyleSheet()

```ts
new CSSStyleSheet(options?: { media?: string, disabled?: boolean })
```

Makes an empty one, for [`document.adoptedStyleSheets`](document.md#adoptedstylesheets).

## Rules

### cssRules

```ts
readonly cssRules: CSSRuleList
readonly rules: CSSRuleList
```

Its rules: a list with a `length`. `rules` is its old name.

### insertRule()

```ts
insertRule(rule: string, index?: number): number
addRule(selector: string, style: string, index?: number): number
```

Adds a rule, at the start by default, and returns where it is. `addRule()` is the old way.

### deleteRule()

```ts
deleteRule(index: number): void
removeRule(index?: number): void
```

Removes a rule.

### replaceSync()

```ts
replaceSync(text: string): void
replace(text: string): Promise<CSSStyleSheet>
```

Replaces everything it has. Only for a sheet made by a script.

## The sheet

### disabled

```ts
disabled: boolean
```

Its rules don't apply.

### media

```ts
media: MediaList
```

The media queries it's for: `mediaText`, `length`, `item()`, `appendMedium()` and `deleteMedium()`.

### href

```ts
readonly href: string | null
readonly title: string | null
readonly type: "text/css"
readonly ownerNode: Element | null
readonly parentStyleSheet: CSSStyleSheet | null
readonly ownerRule: CSSRule | null
```

Where it comes from: its URL, its element, or the sheet that imports it.

## CSSStyleRule

A rule with a selector. All rules are a `CSSRule`.

### selectorText

```ts
selectorText: string
style: CSSStyleDeclaration
readonly cssRules: CSSRuleList
```

Its selector, its properties, and the rules that are nested in it.

### cssText

```ts
readonly cssText: string
readonly parentRule: CSSRule | null
readonly parentStyleSheet: CSSStyleSheet | null
readonly type: number
```

The whole rule as text, and what it's in. Every rule has these.

## The other rules

| Rule | Class | What it has |
|---|---|---|
| `@media` | `CSSMediaRule` | `media`, `conditionText`, `matches`, `cssRules` |
| `@supports` | `CSSSupportsRule` | `conditionText`, `matches`, `cssRules` |
| `@layer` | `CSSLayerBlockRule`, `CSSLayerStatementRule` | `name`, `cssRules`; `nameList` |
| `@import` | `CSSImportRule` | `href`, `media`, `layerName`, `supportsText`, `styleSheet` |
| `@property` | `CSSPropertyRule` | `name`, `syntax`, `inherits`, `initialValue` |
| `@keyframes` | `CSSKeyframesRule`, `CSSKeyframeRule` | `name`, `cssRules`, `length`, `appendRule()`, `deleteRule()`, `findRule()`; `keyText`, `style`. Nothing is animated |
| `@font-face` | `CSSFontFaceRule` | `style`. Fonts are loaded with [`document.loadFont()`](../document.md#loadfont) |
| `@container` | `CSSContainerRule` | `containerName`, `containerQuery`. Its rules are ignored |
| `@scope` | `CSSScopeRule` | `start`, `end`. Its rules are ignored |
| `@starting-style` | `CSSStartingStyleRule` | Its rules are ignored |

The ones that have rules are a `CSSGroupingRule`, with `insertRule()` and `deleteRule()`. `CSSConditionRule` is what the ones with a condition have in common.
