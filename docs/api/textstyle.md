---
title: TextStyle
description: "The style of a part of a text: its font, its color, and the decorations drawn on it and behind it"
group: Text
---

# TextStyle

The style of a part of a text: its font, its color, and the decorations drawn on it and behind it.

A style can't be changed once it's created. You can use it in any number of paragraphs.

```js
var normal = new TextStyle({family: "Helvetica Neue", size: 16, color: "#222222"});
var link = new TextStyle({family: "Helvetica Neue", size: 16, color: "#0066cc", decoration: 1});
```

## Constructor

### new TextStyle()

```ts
new TextStyle(options?: {
  /** Another style: what the options don't give is what it has */
  base?: TextStyle
  /**
   * The name of a font, or an array of names: the first one that exists is used, the fonts of
   * the system give the characters it doesn't have (emojis...). A font loaded with
   * `document.loadFont()` is found by its name
   */
  family?: string | string[]
  /** Size of the font in pixels (16 by default) */
  size?: number
  /** Weight of the font, from 100 to 900 (400 by default, 700 is bold) */
  weight?: number
  /** Italic text */
  italic?: boolean
  /** Color of the text: a CSS color, or a number (0xAARRGGBB) */
  color?: string | number
  /**
   * Height of a line in pixels. What is over the height of the font goes above and under the
   * text, in halves. The font gives it by default
   */
  lineHeight?: number
  /** Space added after each character, in pixels */
  letterSpacing?: number
  /** Space added to each space, in pixels */
  wordSpacing?: number
  /** How far under its line the text is drawn, in pixels (negative: above) */
  baselineShift?: number
  /** Lines drawn on the text: 1 under it, 2 over it, 4 through it, or a sum of them */
  decoration?: number
  /** Color of these lines (the color of the text by default) */
  decorationColor?: string | number
  /** 'solid' (default), 'double', 'dotted', 'dashed' or 'wavy' */
  decorationStyle?: string
  /** Thickness of these lines, relative to the thickness the font defines (1 by default) */
  decorationThickness?: number
  /** Color drawn behind the text */
  background?: string | number
  /**
   * Shadows of the text, in one flat array: the horizontal offset, the vertical offset, the radius
   * of the blur and the color of each one. Two shadows: `[0, 1, 2, "black", 0, 0, 8, "blue"]`
   */
  shadows?: any[]
})
```

Creates a text style.

- `options`: The properties of the style, all optional

See also: [`Paragraph.begin()`](paragraph.md#begin), [`Paragraph.push()`](paragraph.md#push)
