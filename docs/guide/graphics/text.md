---
title: Text
---

# Text

This page covers rich text: `TextStyle` (the look of a run of text), `Paragraph` (a text laid
out in lines, with fonts, fallback, shaping, bidi, and the geometry an editor needs), drawing it with
`ctx.drawParagraph()`, sizing a canvas from it with `canvas.setMeasure()`, and fonts
(`document.loadFont()`, the system fonts). It ends with the features and limits of the 2D context's plain
`fillText()`. A standard application doesn't need these classes for its text, because the DOM uses them for you
([The standard DOM](../dom/overview.md)). Use them directly for text drawn in a `<canvas>` or a native
canvas.

- [Quick example](#quick-example)
- [TextStyle](#textstyle)
- [Paragraph](#paragraph)
- [Geometry: lines, rectangles, carets](#geometry-lines-rectangles-carets)
- [A canvas sized by its text](#a-canvas-sized-by-its-text)
- [Fonts](#fonts)
- [Text in the 2D context](#text-in-the-2d-context)
- [Costs](#costs)
- [Pitfalls](#pitfalls)

HarfBuzz shapes the text and Skia's paragraph library (skparagraph) lays it out. You get fonts with fallback
(emoji, scripts the first font doesn't support), ligatures and kerning, right-to-left and mixed directions,
line breaks where the language allows them, and grapheme clusters.

## Quick example

```js
const body = new TextStyle({ size: 16, color: "#222222", lineHeight: 24 });
const bold = new TextStyle({ size: 16, color: "#222222", lineHeight: 24, weight: 700 });

const p = new Paragraph();
p.begin(body, { align: "left" });
p.text("Hello ");
p.push(bold);
p.text("world");
p.pop();
p.text(" \u{1F44B}, this line wraps when the canvas is narrow.");

const canvas = new Canvas(300, 100);
const ctx = canvas.getContext("2d", { record: true });  // repainted as a whole: no texture needed
canvas.addEventListener("paint", () => {
    ctx.clearRect(0, 0, 300, 100);
    p.layout(300);                      // lines for this width (returns their height)
    ctx.drawParagraph(p, 0, 0);
});
```

## TextStyle

`new TextStyle(options)` creates a style. A style can't be changed once created, but any number of paragraphs can
share it. Every option is optional:

| Option | Meaning |
|---|---|
| `family` | A font name, or an array of names tried in order. Fonts loaded with `document.loadFont()` are found by their name (any case), then the system fonts. Characters missing from all of them come from a font the system chooses. Default: "Helvetica Neue" on macOS, "Segoe UI" on Windows, fontconfig's default font on Linux. |
| `size` | Font size in points. Default 16. |
| `weight` | 1 to 1000, 400 by default, 700 is bold. Picks the face of the family with that weight. |
| `italic` | `true` for the italic face. |
| `color` | A CSS color string (as in the 2D context) or a number `0xAARRGGBB`. Default black. |
| `lineHeight` | Height of a line in points. Any space beyond the height of the font is split above and under the text. Default: the line height of the font. |
| `letterSpacing` | Points added after each character. |
| `wordSpacing` | Points added to each space. |
| `baselineShift` | Distance under the line at which the text is drawn, in points (negative: above). |
| `decoration` | Lines drawn on the text: 1 under, 2 over, 4 through, or a sum. |
| `decorationColor` | Color of these lines (the text's by default). Only read with `decoration`. |
| `decorationStyle` | `"solid"` (default), `"double"`, `"dotted"`, `"dashed"`, `"wavy"`. Only read with `decoration`. |
| `decorationThickness` | Thickness relative to the font's (1 by default). Only read with `decoration`. |
| `background` | A color drawn behind the text. |
| `shadows` | A flat array, 4 entries per shadow: `[offsetX, offsetY, blur, color, ...]`. The blur is a radius, as in CSS. |

Invalid options are ignored, not reported.

## Paragraph

```js
const p = new Paragraph();
p.begin(style, options);   // starts the content: what the paragraph had is dropped
p.text("...");             // in the last style pushed
p.push(otherStyle);        // the text added from now on has this style...
p.pop();                   // ...until pop()
p.placeholder(width, height, baseline, align);   // a box in the line, counts as one character
const height = p.layout(width);
```

`begin(style, options)`: `style` (required) applies to all the text that has no other style, and sets
the height of an empty paragraph. `options`:

| Option | |
|---|---|
| `align` | `"left"`, `"right"`, `"center"`, `"justify"`, `"start"` (default), `"end"` |
| `rtl` | `true`: written right to left (`"start"` is then the right) |
| `wrap` | `true` (default): lines break at the width passed to `layout()`. `false`: only at the line feeds of the text. A word longer than the width is broken. |
| `maxLines` | The maximum number of lines. The lines after it aren't made. |
| `ellipsis` | The string that ends the last line when text was left out, e.g. `"…"`. Without `maxLines`, the text is cut to one line. |

`text(string)`: a line feed (`\n`) ends a line; tabs are replaced by spaces.

`placeholder(width, height, baseline, align)` keeps room in a line for something you draw separately (an image,
another canvas). `baseline` is the distance from the top of the box to its baseline (default: its height, so the
bottom of the box sits on the baseline of the text). `align`: 0 baselines aligned (default), 1 the middle
of the box on the middle of the text, 2 its top at the top of the line, 3 its bottom at the bottom of the
line. `placeholders()` returns their final positions.

**A paragraph is built the first time you lay it out, draw it, or read anything from it.** After that, `text()`,
`push()`, `pop()` and `placeholder()` are ignored until the next `begin()`. To change a text, call
`begin()` and add everything again.

`layout(width)` makes the lines for a width and returns their height. It does nothing when the paragraph
is already laid out for this width. Call it before reading any geometry: getters and methods use the last
width the paragraph was laid out for. That's 0 for a new paragraph (one word per line), or the width the layout
chose for a canvas that measures with it.

Properties (read-only):

| Property | |
|---|---|
| `height` | Height of the lines. |
| `longestLine` | Width of the longest line. |
| `minWidth` | Width of the longest word: the narrowest width without overflow. |
| `maxWidth` | Width of the text on one line (without wrapping): its natural width. |
| `baseline` | Distance from the top to the baseline of the first line. |
| `lineCount` | Number of lines. |
| `length` | Length of the text in UTF-16 code units, plus 1 per placeholder. |
| `truncated` | `true` when `maxLines` left lines out. |
| `revision` | A number that changes each time the lines are made again (other text or other width). |

`ctx.drawParagraph(paragraph, x, y)` draws it on a 2D context with its top left corner at (x, y), as it was
last laid out (call `layout()` with the width you draw it in first).

## Geometry: lines, rectangles, carets

All offsets are UTF-16 code units, as JS strings count them: `"\u{1F600}".length` is 2. Results are flat
arrays of numbers, in points relative to the top left of the paragraph.

| Method | Returns |
|---|---|
| `lines()` | 7 numbers per line: `start`, `end` (without the line break), `left`, `top`, `width`, `height`, `baseline` (from the top of the paragraph). A text that ends with a line break has an empty last line, after it. |
| `rects(start, end)` | `[x, y, width, height, ...]`: the area covered by the characters from `start` to `end`, one rectangle per line and per direction run (use it to draw a selection). |
| `placeholders()` | `[x, y, width, height, ...]`, one per placeholder. |
| `caret(offset)` | `[x, top, height]`: the position of a caret before the character at `offset`. For an offset inside a character, it's the end of the character. |
| `cluster(offset)` | `[start, end, x, y, width, height]`: the character (grapheme cluster: a letter and its accents, an emoji made of several code points) that contains the code unit at `offset`, with its box. `null` at the end of the text. A line feed has no width. |
| `offsetAt(x, y)` | The caret offset closest to a point: always at the edge of a character, never inside one. |

Skia only handles whole characters: `rects()` of a range that cuts a character returns nothing. Use
`cluster()` to move a caret by characters (or `Intl.Segmenter` on the string).

```js
// Selection rectangles and the caret, for an editor
p.layout(width);
const r = p.rects(selStart, selEnd);
for (let i = 0; i < r.length; i += 4) ctx.fillRect(r[i], r[i + 1], r[i + 2], r[i + 3]);
ctx.drawParagraph(p, 0, 0);
const [x, top, h] = p.caret(selEnd);
ctx.fillRect(x, top, 1, h);
// Click: offset under the mouse
canvas.addEventListener("mousedown", (e) => { selStart = selEnd = p.offsetAt(e.layerX, e.layerY); });
```

## A canvas sized by its text

`canvas.setMeasure(paragraph)` makes the paragraph the measure function of the canvas's Yoga node. The
layout asks the paragraph for its height at the width set by the parent, and the canvas's first baseline is
the paragraph's (for `alignItems: "baseline"`). After `setMeasure(null)`, the style decides the size again.

- The canvas must be a leaf: on a canvas that has children the call is ignored. Put the text in a canvas
  of its own.
- Call `setMeasure(paragraph)` again after `begin()`: Yoga remembers the size of the old text, and this makes it
  measure again.
- A canvas that isn't stretched (e.g. `alignSelf: "flex-start"` in a column) is as wide as its text
  (`Math.ceil(maxWidth)`), or as wide as it can be when the text wraps.
- The layout lays the paragraph out for the widths it tries. When you draw, call `p.layout(width)`
  with the width you draw in (`canvas.layoutWidth`).

```js
const label = new Canvas();          // no size: the text gives it
const ctx = label.getContext("2d", { record: true });
label.setMeasure(p);
column.add(label);
label.addEventListener("paint", () => {
    ctx.clearRect(0, 0, label.layoutWidth, label.layoutHeight);
    p.layout(label.layoutWidth);
    ctx.drawParagraph(p, 0, 0);
});
// Later, another text:
p.begin(body); p.text("New text"); label.setMeasure(p); label.requestPaint();
```

## Fonts

### Loading a font file

```js
document.loadFont({ file: "fonts/Inter-Regular.ttf", name: "Inter" });   // true when loaded
document.loadFont({ file: "fonts/Inter-Bold.ttf", name: "Inter" });
new TextStyle({ family: "Inter", weight: 700 });   // the bold file
```

- `file`: a path relative to the application (TTF, OTF...). Paths can't leave the directory of the
  application: an absolute path elsewhere, or a `file://` URL, returns `false`. See [Files and storage](../system/files.md).
  The file is read synchronously.
- `name`: the family name, case-insensitive. nidium looks up loaded fonts before system
  fonts, so a loaded font replaces a system font of the same name.
- A variable font has all its weights: `new TextStyle({ family: "Inter", weight: 450 })`.
- Several files can be loaded under one name. Paragraphs pick the face from `weight` and `italic`. The 2D
  context (`fontFamily`) uses the last file loaded under that name.
- Returns `false` when the file can't be read or isn't a font.
- The fonts of `@font-face` in the stylesheets of a document have their name here too. One that is on a server isn't there at
  once: draw again later. See [Fonts](../dom/layout-and-text.md#fonts).

### Fonts of the system

You can use the name of any installed family: `"Menlo"`, `"Hiragino Sans"`, `"Arial"`. On macOS the system font
(San Francisco) isn't a listed family: use the name `".AppleSystemUIFont"` (the DOM maps `system-ui` to it;
`TextStyle` doesn't recognize `"system-ui"` or `"sans-serif"` and uses the default font for them). An unknown name
also selects the default font, without an error. On Windows, the system font is `"Segoe UI"`. On Linux the fonts come from fontconfig, and the boundaries of
lines and words from the system's ICU (`libicuuc`, loaded when the first paragraph is made).

## Text in the 2D context

`ctx.fillText(text, x, y)`, `strokeText()`, `measureText()` (only `width`) and `breakText(text,
maxWidth)` draw and measure with one font (`fontFamily`, `fontSize`, `fontStyle`: see
[Canvas and 2D](canvas.md#text-in-the-2d-context)), without shaping and without fallback:

| | `fillText()` | `Paragraph` |
|---|---|---|
| Fonts | one, synthetic bold/italic | families with fallback, real faces |
| Emoji, scripts missing from the font | missing glyphs | from the system fonts |
| Ligatures, kerning, complex scripts, bidi | no | yes |
| Line breaking | `breakText()`: simple word wrap | by language rules, `maxLines`, ellipsis |
| Several styles | one call per style, positioned by hand | `push()`/`pop()` |
| Geometry (carets, selection, hit test) | `measureText().width` | `lines()`, `rects()`, `caret()`, `offsetAt()` |
| Default size | 12 | 16 |

Use `fillText()` for short labels in one font (numbers on a chart), a `Paragraph` for everything else.

## Costs

- Building and laying out a short label takes about 7 µs (measured: 1,000 paragraphs of a few words,
  created, filled and laid out, in 7 ms).
- `layout(width)` costs nothing if the paragraph already has that width. A new width makes the lines again; a text of
  11,000 characters takes about 1 ms.
- `TextStyle` objects are cheap to create, but sharing them is free.
- Rebuilding is the expensive part: `begin()` and `text()` discard the shaping. Keep a paragraph per text and
  rebuild it only when the text or its styles change, not at each frame. The DOM works this way: one step of
  a window resize on a long document (421 paragraphs) takes 2 ms.
- A canvas measured by a paragraph is measured during the layout, for each width Yoga tries: one
  paragraph per measured canvas, no extra work on your side.
- `drawParagraph()` records the text (cheap) on a canvas without a surface. Such a record isn't one shape,
  so a translucent canvas with a paragraph is drawn in a layer until it has been unchanged for 3 frames ([Canvas and 2D](canvas.md)).

## Pitfalls

- Don't read anything before `layout(width)`: a new paragraph is laid out for a width of 0 the first time you
  read from it (`height` of "Hello world" is then several lines).
- Text added after the paragraph was laid out, drawn or queried is silently ignored. Start again with
  `begin()`.
- After `begin()` on a paragraph passed to `setMeasure()`, call `setMeasure()` again, or the canvas keeps
  the old size.
- `setMeasure()` on a canvas with children does nothing.
- Offsets are UTF-16 code units: an emoji is 2 or more, a placeholder is 1. Never put a caret inside a
  character: use `cluster()` and `offsetAt()`.
- `lines()` returns 7 numbers per line, `rects()` and `placeholders()` 4 per box, as flat arrays of numbers.
- `document.loadFont()` paths are relative to the application and can't leave its directory.
- `"system-ui"` and `"sans-serif"` aren't font names for `TextStyle`; for the system font, use
  `".AppleSystemUIFont"` on macOS and `"Segoe UI"` on Windows.
