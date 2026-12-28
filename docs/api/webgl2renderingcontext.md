---
title: WebGL2RenderingContext
description: "WebGL 2, as on the web: the context returned by Canvas.getContext(\"webgl2\"), with the methods and constants of its specification, which includes all of WebGL 1"
group: WebGL and WebGPU
---

# WebGL2RenderingContext

WebGL 2, as on the web: the context returned by `Canvas.getContext("webgl2")`, with the methods and constants of [its specification](https://registry.khronos.org/webgl/specs/latest/2.0/), which includes all of WebGL 1. You can write shaders in GLSL ES 3.00 (`#version 300 es`).

It uses the WebGL 1 objects, plus `WebGLQuery`, `WebGLSampler`, `WebGLSync`, `WebGLTransformFeedback` and `WebGLVertexArrayObject`. `getSupportedExtensions()` doesn't list the WebGL 1 extensions that are part of WebGL 2 (vertex array objects, instances, several draw buffers, float textures...).

A canvas has one context: `getContext("webgl2")` returns `null` if the canvas has a WebGL 1 context. It also returns `null` when nidium is built without ANGLE (`NIDIUM_WEBGL_ANGLE=OFF`), and on Linux when the driver doesn't have OpenGL ES 3.

The points specific to nidium listed in `WebGLRenderingContext` apply here, and:

- `clientWaitSync()` never waits (`MAX_CLIENT_WAIT_TIMEOUT_WEBGL` is 0): call it again later, from a timer or the next frame.
- The result of a query and the state of a sync object are only known in a later turn of the event loop, never in the turn that asked for them.

```js
var gl = new Canvas(200, 200).getContext("webgl2");

console.log(gl.getParameter(gl.VERSION)); // WebGL 2.0 (...)

var array = gl.createVertexArray();

gl.bindVertexArray(array);
```
