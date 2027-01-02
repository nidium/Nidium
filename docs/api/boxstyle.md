---
title: BoxStyle
description: "The look of a CSS box: background, rounded corners, borders, shadows, outline"
group: Canvas
---

# BoxStyle

The look of a CSS box: background, rounded corners, borders, shadows, outline.

Pass it to `Canvas.setBox()`: the canvas then paints it without a script. A style can't be changed once it's created. Use the same one for every canvas that looks the same, and set another one on a canvas that changes.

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
  /**
   * Radius of its corners in pixels, or a percentage of its width and of its height ('50%'). An
   * array has the ones of the top left, top right, bottom right and bottom left corners
   */
  radius?: number | string | (number | string)[]
  /**
   * Width of its borders in pixels, or an array with the widths of the top, right, bottom and
   * left sides
   */
  borderWidth?: number | number[]
  /** Color of its borders, or an array with the colors of the top, right, bottom and left sides */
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

- `options`: The properties of the box, all optional. Colors are CSS colors supported by the 2D context, or numbers (0xAARRGGBB)

See also: [`Canvas.setBox()`](canvas.md#setbox)
