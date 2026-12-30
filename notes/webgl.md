# WebGL

WebGL 1 and WebGL 2 are ANGLE (`NIDIUM_WEBGL`, on by default). A context is a context of ANGLE with the validation of WebGL
(`Graphics::ANGLEContext`): OpenGL ES 2.0 for `"webgl"`, OpenGL ES 3.0 for `"webgl2"`. It draws with Metal, with Direct3D 11
on Windows and with the OpenGL ES of the system on Linux (their sections are below; the rest of this paragraph is macOS). Its
framebuffer 0 is an IOSurface (with what the context attributes ask for) that Skia composes as an image
(`Canvas3DContext::composeImage()`: a texture of Metal, or a rectangle texture of its OpenGL context). The functions are the
`GL_Xxx()` entry points of ANGLE, called through `GL_CALL()` (`Binding/JSWebGLCall.h`), which makes the context current
(`useANGLE()`): the current context of ANGLE has nothing to do with the one of OpenGL. Shaders are given as they are: ANGLE does
what WebGL has and OpenGL doesn't.

Until 2026-12-28 there was also the binding of 2016, written by hand on the OpenGL of the system (WebGL 1 only, 205 of the 940
conformance pages), which Linux had. It was removed once ANGLE was measured against it there (below).

The binding (`Binding/JSWebGL.{h,cpp}` and what is generated):

- `tools/webgl/generate.py` writes it when nidium is built, into `build/<preset>/src/gen/Binding`, from the IDL
  of Khronos (`tools/webgl/idl`: `webgl.idl`, `webgl2.idl`, and `extensions.idl`, the IDL of every extension of
  the registry in one file; `tools/webgl/update_idl.py` makes them from a checkout of the WebGL repository of
  Khronos, the one `tests/webgl/setup.sh` fetches) and from the headers of ANGLE (`entry_points_gles_*_autogen.h`:
  the functions it has, with their types). `tools/webidl/idl.py` parses the IDL, as for WebGPU.
  - For each method of the IDL a native (`WebGLContext::JS_<name>()`) that converts the arguments as Web IDL
    says (numbers wrap, a `GLfloat` list is a `Float32Array` or anything iterable, an object must be one of
    the right class: a `TypeError` otherwise), picks the overload (by the number of arguments, then by what one
    of them is), returns what the IDL says when the context is lost, checks the objects (`validate()`: of
    this context, not deleted), then calls OpenGL. When the method and a function of ANGLE have the same name,
    the same number of parameters and types that pair, the call is generated (`gl.clear()` is `GL_Clear()`);
    otherwise the native calls a method of `WebGLContext` written by hand in `JSWebGL.cpp`, which has the
    name of the one of the IDL and typed parameters (`void bindBuffer(v8::Isolate *, GLenum, JSWebGLBuffer *)`):
    `rules.BY_HAND` lists them, with the reason.
  - `tools/webgl/rules.py` has everything that isn't deduced, as for WebGPU: what is by hand, the functions
    whose name differs (`GL_FUNCTIONS`), what a lost context returns (`LOST_RESULTS`), the extensions
    (`EXTENSIONS`: the ones nidium has, each with the extensions of ANGLE it needs; `UNSUPPORTED_EXTENSIONS`:
    the others, with why). Something of the IDL without a pair and without a rule stops the generation with
    its name, and so does a rule nothing used.
  - Also generated: the constants for C++ (`WGL::ARRAY_BUFFER`, `JSWebGLConstants.h`: what `JSWebGL.cpp`
    uses, never a number), the tables of constants and methods of the interface and of each extension, and
    `JSWebGLEntryPoints.h`, which declares the functions of the extensions of ANGLE that are called
    (`<angle_entry_points.h>` only has OpenGL ES 2.0 and a few others; `rules.GL_BY_HAND` names the ones the
    code written by hand calls).
  - `JSWebGLRuntime.h` is what the generated code and the code written by hand share: the conversions
    (`WebGL::Convert()`, `List<T>`, `Bytes`), and the dispatcher of the natives (`WebGL::Native<>`).
