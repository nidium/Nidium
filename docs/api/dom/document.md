---
title: Document
description: "The document of an application, used to create and find elements."
---

# Document

The document of an application, used to create and find elements. It's a [`Node`](node.md).

It also has the functions of nidium's [native document](../document.md): `loadFont()`, `getFrameStats()`, `getPasteBuffer()`...

## Finding elements

### getElementById()

```ts
getElementById(elementId: string): HTMLElement | null
```

Returns the element with this `id`, or null.

### querySelector()

```ts
querySelector(selectors: string): Element | null
```

Returns the first element that matches a [selector](selectors.md), or null.

```js
document.querySelector("#list > li.done");
```

### querySelectorAll()

```ts
querySelectorAll(selectors: string): NodeList
```

Returns all the elements that match, in document order. The list isn't live.

### getElementsByClassName()

```ts
getElementsByClassName(classNames: string): HTMLCollection
```

Returns the elements that have all these classes, as a live list.

### getElementsByTagName()

```ts
getElementsByTagName(name: string): HTMLCollection
getElementsByTagNameNS(namespace: string | null, localName: string): HTMLCollection
```

Returns the elements with this tag name, as a live list. `"*"` matches all of them.

### getElementsByName()

```ts
getElementsByName(name: string): NodeList
```

Returns the elements with this `name` attribute, as a live list.

## Creating nodes

### createElement()

```ts
createElement(name: string): HTMLElement
```

Creates an element. It's displayed once it's in the document.

```js
const button = document.createElement("button");
button.textContent = "Save";
document.body.append(button);
```

### createElementNS()

```ts
createElementNS(namespace: string | null, name: string): Element
```

Creates an element in another namespace. An `<svg>` created this way is drawn with its content, like an `<svg>` written in the markup.

### createTextNode()

```ts
createTextNode(data: string): Text
```

Creates a [text node](text.md).

### createComment()

```ts
createComment(data: string): Comment
```

Creates a comment.

### createDocumentFragment()

```ts
createDocumentFragment(): DocumentFragment
```

Creates a [fragment](documentfragment.md), used to insert several nodes at once.

### createAttribute()

```ts
createAttribute(name: string): Attr
createAttributeNS(namespace: string | null, name: string): Attr
```

Creates an attribute node. `element.setAttribute()` is simpler, and faster.

### importNode()

```ts
importNode(node: Node, deep?: boolean): Node
```

Returns a copy of a node, for instance from another document. Use it to copy the content of a `<template>`.

### adoptNode()

```ts
adoptNode(node: Node): Node
```

Removes a node from its parent and moves it to this document. Inserting a node does this too.

### createEvent()

```ts
createEvent(type: string): Event
```

The old way to create an event, for libraries that still use it. Use `new Event()` instead.

## Its elements

### documentElement

```ts
readonly documentElement: HTMLElement
```

The `<html>` element. Scroll the window with it: `document.documentElement.scrollTop = 0`.

### head

```ts
readonly head: HTMLHeadElement
```

The `<head>` element, where a script can add a `<style>`.

### body

```ts
body: HTMLElement
```

The `<body>` element, which contains the `<layout>` of the application.

### activeElement

```ts
readonly activeElement: Element | null
```

The focused element, or the body.

### forms

```ts
readonly forms: HTMLCollection
readonly images: HTMLCollection
readonly links: HTMLCollection
readonly scripts: HTMLCollection
```

Live lists of the `<form>`, `<img>`, `<a href>` and `<script>` elements.

### doctype

```ts
readonly doctype: DocumentType | null
```

The doctype node: `<!DOCTYPE html>`.

### implementation

```ts
readonly implementation: DOMImplementation
```

Creates other documents, which aren't displayed: `createHTMLDocument(title)` and `createDocument(namespace, name, doctype)`. Also `createDocumentType()`.

The document of an application is an `HTMLDocument`; `createDocument()` returns an `XMLDocument`.

## State

### readyState

```ts
readonly readyState: "loading" | "interactive" | "complete"
```

`"loading"` while the classic scripts run, `"interactive"` once the layout is in the body, `"complete"` after the module scripts.

### title

```ts
title: string
```

The text of the `<title>` element. To change the window title, use [`window.title`](../window.md#title).

### dir

```ts
dir: string
```

The `dir` attribute of the `<html>` element.

### URL

```ts
readonly URL: string
readonly documentURI: string
```

The directory of the application, as a `file:` URL. Relative URLs are resolved from this directory.

### defaultView

```ts
readonly defaultView: Window | null
```

The window, or null for a document that isn't displayed.

### hasFocus()

```ts
hasFocus(): boolean
```

Always true for the document of the application. To follow the focus of the window, use its `focus` and `blur` events.

### visibilityState

```ts
readonly visibilityState: "visible"
readonly hidden: false
```

The document is always visible.

## Stylesheets

### styleSheets

```ts
readonly styleSheets: StyleSheetList
```

The sheets of the `<style>` and `<link>` elements. See [`CSSStyleSheet`](cssstylesheet.md).

### adoptedStyleSheets

```ts
adoptedStyleSheets: CSSStyleSheet[]
```

Sheets created by a script, applied after the other sheets.

```js
const sheet = new CSSStyleSheet();
sheet.replaceSync(".card { padding: 16px; }");
document.adoptedStyleSheets = [sheet];
```

## Events

### DOMContentLoaded

```ts
addEventListener("DOMContentLoaded", (event: Event) => void)
```

Fired when the layout is in the document and the module scripts have run. A classic script has to wait for it before looking for elements.

### readystatechange

```ts
addEventListener("readystatechange", (event: Event) => void)
```

Fired when `readyState` changes.

### scroll

```ts
addEventListener("scroll", (event: Event) => void)
```

Fired when the window is scrolled, at most once per frame.
