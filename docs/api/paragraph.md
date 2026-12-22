---
title: Paragraph
description: "Text and its lines, with font fallback, ligatures, emojis, right-to-left scripts, and lines broken where the language allows it"
group: Text
---

# Paragraph

Text and its lines, with font fallback, ligatures, emojis, right-to-left scripts, and lines broken where the language allows it.

A paragraph contains text in several styles, and placeholders (boxes that take the place of a character). Once it's laid out for a width, you can get the position of everything: the lines, the rectangles of a range of text (a selection), the caret, and the offset at a point. A 2D context draws it with `drawParagraph()`, and `Canvas.setMeasure()` sizes a canvas from it.

Offsets count UTF-16 code units, as in JavaScript strings. A placeholder counts as one: `paragraph.length` is the length of all its text plus the number of placeholders.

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

## Properties

### baseline

```ts
readonly baseline: number
```

The distance from the top of the paragraph to the baseline of its first line. Known once the paragraph is laid out.

### height

```ts
readonly height: number
```

Height of the lines. Known once the paragraph is laid out.

### length

```ts
readonly length: number
```

The length of the text, plus one per placeholder.

### lineCount

```ts
readonly lineCount: number
```

Number of lines. Known once the paragraph is laid out.

### longestLine

```ts
readonly longestLine: number
```

Width of the longest line. Known once the paragraph is laid out.

### maxWidth

```ts
readonly maxWidth: number
```

The smallest width at which the text doesn't wrap. Known once the paragraph is laid out.

### minWidth

```ts
readonly minWidth: number
```

The smallest width at which every word fits on a line. Known once the paragraph is laid out.

### revision

```ts
readonly revision: number
```

A number that changes each time the lines are built again. Anything you read from the lines before that is out of date.

### truncated

```ts
readonly truncated: boolean
```

True when some text was left out (`maxLines`). Known once the paragraph is laid out.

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

Starts the content of the paragraph. Any previous content is dropped.

Once the paragraph has been laid out, drawn or queried, anything you add is ignored until you call `begin()` again.

- `style`: The default style of the text
- `options`: The settings of the lines, all optional

### caret()

```ts
caret(offset: number): number[]
```

Returns the position of a caret placed before the character at an offset. Pass the length of the text to place it after the last character.

- Returns: the horizontal position of the caret, its top and its height

### cluster()

```ts
cluster(offset: number): number[] | null
```

Returns the range of the character that contains a code unit. A caret can't be placed inside this range: a letter with its accents, for example, or an emoji made of several others.

To move a caret by one character, go to the start or the end of this range.

- `offset`: Offset of one of the character's code units
- Returns: the start and end offsets, then the left, top, width and height (a line feed has no width). null at the end of the text

### layout()

```ts
layout(width: number): number
```

Lays out the lines of the paragraph for a width. Does nothing if they are already laid out for this width.

- `width`: The width of the lines
- Returns: the height of the lines

### lines()

```ts
lines(): number[]
```

Returns the lines of the paragraph.

- Returns: 7 numbers per line: its start and end offsets, its left, top, width and height, and the distance from the top of the paragraph to its baseline

### offsetAt()

```ts
offsetAt(x: number, y: number): number
```

Returns the offset of the caret position closest to a point.

- `x`: Horizontal position, from the left of the paragraph
- `y`: Vertical position, from its top

### placeholder()

```ts
placeholder(width: number, height: number, baseline?: number, align?: number): void
```

Adds a box in the text. It reserves a place in a line for something you draw separately (an image, another canvas).

It counts as one character.

- `baseline`: The distance from the top of the box to its baseline, which is aligned with the baseline of the text. By default, it's the bottom of the box
- `align`: 0: aligns the baselines (default). 1: aligns the middle of the box with the middle of the text. 2: aligns the top of the box with the top of the line. 3: aligns the bottom of the box with the bottom of the line. Default: `0`

### placeholders()

```ts
placeholders(): number[]
```

Returns the position of the boxes added with `placeholder()`, in the order they were added.

- Returns: 4 numbers per box: left, top, width and height

### pop()

```ts
pop(): void
```

Removes the last pushed style. The text you add next uses the style before it.

### push()

```ts
push(style: TextStyle): void
```

Sets the style of the text you add next, until `pop()` is called.

### rects()

```ts
rects(start: number, end: number): number[]
```

Returns the rectangles of a range of text, for a selection for example. There is one per line, or more where the direction of the text changes.

The range has to contain whole characters (see `cluster()`): a part of a character has no rectangle.

- `start`: Offset of the start of the range
- `end`: Offset of its end
- Returns: 4 numbers per rectangle: left, top, width and height

### text()

```ts
text(text: string): void
```

Adds text, in the last pushed style. A line feed ends a line.
