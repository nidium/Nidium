---
title: HTMLCanvasElement
description: "An element that scripts draw in, with a 2D, WebGL or WebGPU context."
---

# HTMLCanvasElement

An element that scripts draw in, with a 2D, WebGL or WebGPU context.

`width` and `height` are the size of its bitmap in pixels, which is stretched to its box. [Canvas, video and audio](../../guide/dom/canvas-and-media.md#canvas) explains how to get a sharp drawing on a Retina display.

## Drawing

### getContext()

```ts
getContext(type: "2d", options?: { record?: boolean }): CanvasRenderingContext2D | null
getContext(type: "webgl", attributes?: WebGLContextAttributes): WebGLRenderingContext | null
getContext(type: "webgl2", attributes?: WebGLContextAttributes): WebGL2RenderingContext | null
getContext(type: "webgpu"): GPUCanvasContext | null
```

Returns the context, the same object each time. A canvas only supports one type of context: asking for another type returns null.

`record` (a nidium addition, read when the context is created) works as in [`Canvas.getContext()`](../canvas.md#getcontext), for a canvas with the `autosize` attribute: its 2D context records the drawing instead of drawing in a texture. The surface always has the size of the element.

See [`CanvasRenderingContext2D`](../canvasrenderingcontext2d.md), [`WebGLRenderingContext`](../webglrenderingcontext.md), [`WebGL2RenderingContext`](../webgl2renderingcontext.md) and [`GPUCanvasContext`](../gpucanvascontext.md).

### toDataURL()

```ts
toDataURL(): string
```

Returns the drawing as the `data:` URL of a PNG. Asking for any other type returns a PNG too.

## Size

### width

```ts
width: number
height: number
```

The size of the bitmap, in pixels, 300 by 150 by default. Setting either clears the drawing.

### autoSize

```ts
autoSize: boolean
```

Makes the bitmap follow the size of the box, in display pixels. A unit of the context is then a point. It's a nidium addition, read when the context is created.

```js
canvas.autoSize = true;
canvas.addEventListener("resize", draw);
```

## Effects

### backgroundEffect

```ts
backgroundEffect: BackgroundEffect | null
```

The effect drawn behind the canvas: the blurred page, or a shader. It's a nidium addition: see [`BackgroundEffect`](../backgroundeffect.md).

## Events

### resize

```ts
addEventListener("resize", (event: Event) => void)
```

Fired with `autoSize` when the box changes size. Draw again when you get it.

### contextlost

```ts
addEventListener("contextlost" | "contextrestored", (event: Event) => void)
```

Fired one after the other when the GPU was lost (on Windows, when its driver is updated or restarted) and the 2D context has another bitmap, empty: draw again on `contextrestored`. Unlike in a browser, the context keeps its state (transform, clip, styles).

### webglcontextlost

```ts
addEventListener("webglcontextlost" | "webglcontextrestored", (event: WebGLContextEvent) => void)
```

Fired when the WebGL context is lost (with `WEBGL_lose_context`, or with the GPU), or restored. Call `preventDefault()` on `webglcontextlost` to allow the context to be restored. `statusMessage` is always empty.
