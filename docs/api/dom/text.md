---
title: Text
description: "A text node of the document."
classes: Text Comment
---

# Text

A text node of the document. It's a [`Node`](node.md). A comment is a `Comment`, which has the same members, except those in the last section.

`CDATASection` and `ProcessingInstruction` (with its `target`) exist for documents that aren't HTML. They all extend `CharacterData`.

## Constructor

### new Text()

```ts
new Text(data?: string)
new Comment(data?: string)
```

Creates a text node, or a comment. The same as `document.createTextNode()` and `createComment()`.

## Content

### data

```ts
data: string
readonly length: number
```

The text, and its length in UTF-16 code units.

### appendData()

```ts
appendData(data: string): void
insertData(offset: number, data: string): void
deleteData(offset: number, count: number): void
replaceData(offset: number, count: number, data: string): void
substringData(offset: number, count: number): string
```

Change or read a part of the text.

## Its place

### before()

```ts
before(...nodes: (Node | string)[]): void
after(...nodes: (Node | string)[]): void
replaceWith(...nodes: (Node | string)[]): void
remove(): void
```

The same as for an [element](element.md#before).

### nextElementSibling

```ts
readonly nextElementSibling: Element | null
readonly previousElementSibling: Element | null
```

The next and the previous element in the same parent, or null.

## Texts only

### splitText()

```ts
splitText(offset: number): Text
```

Splits the node in two, and returns the second part, which comes right after it.

### wholeText

```ts
readonly wholeText: string
```

The text of this node joined with that of the text nodes right next to it.
