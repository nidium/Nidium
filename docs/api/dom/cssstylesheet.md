---
title: CSSStyleSheet
description: "A stylesheet: the sheet of a <style> or a <link>, or a sheet created by a script."
classes: CSSStyleSheet StyleSheet StyleSheetList MediaList
---

# CSSStyleSheet

A stylesheet: the `sheet` of a `<style>` or a `<link>`, or a sheet created by a script. nidium parses its text once and styles the document with it.

```js
const theme = new CSSStyleSheet();
theme.replaceSync(":root { --accent: #3fbdb9; }");
document.adoptedStyleSheets = [theme];
```

There are no rule objects (`cssRules`, `insertRule()`, `CSSStyleRule`...), only the text of the sheet. To change the
styles of an application, change the text of a `<style>`, replace a sheet created by a script, or better, change
classes and [`element.style`](cssstyledeclaration.md), which cost much less.

## Constructor

### new CSSStyleSheet()

```ts
new CSSStyleSheet(options?: { media?: string, disabled?: boolean, baseURL?: string })
```

Creates an empty sheet, for [`document.adoptedStyleSheets`](document.md#adoptedstylesheets). Each `url()` in its text is relative to `baseURL`. Such a sheet can't import others: its `@import` rules are ignored.

## The text

### replaceSync()

```ts
replaceSync(text: string): void
replace(text: string): Promise<CSSStyleSheet>
```

Replaces the whole text of the sheet. This only works on a sheet created by a script; any other sheet throws a `NotAllowedError`. The sheet of a `<style>` follows the text of its element.

## The sheet

### disabled

```ts
disabled: boolean
```

True if the rules of the sheet don't apply.

### media

```ts
media: MediaList
```

The media queries of the sheet, available as text in `sheet.media.mediaText`. Setting it (or the `media` attribute of
the element) changes when the sheet applies.

### href

```ts
readonly href: string | null
readonly title: string | null
readonly type: "text/css"
readonly ownerNode: Element | null
readonly parentStyleSheet: null
readonly ownerRule: null
```

The origin of the sheet: its URL and its element. An imported sheet (`@import`) is part of the sheet that imports it, not a separate one.

## StyleSheetList

The type of [`document.styleSheets`](document.md#stylesheets): the sheets of the `<style>` and `<link>` elements, in document order. Read them by index, or with `length` and `item()`.
