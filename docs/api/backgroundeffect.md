---
title: BackgroundEffect
description: "What is drawn behind a canvas: the window that is under it, blurred or with other colors, a shader, or a shader that reads what is under"
group: Canvas
---

# BackgroundEffect

What is drawn behind a canvas: the window that is under it, blurred or with other colors, a shader, or a shader that reads what is under.

Given to `Canvas.backgroundEffect`, or to the `effect` of a `BoxStyle`. The same one can be given to several canvases. Only the uniforms of its shader can be changed.

```js
var glass = new Canvas(200, 100);

glass.backgroundEffect = new BackgroundEffect({ blur: 20, radius: 12 });
document.canvas.add(glass);
```

## Constructor

### new BackgroundEffect()

```ts
new BackgroundEffect(options: {
  /** How much what is under is blurred, in points (the standard deviation, as blur() in CSS) */
  blur?: number
  /**
   * Functions of the filter property of CSS: blur(), brightness(), contrast(), saturate(),
   * grayscale(), sepia(), hue-rotate(), invert(), opacity()
   */
  filter?: string
  /**
   * Radius of its four corners in points, or a percentage of its smallest side ('50%'). The
   * one of the box by default, for a canvas that is a box
   */
  radius?: number | string
  /** How far around the canvas it's drawn too, in points */
  spread?: number
  /**
   * A program in SkSL, the language of Skia, whose `half4 main(float2 at)` gives the color of
   * each point, premultiplied by its alpha
   */
  shader?: string
  /** The values of the uniforms of the shader, by their name */
  uniforms?: any
})
```

Creates an effect. Throws when the filter isn't one, when the shader doesn't compile, and for a uniform it doesn't have.

- `options`: What is drawn, all optional

The shader can read two names that nidium declares: `uniform float2 resolution`, the size of the canvas in points, and `uniform shader backdrop`, what is behind it (`backdrop.eval(at)`).

See also: [`Canvas.backgroundEffect`](canvas.md#backgroundeffect)

## Methods

### setUniform()

```ts
setUniform(name: string, value: number | number[] | Float32Array | string): void
```

Changes a uniform of the shader, for each canvas that has this effect.

- `name`: The name of the uniform
- `value`: A number, an array (or a typed array) with its components, or a color for what has three or four of them

```js
var wave = new BackgroundEffect({
    shader: `uniform float time;
             half4 main(float2 at) { return half4(half3(0.5 + 0.5 * sin(at.x / 20 + time)), 1); }`
});

(function draw(time) {
    wave.setUniform("time", (time || 0) / 1000);
    requestAnimationFrame(draw);
})();
```
