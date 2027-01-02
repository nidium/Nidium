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
   * grayscale(), sepia(), hue-rotate(), invert(), opacity(). And the built-in effects: liquid-glass()
   */
  filter?: string
  /**
   * Radius of its corners in points, or a percentage of its width and of its height ('50%'). An
   * array has the ones of the top left, top right, bottom right and bottom left corners. For a
   * canvas that is a box, the default is the radius of the box
   */
  radius?: number | string | (number | string)[]
  /** How far around the canvas it's drawn too, in points */
  spread?: number
  /**
   * A program in SkSL, the language of Skia, whose `half4 main(float2 at)` gives the color of
   * each point, premultiplied by its alpha
   */
  shader?: string
  /** The values of the uniforms of the shader, or of the parameters of a built-in effect, by their name */
  uniforms?: any
})
```

Creates an effect. Throws if the filter is invalid, if the shader doesn't compile, if there's both a shader and a built-in effect, or if you pass a uniform the shader doesn't have.

- `options`: The settings of the effect, all optional

nidium declares two names the shader can read: `uniform float2 resolution`, the size of the canvas in points, and `uniform shader backdrop`, the content behind it (`backdrop.eval(at)`).

`filter` also takes the [built-in effects](../guide/graphics/effects.md):

```js
glass.backgroundEffect = new BackgroundEffect({ filter: "blur(1px) liquid-glass(depth 40px)", radius: 20 });
glass.backgroundEffect.setUniform("depth", 60);
```

See also: [`Canvas.backgroundEffect`](canvas.md#backgroundeffect)

## Methods

### setUniform()

```ts
setUniform(name: string, value: number | number[] | Float32Array | string): void
```

Changes a uniform of the shader, or a parameter of the built-in effect, for every canvas that uses this effect.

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
