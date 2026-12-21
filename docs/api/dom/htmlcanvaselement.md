---
title: HTMLCanvasElement
description: "An element a script draws in, with a 2D, a WebGL or a WebGPU context."
---

# HTMLCanvasElement

An element a script draws in, with a 2D, a WebGL or a WebGPU context.

`width` and `height` are the pixels of its bitmap, which is stretched to its box: [Canvas, video and audio](../../guide/dom/canvas-and-media.md#canvas) says how to be sharp on a Retina display.

## Drawing

### getContext()

```ts
getContext(type: "2d", options?: { record?: boolean }): CanvasRenderingContext2D | null
getContext(type: "webgl", attributes?: WebGLContextAttributes): WebGLRenderingContext | null
getContext(type: "webgl2", attributes?: WebGLContextAttributes): WebGL2RenderingContext | null
getContext(type: "webgpu"): GPUCanvasContext | null
```

Its context, the same one each time. A canvas only has one kind: asking for another one gives null.

`record` (an addition of nidium, read when the context is made) is the one of [`Canvas.getContext()`](../canvas.md#getcontext), for a canvas with the `autosize` attribute: its 2D context records what is drawn instead of drawing it in a texture. The size of the surface is always the one of the element.

See [`CanvasRenderingContext2D`](../canvasrenderingcontext2d.md), [`WebGLRenderingContext`](../webglrenderingcontext.md), [`WebGL2RenderingContext`](../webgl2renderingcontext.md) and [`GPUCanvasContext`](../gpucanvascontext.md).

### toDataURL()

```ts
toDataURL(): string
```

What is drawn, as the `data:` URL of a PNG. Any other type asked gives a PNG too.

## Size

### width

```ts
width: number
height: number
```

The size of its bitmap, in pixels: 300 by 150 by default. Setting one clears what is drawn.

### autoSize

```ts
autoSize: boolean
```

Makes the bitmap follow the box, in the pixels of the display: a unit of the context is then a point. It's an addition of nidium, read when the context is made.

```js
canvas.autoSize = true;
canvas.addEventListener("resize", draw);
```

## Effects

### backgroundEffect

```ts
backgroundEffect: BackgroundEffect | null
```

What is drawn behind it: the page blurred, or a shader. It's an addition of nidium: see [`BackgroundEffect`](../backgroundeffect.md).

## Events

### resize

```ts
addEventListener("resize", (event: Event) => void)
```

With `autoSize`, the size of its box changed: draw again.

### webglcontextlost

```ts
addEventListener("webglcontextlost" | "webglcontextrestored", (event: WebGLContextEvent) => void)
```

Its WebGL context was lost, or is back. Call `preventDefault()` on the first one to let it come back. `statusMessage` is always empty.
