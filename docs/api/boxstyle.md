---
title: BoxStyle
description: "What a box of CSS paints of itself: a background, round corners, borders, shadows, an outline"
group: Canvas
---

# BoxStyle

What a box of CSS paints of itself: a background, round corners, borders, shadows, an outline.

`Canvas.setBox()` gives it to a canvas, which then paints it without a script. A style can't be changed once it's created: give the same one to every canvas that looks like this, and another one to a canvas that changes.

```js
var card = new BoxStyle({
    background: "#ffffff", radius: 8, borderWidth: 1, borderColor: "#dddddd",
    shadows: [{y: 2, blur: 8, color: "rgba(0, 0, 0, 0.2)"}]
});
var canvas = new Canvas(200, 100);

canvas.setBox(card);
document.canvas.add(canvas);
```

## Constructor

### new BoxStyle()

```ts
new BoxStyle(options?: {
  /** Color of the box */
  background?: string | number
  /** Radius of its four corners in pixels, or a percentage of its smallest side ('50%') */
  radius?: number | string
  /**
   * Width of its borders in pixels, or an array with the ones of the top, right, bottom and
   * left sides
   */
  borderWidth?: number | number[]
  /** Color of its borders, or an array with the ones of the top, right, bottom and left sides */
  borderColor?: string | number | (string | number | null)[]
  /**
   * Shadows, the first one over the others: objects with `x`, `y`, `blur`, `spread` (0 by
   * default), `color` (black) and `inset` (false), as in box-shadow
   */
  shadows?: any[]
  /**
   * A line around the box: an object with its `width`, its `offset` (how far from the box) and
   * its `color`
   */
  outline?: any
  /** What is drawn behind the box, in its corners */
  effect?: BackgroundEffect
})
```

Creates the style of a box.

- `options`: What the box paints, all optional. Colors are the ones of CSS the 2D context takes, or numbers (0xAARRGGBB)

See also: [`Canvas.setBox()`](canvas.md#setbox)
