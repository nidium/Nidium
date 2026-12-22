---
title: BackgroundEffect
description: "An effect drawn behind a canvas: the window under it, blurred or with other colors, or a shader, which can read the content under the canvas"
group: Canvas
---

# BackgroundEffect

An effect drawn behind a canvas: the window under it, blurred or with other colors, or a shader, which can read the content under the canvas.

Set it as the `Canvas.backgroundEffect` of a canvas, or as the `effect` of a `BoxStyle`. Several canvases can share the same effect. Once it's created, you can only change the uniforms of its shader.

```js
var glass = new Canvas(200, 100);

glass.backgroundEffect = new BackgroundEffect({ blur: 20, radius: 12 });
document.canvas.add(glass);
```

## Constructor

### new BackgroundEffect()

```ts
new BackgroundEffect(options: {
  /** Blur of the content under the canvas, in points (the standard deviation, as blur() in CSS) */
  blur?: number
  /**
   * Functions of the filter property of CSS: blur(), brightness(), contrast(), saturate(),
   * grayscale(), sepia(), hue-rotate(), invert(), opacity()
   */
  filter?: string
  /**
   * Radius of its four corners in points, or a percentage of its smallest side ('50%'). For a
   * canvas that is a box, the default is the radius of the box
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

Creates an effect. Throws if the filter is invalid, if the shader doesn't compile, or if you pass a uniform the shader doesn't have.

- `options`: The settings of the effect, all optional

nidium declares two names the shader can read: `uniform float2 resolution`, the size of the canvas in points, and `uniform shader backdrop`, the content behind it (`backdrop.eval(at)`).

See also: [`Canvas.backgroundEffect`](canvas.md#backgroundeffect)

## Methods

### setUniform()

```ts
setUniform(name: string, value: number | number[] | Float32Array | string): void
```

Changes a uniform of the shader, for every canvas that uses this effect.

- `name`: The name of the uniform
- `value`: A number, an array (or a typed array) of components, or a color for a uniform with three or four components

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
