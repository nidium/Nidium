# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

from dokumentor import *

# The methods and the constants of WebGL are the ones of its specifications, from whose IDL the binding is
# generated (tools/webgl) : they aren't listed here. What is particular to nidium is in the guide
# (docs/en/guide/graphics/webgl.md).

ClassDoc("WebGLRenderingContext", """WebGL 1, as on the web: the context `Canvas.getContext("webgl")` gives, with the methods and the constants of [its specification](https://registry.khronos.org/webgl/specs/latest/1.0/). What a browser documents about them applies.

The objects it makes are the ones of the specification too (`WebGLBuffer`, `WebGLFramebuffer`, `WebGLProgram`, `WebGLRenderbuffer`, `WebGLShader`, `WebGLTexture`, `WebGLUniformLocation`, `WebGLActiveInfo`, `WebGLShaderPrecisionFormat`), and `getExtension()` gives the extensions `getSupportedExtensions()` lists.

What is particular to nidium:

- `getContext("webgl", attributes)` takes the context attributes of the web: `alpha`, `depth`, `stencil`, `antialias`, `premultipliedAlpha`.
- The size of the drawing buffer is `drawingBufferWidth` by `drawingBufferHeight`, in pixels: the size of a `Canvas` multiplied by the pixel ratio of the display. `viewport()` is in the units of the canvas, the rest (`scissor()`, `readPixels()`, `gl_FragCoord`) in pixels.
- `texImage2D()` and `texSubImage2D()` take an `Image`, a canvas, or pixels as an `ImageData` has them (an object with `data`, `width` and `height`).
- `NIDIUM_WEBGL_DEBUG=1` in the environment writes each error of WebGL when it's made, with its reason.

The guide has more (Graphics, WebGL): the extensions, lost contexts, what isn't there.""",
    SeesDocs("WebGL2RenderingContext|Canvas.getContext|Canvas"),
    [ExampleDoc("""var canvas = new Canvas(200, 200);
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
gl.drawArrays(gl.TRIANGLES, 0, 3);""")],
    NO_Extends,
    NO_Inherrits,
    products=["Frontend"]
)

ClassDoc("WebGL2RenderingContext", """WebGL 2, as on the web: the context `Canvas.getContext("webgl2")` gives, with the methods and the constants of [its specification](https://registry.khronos.org/webgl/specs/latest/2.0/), which has everything of WebGL 1. Shaders can be written in GLSL ES 3.00 (`#version 300 es`).

Its objects are the ones of WebGL 1 and `WebGLQuery`, `WebGLSampler`, `WebGLSync`, `WebGLTransformFeedback` and `WebGLVertexArrayObject`. What was an extension of WebGL 1 and is a part of WebGL 2 (vertex array objects, instances, several draw buffers, float textures...) isn't listed by `getSupportedExtensions()` anymore.

A canvas has one context: `getContext("webgl2")` is `null` for a canvas that has a WebGL 1 context, and in a nidium built without ANGLE (`NIDIUM_WEBGL_ANGLE=OFF`).

What is particular to nidium is what `WebGLRenderingContext` says, and:

- `clientWaitSync()` never waits (`MAX_CLIENT_WAIT_TIMEOUT_WEBGL` is 0): ask again later, from a timer or the next frame.
- The result of a query and the state of a sync object are known in a later turn of the event loop than the one that asked, never in the same one.""",
    SeesDocs("WebGLRenderingContext|Canvas.getContext|Canvas"),
    [ExampleDoc("""var gl = new Canvas(200, 200).getContext("webgl2");

console.log(gl.getParameter(gl.VERSION)); // WebGL 2.0 (...)

var array = gl.createVertexArray();

gl.bindVertexArray(array);""")],
    NO_Extends,
    NO_Inherrits,
    products=["Frontend"]
)
