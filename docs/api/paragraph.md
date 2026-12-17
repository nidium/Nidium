---
title: Paragraph
description: "A text and its lines: fonts with fallback, ligatures, emojis, right-to-left scripts, lines broken where the language allows it"
group: Text
products: [frontend]
---

# Paragraph

A text and its lines: fonts with fallback, ligatures, emojis, right-to-left scripts, lines broken where the language allows it.

A paragraph is made of text in several styles and of placeholders (boxes that take the place of a character). Once it's laid out for a width it tells where everything is: the lines, the rectangles of a range of text (a selection), where a caret goes, and what is at a point. A 2D context draws it with `drawParagraph()`, and a canvas gets its size from it with `Canvas.setMeasure()`.

The offsets are the ones of the strings of JavaScript (UTF-16 code units): `paragraph.length` is the sum of the `length` of its strings, plus one per placeholder.

```js
var style = new TextStyle({size: 18, color: "#000000"});
var bold = new TextStyle({size: 18, color: "#000000", weight: 700});
var p = new Paragraph();

p.begin(style, {align: "center"});
p.text("Hello ");
p.push(bold);
p.text("world");
p.pop();
p.text(" \u{1F44B}");

var canvas = new Canvas(300, 100);
var ctx = canvas.getContext("2d");

document.canvas.add(canvas);
// 300 pixels wide : returns the height of its lines
var height = p.layout(300);
ctx.drawParagraph(p, 0, (100 - height) / 2);
```

## Constructor

### new Paragraph()

```ts
new Paragraph()
```

Creates an empty paragraph.

- Returns: the paragraph

See also: [`begin()`](#begin)

## Properties

### baseline

```ts
readonly baseline: number
```

How far under the top of the paragraph the baseline of its first line is. Known once the paragraph is laid out.

See also: [`layout()`](#layout)

### height

```ts
readonly height: number
```

Height of the lines. Known once the paragraph is laid out.

See also: [`layout()`](#layout)

### length

```ts
readonly length: number
```

Length of the content: the one of its strings, and one per placeholder.

See also: [`layout()`](#layout)

### lineCount

```ts
readonly lineCount: number
```

Number of lines. Known once the paragraph is laid out.

See also: [`layout()`](#layout)

### longestLine

```ts
readonly longestLine: number
```

Width of the longest line. Known once the paragraph is laid out.

See also: [`layout()`](#layout)

### maxWidth

```ts
readonly maxWidth: number
```

The width from which the text isn't broken in lines. Known once the paragraph is laid out.

See also: [`layout()`](#layout)

### minWidth

```ts
readonly minWidth: number
```

The width under which a word doesn't fit on a line. Known once the paragraph is laid out.

See also: [`layout()`](#layout)

### revision

```ts
readonly revision: number
```

A number that changes each time the lines are made again: what was read from them has to be read again.

See also: [`layout()`](#layout)

### truncated

```ts
readonly truncated: boolean
```

True when some text was left out (`maxLines`). Known once the paragraph is laid out.

See also: [`layout()`](#layout)

## Methods

### begin()

```ts
begin(style: TextStyle, options?: {
  /** 'left', 'right', 'center', 'justify', 'start' (default) or 'end' */
  align?: string
  /** The text is written from right to left ('start' is then the right) */
  rtl?: boolean
  /**
   * Lines are broken at the width given to `layout()` (default). False: only at the line feeds
   * of the text
   */
  wrap?: boolean
  /** The lines after this one aren't made */
  maxLines?: number
  /** What ends the last line when some text is left out (with `maxLines`) */
  ellipsis?: string
}): void
```

Starts the content of the paragraph: what it had is dropped.

Everything added after the paragraph was laid out, drawn or asked for something is ignored, until `begin()` is called again.

- `style`: The style of the text that has no other one
- `options`: How the lines are made, all optional

See also: [`text()`](#text), [`push()`](#push), [`placeholder()`](#placeholder), [`layout()`](#layout)

### caret()

```ts
caret(offset: number): number[]
```

Where a caret is drawn before the character at an offset (after the last one, for the length of the text).

- Returns: the horizontal position of the caret, its top and its height

See also: [`offsetAt()`](#offsetat), [`cluster()`](#cluster)

### cluster()

```ts
cluster(offset: number): number[]
```

The character that has a code unit: what a caret doesn't go into, like a letter with its accents or an emoji made of several ones.

A caret that moves by one character goes to the start or to the end of this range.

- `offset`: Offset of one of its code units
- Returns: the offsets of its start and of its end, then its left, top, width and height (a line feed has no width). null at the end of the text

See also: [`caret()`](#caret), [`rects()`](#rects)

### layout()

```ts
layout(width: number): number
```

Makes the lines of the paragraph for a width. Nothing is done when they were already made for this width.

- `width`: The width of the lines
- Returns: the height of the lines

See also: [`height`](#height), [`lines()`](#lines), [`maxWidth`](#maxwidth)

### lines()

```ts
lines(): number[]
```

The lines of the paragraph.

- Returns: 7 numbers per line: the offsets of its start and of its end, its left, its top, its width, its height, and how far under the top of the paragraph its baseline is

See also: [`layout()`](#layout), [`lineCount`](#linecount)

### offsetAt()

```ts
offsetAt(x: number, y: number): number
```

The offset of the closest place for a caret to a point.

- `x`: Horizontal position, from the left of the paragraph
- `y`: Vertical position, from its top

See also: [`caret()`](#caret)

### placeholder()

```ts
placeholder(width: number, height: number, baseline?: number, align?: number): void
```

Adds a box in the text: a place that is kept in a line, for something that is drawn apart (an image, another canvas).

It counts as one character.

- `baseline`: How far under the top of the box its baseline is, which is put on the one of the text (its bottom by default)
- `align`: 0: the baselines are aligned (default). 1: the middle of the box is the one of the text. 2: its top is the one of the line. 3: its bottom is the one of the line. Default: `0`

See also: [`placeholders()`](#placeholders)

### placeholders()

```ts
placeholders(): number[]
```

Where the lines put the boxes added with `placeholder()`, in the order they were added.

- Returns: 4 numbers per box: left, top, width and height

See also: [`placeholder()`](#placeholder)

### pop()

```ts
pop(): void
```

Ends the last style that was pushed: the text added from now on has the one before it.

See also: [`push()`](#push)

### push()

```ts
push(style: TextStyle): void
```

The text added from now on has this style, until `pop()` is called.

See also: [`pop()`](#pop), [`text()`](#text)

### rects()

```ts
rects(start: number, end: number): number[]
```

The rectangles of a range of text: what a selection covers. One per line, more where the direction of the text changes.

The range has to be made of whole characters (see `cluster()`): a part of one has no rectangle.

- `start`: Offset of the start of the range
- `end`: Offset of its end
- Returns: 4 numbers per rectangle: left, top, width and height

See also: [`cluster()`](#cluster), [`caret()`](#caret)

### text()

```ts
text(text: string): void
```

Adds text, in the last style that was pushed. A line feed ends a line.

See also: [`begin()`](#begin), [`push()`](#push)
