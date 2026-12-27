---
title: DisplayStyle
description: "The style of an element of a DisplayTree: its kind of box, its layout, its look, its text"
group: Style and display
---

# DisplayStyle

The style of an element of a `DisplayTree`: its kind of box, its layout, its look, its text.

A style can't be changed once it's created. Use the same one for every node that looks the same.

## Constructor

### new DisplayStyle()

```ts
new DisplayStyle(options?: {
  /** 'block' (default), 'flex', 'inline', 'inline-block', 'inline-flex' or 'contents' */
  display?: string
  /**
   * The layout of the box, as `Canvas.setLayout()` takes it. `block`, `flex` and `atom` are
   * for a box that is a child of a block, an item of a flex container, or a box in a
   * text
   */
  layout?: any
  block?: any
  flex?: any
  atom?: any
  /** What the box paints */
  box?: BoxStyle
  /** The style of its text */
  text?: TextStyle
  /** From 0 to 1 */
  opacity?: number
  /** True for a box that its layout places: it isn't a part of the text around it */
  outOfFlow?: boolean
  /**
   * False for an inline element that has something of a box: it's then a box in the text, not
   * a span of it
   */
  plain?: boolean
  /** False for a box whose text has its own canvas */
  ownsText?: boolean
  /** True for a flex container in a row: its texts get narrower */
  row?: boolean
  /** The wheel scrolls its content horizontally */
  scrollX?: boolean
  /** The wheel scrolls its content vertically */
  scrollY?: boolean
  /** True for a long list, or one of its rows, whose content is always built, even far out of view */
  whole?: boolean
  /**
   * False: a box that scrolls doesn't keep what is in view in place when something above it changes, or, on a box
   * inside, this box isn't the one kept in place. Default: true
   */
  scrollAnchor?: boolean
  /** Lines drawn on its text: 1 under it, 2 over it, 4 through it */
  decoration?: number
  /** Color of these lines */
  decorationColor?: string | number
  /** 'solid', 'double', 'dotted', 'dashed' or 'wavy' */
  decorationStyle?: string
  /** As a span: the color behind its text */
  background?: string | number
  /** As a span: how far under its line its text is */
  baselineShift?: number
  /** No line or background on its text */
  hidden?: boolean
  /**
   * "none": the mouse goes through the box, to what is under it, and `DisplayTree.nodeAt()` doesn't find it. "auto": it
   * doesn't. By default, what the parent says
   */
  pointerEvents?: "auto" | "none"
  /** 'left', 'right', 'center', 'justify', 'start' or 'end' */
  align?: string
  /** Right to left */
  rtl?: boolean
  /** False keeps each paragraph on one line */
  wrap?: boolean
  /** The most lines a paragraph has: what is left out ends with an ellipsis */
  maxLines?: number
  /** Several white spaces are one (true by default) */
  collapse?: boolean
  /** New lines are kept */
  newlines?: boolean
  /** Its text doesn't break, in a paragraph that does */
  nowrap?: boolean
  /** 'uppercase', 'lowercase' or 'capitalize' */
  transform?: string
  /** As a box in a text: its top margin */
  atomTop?: number
  /** The sum of its left and right margins */
  atomWidth?: number
  /** The sum of its top and bottom margins */
  atomHeight?: number
  /**
   * How it's placed in its line: 0 on the baseline, 1 in the middle, 2 at the top, 3 at the
   * bottom
   */
  atomAlign?: number
})
```

Creates a style.

- `options`: The properties of the style, all optional

See also: [`DisplayNode.setStyle()`](displaynode.md#setstyle)
