---
title: WebGL2RenderingContext
description: "WebGL 2, as on the web: the context Canvas.getContext(\"webgl2\") gives, with the methods and the constants of its specification, which has everything of WebGL 1"
group: WebGL and WebGPU
products: [frontend]
---

# WebGL2RenderingContext

WebGL 2, as on the web: the context `Canvas.getContext("webgl2")` gives, with the methods and the constants of [its specification](https://registry.khronos.org/webgl/specs/latest/2.0/), which has everything of WebGL 1. Shaders can be written in GLSL ES 3.00 (`#version 300 es`).

Its objects are the ones of WebGL 1 and `WebGLQuery`, `WebGLSampler`, `WebGLSync`, `WebGLTransformFeedback` and `WebGLVertexArrayObject`. What was an extension of WebGL 1 and is a part of WebGL 2 (vertex array objects, instances, several draw buffers, float textures...) isn't listed by `getSupportedExtensions()` anymore.

A canvas has one context: `getContext("webgl2")` is `null` for a canvas that has a WebGL 1 context, and in a nidium built without ANGLE (`NIDIUM_WEBGL_ANGLE=OFF`).

What is particular to nidium is what `WebGLRenderingContext` says, and:

- `clientWaitSync()` never waits (`MAX_CLIENT_WAIT_TIMEOUT_WEBGL` is 0): ask again later, from a timer or the next frame.
- The result of a query and the state of a sync object are known in a later turn of the event loop than the one that asked, never in the same one.

```js
var gl = new Canvas(200, 200).getContext("webgl2");

console.log(gl.getParameter(gl.VERSION)); // WebGL 2.0 (...)

var array = gl.createVertexArray();

gl.bindVertexArray(array);
```
