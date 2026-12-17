# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

from dokumentor import *

ClassDoc("GPU", """WebGPU, as on the web (https://www.w3.org/TR/webgpu/), drawing with Dawn on Metal: `navigator.gpu` in a standard application, and `__nidium__.gpu` in any application (`undefined` when nidium was built without `NIDIUM_WEBGPU`).

The classes and the constants of the specification are globals (`GPUDevice`, `GPUBuffer`, `GPUTexture`, `GPUBufferUsage`, `GPUTextureUsage`, `GPUValidationError`...), with the methods the specification gives them. Shaders are written in WGSL. Only the main context has it, not the threads.

What differs from a browser:

- `GPUDevice.importExternalTexture()` throws: a video isn't a texture without a copy. `GPUQueue.copyExternalImageToTexture()` copies its picture.
- The compatibility mode (`featureLevel: "compatibility"`) and `compilationHints` are ignored.
- What isn't of the right type throws a `TypeError` that names the member. What WebGPU refuses goes to the error scopes, then to the `uncapturederror` event of the device, then to the console.

The guide has more (Graphics, WebGPU).""",
    SeesDocs("GPUCanvasContext|GPUQueue.copyExternalImageToTexture|Canvas.getContext"),
    [ExampleDoc("""var gpu = __nidium__.gpu;

gpu.requestAdapter().then(function(adapter) {
    return adapter.requestDevice();
}).then(function(device) {
    // Doubles four numbers on the GPU
    var module = device.createShaderModule({ code: `
        @group(0) @binding(0) var<storage, read_write> data : array<f32>;

        @compute @workgroup_size(4) fn main(@builtin(global_invocation_id) id : vec3u) {
            data[id.x] = data[id.x] * 2;
        }
    ` });
    var pipeline = device.createComputePipeline({ layout: "auto", compute: { module: module } });
    var buffer = device.createBuffer({
        size: 16,
        usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_SRC | GPUBufferUsage.COPY_DST
    });
    var result = device.createBuffer({ size: 16, usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST });

    device.queue.writeBuffer(buffer, 0, new Float32Array([1, 2, 3, 4]));

    var encoder = device.createCommandEncoder();
    var pass = encoder.beginComputePass();

    pass.setPipeline(pipeline);
    pass.setBindGroup(0, device.createBindGroup({
        layout: pipeline.getBindGroupLayout(0),
        entries: [{ binding: 0, resource: { buffer: buffer } }]
    }));
    pass.dispatchWorkgroups(1);
    pass.end();
    encoder.copyBufferToBuffer(buffer, 0, result, 0, 16);
    device.queue.submit([encoder.finish()]);

    return result.mapAsync(GPUMapMode.READ).then(function() {
        console.log(Array.from(new Float32Array(result.getMappedRange()))); // 2, 4, 6, 8
        result.unmap();
    });
});""")],
    NO_Extends,
    NO_Inherrits,
    products=["Frontend"]
)

FunctionDoc("GPU.requestAdapter", "Asks for the GPU of the system. The promise gives a `GPUAdapter`, or null when there is none.",
    SeesDocs("GPU|GPU.getPreferredCanvasFormat"),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Slow,
    [ParamDoc("options", "`powerPreference` (`\"low-power\"` or `\"high-performance\"`) and `forceFallbackAdapter`", "object", NO_Default, IS_Optional)],
    ReturnDoc("A promise of the adapter", "Promise")
)

FunctionDoc("GPU.getPreferredCanvasFormat", "The format of texture a canvas is drawn the fastest with: `\"bgra8unorm\"`.",
    SeesDocs("GPUCanvasContext.configure"),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    ReturnDoc("The format", "string")
)

ClassDoc("GPUCanvasContext", """The WebGPU context of a canvas: what `getContext("webgpu")` gives, for a `Canvas` or a `<canvas>`.

Once it's configured with a device, `getCurrentTexture()` gives the texture the canvas shows at the next frame: what is drawn in it is displayed without a copy. A canvas nothing is drawn in keeps its last image, and costs nothing.""",
    SeesDocs("GPU|Canvas.getContext"),
    [ExampleDoc("""var canvas = new Canvas(400, 300);
document.canvas.add(canvas);

var context = canvas.getContext("webgpu");

__nidium__.gpu.requestAdapter().then(function(adapter) {
    return adapter.requestDevice();
}).then(function(device) {
    context.configure({ device: device, format: __nidium__.gpu.getPreferredCanvasFormat() });

    // An orange canvas
    var encoder = device.createCommandEncoder();

    encoder.beginRenderPass({
        colorAttachments: [{
            view: context.getCurrentTexture().createView(),
            clearValue: [1, 0.5, 0, 1], loadOp: "clear", storeOp: "store"
        }]
    }).end();
    device.queue.submit([encoder.finish()]);
});""")],
    NO_Extends,
    NO_Inherrits,
    section="GPU",
    products=["Frontend"]
)