- Objects (`WebGLBuffer`, `WebGLProgram`...): a `WebGLObject` is a name of OpenGL, deleted with its JS object
  (in its finalizer) or by `deleteXxx()`. The context knows its objects (a list, and maps from the names: what
  OpenGL gives back, `getParameter(gl.CURRENT_PROGRAM)`, becomes the object again with `objectOf()`), and tells
  them when it goes first. As in WebGL an object that is bound or attached stays alive without a reference from
  JS: the context traces what is bound (buffers, textures by unit, the framebuffer, the program, the vertex
  array), a program its shaders, a framebuffer what is attached, a vertex array its buffers. These are **read
  back from OpenGL after each call that changes them** (`boundObject()`), not deduced from the arguments: a
  call OpenGL refused changes nothing. A program or a shader that is deleted while OpenGL uses it stays valid
  until it isn't used (`m_Zombies`, `sweepDeleted()`).
- Errors: the ones the binding makes itself (`generateError()`: an object of another context, a list of the
  wrong length...) are kept and given by `getError()` before the ones of OpenGL. A method that returns null on
  an error runs its call with `GL_TRY()` (`attempt()`): the errors OpenGL had are taken first, so the one of
  this call can be told apart. `NIDIUM_WEBGL_DEBUG=1` writes each error on stderr when it's made, with the
  method and what ANGLE says about it (`WebGL: drawArrays: INVALID_OPERATION : ...`): the first thing to try
  when something doesn't draw. It asks OpenGL for its errors after each call, so it's slow.
- Extensions: the context of ANGLE is made with none enabled (`EGL_EXTENSIONS_ENABLED_ANGLE` is false; a
  `ShaderLayer` keeps them all), so what an application didn't ask for with `getExtension()` isn't there, as
  WebGL says. An extension is supported when ANGLE has, or can enable, every extension it needs, and
  `getExtension()` enables them (`GL_RequestExtensionANGLE()`). Its object (`JSWebGLExtension`, the same one
  each time) has the constants and the methods of the IDL of the extension, generated like the ones of the
  context (`JSExt_<extension>_<method>`). What an extension adds to `getParameter()` is written by hand
  there, behind `extensionEnabled()`. Every extension of the registry that ANGLE has on Metal is
  there (38 for WebGL 1, 37 for WebGL 2), but the timer queries (`rules.UNSUPPORTED_EXTENSIONS` says why for each
  one left out). The IDL of an extension says which versions have it (`update_idl.py` writes both unless the
  registry says it's in the core of WebGL 2, or removed there); `"versions"` in its rule says otherwise, and
  `"gl2"` what it needs of ANGLE in a context of OpenGL ES 3 when that differs (what is core there).
  `WEBGL_multi_draw` reads each of its lists from an offset (`drawList()`), ANGLE draws.
- Pixels: `texImage2D()` and `texSubImage2D()` take a typed array, or a picture: an `Image`, a canvas with a 2D
  or a WebGL context, pixels as an `ImageData` has them (and in a standard application an `<img>`, a `<canvas>`
  or a `<video>`, wrapped in `html.js`). A picture is read by the CPU as RGBA and converted to the format and
  the type asked. `UNPACK_FLIP_Y_WEBGL` and `UNPACK_PREMULTIPLY_ALPHA_WEBGL` are done by the CPU on a copy,
  OpenGL doesn't have them. The sizes of the arrays are checked by ANGLE (its `Robust` functions, which take
  the size of the data).
