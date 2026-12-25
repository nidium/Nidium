# WebGPU (work in progress, December 2026)

`NIDIUM_WEBGPU` (macOS only, on by default there) adds WebGPU, with Dawn on Metal: the API of the
specification, canvases with a `webgpu` context, and three.js drawing with its WebGPU renderer (a test target).
`ROADMAP.md` has what is left.

On iOS too (macOS and iOS: Metal). Dawn gave a GPU of iOS no vendor (`GetDevicePCIInfo()` there was 0, so
`adapter.info.vendor` was empty and Dawn didn't do what it does for Apple's GPUs, a subgroup of 32 for one):
`patch/dawn_ios_vendor.patch`, applied to the iOS builds only, says Apple (all of them are).

- `__nidium__.gpu` is the `GPU` object (what `navigator.gpu` is on the web), and the classes and constants of
  the specification are globals (`GPUDevice`, `GPUBufferUsage`, `GPUValidationError`...). Only in the main
  context, not in the threads. The instance of Dawn is made the first time an adapter is asked.
- **The bindings are generated** when nidium is built, by `tools/webgpu/generate.py`, into
  `build/<preset>/src/gen/Binding/JSWebGPUGenerated.{h,cpp}`, from two files that come with Dawn:
  `third_party/gpuweb/webgpu.idl` (the interface of the specification: what JS sees) and `src/dawn/dawn.json`
  (the C API of Dawn, the file its own headers are generated from). `tools/webidl/idl.py` parses the Web IDL the
  specification uses, and stops on what it doesn't know. The two descriptions are paired by their names
  without case, spaces nor dashes (`canon()`) and by their types.
  - `tools/webgpu/rules.py` has everything that isn't deduced: what is written by hand (`CUSTOM`,
    `CUSTOM_MEMBERS`, `HANDWRITTEN`), what is left out and why (`IGNORED*`, `UNSUPPORTED*`: these throw), the
    names that differ (`MEMBER_PATHS`, `TYPES`). Something of the IDL without a pair and without a rule stops
    the generation with its name, and so does a rule nothing used: after an update of Dawn, the build says what
    changed. `NIDIUM_WEBGPU_NOTES=1` prints what was left out silently (limits Dawn doesn't have).
  - What is generated: `ToEnum()`/`FromEnum()` for each enum (the spellings of the IDL, sorted), a
    `From_<Dictionary>()` function per dictionary (it starts from the `_INIT` macro of Dawn, sets the defaults
    of the IDL, throws a `TypeError` that names the member), and a class per interface
    (`JSGPUBuffer : GPUObject<JSGPUBuffer, WGPUBuffer>`: the handle, the label, the natives).
  - `JSWebGPURuntime.h` is what the generated code and the code written by hand share: the conversions of Web
    IDL (`ToInt<T>()` with `[EnforceRange]` and `[Clamp]`, sequences from anything iterable, the dictionaries
    that are also lists like `GPUExtent3D`), `Scratch` (the memory of what a call converts, freed when it
    returns, and the roots of the objects it refers to), `GPUObject`.
  - `JSWebGPU.cpp` has what is written by hand: a method listed in `CUSTOM` is declared by the generator and
    implemented there (`JSGPUBuffer::JS_mapAsync()`). `JSWebGPUScript.h` is JS: the error classes and
    `GPUUncapturedErrorEvent`, which are plain classes of the specification with nothing native.
  - To add what the IDL has and the binding doesn't: remove its rule and see what the generator says; write it
    by hand only if it can't be deduced.
- Promises: a method that returns one gives Dawn a `Request` (the promise as a root) with a callback in
  `AllowProcessEvents` mode: Dawn only calls it from `wgpuInstanceProcessEvents()`, which a timer of 1 ms runs
  while a request waits (`Events`, under a `JSAutoEntry`: the reactions run when it returns), and never
  otherwise: an application that awaits nothing has no timer. What Dawn has to tell without a request (a
  device lost by `destroy()`, an error no scope caught) calls `Events::Kick()`.
- A device of Dawn belongs to the thread of the loop (it's built without `ImplicitDeviceSynchronization`).
  The finalizers of the classes run there. The only thing freed elsewhere is the ArrayBuffer of a mapped
  range (`getMappedRange()`: external memory, the one of the buffer, with a reference of it): its reference
  is given to the loop to release (`Buffer_ReleaseRange()`).
- Errors: what the conversions refuse throws a `TypeError` at once; what Dawn refuses (validation) goes to
  the error scopes, then to the `uncapturederror` event of the device, then to the console
  (`WebGPU: ...`). The label of an object is in the messages: set them.
- Canvases: `canvas.getContext("webgpu")` gives a `GPUCanvasContext` (`Binding/JSWebGPUCanvas.cpp`, written
  by hand; a `CanvasContext` of mode `CONTEXT_WEBGPU`), for the canvases of nidium and the `<canvas>` of the
  DOM, where `navigator.gpu` is the `GPU` object.
  - What a configured canvas shows is a `Graphics::GPUSwapChain`: two IOSurfaces, each imported in Dawn as
    shared texture memory (the device gets the `SharedTextureMemoryIOSurface` and `SharedFenceMTLSharedEvent`
    features of Dawn when it's asked for, without listing them: they have no name in WebGPU).
    `getCurrentTexture()` begins an access to the surface that isn't shown and gives its texture
    (`acquire()`), the same one until the frame. The frame (`composeImage()`) ends the access
    (`present()`), waits until Metal has scheduled its commands (`wgpuInstanceWaitAny()` on the fence, 500 ms
    at most; the instance has `TimedWaitAny` for this), destroys the texture and gives the surface to Skia as
    an image (`Graphics::SharedImage`, also what `ANGLEContext` shows its surface with): a texture of
    Metal, or a rectangle texture of OpenGL. Nothing is copied, and a canvas nothing was drawn in is the
    same image (`Composed::content`), so it costs no frame.
  - Formats: `bgra8unorm` (the preferred one), `rgba8unorm`, `rgba16float`; anything else is a `TypeError`.
    Alpha modes: `opaque` (the default: the alpha of the texture is read as one, with a view of Metal whose
    alpha is swizzled, or a color type of Skia without alpha with OpenGL; `kOpaque_SkAlphaType` alone isn't
    enough, Skia still blends) and `premultiplied`. `colorSpace` and `toneMapping` are kept and given back
    by `getConfiguration()`, nothing more.
  - With OpenGL, `CGLTexImageIOSurface2D()` refuses the surfaces whose bytes are RGBA, and Skia has no
    opaque type for 16 bits floats: these two are read by the CPU and given to Skia as a picture
    (`SharedImage::copy()`, once per image drawn). `bgra8unorm` is never copied.
  - A texture nothing was drawn in is cleared (the surface is zeroed by the CPU). A canvas that is
    configured and has no image yet tells the frame it has nothing to show (`Composed::empty`): it isn't
    a canvas to draw directly (`preComposeOn()`).
  - Size: the texture has the size of the bitmap of the canvas. A canvas of nidium gets its size from the
    layout, during the frame and after the `requestAnimationFrame()` callbacks: what was drawn before is
    presented and stays shown (`m_Previous`, stretched) until something is drawn at the new size. The
    `<canvas>` of the DOM has the size its `width` and `height` say, at once.
  - A device that is destroyed, a context that is configured again or dropped with a texture that waits:
    all tested (`canvas of a device that is destroyed`, `canvases that are dropped`).
- Pictures as textures: `queue.copyExternalImageToTexture()` (by hand in `JSWebGPU.cpp`) takes an `Image`,
  a canvas with a 2D or a WebGL context, or pixels as an `ImageData` has them (`{ data, width, height }`).
  The pixels are read by the CPU (`ReadExternalImage()`), written in a temporary texture, and copied by
  `wgpuQueueCopyTextureForBrowser()`, the function of Dawn Chrome uses: it converts to the format of the
  destination, flips (`flipY`) and premultiplies or not (`premultipliedAlpha`; an image and an `ImageData`
  aren't premultiplied, canvases are). As in the specification the destination needs the `COPY_DST` and
  `RENDER_ATTACHMENT` usages. In a standard application the source can be an `<img>`, a `<canvas>` or a
  `<video>` (`html.js` wraps the method, as it does for `drawImage()`); one that has no picture yet is an
  `InvalidStateError`. The `GPUQueue` object keeps its device for this (`QueueState`).
- three.js: `tests/dom/apps/three-scene` (in `tests/dom/run.sh targets`) is `three/webgpu` from npm, as
  published, in a `<canvas>`: 9 stages that read the window (planes, a lit sphere, a data texture, a
  `CanvasTexture` and a `TextureLoader`, an animation loop, a resize). Its renderer falls back to WebGL 2
  without saying so when something of WebGPU is missing: the `backend` stage checks which one it has.
  What it needed that the tests of nidium hadn't found: `img.width` without attribute is the width of
  the image.
- Tests: `tests/jsunittest/WebGPU.js` (frontend suite; what is drawn in textures is read back, and the
  canvases are read on the window). Its tests are async functions (`test()` there explains what the runner
  needs for that). `tests/dom/run.sh display` has the `<canvas>` and the elements as pictures. After a
  change, also run the suite with the two OpenGL builds (the IOSurface paths differ) and the debug V8
  with its stress flags.

## On Windows (2026-12-25)

- The device is a Direct3D 12 one: with 11 Dawn lacks timestamps, `indirect-first-instance` and more. It's asked for the GPU of the Direct3D 11 device
  that draws the window (`RequestAdapterOptionsLUID`). No `shader-f16` nor subgroups: they need DXC, Microsoft's newer compiler, which isn't built.
- `GPUSwapChain`: the images are textures of 11, shared by a handle that 12 opens. The two queues have no order, so each side has a fence
  (`D3D11Interop`): Skia waits for the one of Dawn before it reads, Dawn for the one of nidium before it draws in an image again. The GPU waits, never
  the processor. `signal()` flushes the context: a signal that isn't sent is waited for without end.
- Direct3D 11 has no view of a texture that gives one for its alpha (`TextureComponentSwizzle`): the image of an opaque canvas is given to Skia with
  `kUnknown_SkAlphaType`, and its shader does it.
- Its shaders are kept on the disk with the ones of Skia (`ShaderCache`).
- The 25 tests pass, also with the validation of Dawn; three.js (the page "3D" of `dom-showcase`) draws at the 360 Hz of the display.
