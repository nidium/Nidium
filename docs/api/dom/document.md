---
title: Document
description: "The document of an application: it makes elements, and finds them."
---

# Document

The document of an application: it makes elements, and finds them. It's a [`Node`](node.md).

It also has the functions of the [native document](../document.md) of nidium: `loadFont()`, `getFrameStats()`, `getPasteBuffer()`...

## Finding elements

### getElementById()

```ts
getElementById(elementId: string): HTMLElement | null
```

The element that has an `id`, or null.

### querySelector()

```ts
querySelector(selectors: string): Element | null
```

The first element that matches a [selector](selectors.md), or null.

```js
document.querySelector("#list > li.done");
```

### querySelectorAll()

```ts
querySelectorAll(selectors: string): NodeList
```

Every element that matches, in the order of the document. The list doesn't change afterwards.

### getElementsByClassName()

```ts
getElementsByClassName(classNames: string): HTMLCollection
```

The elements that have all these classes, as a live list.

### getElementsByTagName()

```ts
getElementsByTagName(name: string): HTMLCollection
getElementsByTagNameNS(namespace: string | null, localName: string): HTMLCollection
```

The elements that have this name, as a live list. `"*"` is all of them.

### getElementsByName()

```ts
getElementsByName(name: string): NodeList
```

The elements whose `name` attribute is this one, as a live list.

## Creating nodes

### createElement()

```ts
createElement(name: string): HTMLElement
```

Makes an element. It's displayed once it's in the document.

```js
const button = document.createElement("button");
button.textContent = "Save";
document.body.append(button);
```

### createElementNS()

```ts
createElementNS(namespace: string | null, name: string): Element
```

Makes an element of another namespace. An `<svg>` made this way is drawn, with what it has, as one written in the markup.

### createTextNode()

```ts
createTextNode(data: string): Text
```

Makes a [text](text.md).

### createComment()

```ts
createComment(data: string): Comment
```

Makes a comment.

### createDocumentFragment()

```ts
createDocumentFragment(): DocumentFragment
```

Makes a [fragment](documentfragment.md): nodes to insert at once.

### createAttribute()

```ts
createAttribute(name: string): Attr
createAttributeNS(namespace: string | null, name: string): Attr
```

Makes an attribute node. `element.setAttribute()` is simpler, and faster.

### importNode()

```ts
importNode(node: Node, deep?: boolean): Node
```

A copy of a node, of another document for instance. What a `<template>` has is copied this way.

### adoptNode()

```ts
adoptNode(node: Node): Node
```

Takes a node out of where it is, and makes it one of this document. Inserting a node does it too.

### createEvent()

```ts
createEvent(type: string): Event
```

The old way to make an event, for the libraries that still do. Use `new Event()`.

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

The `<head>` element, where a script adds its `<style>`.

### body

```ts
body: HTMLElement
```

The `<body>` element, which has what is in the `<layout>` of the application.

### activeElement

```ts
readonly activeElement: Element | null
```

The element that has the focus, or the body.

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

Makes other documents, which aren't displayed: `createHTMLDocument(title)` and `createDocument(namespace, name, doctype)`. Also `createDocumentType()`.

The document of an application is an `HTMLDocument`, what `createDocument()` makes is an `XMLDocument`.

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

The text of the `<title>` element. The title of the window is [`window.title`](../window.md#title).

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

The directory of the application, as a `file:` URL. Relative URLs start from there.

### defaultView

```ts
readonly defaultView: Window | null
```

The window, or null for a document that isn't displayed.

### hasFocus()

```ts
hasFocus(): boolean
```

Always true for the document of the application. The window tells with its `focus` and `blur` events.

### visibilityState

```ts
readonly visibilityState: "visible"
readonly hidden: false
```

Always visible.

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

Sheets made by a script, which come after the other ones.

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

The layout is in the document, and the module scripts ran. A classic script waits for it to find its elements.

### readystatechange

```ts
addEventListener("readystatechange", (event: Event) => void)
```

`readyState` changed.

### scroll

```ts
addEventListener("scroll", (event: Event) => void)
```

The window was scrolled. At most once per frame.