- Context attributes (`getContext("webgl", { alpha, depth, stencil, antialias, premultipliedAlpha })`,
  `Canvas3DContext::Attributes`, read by `JSCanvas::JS_getContext()`): with the defaults of the web (no
  stencil buffer unless it's asked for), and `getContextAttributes()` gives what the buffer has. ANGLE
  has an EGL config for each combination of depth, stencil and samples (`ConfigFor()` in `ANGLEContext.cpp`).
  Without alpha the IOSurface is made with an RGB format: ANGLE then never writes its alpha, which stays one,
  but with antialiasing it forgets the alpha of the samples, so such a buffer is cleared once when it's made
  (`Canvas3DContext::createFBO()`). Without `premultipliedAlpha` the image given to Skia says its colors
  aren't multiplied (`SharedImage::image(..., straight)`), also when the canvas is the source of a texture
  or of WebGPU.
- `preserveDrawingBuffer` is true by default for a canvas of nidium (a buffer keeps what was drawn in it,
  as it always did) and false, the default of the web, for the `<canvas>` of the DOM (`html.js` gives it).
  False is two surfaces (`ANGLEContext::Attributes::preserve`): the one that is drawn in and the one that is
  shown. A frame that finds something was drawn (`Canvas3DContext::composeImage()`, `m_Drawn`) exchanges
  them (`ANGLEContext::present()`) and clears the one the application gets (`resetDrawingBuffer()`: color,
  depth and stencil, its state left as it is); one that finds nothing drawn only flushes, so that what was
  asked gets to the GPU (a sync object, a query). "Drawn" is what `rules.DRAWS` names (`clear()`, the draw
  calls, `blitFramebuffer()`) while the drawing buffer is the framebuffer (`WebGLContext::drew()`), not any
  call as for a buffer that is preserved: what only reads after a frame sees the empty buffer and the
  canvas keeps showing its picture, which the window can be drawn again from. Each surface has its depth,
  stencil and samples (ANGLE makes them per surface): twice the memory of a preserved buffer.
- The drawing buffer and the size of the canvas: another size is another buffer, empty, and nothing else
  of the context changes, the viewport included (it's set once, when the context is made), as WebGL says:
  the application calls `gl.viewport()`. The same size again changes nothing (`canvas.width = canvas.width`
  doesn't clear, unlike a 2D canvas). Only a canvas of nidium that follows its layout, which is resized by
  the layout and not by the application, gets its viewport set each time. A size the GPU can't have (more
  than 16384 on a side, or than 64 millions of pixels) gives a smaller buffer of the same proportions
  (`ClampDrawingBuffer()`; Metal aborts otherwise), and a canvas without size a buffer of 1 by 1:
  `drawingBufferWidth` and `drawingBufferHeight` tell.
- A vertex array keeps what was given to it (`WebGLVertexArrayState`): the buffer of each attribute, which
  stays its buffer once deleted while the array isn't bound (OpenGL keeps it too, under a name that is
  nobody's by then: `getVertexAttrib()` gives the object that is kept), its element buffer, and whether
  each attribute is normalized (ANGLE answers false for the types that can't be).
- Float textures: WebGL 1 only has formats without a size (`RGBA` with `FLOAT`), which ANGLE doesn't draw
  in. Once `OES_texture_float` is enabled, with the extensions of ANGLE for it, `texImage2D()` gives such a
  texture its sized format (`sizedFormat()`: `RGBA32F`, as Chrome does), so it can be attached to a
  framebuffer (`WEBGL_color_buffer_float`). An application can't give a sized format itself.
- Lost contexts (`WEBGL_lose_context`, and a GPU that is lost: `deviceLost()`, Windows, see [skia.md](skia.md)). `loseContext()` loses it at once: the
  objects become the ones of no context (`m_Context` is null: `validate()` refuses them, `isBuffer()` is
  false), nothing is bound, the objects of the other extensions are lost for good (`JSWebGLExtension::m_Lost`:
  `getExtension()` makes others once restored), and each native returns what the IDL says for a lost context
  (`rules.LOST_RESULTS`; `rules.WHEN_LOST` lists the methods that still run: `createXxx()` gives an object
  of no context). The context of OpenGL stays, and its picture. The canvas is told later, by messages of
  its handler (`WEBGLCONTEXTLOST_EVENT`, `JSCanvas::onMessage()`): `webglcontextlost`, whose
  `preventDefault()` makes the context restorable; `restoreContext()` then asks for
  `WEBGLCONTEXTRESTORED_EVENT`, where the context of ANGLE is replaced by a new one
  (`Canvas3DContext::recreateContext()`, `WebGLContext::setup()`: what a constructor does) before
  `webglcontextrestored` is fired. In a standard application the `<canvas>` gets them as
  `WebGLContextEvent` (`html.js` relays the ones of its surface).
- WebGL 2 is the same `WebGLContext` with `m_Version` 2, on a context of OpenGL ES 3.0. The generator makes
  two interfaces from the IDL, `WebGLRenderingContext` and `WebGL2RenderingContext` (the classes
  `JSWebGLRenderingContext` and `JSWebGL2RenderingContext`, `NIDIUM_WEBGL_CONTEXT_CLASS` in `JSWebGL.h`): a
  method of `WebGLRenderingContextBase` has one native for both (`JS_<name>`, `WebGL::Native`), the ones of
  the mixins of WebGL 2 have theirs (`JS2_<name>`, `WebGL::Native2`, which refuses a context of version 1). A
  method that WebGL 2 overloads again (`texImage2D`, `bufferData`, `readPixels`, `uniform1fv`...) has the
  overloads of its version, and what is written by hand is declared once per list of types. What is by hand
  for WebGL 2 is in `JSWebGL2.cpp` (buffers, framebuffers, the textures from a buffer or with an offset,
  uniforms, queries, samplers, sync objects, transform feedback, vertex arrays, `getParameter2()`,
  `getIndexedParameter()`); `JSWebGLInternal.h` is what the two files share.
  - What WebGL 2 says and OpenGL ES 3 doesn't is in the binding: a query result or the status of a sync object
    never changes in the turn of the loop that asked (`WebGL::Turn()`, a counter a timer of 0 ms moves: the
    result is read when a later turn asks); `MAX_CLIENT_WAIT_TIMEOUT_WEBGL` is 0, so `clientWaitSync()` never
    waits; a call that takes an array while a buffer is bound for the pixels (or the reverse) is an
    INVALID_OPERATION (`pixelBufferIs()`); `UNPACK_FLIP_Y_WEBGL` and `UNPACK_PREMULTIPLY_ALPHA_WEBGL` are
    refused for the uploads from a buffer and for the arrays of a 3D texture; what is skipped and taken of a
    row must be in the row (`unpackIsValid()`, `packIsValid()`); `DEPTH_STENCIL` is still a format of a
    renderbuffer (`DEPTH24_STENCIL8` for OpenGL, `m_DepthStencilRenderbuffers` remembers which);
    `PRIMITIVE_RESTART_FIXED_INDEX` is always on and can't be asked for, texture swizzles don't exist;
    `getFramebufferAttachmentParameter()` and `getInternalformatParameter()` check what they are asked
    themselves (ANGLE answers for anything).
  - A picture as a texture (`texImage2D(…, source)`, `texImage3D()`, `texSubImage3D()`) can be a part of it:
    `sourcePixels()` takes the rows `UNPACK_ROW_LENGTH`, `UNPACK_SKIP_*` and `UNPACK_IMAGE_HEIGHT` say, converts
    them, and OpenGL gets them with these parameters reset (`resetUnpack()`, `restoreUnpack()`).
  - The objects a transform feedback or a vertex array keeps are tracked like the others (read back from
    OpenGL after each call, `syncIndexedBuffer()`), and `getIndexedParameter()` gives the tracked object: a
    buffer that was deleted has no name anymore.
- A drawing buffer starts with a depth of one and a stencil of zero, as WebGL says, cleared when it's made
  (`Canvas3DContext::createFBO()`): the surface of ANGLE starts with zeros, and nothing passed the depth test
  until the application cleared.
- Not as on the web: `gl.viewport()` is in the units of the canvas (points for a canvas of nidium
  that follows its layout, see `getPixelRatio()`), `gl.scissor()` in pixels. Only in the drawing buffer: in a
  framebuffer of the application it's in its pixels (a texture has no points: until 2026-12-21 a viewport of 64
  drew 128 pixels wide in it on a Retina display). `Canvas3DContext::setViewport()` keeps what was given, and
  `setDrawsInFramebuffer()` applies it again when the target changes, as it may be given before
  `bindFramebuffer()`. Both bindings go through them; a resize by the layout forgets what was given.
- `getContext("webgl")` and `"experimental-webgl"` give WebGL 1, `"webgl2"` WebGL 2 (null without ANGLE: it
  gave a WebGL 1 context before, and what asks for it believes what it gets). A canvas has one context: asking
  for the other version then gives null. `docs/guide/graphics/webgl.md` is what an application has to know.
- Tests: `tests/webgl` (the conformance tests of Khronos, see [tests.md](tests.md)). After a change of the binding:
  `tests/webgl/run.sh` and `tests/webgl/run.sh --version 2`, which fail when a page passes less checks than
  `cts.expected` (`cts2.expected`) says; `--update` records what got better, and the file is committed with the
  change. 903 of the 940 pages of WebGL 1 and 1932 of the 2072 of WebGL 2 pass every check (`ROADMAP.md` has
  what the others miss); `CTS_VERSION=2` runs a page alone on a WebGL 2 context. A page alone, with what it prints:
  `CTS_PAGE=conformance/... CTS_VERBOSE=1 bin/nidium.app/Contents/MacOS/nidium tests/webgl/cts.nml`
  (with `NIDIUM_HIDDEN_WINDOW=1 NIDIUM_MUTE=1`).

## On Linux, in a window drawn with OpenGL (2026-12-28)

ANGLE draws with the OpenGL ES of the system, through EGL, as in the Vulkan build ([skia.md](skia.md)), but what it draws reaches
Skia another way, that needs nothing of the driver (no dma-buf: llvmpipe, which the CI has, works):

- The window has a context of EGL with X11 too (`SDL_HINT_VIDEO_FORCE_EGL`; SDL prefers GLX). Without EGL it's GLX, and
  `getContext("webgl")` is null, with a message (`SDL_VIDEO_FORCE_EGL=0` to try).
- ANGLE has one context of the driver for all of its own. `patch/angle_linux_share.patch` makes it on the display of the window,
  sharing its objects with the context of the window (`ANGLE_NidiumShareWith()`). `ANGLEContext::resolve()` copies what was drawn to a texture
  of ANGLE, whose name for the driver `ANGLE_NidiumTakeTexture()` gives: Skia adopts it, and deletes it once nothing draws with it.
- What a canvas shows is allocated with `glTexStorage2DEXT()`, an extension ANGLE only had when the driver lists `GL_EXT_texture_storage`:
  Mesa 23.2 (Ubuntu 22.04) doesn't, though it's core in OpenGL ES 3.0, and no canvas of WebGL was made there (2026-12-28: only the CI
  saw it, in the suite that doesn't decide). The patch asks for ES 3.0 or the extension, and `WebGL.js` decides now. To try an older Mesa
  with a build of another Linux: its `libEGL_mesa`, `libglapi`, `dri/swrast_dri.so` and what they need (LLVM...) in a directory, given
  with `LD_LIBRARY_PATH`, `LIBGL_DRIVERS_PATH` and `__EGL_VENDOR_LIBRARY_FILENAMES`.
- **The driver has one current context per thread, and SDL and ANGLE each remember theirs**: each gives it back before the other takes
  it (`TakeDriver()`, `GiveDriverBack()`, called by `SDLUIInterface::makeGLCurrent()`). Any `EGL_Xxx()` or `GL_Xxx()` of ANGLE has to come after
  `makeCurrent()` or `TakeDriver()`. Releasing an image of Skia takes the driver for Skia: a context of ANGLE destroyed after that deleted the
  framebuffers of Skia that had the same numbers, and nothing was drawn anymore.
- The surfaces of ANGLE are framebuffers of its context (`NidiumFramebufferSurface`, in the patch), not pbuffers of EGL. With pbuffers going from a
  canvas to another is an `eglMakeCurrent()` (32 canvases: 2.6 ms of calls per frame instead of 0.3), and a flush crashes in Mesa 26.2 on
  Wayland with llvmpipe. A driver resolves the samples of a pbuffer when it's read, not the ones of a framebuffer: what reads one in ANGLE
  asks `getFramebufferIDToRead()`. Without OpenGL ES 3 they are pbuffers.
- The patch also has a fix of ANGLE: a surface with a depth buffer and no stencil crashed when it was cleared (`invalidateSubFramebuffer()`).

Conformance in the `ubuntu` machine of OrbStack: 901 of the 940 pages of WebGL 1 (205 with the binding of 2016) and 1951 of the 2072 of WebGL 2. On
its virtual GPU (Mesa's zink on Venus, which stops the process, `libvulkan_virtio.so`) 25 pages of WebGL 2 crash (3D textures of half floats given as
floats, transform feedback...) that pass with llvmpipe. `khr-parallel-shader-compile` makes bigger shaders until one takes half a second: too long there.

Measured against the binding of 2016 with `tests/bench/webgl` (milliseconds per frame, until the GPU is done and the window drawn; M5 Max through
OrbStack, and llvmpipe). No GPU driven by a native Linux driver was measured:

| | GPU: ANGLE | GPU: 2016 | llvmpipe: ANGLE | llvmpipe: 2016 |
|---|---|---|---|---|
| 20000 small objects | 8.1 | 8.3 | 441 | 341 |
| 60 objects of 40000 triangles | 3.1 | 3.2 | 305 | 211 |
| a heavy shader on every pixel | 1.8 | 1.9 | 18 | 20 |
| 1.2 MB of vertices, 4 MB of texture | 1.5 | 1.6 | 5.3 | 6.5 |
| 100000 uniforms | 4.8 | 4.7 | 7.5 | 7.3 |
| 32 canvases that change | 6.2 | 9.7 | 8.7 | 15 |

Many triangles are slower with llvmpipe only (2 frames measured, not looked into). The executable is 3.7 MB bigger (85.2, arm64, stripped).

## On Windows (2026-12-25)

ANGLE draws with Direct3D 11, on the device of Skia (`D3D11Context::Device()`): one queue of commands, nothing to wait for
between the two.

- ANGLE doesn't resolve a texture it's given (`EGL_D3D_TEXTURE_ANGLE`), it only takes one that has the samples of the config. With
  `antialias` the framebuffer 0 is a texture of 4 samples, that `ANGLEContext::resolve()` copies to the image Skia shows, with
  `ResolveSubresource()` (which changes nothing of the state ANGLE knows): when it's presented, or at each flush when the drawing
  buffer is preserved. Without it, the images are drawn in directly, as on macOS.
- `alpha: false` is `GL_RGB` for the surface, which ANGLE accepted and ignored there: `patch/angle_d3d_opaque_surface.patch`.
- Conformance, compared with `cts.windows.expected` and `cts2.windows.expected` (`run.sh` picks them; it needs the session of somebody who is
  logged in): 907 of the 940 pages of WebGL 1 and 1958 of the 2072 of WebGL 2 are clean. Less than with Metal: the pages with a video (not ported),
  ETC, ASTC and PVRTC textures (a desktop GPU has none), what Direct3D 11 can't do (a layer of a 3D texture with a depth buffer, the mipmaps
  of a texture whose base level isn't 0), the pages that compile hundreds of shaders, too long for their 20 seconds.
- A sync object is asked with a flush (`JSWebGL2.cpp`): without one, Direct3D 11 can keep the last commands until something else is sent, and
  the sync object is never signaled (one run in three of its test with no shader in the cache).