FunctionDoc("GPUCanvasContext.configure", """Gives the canvas a device and the format of its textures. What was drawn before is dropped.

A `TypeError` is thrown for a format a canvas can't have.""",
    SeesDocs("GPUCanvasContext.unconfigure|GPUCanvasContext.getCurrentTexture|GPU.getPreferredCanvasFormat"),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ParamDoc("configuration", "How the canvas is drawn", ObjectDoc([
        ("device", "The device that draws in the canvas", "GPUDevice"),
        ("format", "`\"bgra8unorm\"`, `\"rgba8unorm\"` or `\"rgba16float\"`", "string"),
        ("usage", "What its textures are used for, a sum of `GPUTextureUsage` (`RENDER_ATTACHMENT` by default)", "integer"),
        ("viewFormats", "The other formats its textures can be viewed with (`\"bgra8unorm-srgb\"`...)", "[string]"),
        ("alphaMode", "`\"opaque\"` (default: the alpha of what is drawn is ignored) or `\"premultiplied\"` (the canvas is drawn over what is behind it)", "string"),
        ("colorSpace", "`\"srgb\"` or `\"display-p3\"`: kept, but colors are always sRGB", "string"),
        ("toneMapping", "`{ mode: \"standard\" }` or `{ mode: \"extended\" }`: kept, nothing more", "object")
    ]), NO_Default, IS_Obligated)],
    NO_Returns
)

FunctionDoc("GPUCanvasContext.unconfigure", "Takes its device from the canvas, which shows nothing anymore.",
    SeesDocs("GPUCanvasContext.configure"),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    NO_Returns
)

FunctionDoc("GPUCanvasContext.getConfiguration", "What `configure()` was given, with the defaults; null when the canvas isn't configured.",
    SeesDocs("GPUCanvasContext.configure"),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    ReturnDoc("The configuration", "object")
)

FunctionDoc("GPUCanvasContext.getCurrentTexture", """The texture the canvas shows at the next frame: the same one until the window is drawn, then another one, whose content is cleared. Ask for it at each frame.

It has the size of the bitmap of the canvas, in pixels. An `InvalidStateError` is thrown when the canvas isn't configured.""",
    SeesDocs("GPUCanvasContext.configure"),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    ReturnDoc("The texture", "GPUTexture")
)

FieldDoc("GPUCanvasContext.canvas", "The canvas of the context.",
    SeesDocs("Canvas.getContext"),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Readonly,
    "Canvas",
    NO_Default
)

ClassDoc("GPUQueue", "The queue of a device (`device.queue`), with the methods of the specification: `submit()`, `writeBuffer()`, `writeTexture()`, `onSubmittedWorkDone()`... Only what is particular to nidium is described here.",
    SeesDocs("GPU|GPUCanvasContext"),
    NO_Examples,
    NO_Extends,
    NO_Inherrits,
    section="GPU",
    products=["Frontend"]
)

FunctionDoc("GPUQueue.copyExternalImageToTexture", """Copies a picture in a texture, which needs the `COPY_DST` and `RENDER_ATTACHMENT` usages. The colors are converted to the format of the texture.

The picture is an `Image`, a canvas with a 2D or a WebGL context (as it is now), or pixels as an `ImageData` has them: an object with `data` (RGBA bytes, not premultiplied), `width` and `height`. In a standard application it can be an `<img>`, a `<canvas>` or a `<video>`.

An `InvalidStateError` is thrown for a source that has no picture (an image that isn't loaded, a canvas without context), and an `OperationError` when the copy isn't inside the source. A canvas with a `webgpu` context isn't a source.""",
    SeesDocs("GPU|Image"),
    [ExampleDoc("""var img = new Image();

img.onload = function() {
    var texture = device.createTexture({
        size: [img.width, img.height],
        format: "rgba8unorm",
        usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT
    });

    device.queue.copyExternalImageToTexture({ source: img, flipY: true }, { texture: texture },
                                            [img.width, img.height]);
};
img.src = "picture.png";""")],
    IS_Dynamic, IS_Public, IS_Slow,
    [ParamDoc("source", "The picture", ObjectDoc([
        ("source", "An image, a canvas or an `ImageData`", "Image|Canvas|ImageData"),
        ("origin", "Where the copy starts in the picture: `[x, y]` or `{ x, y }` (its top left corner by default)", "[integer]"),
        ("flipY", "The last row of the picture is the first of what is copied", "boolean")
    ]), NO_Default, IS_Obligated),
     ParamDoc("destination", "Where it goes", ObjectDoc([
        ("texture", "The texture", "GPUTexture"),
        ("mipLevel", "The level of the texture (0 by default)", "integer"),
        ("origin", "Where the copy goes in the texture: `[x, y, z]` or `{ x, y, z }`", "[integer]"),
        ("premultipliedAlpha", "The colors written are multiplied by their alpha (false by default)", "boolean")
    ]), NO_Default, IS_Obligated),
     ParamDoc("copySize", "The size of what is copied: `[width, height]` or `{ width, height }`", "[integer]", NO_Default, IS_Obligated)],
    NO_Returns
)
