---
title: WebGL
---

# WebGL

How to draw with WebGL 1 and WebGL 2 in a nidium application: getting a context on a `Canvas` of nidium or on a
`<canvas>` of the standard DOM, what each build has, the drawing buffer and its units, extensions, textures made
from pictures, lost contexts, debugging, and what costs what. What a browser documents about WebGL applies
(the API is the one of the Khronos specification); this page is about what is specific to nidium.

- [Which build has what](#which-build-has-what)
- [Getting a context](#getting-a-context)
- [Context attributes](#context-attributes)
- [The drawing buffer, its size and its units](#the-drawing-buffer-its-size-and-its-units)
- [How a WebGL canvas reaches the screen](#how-a-webgl-canvas-reaches-the-screen)
- [WebGL 2](#webgl-2)
- [Extensions](#extensions)
- [Pictures as textures](#pictures-as-textures)
- [Reading what was drawn](#reading-what-was-drawn)
- [Arguments, errors and debugging](#arguments-errors-and-debugging)
- [Lost contexts](#lost-contexts)
- [three.js](#threejs)
- [Performance](#performance)
- [Pitfalls](#pitfalls)

## Which build has what

There are two implementations, chosen when nidium is built:

| | macOS (default build) | Linux, and macOS builds with `NIDIUM_WEBGL_ANGLE=OFF` |
|---|---|---|
| Drawn by | ANGLE (the GLES implementation of Chrome) on Metal | the OpenGL of the system |
| `getContext("webgl")` | WebGL 1 (OpenGL ES 2.0) | WebGL 1, the binding written in 2016 |
| `getContext("webgl2")` | WebGL 2 (OpenGL ES 3.0) | `null` |
| Binding | generated from the Khronos IDL: arguments converted and checked as Web IDL says | written by hand, loose conversions |
| Extensions | 38 for WebGL 1, 37 for WebGL 2 (listed below) | none: `getExtension()` always returns `null` |
| Context attributes | honored, `getContextAttributes()` reports them | ignored; no `getContextAttributes()`, no `getSupportedExtensions()`, no `drawingBufferWidth`/`Height` |
| Khronos conformance pages passing every check | 903 of 940 (WebGL 1), 1932 of 2072 (WebGL 2) | 205 (WebGL 1), with crashes |

The rest of this page describes the ANGLE implementation. On Linux, write for WebGL 1 and detect what you use:

```javascript
const gl2 = canvas.getContext("webgl2");          // null on Linux
const hasExtensions = typeof gl.getSupportedExtensions === "function";
```

A bad argument in the old binding throws a plain `Error: Invalid argument`, not a `TypeError`.

## Getting a context

`canvas.getContext(type, attributes)` with `"webgl"` (or `"experimental-webgl"`) or `"webgl2"`. A canvas has
one context for its whole life: asking for another type, or the other WebGL version, returns `null` (and a
"Bad context requested" warning on a `Canvas` of nidium). An unknown type returns `null`.

On a `Canvas` of nidium (see [Canvas and 2D](canvas.md)):

```javascript
const canvas = new Canvas(400, 300);            // 400x300 points
document.addToRootCanvas(canvas);   // keep a reference: the root doesn't keep its children alive

const gl = canvas.getContext("webgl");

gl.clearColor(0, 0, 0.2, 1);
gl.clear(gl.COLOR_BUFFER_BIT);
```

On a `<canvas>` of a standard application (see [The standard DOM](../dom/overview.md)):

```html
<canvas id="view" width="800" height="600" style="width: 400px; height: 300px"/>
```

```javascript
window.addEventListener("ready", () => {
    const canvas = document.getElementById("view");
    const gl = canvas.getContext("webgl2");      // gl.canvas === canvas
    // ...
});
```

`WebGLRenderingContext`, `WebGL2RenderingContext`, `WebGLBuffer`, `WebGLTexture`... are globals, as on the web.

## Context attributes

`getContext("webgl", { ... })` reads these members, with the defaults of the web except one:

| Attribute | Default | Notes |
|---|---|---|
| `alpha` | `true` | `false`: the buffer has no alpha, the canvas is opaque |
| `depth` | `true` | 24 bits |
| `stencil` | `false` | 8 bits when asked |
| `antialias` | `true` | 4 samples per pixel |
| `premultipliedAlpha` | `true` | `false`: the colors are composed as not multiplied by their alpha |
| `preserveDrawingBuffer` | **`true` on a `Canvas` of nidium, `false` on a DOM `<canvas>`** | see below |

`failIfMajorPerformanceCaveat`, `desynchronized` and `powerPreference` are reported by `getContextAttributes()`
(`false`, `false`, `"default"`) and otherwise ignored. `getContextAttributes()` tells what the buffer really has.

`preserveDrawingBuffer`:

- `true` (a `Canvas` of nidium, the behavior nidium always had): the buffer keeps what was drawn in it from one
  frame to the next. Draw only what changes.
- `false` (the `<canvas>` of the DOM, as on the web): once a frame showed what was drawn, the application gets
  an empty buffer (color, depth and stencil cleared; the rest of the state kept). What it draws next is all the
  next frame shows. While nothing is drawn, the canvas keeps showing its last picture.

Either kind of canvas can ask for the other value explicitly.

## The drawing buffer, its size and its units

The drawing buffer has `gl.drawingBufferWidth` by `gl.drawingBufferHeight` pixels.

**A `Canvas` of nidium** follows its layout: its buffer is its size multiplied by the pixel ratio of the display
(`window.devicePixelRatio`, 2 on a Retina display). A `new Canvas(200, 100)` has a 400x200 buffer. When the
layout resizes it, it gets a new, empty buffer, and nidium sets the viewport for you.

- `gl.viewport()` takes **points** (the units of the canvas): `gl.viewport(0, 0, canvas.width, canvas.height)`
  covers it on any display. The default viewport is already right: leave it alone unless you need another one.
  Passing the size in device pixels draws twice too big.
- In a framebuffer you made (a texture, a renderbuffer), `gl.viewport()` takes the **pixels** of what it draws in:
  `gl.viewport(0, 0, 512, 512)` covers a texture of 512 by 512 on any display.
- `gl.scissor()`, `gl.getParameter(gl.VIEWPORT)`, `gl.readPixels()` and `gl_FragCoord` are in **pixels**.
- `canvas.getContext("webgl", { surfaceSize: { width: w, height: h } })` gives the canvas a buffer of exactly
  `w` by `h` pixels that the layout leaves alone and the frame stretches to the canvas. Its units are then
  pixels everywhere (`viewport()` included). `canvas.setSurfaceSize(w, h)` gives it another size later.

**A DOM `<canvas>`** is the canvas of the web: the `width` and `height` attributes (300 by 150 by default) are
the pixels of the buffer, stretched to the CSS box. For a sharp picture on a display with a ratio of 2, make
the attributes twice the CSS size. `gl.viewport()` takes pixels, as on the web.

- Setting `width` or `height` to another size gives a new, empty buffer. Nothing else changes, **the viewport
  included**: call `gl.viewport(0, 0, gl.drawingBufferWidth, gl.drawingBufferHeight)` yourself. Setting the same
  size changes nothing (unlike a 2D canvas, it doesn't clear).
- With the `autosize` attribute (nidium only, read when the context is created) the buffer follows the box in
  pixels of the display and the units are points, like a `Canvas` of nidium; the element gets a `resize` event
  when its box changes size, and `drawingBufferWidth`/`Height` then report points, not pixels.

**Limits**: a buffer more than 16384 pixels on a side, or more than 64 million pixels, is scaled down by steps
of 0.75 until it fits (a canvas of 20000x100 pixels gets a 15000x75 buffer): read `drawingBufferWidth` and
`drawingBufferHeight` instead of assuming. A canvas without size gets a 1x1 buffer.

## How a WebGL canvas reaches the screen

You don't present anything: draw (usually from a `requestAnimationFrame()` callback), and the next frame shows
the buffer.

- On macOS the buffer is an IOSurface that the compositor (Skia, on Metal) draws as an image, in the order of
  the canvases, with the canvas's opacity and clip. Nothing is copied.
- The window is only drawn again when something visible changed. With `preserveDrawingBuffer: true`, **any**
  call on the context since the last frame counts as a change, even `gl.getError()` or `gl.getParameter()`.
  With `false`, only what draws into the drawing buffer counts (`clear()`, `clearBuffer*()`, `draw*()`,
  `multiDraw*()`, `blitFramebuffer()` while the default framebuffer is bound); a frame where nothing was drawn
  still flushes, so queries and sync objects make progress.
- A canvas that is idle costs nothing. A `requestAnimationFrame()` loop that never stops still runs your JS and
  the layout at every refresh: stop it when nothing moves.
- `preserveDrawingBuffer: false` is two surfaces (one drawn, one shown), each with its own depth, stencil and
  samples: twice the memory of a preserved buffer.
- A context and its surfaces are released when the canvas is collected.

With the OpenGL builds (Linux) the canvas is drawn by nidium with its own GL program, nidium can't tell
whether it changed, and the window is drawn again (entirely) at every frame that runs while a WebGL canvas is
displayed.

## WebGL 2

`getContext("webgl2")` gives everything of WebGL 1, GLSL ES 3.00 (`#version 300 es`), and what WebGL 2 adds:
vertex array objects, instancing, uniform buffers, 3D and array textures, sized and integer formats, multiple
draw buffers, multisampled renderbuffers and `blitFramebuffer()`, pixel buffers, samplers, queries, sync
objects, transform feedback.

- Extensions that became core aren't extensions anymore: `getExtension("OES_vertex_array_object")`,
  `"ANGLE_instanced_arrays"`, `"WEBGL_draw_buffers"`, `"OES_texture_float"`... return `null` on a WebGL 2 context.
- Results the GPU gives later are never available in the turn of the event loop that asked, as in browsers:
  `getQueryParameter(q, gl.QUERY_RESULT_AVAILABLE)` is `false` and `getSyncParameter()` gives `UNSIGNALED`
  until a later turn. Ask again from a timer or the next frame.
- `clientWaitSync()` never waits: `MAX_CLIENT_WAIT_TIMEOUT_WEBGL` is 0, so its timeout must be 0.
- `texImage3D()` and `texSubImage3D()` take the same pictures as `texImage2D()`; the layers are stacked
  vertically in the picture.
- `PRIMITIVE_RESTART_FIXED_INDEX` is always on; texture swizzles don't exist (as in WebGL 2).

## Extensions

`gl.getSupportedExtensions()` lists them, `gl.getExtension(name)` enables one and returns its object (the same
object each time). As the specification says, nothing of an extension is there before `getExtension()`: a
float texture is refused until `getExtension("OES_texture_float")`.

WebGL 1, on a Mac with Apple silicon (38):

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

WebGL 2, on a Mac with Apple silicon (37):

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

Never available: `EXT_disjoint_timer_query` and `EXT_disjoint_timer_query_webgl2` (timer queries, left out on
purpose), `OVR_multiview2` (ANGLE doesn't have it on Metal), and the draft extensions.

Float render targets: in WebGL 1, after `getExtension("OES_texture_float")` a `texImage2D(..., gl.RGBA, gl.FLOAT,
...)` texture can be attached to a framebuffer (nidium gives it a sized format internally); in WebGL 2 use
`EXT_color_buffer_float`.

## Pictures as textures

`texImage2D()` and `texSubImage2D()` take a typed array (in WebGL 2 also with an offset, or from the buffer
bound to `PIXEL_UNPACK_BUFFER`), or a picture:

- an `Image` of nidium once loaded, or a loaded `<img>` in a standard application
- a canvas with a 2D or a WebGL context (`Canvas`, `<canvas>`), as it is at the time of the call. The pixels of
  a `Canvas` of nidium are the pixels of the display (a `new Canvas(8, 8)` is 16x16 at a ratio of 2)
- a `<video>`: the picture it shows
- an `ImageData`, or any object with `data` (RGBA bytes, not premultiplied), `width` and `height`

```javascript
const img = new Image();

img.onload = () => {
    gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
    gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, true);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, img);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
};
img.src = "texture.png";
```

- A picture is read by the CPU as RGBA, converted to the format and type asked, then uploaded.
  `UNPACK_FLIP_Y_WEBGL` and `UNPACK_PREMULTIPLY_ALPHA_WEBGL` are applied by the CPU on a copy. Upload once and
  reuse the texture; a `<video>` or a canvas uploaded at every frame pays a CPU read and an upload each time.
- In WebGL 1 a texture whose size isn't a power of two is only drawn with `CLAMP_TO_EDGE` and without mipmaps.
- In WebGL 2 a part of the picture can be uploaded with `UNPACK_ROW_LENGTH`, `UNPACK_SKIP_*` and
  `UNPACK_IMAGE_HEIGHT`.
- An image of SVG is uploaded at the size its document gives (its `width` and `height`).
- Not handled: color profiles, 16 or 10 bits per channel images, EXIF orientation. The colors of a
  `<video>` uploaded this way can differ slightly from what the video shows.

## Reading what was drawn

- `gl.readPixels()` reads the buffer (in pixels).
- `canvas.toDataURL()` gives the buffer as a PNG (any type asked gives a PNG), and a 2D context draws a WebGL
  canvas with `drawImage(canvas, ...)`. Both read the buffer with the CPU.
- With `preserveDrawingBuffer: false`, everything that reads after a frame sees the empty buffer: read in the
  same callback that drew.
- `toBlob()` doesn't exist.

## Arguments, errors and debugging

Arguments are converted as Web IDL says, like a browser:

- A missing argument, or an object of the wrong class, throws a `TypeError`
  (`gl.attachShader(program, {})` throws `TypeError: shader is not a WebGLShader`). `null` is only accepted where
  the IDL says so (`bindBuffer(target, null)`).
- Numbers are converted, not checked: `gl.clear("16384")` clears.
- An object of another context, or a deleted one, is a GL error, not an exception.
- What WebGL refuses doesn't throw: `gl.getError()` returns it.

`NIDIUM_WEBGL_DEBUG=1` in the environment prints each error on stderr when it's made, with the method and what
ANGLE says (it also prints the extensions of ANGLE when a context is made):

```
WebGL: drawArrays: INVALID_OPERATION : glDrawArrays: Vertex shader input type does not match the type of the bound vertex attribute.
```

It's the first thing to try when nothing is drawn. It asks for the errors after every call, so it's slow: don't
leave it on.

```sh
NIDIUM_WEBGL_DEBUG=1 ./bin/nidium.app/Contents/MacOS/nidium app.nml
```

## Lost contexts

Nothing loses a context but the application itself, through `WEBGL_lose_context`: use it to test that your
application can rebuild its resources.

```javascript
const lose = gl.getExtension("WEBGL_lose_context");

canvas.addEventListener("webglcontextlost", (event) => {
    event.preventDefault();          // "I can rebuild": makes the context restorable
    setTimeout(() => lose.restoreContext(), 1000);
});
canvas.addEventListener("webglcontextrestored", () => {
    // A new context: every buffer, texture, program and extension has to be made again
});

lose.loseContext();
```

- The context is lost at once (`gl.isContextLost()` is `true`, `gl.getError()` returns `CONTEXT_LOST_WEBGL`
  once); the events come later. Without `preventDefault()` the context can't be restored.
- While lost, every method returns what the IDL says for a lost context; objects created before belong to no
  context (`gl.isBuffer(old)` is `false`). The canvas keeps showing its last picture.
- On a DOM `<canvas>` the events are `WebGLContextEvent`s fired on the element.

## three.js

three.js's classic renderer (`WebGLRenderer` from the `three` npm package) creates a WebGL 2 context on a
`<canvas>` and draws (tried with r187; it isn't a test target, so check what you use). The tested way to use
three.js in nidium is its WebGPU renderer, see [WebGPU](webgpu.md#threejs).

`WebGPURenderer` with `forceWebGL: true` (its WebGL 2 backend) fails at the first render in nidium
(`ReferenceError: ImageBitmap is not defined`): don't rely on that fallback.

## Performance

- The canvas is composed without a copy, and a canvas that wasn't touched since the last frame costs no frame.
  With a preserved buffer, don't call anything on the context in frames where nothing changes, not even
  queries like `getError()`: any call makes the window draw again.
- Prefer a preserved buffer (the default of a `Canvas` of nidium) when you redraw only part of the scene;
  `preserveDrawingBuffer: false` doubles the memory of the buffer.
- `antialias: true` (the default) uses 4 samples per pixel; turn it off for large canvases that don't need it,
  and leave `stencil` off unless used.
- Pictures given to `texImage2D()` are read and converted by the CPU: upload once, and for data that changes,
  `texSubImage2D()` with a typed array of the right format is cheaper than a picture.
- `readPixels()`, `toDataURL()` and `drawImage()` of a WebGL canvas stall on the GPU and read on the CPU: not at
  every frame.
- `NIDIUM_WEBGL_DEBUG=1` slows every call.
- A WebGL globe of 6749 points used about 62% of a core with ANGLE and
  60% with the OpenGL of the system when ANGLE was introduced: the same, within what two runs differ by.

## Pitfalls

- `getContext("webgl2")` is `null` on Linux and in OpenGL builds; there, `getExtension()` is always `null` and
  `getSupportedExtensions()`, `getContextAttributes()` and `drawingBufferWidth` don't exist.
- `gl.viewport()` is in points on a `Canvas` of nidium (and an `autosize` `<canvas>`), in pixels on a plain DOM
  `<canvas>` and in a framebuffer you made. `gl.scissor()` and `readPixels()` are always in pixels.
- Resizing a DOM `<canvas>` doesn't change the viewport: set it after changing `width`/`height`.
- `preserveDrawingBuffer` defaults differ: `true` on a `Canvas` of nidium, `false` on a `<canvas>`. Code written
  for the web that reads pixels after a frame gets an empty buffer on a `<canvas>`, as in a browser.
- A canvas has one context: `getContext("webgl2")` after `getContext("webgl")` returns `null`.
- Extensions are off until `getExtension()`: a float texture fails before `getExtension("OES_texture_float")`.
- Query results and sync status never change within the same turn of the loop: poll from a timer or the next
  frame, and never expect `clientWaitSync()` to block.
