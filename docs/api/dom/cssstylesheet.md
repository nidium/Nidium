---
title: CSSStyleSheet
description: "A stylesheet: the one of a <style> or a <link> (their sheet), or one a script makes."
classes: CSSStyleSheet StyleSheet StyleSheetList MediaList
---

# CSSStyleSheet

A stylesheet: the one of a `<style>` or a `<link>` (their `sheet`), or one a script makes. Its text is given to
nidium as it is, which parses it once and styles with it.

```js
const theme = new CSSStyleSheet();
theme.replaceSync(":root { --accent: #3fbdb9; }");
document.adoptedStyleSheets = [theme];
```

A sheet is its text: there are no rule objects (`cssRules`, `insertRule()`, `CSSStyleRule`...). To change the
styles of an application, change the text of a `<style>`, replace a sheet made by a script, or better, change
classes and [`element.style`](cssstyledeclaration.md), which cost much less.

## Constructor

### new CSSStyleSheet()

```ts
new CSSStyleSheet(options?: { media?: string, disabled?: boolean, baseURL?: string })
```

Makes an empty one, for [`document.adoptedStyleSheets`](document.md#adoptedstylesheets). `baseURL` is what the
`url()` of its text are relative to. Such a sheet imports nothing: its `@import` rules are ignored.

## The text

### replaceSync()

```ts
replaceSync(text: string): void
replace(text: string): Promise<CSSStyleSheet>
```

Replaces everything it has. Only for a sheet made by a script: on any other it throws a `NotAllowedError`. The sheet of a `<style>` follows the text of its element.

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

The media queries it's for, as a text: `sheet.media.mediaText`. Setting it (or the `media` attribute of the
element) changes when the sheet applies.

### href

```ts
readonly href: string | null
readonly title: string | null
readonly type: "text/css"
readonly ownerNode: Element | null
readonly parentStyleSheet: null
readonly ownerRule: null
```

Where it comes from: its URL and its element. A sheet that is imported (`@import`) is a part of the one that imports it, not a sheet of its own.

## StyleSheetList

[`document.styleSheets`](document.md#stylesheets): the sheets of the `<style>` and `<link>` of the document, in
their order, read by their index, with `length` and `item()`.
