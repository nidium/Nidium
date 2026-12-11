# WebGL

Nidium has WebGL 1 and WebGL 2, as on the web (https://registry.khronos.org/webgl/specs/latest/). What a browser
documents about WebGL applies: this page is about what is specific to nidium.

On macOS it's drawn by ANGLE, the implementation of Chrome, on Metal, and its API is generated from the IDL of
the specifications: what follows is about this one. A nidium built without ANGLE (`NIDIUM_WEBGL_ANGLE=OFF`: the
OpenGL of the system, the only one on Linux for now) has an older implementation, written by hand, which is less
strict and has less of WebGL: WebGL 1 only, no extensions, arguments converted loosely.

## A context

A canvas gets a `WebGLRenderingContext` from `getContext("webgl")` and a `WebGL2RenderingContext` from
`getContext("webgl2")`: a `Canvas` of nidium, or a `<canvas>` of a standard application (what an NML file
is by default). A canvas has one context: asking for the other version gives `null`.

```javascript
// <application dom="none">: document.canvas is a canvas that fills the window
const canvas = new Canvas(400, 300);
document.canvas.add(canvas);

const gl = canvas.getContext("webgl");

gl.clearColor(0, 0, 0.2, 1);
gl.clear(gl.COLOR_BUFFER_BIT);
```

- `getContext("webgl", attributes)` takes the context attributes of the web, with the same defaults:
  `alpha` (true), `depth` (true: 24 bits), `stencil` (false; 8 bits when asked), `antialias` (true: 4 samples
  per pixel) and `premultipliedAlpha` (true). `getContextAttributes()` tells what the buffer has.
- `preserveDrawingBuffer` is where a `Canvas` of nidium and a `<canvas>` differ. A `Canvas` keeps what was
  drawn in it from one frame to the next (true by default). A `<canvas>` of a standard application is the
  one of the web (false by default): once a frame showed what was drawn, the application has an empty
  buffer again, and what it draws next is all the next frame shows. Either can ask for the other
  (`{ preserveDrawingBuffer: false }`, or `true`). While nothing is drawn the canvas keeps showing its last
  picture; `readPixels()` after a frame reads the empty buffer, as on the web.
- `canvas.toDataURL()` gives the drawing buffer as a PNG, and a 2D context draws it with
  `drawImage(canvas, ...)`: both read it with the CPU, and both read an empty buffer after a frame when it
  isn't preserved (do it in the callback that drew).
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

## WebGL 2

`getContext("webgl2")` gives a context of WebGL 2: everything of WebGL 1, shaders in GLSL ES 3.00
(`#version 300 es`), and what the specification adds: vertex array objects, instances, uniform buffers, 3D
textures and arrays of textures, textures with a sized format and integers, several draw buffers, multisampled
renderbuffers and `blitFramebuffer()`, pixel buffers, samplers, queries, sync objects, transform feedback.

```javascript
const gl = new Canvas(400, 300).getContext("webgl2");

if (gl === null) {
    // A nidium built without ANGLE
}
```

- What was an extension of WebGL 1 and is a part of WebGL 2 isn't an extension there: `getExtension()` gives
  `null` for `OES_vertex_array_object`, `ANGLE_instanced_arrays`, `WEBGL_draw_buffers`, `OES_texture_float`...
  Its extensions on a Mac with Apple silicon:

  `EXT_clip_control`, `EXT_color_buffer_float`, `EXT_color_buffer_half_float`, `EXT_conservative_depth`,
  `EXT_depth_clamp`, `EXT_float_blend`, `EXT_polygon_offset_clamp`, `EXT_render_snorm`,
  `EXT_texture_compression_bptc`, `EXT_texture_compression_rgtc`, `EXT_texture_filter_anisotropic`,
  `EXT_texture_mirror_clamp_to_edge`, `EXT_texture_norm16`, `KHR_parallel_shader_compile`,
  `NV_shader_noperspective_interpolation`, `OES_draw_buffers_indexed`, `OES_sample_variables`,
  `OES_shader_multisample_interpolation`, `OES_texture_float_linear`, `WEBGL_blend_func_extended`,
  `WEBGL_clip_cull_distance`, `WEBGL_compressed_texture_astc`, `WEBGL_compressed_texture_etc`,
  `WEBGL_compressed_texture_etc1`, `WEBGL_compressed_texture_pvrtc`, `WEBGL_compressed_texture_s3tc`,
  `WEBGL_compressed_texture_s3tc_srgb`, `WEBGL_debug_renderer_info`, `WEBGL_debug_shaders`,
  `WEBGL_draw_instanced_base_vertex_base_instance`, `WEBGL_lose_context`, `WEBGL_multi_draw`,
  `WEBGL_multi_draw_instanced_base_vertex_base_instance`, `WEBGL_polygon_mode`, `WEBGL_provoking_vertex`,
  `WEBGL_render_shared_exponent`, `WEBGL_stencil_texturing`.
- What the GPU answers later is never known in the turn of the event loop that asked, as in a browser: the
  result of a query (`getQueryParameter(query, gl.QUERY_RESULT_AVAILABLE)`) and the state of a sync object
  are `false` and `UNSIGNALED` until a later turn. Ask again from a timer or at the next frame.
- `clientWaitSync()` never waits: its timeout must be 0 (`MAX_CLIENT_WAIT_TIMEOUT_WEBGL`), a wait would
  stop the application.
- `texImage3D()` and `texSubImage3D()` take the same pictures as `texImage2D()` (see below): the layers are one
  under the other in the picture.

## Pictures as textures

`gl.texImage2D()` and `gl.texSubImage2D()` take a typed array (in WebGL 2, also from an offset in it, or from
the buffer bound to `PIXEL_UNPACK_BUFFER`), or as a picture:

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

- `EXT_disjoint_timer_query` (and `EXT_disjoint_timer_query_webgl2`): timer queries tell about the GPU of who
  runs the application. `OVR_multiview2`, which ANGLE doesn't have on Metal.
- `toBlob()`, and anything but a PNG from `toDataURL()`.
