# WebGL

Nidium has WebGL 1, as on the web (https://registry.khronos.org/webgl/specs/latest/1.0/). What a browser documents
about WebGL applies: this page is about what is specific to nidium.

On macOS it's drawn by ANGLE, the implementation of Chrome, on Metal, and its API is generated from the IDL of
the specification: what follows is about this one. A nidium built without ANGLE (`NIDIUM_WEBGL_ANGLE=OFF`: the
OpenGL of the system, the only one on Linux for now) has an older implementation, written by hand, which is less
strict and has less of WebGL: no extensions, arguments converted loosely.

## A context

A canvas gets a `WebGLRenderingContext` from `getContext("webgl")`: a `Canvas` of nidium, or a `<canvas>` of a
standard application (`<application dom="standard">`).

```javascript
const canvas = new Canvas(400, 300);
document.canvas.add(canvas);

const gl = canvas.getContext("webgl");

gl.clearColor(0, 0, 0.2, 1);
gl.clear(gl.COLOR_BUFFER_BIT);
```

- `getContext("webgl", attributes)` takes the context attributes of the web, with the same defaults:
  `alpha` (true), `depth` (true: 24 bits), `stencil` (false; 8 bits when asked), `antialias` (true: 4 samples
  per pixel) and `premultipliedAlpha` (true). `getContextAttributes()` tells what the buffer has.
  `preserveDrawingBuffer` is always true: the buffer keeps what was drawn in it from one frame to the next.
- Another size (the `width` or `height` of the canvas) gives another drawing buffer, empty. Nothing else
  changes, as in a browser: the viewport stays what it was, call `gl.viewport()`. A size the GPU can't have
  gives a smaller buffer: read `gl.drawingBufferWidth` and `gl.drawingBufferHeight`.
- Its size is the one of the bitmap of the canvas, in pixels (`gl.drawingBufferWidth`,
  `gl.drawingBufferHeight`): the `width` and `height` of a `<canvas>`, and the size of a `Canvas` of nidium
  multiplied by the pixel ratio of the display.
- `gl.viewport()` is in the units of the canvas: pixels of the bitmap for a `<canvas>`, as on the web, and
  points for a `Canvas` of nidium (`gl.viewport(0, 0, canvas.width, canvas.height)` covers it on any display).
  `gl.scissor()`, `gl.getParameter(gl.VIEWPORT)`, `gl.readPixels()` and `gl_FragCoord` are in pixels.
- A canvas nothing was drawn in since the last frame costs nothing: the window isn't drawn again.

## Arguments and errors

The methods take their arguments as Web IDL says, like a browser:

- An argument that is missing, or an object of the wrong class, throws a `TypeError` that names it:
  `WebGLRenderingContext.attachShader: argument 2 is not a WebGLShader`. `null` is only taken where WebGL says
  so (`bindBuffer(target, null)`).
- Numbers are converted, not checked: `gl.clear("16384")` clears.
- What WebGL refuses doesn't throw: `gl.getError()` gives it, as on the web.

`NIDIUM_WEBGL_DEBUG=1` in the environment writes each error when it's made, with the method and the reason:

```
WebGL: drawArrays: INVALID_OPERATION : Vertex buffer is not big enough for the draw call.
```

It's the first thing to try when nothing is drawn. It asks for the errors after each call, so it's slow.

## Extensions

`gl.getSupportedExtensions()` lists them and `gl.getExtension(name)` enables one. As in WebGL, what an
extension adds isn't there until it's asked for: a float texture is refused before
`getExtension("OES_texture_float")`. On a Mac with Apple silicon:

`ANGLE_instanced_arrays`, `EXT_blend_minmax`, `EXT_clip_control`, `EXT_color_buffer_half_float`,
`EXT_depth_clamp`, `EXT_float_blend`, `EXT_frag_depth`, `EXT_polygon_offset_clamp`, `EXT_sRGB`,
`EXT_shader_texture_lod`, `EXT_texture_compression_bptc`, `EXT_texture_compression_rgtc`,
`EXT_texture_filter_anisotropic`, `EXT_texture_mirror_clamp_to_edge`, `KHR_parallel_shader_compile`,
`OES_element_index_uint`, `OES_fbo_render_mipmap`, `OES_standard_derivatives`, `OES_texture_float`,
`OES_texture_float_linear`, `OES_texture_half_float`, `OES_texture_half_float_linear`,
`OES_vertex_array_object`, `WEBGL_blend_func_extended`, `WEBGL_color_buffer_float`,
`WEBGL_compressed_texture_astc`, `WEBGL_compressed_texture_etc`, `WEBGL_compressed_texture_etc1`,
`WEBGL_compressed_texture_pvrtc`, `WEBGL_compressed_texture_s3tc`, `WEBGL_compressed_texture_s3tc_srgb`,
`WEBGL_debug_renderer_info`, `WEBGL_debug_shaders`, `WEBGL_depth_texture`, `WEBGL_draw_buffers`,
`WEBGL_lose_context`, `WEBGL_multi_draw`, `WEBGL_polygon_mode`.

## Pictures as textures

`gl.texImage2D()` and `gl.texSubImage2D()` take a typed array, or as a picture:

- an `Image`, or an `<img>` that is loaded
- a canvas with a 2D or a WebGL context (`Canvas`, `<canvas>`), as it is when the function is called
- a `<video>`: the picture it shows
- an `ImageData`, or any object with `data` (RGBA bytes, not premultiplied), `width` and `height`

`gl.pixelStorei()` has `UNPACK_FLIP_Y_WEBGL` and `UNPACK_PREMULTIPLY_ALPHA_WEBGL`. As in WebGL 1, a texture
whose size isn't a power of two is only drawn with `CLAMP_TO_EDGE` and without mipmaps.

## A context that is lost

Nothing loses a context but the application itself, with the `WEBGL_lose_context` extension, which is how
what an application does about it is tested:

```js
const lose = gl.getExtension("WEBGL_lose_context");

canvas.addEventListener("webglcontextlost", (event) => {
    event.preventDefault();          // "I can make everything again"
    setTimeout(() => lose.restoreContext(), 1000);
});
canvas.addEventListener("webglcontextrestored", () => {
    // A new context : every buffer, texture, program and extension has to be made again
});
lose.loseContext();
```

As in a browser the context is lost at once and the events come later, `gl.isContextLost()` tells, and
the objects made before are the ones of no context anymore.

## What isn't there

- WebGL 2: `getContext("webgl2")` is `null`, as in a browser that doesn't have it.
- A drawing buffer that is cleared after each frame (`preserveDrawingBuffer: false`).
- `EXT_disjoint_timer_query`: timer queries tell about the GPU of who runs the application.
- A canvas with a WebGL context as the source of `drawImage()` in a standard application.
