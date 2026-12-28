---
title: WebGLRenderingContext
description: "WebGL 1, as on the web: the context returned by Canvas.getContext(\"webgl\"), with the methods and constants of its specification"
group: WebGL and WebGPU
---

# WebGLRenderingContext

WebGL 1, as on the web: the context returned by `Canvas.getContext("webgl")`, with the methods and constants of [its specification](https://registry.khronos.org/webgl/specs/latest/1.0/). The documentation of browsers applies to them.

The objects it creates are standard too (`WebGLBuffer`, `WebGLFramebuffer`, `WebGLProgram`, `WebGLRenderbuffer`, `WebGLShader`, `WebGLTexture`, `WebGLUniformLocation`, `WebGLActiveInfo`, `WebGLShaderPrecisionFormat`), and `getExtension()` returns the extensions that `getSupportedExtensions()` lists.

Specific to nidium:

- `getContext("webgl", attributes)` takes the standard context attributes: `alpha`, `depth`, `stencil`, `antialias`, `premultipliedAlpha`, `preserveDrawingBuffer` (`true` by default on a `Canvas`, `false` on a `<canvas>`).
- The size of the drawing buffer is `drawingBufferWidth` by `drawingBufferHeight`, in pixels: the size of a `Canvas` multiplied by the pixel ratio of the display. On a `Canvas`, `viewport()` is in points (in pixels when a framebuffer is bound, or with `surfaceSize`), and everything else (`scissor()`, `readPixels()`, `gl_FragCoord`) is in pixels. On a `<canvas>`, everything is in pixels.
- `texImage2D()` and `texSubImage2D()` take an `Image`, a canvas, or pixels in the format of an `ImageData` (an object with `data`, `width` and `height`).
- Set `NIDIUM_WEBGL_DEBUG=1` in the environment to print each WebGL error as it happens, with its reason.

A build without ANGLE (`NIDIUM_WEBGL_ANGLE=OFF`) has an older binding, without extensions, context attributes or `drawingBufferWidth`. See [Which build has what](../guide/graphics/webgl.md#which-build-has-what).

The guide covers more: the extensions, lost contexts, unsupported features. See [WebGL](../guide/graphics/webgl.md).

```js
var canvas = new Canvas(200, 200);
document.canvas.add(canvas);

var gl = canvas.getContext("webgl");
var program = gl.createProgram();

[[gl.VERTEX_SHADER, "attribute vec2 position; void main() { gl_Position = vec4(position, 0.0, 1.0); }"],
 [gl.FRAGMENT_SHADER, "void main() { gl_FragColor = vec4(1.0, 0.5, 0.0, 1.0); }"]].forEach(function(source) {
    var shader = gl.createShader(source[0]);

    gl.shaderSource(shader, source[1]);
    gl.compileShader(shader);
    gl.attachShader(program, shader);
});
gl.linkProgram(program);
gl.useProgram(program);

// A triangle
gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, 0, 1]), gl.STATIC_DRAW);
gl.enableVertexAttribArray(0);
gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);

gl.clearColor(0, 0, 0.2, 1);
gl.clear(gl.COLOR_BUFFER_BIT);
gl.drawArrays(gl.TRIANGLES, 0, 3);
```
