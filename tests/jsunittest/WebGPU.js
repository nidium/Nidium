/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// WebGPU without a window : what is computed or drawn in a texture is read back.
// The entry point is |__nidium__.gpu|, what |navigator.gpu| is in a standard application.

(function() {

const gpu = __nidium__.gpu;

/*
    A test that is an async function. The runner sees every exception that
    unwinds a frame nothing called (what an async function is once it awaited
    something) as a failure, whether a catch waits for it or not, reports it and
    makes the function return. So here :
    - what is expected to be rejected is awaited with rejection()
    - what is expected to throw is called by thrown()
    - a test that failed was reported : it doesn't report again
*/
function test(name, fn) {
    Tests.registerAsync("WebGPU " + name, function(next) {
        const current = Tests.currentTest;

        fn().then(function() {
            if (Tests.currentTest === current && !current.finished) {
                next();
            }
        }, function(error) {
            setTimeout(function() { throw error; }, 0);
        });
    }, 10000);
}

function rejection(promise) {
    return promise.then(function(value) {
        return { resolved: value };
    }, function(error) {
        return error;
    });
}

function thrown(fn) {
    try {
        fn();
    } catch (error) {
        return error;
    }

    return null;
}

let g_Device = null;

// One device for the tests that need nothing special
async function getDevice() {
    if (!g_Device) {
        const adapter = await gpu.requestAdapter();

        g_Device = await adapter.requestDevice();
        g_Device.addEventListener("uncapturederror", function(event) {
            g_Uncaptured.push(event.error);
            event.preventDefault();
        });
    }

    return g_Device;
}

// The errors of the shared device that no scope caught : a test expects none unless it says so
const g_Uncaptured = [];

async function noError(device) {
    // Errors are told from the loop
    await device.queue.onSubmittedWorkDone();
    await new Promise(function(resolve) { setTimeout(resolve, 5); });

    const errors = g_Uncaptured.splice(0);

    Assert.equal(errors.length, 0, "Unexpected error : " + (errors[0] && errors[0].message));
}

// The content of a buffer, that must have the COPY_SRC usage
async function readBuffer(device, buffer, size) {
    const copy = device.createBuffer({ size: size, usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST });
    const encoder = device.createCommandEncoder();

    encoder.copyBufferToBuffer(buffer, 0, copy, 0, size);
    device.queue.submit([encoder.finish()]);

    await copy.mapAsync(GPUMapMode.READ);

    const bytes = new Uint8Array(copy.getMappedRange()).slice();

    copy.unmap();
    copy.destroy();

    return bytes;
}

// The pixels of a texture of 4 bytes per pixel : a function that gives the one at x, y
async function readTexture(device, texture) {
    const width = texture.width, height = texture.height;
    const bytesPerRow = Math.ceil(width * 4 / 256) * 256;
    const buffer = device.createBuffer({
        size: bytesPerRow * height,
        usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST
    });
    const encoder = device.createCommandEncoder();

    encoder.copyTextureToBuffer({ texture: texture }, { buffer: buffer, bytesPerRow: bytesPerRow }, [width, height]);
    device.queue.submit([encoder.finish()]);

    await buffer.mapAsync(GPUMapMode.READ);

    const bytes = new Uint8Array(buffer.getMappedRange()).slice();

    buffer.unmap();
    buffer.destroy();

    return function(x, y) {
        const at = y * bytesPerRow + x * 4;
        return [bytes[at], bytes[at + 1], bytes[at + 2], bytes[at + 3]];
    };
}

function assertPixel(actual, expected, msg) {
    for (let i = 0; i < 4; i++) {
        Assert(Math.abs(actual[i] - expected[i]) <= 2, msg + " : expected " + expected + " but got " + actual);
    }
}

const TRIANGLE = `
    struct Uniforms { color: vec4f, offset: vec2f };
    @group(0) @binding(0) var<uniform> uniforms: Uniforms;

    @vertex fn vs(@location(0) position: vec2f) -> @builtin(position) vec4f {
        return vec4f(position + uniforms.offset, 0.0, 1.0);
    }

    @fragment fn fs() -> @location(0) vec4f {
        return uniforms.color;
    }`;

// {{{ The entry point
Tests.register("WebGPU entry point", function() {
    Assert.equal(typeof gpu, "object");
    Assert(gpu instanceof GPU, "__nidium__.gpu is a GPU");
    Assert.equal(gpu.getPreferredCanvasFormat(), "bgra8unorm");
    Assert(gpu.wgslLanguageFeatures instanceof Set, "wgslLanguageFeatures is a set");
    Assert(gpu.wgslLanguageFeatures === gpu.wgslLanguageFeatures, "Always the same object");
    Assert(gpu.wgslLanguageFeatures.has("pointer_composite_access"), "A feature of WGSL");

    for (const name of ["GPUAdapter", "GPUDevice", "GPUBuffer", "GPUTexture", "GPUTextureView", "GPUSampler",
                        "GPUBindGroup", "GPUBindGroupLayout", "GPUPipelineLayout", "GPUShaderModule",
                        "GPURenderPipeline", "GPUComputePipeline", "GPUCommandEncoder", "GPUCommandBuffer",
                        "GPURenderPassEncoder", "GPUComputePassEncoder", "GPURenderBundle",
                        "GPURenderBundleEncoder", "GPUQueue", "GPUQuerySet", "GPUError", "GPUValidationError",
                        "GPUOutOfMemoryError", "GPUInternalError", "GPUPipelineError",
                        "GPUUncapturedErrorEvent"]) {
        Assert.equal(typeof globalThis[name], "function", name + " is a class");
    }

    Assert(thrown(function() { new GPUBuffer(); }) !== null, "Objects are made by their device");

    Assert.equal(GPUBufferUsage.MAP_READ, 1);
    Assert.equal(GPUBufferUsage.QUERY_RESOLVE, 0x200);
    Assert.equal(GPUTextureUsage.RENDER_ATTACHMENT, 0x10);
    Assert.equal(GPUShaderStage.COMPUTE, 4);
    Assert.equal(GPUMapMode.WRITE, 2);
    Assert.equal(GPUColorWrite.ALL, 15);

    const error = new GPUValidationError("oops");

    Assert(error instanceof GPUError, "A validation error is an error");
    Assert.equal(error.message, "oops");
    Assert(thrown(function() { new GPUError("x"); }) !== null, "GPUError has no constructor");
    Assert.equal(new GPUPipelineError("m", { reason: "internal" }).reason, "internal");
});

test("adapter", async function() {
    const adapter = await gpu.requestAdapter({ powerPreference: "high-performance" });

    Assert(adapter instanceof GPUAdapter, "An adapter");
    Assert(adapter.features instanceof Set, "Its features are a set");
    Assert(adapter.features === adapter.features, "Always the same features");
    Assert(adapter.features.has("core-features-and-limits"), "The core features");
    Assert(adapter.limits === adapter.limits, "Always the same limits");
    Assert(adapter.limits.maxTextureDimension2D >= 8192, "maxTextureDimension2D");
    Assert(adapter.limits.maxBindGroups >= 4, "maxBindGroups");
    Assert(adapter.limits.maxBufferSize >= 268435456, "maxBufferSize");
    Assert(adapter.info === adapter.info, "Always the same info");
    Assert.equal(typeof adapter.info.vendor, "string");
    Assert(adapter.info.vendor.length > 0, "The vendor has a name");
    Assert.equal(adapter.info.isFallbackAdapter, false);

    const error = await rejection(gpu.requestAdapter({ powerPreference: "medium" }));

    Assert(error instanceof TypeError, "An unknown power preference rejects the promise");
});

test("device", async function() {
    const adapter = await gpu.requestAdapter();
    const wanted = adapter.features.has("timestamp-query") ? ["timestamp-query"] : [];
    const device = await adapter.requestDevice({
        label: "the device",
        requiredFeatures: wanted,
        requiredLimits: { maxBindGroups: 4, maxColorAttachments: undefined }
    });

    Assert(device instanceof GPUDevice, "A device");
    Assert.equal(device.label, "the device");
    device.label = "renamed";
    Assert.equal(device.label, "renamed");
    Assert(device.queue instanceof GPUQueue, "It has a queue");
    Assert(device.queue === device.queue, "Always the same queue");
    Assert(device.features === device.features, "Always the same features");
    Assert.equal(device.features.has("timestamp-query"), wanted.length == 1);
    Assert(!device.features.has("shader-f16"), "A feature that wasn't asked isn't there");
    Assert.equal(device.limits.maxBindGroups, 4);
    Assert.equal(device.adapterInfo.vendor, adapter.info.vendor);
    Assert(device.lost instanceof Promise, "lost is a promise");
    Assert(device.lost === device.lost, "Always the same promise");

    let error = await rejection(adapter.requestDevice({ requiredFeatures: ["not-a-feature"] }));

    Assert(error instanceof TypeError, "An unknown feature rejects the promise");

    error = await rejection(adapter.requestDevice({ requiredLimits: { maxNothing: 1 } }));
    Assert(error instanceof Error && !("resolved" in error), "An unknown limit rejects the promise");

    error = await rejection(adapter.requestDevice({ requiredLimits: { maxBindGroups: 1000000 } }));
    Assert(error instanceof Error && !("resolved" in error), "A limit the adapter doesn't have rejects the promise");

    device.destroy();

    const info = await device.lost;

    Assert.equal(info.reason, "destroyed");
    Assert.equal(typeof info.message, "string");
});
// }}}

// {{{ Buffers
test("buffer", async function() {
    const device = await getDevice();
    const buffer = device.createBuffer({
        label: "numbers",
        size: 16,
        usage: GPUBufferUsage.COPY_SRC | GPUBufferUsage.COPY_DST,
        mappedAtCreation: true
    });

    Assert(buffer instanceof GPUBuffer, "A buffer");
    Assert.equal(buffer.label, "numbers");
    Assert.equal(buffer.size, 16);
    Assert.equal(buffer.usage, GPUBufferUsage.COPY_SRC | GPUBufferUsage.COPY_DST);
    Assert.equal(buffer.mapState, "mapped");

    const range = buffer.getMappedRange();

    Assert(range instanceof ArrayBuffer, "Its memory is an ArrayBuffer");
    Assert.equal(range.byteLength, 16);
    new Uint32Array(range).set([1, 2, 3, 4]);

    const part = buffer.getMappedRange(8, 4);

    Assert.equal(part.byteLength, 4);
    Assert.equal(new Uint32Array(part)[0], 3, "Another view of the same memory");

    buffer.unmap();
    Assert.equal(buffer.mapState, "unmapped");
    Assert.equal(range.byteLength, 0, "unmap() detaches the ArrayBuffers");
    Assert.equal(part.byteLength, 0, "All of them");
    Assert(thrown(function() { buffer.getMappedRange(); }) !== null, "No range of a buffer that isn't mapped");

    let bytes = await readBuffer(device, buffer, 16);

    Assert.equal(Array.from(new Uint32Array(bytes.buffer)).join(), "1,2,3,4");

    // writeBuffer() : offsets and sizes are elements of the array
    device.queue.writeBuffer(buffer, 4, new Uint32Array([10, 20, 30, 40]), 1, 2);
    bytes = await readBuffer(device, buffer, 16);
    Assert.equal(Array.from(new Uint32Array(bytes.buffer)).join(), "1,20,30,4");

    device.queue.writeBuffer(buffer, 0, new Uint8Array([9, 0, 0, 0, 8, 0, 0, 0]).buffer, 4);
    bytes = await readBuffer(device, buffer, 16);
    Assert.equal(Array.from(new Uint32Array(bytes.buffer)).join(), "8,20,30,4", "Bytes of an ArrayBuffer");

    Assert(thrown(function() { device.queue.writeBuffer(buffer, 0, new Uint32Array(2), 3); }) !== null,
           "An offset after the data throws");
    Assert(thrown(function() { device.queue.writeBuffer(buffer, 0, new Uint32Array(2), 0, 3); }) !== null,
           "A size bigger than the data throws");
    Assert(thrown(function() { device.queue.writeBuffer(buffer, 0, "data"); }) instanceof TypeError,
           "Data that isn't a buffer throws");

    // clearBuffer() and copyBufferToBuffer() with its two forms
    const other = device.createBuffer({ size: 16, usage: GPUBufferUsage.COPY_SRC | GPUBufferUsage.COPY_DST });
    const encoder = device.createCommandEncoder();

    encoder.copyBufferToBuffer(buffer, other);
    encoder.clearBuffer(buffer, 4, 8);
    encoder.copyBufferToBuffer(other, 12, buffer, 0, 4);
    device.queue.submit([encoder.finish()]);

    bytes = await readBuffer(device, buffer, 16);
    Assert.equal(Array.from(new Uint32Array(bytes.buffer)).join(), "4,0,0,4");
    bytes = await readBuffer(device, other, 16);
    Assert.equal(Array.from(new Uint32Array(bytes.buffer)).join(), "8,20,30,4");

    buffer.destroy();
    other.destroy();

    await noError(device);
});

test("buffer mapping", async function() {
    const device = await getDevice();
    const buffer = device.createBuffer({ size: 32, usage: GPUBufferUsage.MAP_WRITE | GPUBufferUsage.COPY_SRC });

    Assert.equal(buffer.mapState, "unmapped");

    const mapped = buffer.mapAsync(GPUMapMode.WRITE, 8, 16);

    Assert(mapped instanceof Promise, "mapAsync() returns a promise");
    Assert.equal(buffer.mapState, "pending");
    Assert.equal(await mapped, undefined);
    Assert.equal(buffer.mapState, "mapped");

    Assert(thrown(function() { buffer.getMappedRange(0, 8); }) !== null, "Out of what was mapped");

    new Uint8Array(buffer.getMappedRange(8, 16)).fill(7);
    buffer.unmap();

    const bytes = await readBuffer(device, buffer, 32);

    Assert.equal(bytes[7], 0);
    Assert.equal(bytes[8], 7);
    Assert.equal(bytes[23], 7);
    Assert.equal(bytes[24], 0);

    // A mapping that is given up
    const pending = buffer.mapAsync(GPUMapMode.WRITE);

    buffer.unmap();

    let error = await rejection(pending);

    Assert(error instanceof Error && !("resolved" in error), "unmap() rejects the mapping that was asked");

    // One that can't be : the promise is rejected, and the device has a validation error
    device.pushErrorScope("validation");
    error = await rejection(buffer.mapAsync(GPUMapMode.READ));
    Assert(error instanceof Error && !("resolved" in error), "A buffer that can't be read isn't mapped to be");
    Assert((await device.popErrorScope()) instanceof GPUValidationError, "And it's a validation error");

    // The ArrayBuffer of a buffer that is destroyed
    await buffer.mapAsync(GPUMapMode.WRITE);

    const range = buffer.getMappedRange();

    buffer.destroy();
    Assert.equal(range.byteLength, 0, "destroy() detaches the ArrayBuffers");

    await noError(device);
});
test("buffers dropped while they are mapped", async function() {
    const device = await getDevice();

    // Their memory is freed with the ArrayBuffers, by the collector, whenever it runs
    for (let i = 0; i < 300; i++) {
        const buffer = device.createBuffer({ size: 4096, usage: GPUBufferUsage.COPY_SRC, mappedAtCreation: true });

        new Uint8Array(buffer.getMappedRange()).fill(i);
        new Uint8Array(buffer.getMappedRange(0, 16))[0] = 1;
    }

    await new Promise(function(resolve) { setTimeout(resolve, 50); });
    await noError(device);
});
// }}}

// {{{ Compute
test("compute shader", async function() {
    const device = await getDevice();
    const module = device.createShaderModule({
        label: "double",
        code: `
            struct Params { factor: f32 };
            @group(0) @binding(0) var<storage, read_write> data: array<f32>;
            @group(0) @binding(1) var<uniform> params: Params;
            override bias: f32 = 0.0;

            @compute @workgroup_size(4) fn main(@builtin(global_invocation_id) id: vec3u) {
                data[id.x] = data[id.x] * params.factor + bias;
            }`
    });

    Assert(module instanceof GPUShaderModule, "A shader module");
    Assert.equal(module.label, "double");

    const info = await module.getCompilationInfo();

    Assert(Array.isArray(info.messages), "The compilation info has messages");
    Assert.equal(info.messages.length, 0, "None for a shader that is right");

    const pipeline = device.createComputePipeline({
        layout: "auto",
        compute: { module: module, entryPoint: "main", constants: { bias: 0.5 } }
    });
    const data = device.createBuffer({
        size: 32,
        usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_SRC | GPUBufferUsage.COPY_DST
    });
    const params = device.createBuffer({ size: 16, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });

    device.queue.writeBuffer(data, 0, new Float32Array([1, 2, 3, 4, 5, 6, 7, 8]));
    device.queue.writeBuffer(params, 0, new Float32Array([3]));

    const layout = pipeline.getBindGroupLayout(0);

    Assert(layout instanceof GPUBindGroupLayout, "The layout of an automatic pipeline");

    const group = device.createBindGroup({
        layout: layout,
        entries: [
            { binding: 0, resource: { buffer: data } },
            // A buffer alone is all of it
            { binding: 1, resource: params }
        ]
    });
    const encoder = device.createCommandEncoder({ label: "encoder" });
    const pass = encoder.beginComputePass();

    pass.setPipeline(pipeline);
    pass.setBindGroup(0, group);
    pass.dispatchWorkgroups(2);
    pass.end();

    const commands = encoder.finish();

    Assert(commands instanceof GPUCommandBuffer, "A command buffer");
    device.queue.submit([commands]);

    const bytes = await readBuffer(device, data, 32);

    Assert.equal(Array.from(new Float32Array(bytes.buffer)).join(), "3.5,6.5,9.5,12.5,15.5,18.5,21.5,24.5");

    await noError(device);
});

test("dynamic offsets", async function() {
    const device = await getDevice();
    const module = device.createShaderModule({
        code: `
            struct Cell { value: u32 };
            @group(0) @binding(0) var<uniform> input: Cell;
            @group(0) @binding(1) var<storage, read_write> output: array<u32>;
            @compute @workgroup_size(1) fn main() {
                output[input.value % 4] = input.value;
            }`
    });
    const layout = device.createBindGroupLayout({
        entries: [
            { binding: 0, visibility: GPUShaderStage.COMPUTE, buffer: { hasDynamicOffset: true, minBindingSize: 4 } },
            { binding: 1, visibility: GPUShaderStage.COMPUTE, buffer: { type: "storage" } }
        ]
    });
    const pipeline = device.createComputePipeline({
        layout: device.createPipelineLayout({ bindGroupLayouts: [layout] }),
        compute: { module: module }
    });
    const align = device.limits.minUniformBufferOffsetAlignment;
    const input = device.createBuffer({ size: align * 3 + 16, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
    const output = device.createBuffer({ size: 16, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_SRC });

    for (let i = 0; i < 3; i++) {
        device.queue.writeBuffer(input, align * i, new Uint32Array([5 + i]));
    }

    const group = device.createBindGroup({
        layout: layout,
        entries: [
            { binding: 0, resource: { buffer: input, offset: 0, size: 4 } },
            { binding: 1, resource: { buffer: output } }
        ]
    });
    const encoder = device.createCommandEncoder();
    const pass = encoder.beginComputePass();

    pass.setPipeline(pipeline);
    // The offsets as a list, then as a part of a Uint32Array
    pass.setBindGroup(0, group, [0]);
    pass.dispatchWorkgroups(1);
    pass.setBindGroup(0, group, [align]);
    pass.dispatchWorkgroups(1);
    pass.setBindGroup(0, group, new Uint32Array([123, align * 2, 456]), 1, 1);
    pass.dispatchWorkgroups(1);

    Assert(thrown(function() { pass.setBindGroup(0, group, new Uint32Array(2), 1, 2); }) !== null,
           "Offsets that aren't in the array throw");
    Assert(thrown(function() { pass.setBindGroup(0, group, new Float32Array(2), 0, 1); }) !== null,
           "Offsets that aren't a Uint32Array throw");

    pass.end();
    device.queue.submit([encoder.finish()]);

    const bytes = await readBuffer(device, output, 16);

    Assert.equal(Array.from(new Uint32Array(bytes.buffer)).join(), "0,5,6,7");

    await noError(device);
});
// }}}

// {{{ Rendering
test("render to a texture", async function() {
    const device = await getDevice();
    const module = device.createShaderModule({ code: TRIANGLE });
    const target = device.createTexture({
        label: "target",
        size: [16, 16],
        format: "rgba8unorm",
        usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC
    });

    Assert(target instanceof GPUTexture, "A texture");
    Assert.equal(target.label, "target");
    Assert.equal(target.width, 16);
    Assert.equal(target.height, 16);
    Assert.equal(target.depthOrArrayLayers, 1);
    Assert.equal(target.mipLevelCount, 1);
    Assert.equal(target.sampleCount, 1);
    Assert.equal(target.dimension, "2d");
    Assert.equal(target.format, "rgba8unorm");
    Assert.equal(target.usage, GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC);

    const pipeline = device.createRenderPipeline({
        layout: "auto",
        vertex: {
            module: module,
            buffers: [{ arrayStride: 8, attributes: [{ format: "float32x2", offset: 0, shaderLocation: 0 }] }]
        },
        fragment: { module: module, targets: [{ format: "rgba8unorm" }] }
    });

    Assert(pipeline instanceof GPURenderPipeline, "A render pipeline");

    // The left half of the target, as two triangles with an index buffer
    const vertices = device.createBuffer({ size: 32, usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST });
    const indices = device.createBuffer({ size: 12, usage: GPUBufferUsage.INDEX | GPUBufferUsage.COPY_DST });
    const uniforms = device.createBuffer({ size: 32, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });

    device.queue.writeBuffer(vertices, 0, new Float32Array([-1, -1, 0, -1, 0, 1, -1, 1]));
    device.queue.writeBuffer(indices, 0, new Uint16Array([0, 1, 2, 0, 2, 3]));
    device.queue.writeBuffer(uniforms, 0, new Float32Array([1, 0.5, 0, 1, 0, 0]));

    const group = device.createBindGroup({
        layout: pipeline.getBindGroupLayout(0),
        entries: [{ binding: 0, resource: { buffer: uniforms } }]
    });
    const view = target.createView();

    Assert(view instanceof GPUTextureView, "A view");

    let encoder = device.createCommandEncoder();
    let pass = encoder.beginRenderPass({
        colorAttachments: [{ view: view, clearValue: [0, 0, 1, 1], loadOp: "clear", storeOp: "store" }]
    });

    Assert(pass instanceof GPURenderPassEncoder, "A render pass");
    pass.setPipeline(pipeline);
    pass.setBindGroup(0, group);
    pass.setVertexBuffer(0, vertices);
    pass.setIndexBuffer(indices, "uint16");
    pass.drawIndexed(6);
    pass.end();
    device.queue.submit([encoder.finish()]);

    let pixel = await readTexture(device, target);

    assertPixel(pixel(2, 2), [255, 128, 0, 255], "What was drawn, on the left");
    assertPixel(pixel(7, 13), [255, 128, 0, 255], "Up to the middle");
    assertPixel(pixel(8, 2), [0, 0, 255, 255], "The clear color, on the right");
    assertPixel(pixel(13, 13), [0, 0, 255, 255], "Down to the corner");

    // Again over it : the texture itself as the view, a color as an object, a viewport and a scissor
    device.queue.writeBuffer(uniforms, 0, new Float32Array([0, 1, 0, 1, 1, 0]));

    encoder = device.createCommandEncoder();
    pass = encoder.beginRenderPass({
        colorAttachments: [{ view: target, clearValue: { r: 1, g: 1, b: 1, a: 1 }, loadOp: "load", storeOp: "store" }]
    });
    pass.setPipeline(pipeline);
    pass.setBindGroup(0, group);
    pass.setVertexBuffer(0, vertices, 0, 32);
    pass.setIndexBuffer(indices, "uint16", 0, 12);
    pass.setViewport(0, 0, 16, 16, 0, 1);
    pass.setScissorRect(8, 0, 8, 8);
    pass.drawIndexed(6, 1, 0, 0, 0);
    pass.end();
    device.queue.submit([encoder.finish()]);

    pixel = await readTexture(device, target);

    assertPixel(pixel(2, 2), [255, 128, 0, 255], "What was there is kept");
    assertPixel(pixel(12, 2), [0, 255, 0, 255], "The right half, where the scissor lets it be drawn");
    assertPixel(pixel(12, 12), [0, 0, 255, 255], "Not under it");

    await noError(device);
});

test("textures and samplers", async function() {
    const device = await getDevice();
    const texture = device.createTexture({
        size: { width: 2, height: 2 },
        format: "rgba8unorm",
        usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST | GPUTextureUsage.COPY_SRC,
        mipLevelCount: 2
    });

    Assert.equal(texture.mipLevelCount, 2);

    // Red, green, blue, white, with rows that are longer than their pixels
    const data = new Uint8Array(4 + 16 + 8);

    data.set([255, 0, 0, 255, 0, 255, 0, 255], 4);
    data.set([0, 0, 255, 255, 255, 255, 255, 255], 4 + 12);
    device.queue.writeTexture({ texture: texture }, data, { offset: 4, bytesPerRow: 12, rowsPerImage: 2 }, [2, 2]);
    device.queue.writeTexture({ texture: texture, mipLevel: 1 }, new Uint8Array([9, 9, 9, 255]), {}, [1, 1]);

    let pixel = await readTexture(device, texture);

    assertPixel(pixel(0, 0), [255, 0, 0, 255], "The first pixel written");
    assertPixel(pixel(1, 0), [0, 255, 0, 255], "The second");
    assertPixel(pixel(0, 1), [0, 0, 255, 255], "The second row");
    assertPixel(pixel(1, 1), [255, 255, 255, 255], "Its last pixel");

    // Drawn magnified on a target, with both filters
    const module = device.createShaderModule({
        code: `
            @group(0) @binding(0) var image: texture_2d<f32>;
            @group(0) @binding(1) var smp: sampler;

            struct Out { @builtin(position) position: vec4f, @location(0) uv: vec2f };

            @vertex fn vs(@builtin(vertex_index) index: u32) -> Out {
                var corners = array(vec2f(-1, -1), vec2f(3, -1), vec2f(-1, 3));
                var out: Out;
                out.position = vec4f(corners[index], 0, 1);
                out.uv = vec2f(corners[index].x + 1, 1 - corners[index].y) / 2;
                return out;
            }

            @fragment fn fs(in: Out) -> @location(0) vec4f {
                return textureSample(image, smp, in.uv);
            }`
    });
    const pipeline = await device.createRenderPipelineAsync({
        layout: "auto",
        vertex: { module: module },
        fragment: { module: module, targets: [{ format: "rgba8unorm" }] },
        primitive: { topology: "triangle-list", cullMode: "none" }
    });

    Assert(pipeline instanceof GPURenderPipeline, "A pipeline made later");

    const target = device.createTexture({
        size: [8, 8, 1],
        format: "rgba8unorm",
        usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC
    });

    for (const filter of ["nearest", "linear"]) {
        const sampler = device.createSampler({ magFilter: filter, minFilter: filter, lodMaxClamp: 0 });

        Assert(sampler instanceof GPUSampler, "A sampler");

        const group = device.createBindGroup({
            layout: pipeline.getBindGroupLayout(0),
            entries: [
                { binding: 0, resource: texture.createView({ baseMipLevel: 0, mipLevelCount: 1 }) },
                { binding: 1, resource: sampler }
            ]
        });
        const encoder = device.createCommandEncoder();
        const pass = encoder.beginRenderPass({
            colorAttachments: [{ view: target.createView(), loadOp: "clear", storeOp: "store" }]
        });

        pass.setPipeline(pipeline);
        pass.setBindGroup(0, group);
        pass.draw(3);
        pass.end();
        device.queue.submit([encoder.finish()]);

        pixel = await readTexture(device, target);

        assertPixel(pixel(0, 0), [255, 0, 0, 255], filter + " : a corner is a pixel of the texture");
        assertPixel(pixel(7, 7), [255, 255, 255, 255], filter + " : the opposite one");

        if (filter == "nearest") {
            assertPixel(pixel(3, 0), [255, 0, 0, 255], "nearest : no color between two pixels");
        } else {
            // 3.5 pixels of 8 is 0.875 texel : 3/8 of the way from the first texel to the second
            assertPixel(pixel(3, 0), [159, 96, 0, 255], "linear : between two pixels");
        }
    }

    // A texture alone stands for a view of it
    const group = device.createBindGroup({
        layout: pipeline.getBindGroupLayout(0),
        entries: [{ binding: 0, resource: texture }, { binding: 1, resource: device.createSampler() }]
    });

    Assert(group instanceof GPUBindGroup, "A bind group with a texture");

    // From a texture to another
    const copy = device.createTexture({
        size: [2, 2],
        format: "rgba8unorm",
        usage: GPUTextureUsage.COPY_DST | GPUTextureUsage.COPY_SRC
    });
    const encoder = device.createCommandEncoder();

    encoder.copyTextureToTexture({ texture: texture, origin: [1, 0] }, { texture: copy, origin: { x: 0, y: 1 } },
                                 { width: 1, height: 1 });
    device.queue.submit([encoder.finish()]);

    pixel = await readTexture(device, copy);
    assertPixel(pixel(0, 1), [0, 255, 0, 255], "A pixel copied from a texture to another");

    texture.destroy();
    await noError(device);
});

test("depth, blending and several targets", async function() {
    const device = await getDevice();
    const module = device.createShaderModule({
        code: `
            struct Uniforms { color: vec4f, depth: f32 };
            @group(0) @binding(0) var<uniform> uniforms: Uniforms;

            @vertex fn vs(@builtin(vertex_index) index: u32) -> @builtin(position) vec4f {
                var corners = array(vec2f(-1, -1), vec2f(3, -1), vec2f(-1, 3));
                return vec4f(corners[index], uniforms.depth, 1);
            }

            struct Targets { @location(0) first: vec4f, @location(2) third: vec4f };

            @fragment fn fs() -> Targets {
                var out: Targets;
                out.first = uniforms.color;
                out.third = vec4f(1.0 - uniforms.color.rgb, 1.0);
                return out;
            }`
    });
    const pipeline = device.createRenderPipeline({
        layout: "auto",
        vertex: { module: module },
        fragment: {
            module: module,
            targets: [
                {
                    format: "rgba8unorm",
                    blend: {
                        color: { srcFactor: "src-alpha", dstFactor: "one-minus-src-alpha" },
                        alpha: { srcFactor: "one", dstFactor: "one" }
                    }
                },
                // A target that isn't used
                null,
                { format: "rgba8unorm", writeMask: GPUColorWrite.RED | GPUColorWrite.ALPHA }
            ]
        },
        depthStencil: { format: "depth24plus", depthWriteEnabled: true, depthCompare: "less" },
        multisample: { count: 1 }
    });
    const usage = GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC;
    const first = device.createTexture({ size: [4, 4], format: "rgba8unorm", usage: usage });
    const third = device.createTexture({ size: [4, 4], format: "rgba8unorm", usage: usage });
    const depth = device.createTexture({ size: [4, 4], format: "depth24plus", usage: GPUTextureUsage.RENDER_ATTACHMENT });
    const draws = [];

    // Red at 0.5, half of green in front of it, blue behind : the last one isn't drawn
    for (const [color, z] of [[[1, 0, 0, 1], 0.5], [[0, 1, 0, 0.5], 0.25], [[0, 0, 1, 1], 0.75]]) {
        const uniforms = device.createBuffer({ size: 32, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });

        device.queue.writeBuffer(uniforms, 0, new Float32Array([...color, z]));
        draws.push(device.createBindGroup({
            layout: pipeline.getBindGroupLayout(0),
            entries: [{ binding: 0, resource: { buffer: uniforms } }]
        }));
    }

    const encoder = device.createCommandEncoder();
    const pass = encoder.beginRenderPass({
        colorAttachments: [
            { view: first.createView(), clearValue: [0, 0, 0, 0], loadOp: "clear", storeOp: "store" },
            null,
            { view: third.createView(), clearValue: [0, 0, 0, 0], loadOp: "clear", storeOp: "store" }
        ],
        depthStencilAttachment: {
            view: depth.createView(),
            depthClearValue: 1,
            depthLoadOp: "clear",
            depthStoreOp: "discard"
        }
    });

    pass.setPipeline(pipeline);

    for (const group of draws) {
        pass.setBindGroup(0, group);
        pass.draw(3);
    }

    pass.end();
    device.queue.submit([encoder.finish()]);

    assertPixel((await readTexture(device, first))(1, 1), [128, 128, 0, 255], "Green over red, not blue");
    assertPixel((await readTexture(device, third))(1, 1), [255, 0, 0, 255], "Only the red and the alpha are written");

    await noError(device);
});

test("render bundles and multisampling", async function() {
    const device = await getDevice();
    const module = device.createShaderModule({
        code: `
            @vertex fn vs(@builtin(vertex_index) index: u32) -> @builtin(position) vec4f {
                var corners = array(vec2f(-1, -1), vec2f(1, -1), vec2f(-1, 1));
                return vec4f(corners[index], 0, 1);
            }
            @fragment fn fs() -> @location(0) vec4f { return vec4f(1, 1, 1, 1); }`
    });
    const pipeline = device.createRenderPipeline({
        layout: "auto",
        vertex: { module: module },
        fragment: { module: module, targets: [{ format: "rgba8unorm" }] },
        multisample: { count: 4 }
    });
    const bundleEncoder = device.createRenderBundleEncoder({ colorFormats: ["rgba8unorm"], sampleCount: 4 });

    Assert(bundleEncoder instanceof GPURenderBundleEncoder, "A bundle encoder");
    bundleEncoder.setPipeline(pipeline);
    bundleEncoder.draw(3);

    const bundle = bundleEncoder.finish({ label: "triangle" });

    Assert(bundle instanceof GPURenderBundle, "A bundle");
    Assert.equal(bundle.label, "triangle");

    const samples = device.createTexture({
        size: [8, 8],
        format: "rgba8unorm",
        sampleCount: 4,
        usage: GPUTextureUsage.RENDER_ATTACHMENT
    });
    const target = device.createTexture({
        size: [8, 8],
        format: "rgba8unorm",
        usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC
    });
    const encoder = device.createCommandEncoder();
    const pass = encoder.beginRenderPass({
        colorAttachments: [{
            view: samples.createView(),
            resolveTarget: target.createView(),
            clearValue: [0, 0, 0, 1],
            loadOp: "clear",
            storeOp: "discard"
        }]
    });

    pass.executeBundles([bundle]);
    pass.end();
    device.queue.submit([encoder.finish()]);

    const pixel = await readTexture(device, target);

    assertPixel(pixel(1, 5), [255, 255, 255, 255], "Inside the triangle");
    assertPixel(pixel(6, 1), [0, 0, 0, 255], "Outside");

    // The diagonal goes through the middle of the pixels it crosses : half of their samples
    const edge = pixel(3, 3);

    Assert(edge[0] > 60 && edge[0] < 200, "A pixel of the edge is between the two, got " + edge);

    await noError(device);
});

test("queries", async function() {
    const device = await getDevice();
    const module = device.createShaderModule({
        code: `
            @vertex fn vs(@builtin(vertex_index) index: u32) -> @builtin(position) vec4f {
                var corners = array(vec2f(-1, -1), vec2f(3, -1), vec2f(-1, 3));
                return vec4f(corners[index], 0, 1);
            }
            @fragment fn fs() -> @location(0) vec4f { return vec4f(1); }`
    });
    const pipeline = device.createRenderPipeline({
        layout: "auto",
        vertex: { module: module },
        fragment: { module: module, targets: [{ format: "rgba8unorm" }] }
    });
    const queries = device.createQuerySet({ type: "occlusion", count: 2 });

    Assert(queries instanceof GPUQuerySet, "A query set");
    Assert.equal(queries.type, "occlusion");
    Assert.equal(queries.count, 2);

    const target = device.createTexture({ size: [4, 4], format: "rgba8unorm", usage: GPUTextureUsage.RENDER_ATTACHMENT });
    const result = device.createBuffer({ size: 16, usage: GPUBufferUsage.QUERY_RESOLVE | GPUBufferUsage.COPY_SRC });
    const encoder = device.createCommandEncoder();
    const pass = encoder.beginRenderPass({
        colorAttachments: [{ view: target.createView(), loadOp: "clear", storeOp: "store" }],
        occlusionQuerySet: queries
    });

    pass.setPipeline(pipeline);
    pass.beginOcclusionQuery(0);
    pass.draw(3);
    pass.endOcclusionQuery();
    // Nothing is drawn during the second one
    pass.beginOcclusionQuery(1);
    pass.endOcclusionQuery();
    pass.end();
    encoder.resolveQuerySet(queries, 0, 2, result, 0);
    device.queue.submit([encoder.finish()]);

    const counts = new BigUint64Array((await readBuffer(device, result, 16)).buffer);

    Assert(counts[0] > 0n, "Samples passed during the first query");
    Assert.equal(counts[1], 0n, "None during the second");

    queries.destroy();
    await noError(device);
});
// }}}

// {{{ Errors
test("error scopes", async function() {
    const device = await getDevice();

    device.pushErrorScope("validation");
    device.createBuffer({ size: 16, usage: GPUBufferUsage.VERTEX });
    Assert.equal(await device.popErrorScope(), null, "No error");

    // The scope inside gets the error, the one outside doesn't
    device.pushErrorScope("validation");
    device.pushErrorScope("validation");
    device.createBuffer({ size: 16, usage: 0 });

    const inner = await device.popErrorScope();
    const outer = await device.popErrorScope();

    Assert(inner instanceof GPUValidationError, "A validation error");
    Assert(inner instanceof GPUError, "Which is an error");
    Assert(inner.message.length > 0, "It has a message");
    Assert.equal(outer, null, "The scope outside has no error");

    // A scope for another kind of error lets it through
    device.pushErrorScope("validation");
    device.pushErrorScope("out-of-memory");
    device.createSampler({ lodMinClamp: 2, lodMaxClamp: 1 });
    Assert.equal(await device.popErrorScope(), null, "Not an out of memory error");
    Assert((await device.popErrorScope()) instanceof GPUValidationError, "The validation scope has it");

    const error = await rejection(device.popErrorScope());

    Assert(error instanceof Error && !("resolved" in error), "No scope to pop : rejected");

    await noError(device);
});

test("uncaptured errors", async function() {
    const adapter = await gpu.requestAdapter();
    const device = await adapter.requestDevice();
    const events = [];
    let handled = 0;

    device.onuncapturederror = function(event) {
        handled++;
        event.preventDefault();
    };

    device.addEventListener("uncapturederror", function(event) {
        events.push(event);
    });

    device.createBuffer({ size: 16, usage: 0 });
    Assert.equal(events.length, 0, "The event comes later");

    await device.queue.onSubmittedWorkDone();
    await new Promise(function(resolve) { setTimeout(resolve, 10); });

    Assert.equal(events.length, 1, "One event");
    Assert.equal(handled, 1, "Also given to onuncapturederror");
    Assert(events[0] instanceof GPUUncapturedErrorEvent, "A GPUUncapturedErrorEvent");
    Assert.equal(events[0].type, "uncapturederror");
    Assert(events[0].error instanceof GPUValidationError, "With the error");
    Assert(events[0].defaultPrevented, "Canceled : nothing on the console");

    device.destroy();
});

test("conversions", async function() {
    const device = await getDevice();
    const usage = GPUBufferUsage.VERTEX;
    let error;

    error = thrown(function() { device.createBuffer({ usage: usage }); });
    Assert(error instanceof TypeError, "A member that is required");
    Assert(error.message.includes("GPUBufferDescriptor.size"), "The error names it : " + error.message);
    Assert(error.message.includes("GPUDevice.createBuffer"), "And the method");

    Assert(thrown(function() { device.createBuffer(); }) instanceof TypeError, "A descriptor that is required");
    Assert(thrown(function() { device.createBuffer(12); }) instanceof TypeError, "A descriptor that isn't an object");
    Assert(thrown(function() { device.createBuffer({ size: -1, usage: usage }); }) instanceof TypeError,
           "A negative size");
    Assert(thrown(function() { device.createBuffer({ size: NaN, usage: usage }); }) instanceof TypeError,
           "A size that isn't a number");
    Assert(thrown(function() { device.createBuffer({ size: 2 ** 60, usage: usage }); }) instanceof TypeError,
           "A size that isn't an exact integer");
    Assert(thrown(function() { device.createBuffer({ size: 16, usage: 2 ** 32 }); }) instanceof TypeError,
           "A usage out of 32 bits");
    Assert.equal(device.createBuffer({ size: "16", usage: usage }).size, 16, "A number as a string");
    Assert.equal(device.createBuffer({ size: 16.9, usage: usage }).size, 16, "A number with decimals");

    error = thrown(function() { device.createTexture({ size: [1], format: "rgba9", usage: 1 }); });
    Assert(error instanceof TypeError && error.message.includes("rgba9"), "An unknown format");

    const size = { format: "rgba8unorm", usage: GPUTextureUsage.COPY_DST };

    Assert.equal(device.createTexture({ size: [3], ...size }).height, 1, "A size of one number");
    Assert.equal(device.createTexture({ size: [3, 5], ...size }).height, 5, "Of two");
    Assert.equal(device.createTexture({ size: [3, 5, 2], ...size }).depthOrArrayLayers, 2, "Of three");
    Assert.equal(device.createTexture({ size: new Uint32Array([3, 5]), ...size }).height, 5, "As a typed array");
    Assert.equal(device.createTexture({ size: { width: 3 }, ...size }).height, 1, "As an object");
    Assert.equal(device.createTexture({ size: new Set([7, 9]), ...size }).width, 7, "As anything iterable");
    Assert(thrown(function() { device.createTexture({ size: [], ...size }); }) instanceof TypeError,
           "A size without width");
    Assert(thrown(function() { device.createTexture({ size: [1, 2, 3, 4], ...size }); }) instanceof TypeError,
           "A size of four numbers");
    Assert(thrown(function() { device.createTexture({ size: {}, ...size }); }) instanceof TypeError,
           "A size without width, as an object");
    Assert(thrown(function() { device.createTexture({ size: 3, ...size }); }) instanceof TypeError,
           "A size that is a number");

    Assert(thrown(function() { device.createBindGroup({ layout: {}, entries: [] }); }) instanceof TypeError,
           "An object that isn't a layout");
    Assert(thrown(function() { device.createBindGroup({ layout: null, entries: [] }); }) instanceof TypeError,
           "A layout that is null");
    Assert(thrown(function() { device.createBindGroupLayout({ entries: 12 }); }) instanceof TypeError,
           "Entries that aren't a list");
    Assert(thrown(function() {
        device.createBindGroupLayout({ entries: [{ binding: 0, visibility: 1, externalTexture: {} }] });
    }) instanceof TypeError, "External textures aren't supported");
    Assert(thrown(function() { device.importExternalTexture({}); }) instanceof TypeError,
           "Nor what makes them");
    Assert(thrown(function() { device.createSampler({ lodMinClamp: Infinity }); }) instanceof TypeError,
           "A float that isn't finite");
    // Clamped to 65535, not 100000 modulo 65536 (which is under what Dawn accepts with these filters)
    Assert(device.createSampler({
        maxAnisotropy: 100000, magFilter: "linear", minFilter: "linear", mipmapFilter: "linear"
    }) instanceof GPUSampler, "maxAnisotropy is clamped");
    Assert(thrown(function() { device.createComputePipeline({ layout: "manual", compute: {} }); }) instanceof TypeError,
           "A layout that is neither a layout nor auto");

    const encoder = device.createCommandEncoder();

    Assert(thrown(function() { encoder.copyBufferToBuffer({}, {}); }) instanceof TypeError,
           "Objects that aren't buffers");
    Assert(thrown(function() { encoder.clearBuffer(); }) instanceof TypeError, "An argument that is missing");
    Assert(thrown(function() { GPUBuffer.prototype.unmap.call({}); }) !== null, "A method on another object");
    encoder.finish();

    device.pushErrorScope("validation");
    device.createTexture({ size: [3, 5], ...size }).createView({ swizzle: "rgba" });
    Assert.equal(await device.popErrorScope(), null, "The swizzle that changes nothing needs no feature");
    Assert(thrown(function() {
        device.createTexture({ size: [3, 5], ...size }).createView({ swizzle: "rgbx" });
    }) instanceof TypeError, "A swizzle that isn't one");

    await noError(device);
});

test("shader and pipeline errors", async function() {
    const device = await getDevice();

    device.pushErrorScope("validation");

    const module = device.createShaderModule({ code: "@compute @workgroup_size(1) fn main() { let x: u32 = 1.5; }" });
    const info = await module.getCompilationInfo();

    Assert((await device.popErrorScope()) instanceof GPUValidationError, "A shader that doesn't compile");
    Assert(info.messages.length >= 1, "The compilation info has a message");
    Assert(Object.isFrozen(info.messages), "In a list that can't be changed");

    const message = info.messages[0];

    Assert.equal(message.type, "error");
    Assert.equal(typeof message.message, "string");
    Assert.equal(message.lineNum, 1);
    Assert(message.linePos > 1, "With the place of the error");
    Assert(message.offset > 0 && message.length > 0, "And its length");

    // Such a pipeline : an error for who awaits it
    device.pushErrorScope("validation");

    let error = await rejection(device.createComputePipelineAsync({ layout: "auto", compute: { module: module } }));

    Assert(error instanceof GPUPipelineError, "A GPUPipelineError, got " + error);
    Assert.equal(error.reason, "validation");
    Assert.equal(error.name, "GPUPipelineError");
    Assert(error.message.length > 0, "With a message");
    Assert.equal(await device.popErrorScope(), null, "Not an error of the device");

    error = await rejection(device.createRenderPipelineAsync({ layout: "auto", vertex: { module: module } }));
    Assert(error instanceof GPUPipelineError, "The same for a render pipeline");

    error = await rejection(device.createComputePipelineAsync({ layout: "auto" }));
    Assert(error instanceof TypeError, "A descriptor that isn't one rejects the promise");

    const good = device.createShaderModule({ code: "@compute @workgroup_size(1) fn main() {}" });
    const pipeline = await device.createComputePipelineAsync({
        label: "later",
        layout: "auto",
        compute: { module: good }
    });

    Assert(pipeline instanceof GPUComputePipeline, "A compute pipeline made later");
    Assert.equal(pipeline.label, "later");

    await noError(device);
});
// }}}

// {{{ Canvases
const RATIO = window.devicePixelRatio;

// What the window shows, once the frames that follow were drawn : a function that gives the pixel at x, y
function readScreen() {
    return new Promise(function(resolve) {
        // The first call only enables the readback
        document.getScreenData();

        setTimeout(function() {
            const screen = document.getScreenData();

            resolve(function(x, y) {
                const at = (Math.round(y * RATIO) * screen.width + Math.round(x * RATIO)) * 4;
                return Array.from(screen.data.slice(at, at + 4));
            });
        }, 150);
    });
}

// A canvas of 60 by 40 on the window, at 10, 10 (the window is white)
function createCanvas() {
    const canvas = new Canvas(60, 40);

    canvas.position = "absolute";
    canvas.left = 10;
    canvas.top = 10;
    document.canvas.add(canvas);

    return canvas;
}

// A pass that clears the current texture of a context, and draws what |draw| does
function render(device, context, color, draw, view) {
    const encoder = device.createCommandEncoder();
    const texture = context.getCurrentTexture();
    const pass = encoder.beginRenderPass({
        colorAttachments: [{ view: texture.createView(view), clearValue: color, loadOp: "clear", storeOp: "store" }]
    });

    if (draw) {
        draw(pass);
    }

    pass.end();
    device.queue.submit([encoder.finish()]);

    return texture;
}

test("canvas context", async function() {
    const device = await getDevice();
    const canvas = new Canvas(60, 40);
    const context = canvas.getContext("webgpu");

    Assert(context instanceof GPUCanvasContext, "The webgpu context of a canvas");
    Assert(context.canvas === canvas, "It knows its canvas");
    Assert(canvas.getContext("webgpu") === context, "Always the same context");
    Assert.equal(canvas.getContext("2d"), null, "And no other kind");
    Assert.equal(context.getConfiguration(), null, "Not configured");

    let error = thrown(function() { context.getCurrentTexture(); });

    Assert(error !== null && error.name == "InvalidStateError", "No texture before it's configured");

    Assert(thrown(function() { context.configure(); }) instanceof TypeError, "A configuration is required");
    Assert(thrown(function() { context.configure({ format: "bgra8unorm" }); }) instanceof TypeError,
           "With a device");
    Assert(thrown(function() { context.configure({ device: device }); }) instanceof TypeError, "And a format");
    Assert(thrown(function() { context.configure({ device: {}, format: "bgra8unorm" }); }) instanceof TypeError,
           "A device that isn't one");
    error = thrown(function() { context.configure({ device: device, format: "rgba32float" }); });
    Assert(error instanceof TypeError && error.message.includes("rgba32float"), "A format a canvas can't have");
    Assert(thrown(function() {
        context.configure({ device: device, format: "bgra8unorm", alphaMode: "straight" });
    }) instanceof TypeError, "An alpha mode that isn't one");
    Assert(thrown(function() {
        context.configure({ device: device, format: "bgra8unorm", viewFormats: ["bgra"] });
    }) instanceof TypeError, "A view format that isn't one");
    Assert.equal(context.getConfiguration(), null, "Nothing of this configured it");

    context.configure({ device: device, format: "bgra8unorm" });

    let configuration = context.getConfiguration();

    Assert(configuration.device === device, "The device it was configured with");
    Assert.equal(configuration.format, "bgra8unorm");
    Assert.equal(configuration.usage, GPUTextureUsage.RENDER_ATTACHMENT, "A render attachment by default");
    Assert.equal(configuration.viewFormats.length, 0);
    Assert.equal(configuration.colorSpace, "srgb");
    Assert.equal(configuration.toneMapping.mode, "standard");
    Assert.equal(configuration.alphaMode, "opaque", "Opaque by default");

    const texture = context.getCurrentTexture();

    Assert(texture instanceof GPUTexture, "The current texture");
    Assert(context.getCurrentTexture() === texture, "The same one until it's shown");
    Assert.equal(texture.width, 60 * RATIO, "Its width is the one of the canvas, in pixels");
    Assert.equal(texture.height, 40 * RATIO);
    Assert.equal(texture.format, "bgra8unorm");
    Assert.equal(texture.usage, GPUTextureUsage.RENDER_ATTACHMENT);
    Assert.equal(texture.dimension, "2d");
    Assert.equal(texture.mipLevelCount, 1);
    Assert.equal(texture.sampleCount, 1);

    // Another configuration : another texture, with what it says
    context.configure({
        device: device,
        format: "rgba8unorm",
        usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC,
        viewFormats: ["rgba8unorm-srgb"],
        colorSpace: "display-p3",
        toneMapping: { mode: "extended" },
        alphaMode: "premultiplied"
    });
    configuration = context.getConfiguration();
    Assert.equal(configuration.format, "rgba8unorm");
    Assert.equal(configuration.viewFormats.join(), "rgba8unorm-srgb");
    Assert.equal(configuration.colorSpace, "display-p3");
    Assert.equal(configuration.toneMapping.mode, "extended");
    Assert.equal(configuration.alphaMode, "premultiplied");

    const other = context.getCurrentTexture();

    Assert(other !== texture, "Another texture");
    Assert.equal(other.format, "rgba8unorm");
    Assert.equal(other.usage, GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC);

    // What is drawn in it can be read, before it's shown
    render(device, context, [0, 1, 0, 1]);
    assertPixel((await readTexture(device, context.getCurrentTexture()))(3, 3), [0, 255, 0, 255],
                "What was drawn in the texture of a canvas");

    // The texture before can't be used anymore
    device.pushErrorScope("validation");

    const encoder = device.createCommandEncoder();

    encoder.beginRenderPass({ colorAttachments: [{ view: texture.createView(), loadOp: "clear", storeOp: "store" }] }).end();
    device.queue.submit([encoder.finish()]);
    Assert((await device.popErrorScope()) instanceof GPUValidationError, "The texture of another configuration is destroyed");

    context.unconfigure();
    Assert.equal(context.getConfiguration(), null, "Not configured anymore");
    Assert(thrown(function() { context.getCurrentTexture(); }) !== null, "And without a texture");

    await noError(device);
});

test("canvas on the window", async function() {
    const device = await getDevice();
    const canvas = createCanvas();
    const context = canvas.getContext("webgpu");
    const module = device.createShaderModule({
        code: `
            @vertex fn vs(@builtin(vertex_index) index: u32) -> @builtin(position) vec4f {
                // The left half
                var corners = array(vec2f(-1, -1), vec2f(0, -1), vec2f(-1, 1), vec2f(-1, 1), vec2f(0, -1), vec2f(0, 1));
                return vec4f(corners[index], 0, 1);
            }
            @fragment fn fs(@builtin(position) position: vec4f) -> @location(0) vec4f {
                // Green in the first rows, blue under
                return select(vec4f(0, 0, 1, 1), vec4f(0, 1, 0, 1), position.y < 20.0 * ${RATIO}.0);
            }`
    });
    const pipeline = device.createRenderPipeline({
        layout: "auto",
        vertex: { module: module },
        fragment: { module: module, targets: [{ format: "bgra8unorm" }] }
    });

    let screen = await readScreen();

    assertPixel(screen(40, 30), [255, 255, 255, 255], "A canvas that isn't configured shows nothing");

    context.configure({ device: device, format: "bgra8unorm" });
    screen = await readScreen();
    assertPixel(screen(40, 30), [255, 255, 255, 255], "Nor one nothing was drawn in");

    const first = render(device, context, [1, 0, 0, 1], function(pass) {
        pass.setPipeline(pipeline);
        pass.draw(6);
    });

    screen = await readScreen();
    assertPixel(screen(20, 15), [0, 255, 0, 255], "The top of what was drawn is the top of the canvas");
    assertPixel(screen(20, 45), [0, 0, 255, 255], "And its bottom");
    assertPixel(screen(38, 30), [0, 0, 255, 255], "Up to the middle");
    assertPixel(screen(42, 30), [255, 0, 0, 255], "The color it was cleared with after");
    assertPixel(screen(68, 48), [255, 0, 0, 255], "Up to its corner");
    assertPixel(screen(72, 30), [255, 255, 255, 255], "Nothing out of it");
    assertPixel(screen(40, 52), [255, 255, 255, 255], "Nor under");

    Assert(context.getCurrentTexture() !== first, "Once shown, the current texture is another one");

    // The one that was shown is destroyed
    device.pushErrorScope("validation");

    const encoder = device.createCommandEncoder();

    encoder.beginRenderPass({ colorAttachments: [{ view: first.createView(), loadOp: "load", storeOp: "store" }] }).end();
    device.queue.submit([encoder.finish()]);
    Assert((await device.popErrorScope()) instanceof GPUValidationError, "The texture that was shown can't be used");

    // The new one was asked, and nothing was drawn in it : transparent black, of a canvas that is opaque
    screen = await readScreen();
    assertPixel(screen(20, 15), [0, 0, 0, 255], "A texture nothing was drawn in is cleared");

    // The image stays while no texture is asked, and the window isn't drawn again
    render(device, context, [0, 0, 1, 1]);
    screen = await readScreen();
    assertPixel(screen(40, 30), [0, 0, 255, 255], "Another image");

    const drawn = document.getFrameStats().drawn;

    await new Promise(function(resolve) { setTimeout(resolve, 200); });
    screen = await readScreen();
    assertPixel(screen(40, 30), [0, 0, 255, 255], "It stays");
    Assert(document.getFrameStats().drawn - drawn <= 2, "The window isn't drawn again for a canvas that doesn't change");

    // Each image starts cleared, not with what the one before had
    render(device, context, [0, 0, 0, 0], function(pass) {
        pass.setPipeline(pipeline);
        pass.draw(6);
    });
    screen = await readScreen();
    assertPixel(screen(20, 15), [0, 255, 0, 255], "What is drawn");
    assertPixel(screen(60, 30), [0, 0, 0, 255], "Over black : the alpha of an opaque canvas is ignored");

    // Its size follows the one of the canvas, which the layout gives during the next frame :
    // what is drawn before is shown as it is
    canvas.width = 30;

    const stale = render(device, context, [0, 1, 1, 1]);

    Assert.equal(stale.width, 60 * RATIO, "The size of the canvas is the one of its last layout");
    screen = await readScreen();
    assertPixel(screen(35, 30), [0, 255, 255, 255], "What was drawn before the layout is shown");

    const smaller = render(device, context, [1, 1, 0, 1]);

    Assert.equal(smaller.width, 30 * RATIO, "The texture of a canvas that was resized");
    Assert.equal(smaller.height, 40 * RATIO);
    screen = await readScreen();
    assertPixel(screen(35, 30), [255, 255, 0, 255], "What is drawn in it");
    assertPixel(screen(45, 30), [255, 255, 255, 255], "Nothing where the canvas was");

    // A canvas that is resized and not drawn again keeps what it shows
    canvas.width = 50;
    screen = await readScreen();
    assertPixel(screen(35, 30), [255, 255, 0, 255], "What it showed stays until it's drawn again");
    Assert.equal(context.getCurrentTexture().width, 50 * RATIO, "And its next texture has its size");

    canvas.removeFromParent();
    await noError(device);
});

test("canvas formats and alpha", async function() {
    const device = await getDevice();
    const canvas = createCanvas();
    const context = canvas.getContext("webgpu");

    // Premultiplied : over what is behind, the window
    context.configure({ device: device, format: "bgra8unorm", alphaMode: "premultiplied" });
    render(device, context, [0, 0, 0.5, 0.5]);

    let screen = await readScreen();

    assertPixel(screen(40, 30), [128, 128, 255, 255], "Half of blue over white");

    render(device, context, [0, 0, 0, 0]);
    screen = await readScreen();
    assertPixel(screen(40, 30), [255, 255, 255, 255], "Transparent");

    // The other formats a canvas can have
    context.configure({ device: device, format: "rgba8unorm" });
    render(device, context, [1, 0.5, 0, 1]);
    screen = await readScreen();
    assertPixel(screen(40, 30), [255, 128, 0, 255], "rgba8unorm");

    context.configure({ device: device, format: "rgba16float" });
    render(device, context, [0, 4, 0.25, 0.1]);
    screen = await readScreen();
    assertPixel(screen(40, 30), [0, 255, 64, 255], "rgba16float, what is brighter than white is white");

    context.configure({ device: device, format: "rgba16float", alphaMode: "premultiplied" });
    render(device, context, [0.5, 0, 0, 0.5]);
    screen = await readScreen();
    assertPixel(screen(40, 30), [255, 128, 128, 255], "rgba16float with an alpha");

    // Drawn through a view of another format : what is written is encoded
    context.configure({ device: device, format: "bgra8unorm", viewFormats: ["bgra8unorm-srgb"] });
    render(device, context, [0.5, 0.5, 0.5, 1], null, { format: "bgra8unorm-srgb" });
    screen = await readScreen();
    assertPixel(screen(40, 30), [188, 188, 188, 255], "A view in sRGB");

    // What a canvas can be used for : written, and sampled
    context.configure({
        device: device,
        format: "rgba8unorm",
        usage: GPUTextureUsage.COPY_DST | GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_SRC
    });

    const texture = context.getCurrentTexture();
    const pixels = new Uint8Array(texture.width * texture.height * 4);

    // Magenta, without a list per pixel : collections forced at each allocation would take the time of the test
    new Uint32Array(pixels.buffer).fill(0xffff00ff);

    device.queue.writeTexture({ texture: texture }, pixels, { bytesPerRow: texture.width * 4 }, [texture.width, texture.height]);
    screen = await readScreen();
    assertPixel(screen(40, 30), [255, 0, 255, 255], "Pixels written in the texture of a canvas");

    canvas.removeFromParent();
    await noError(device);
});

test("canvas of a device that is destroyed", async function() {
    const adapter = await gpu.requestAdapter();
    const device = await adapter.requestDevice();
    const canvas = createCanvas();
    const context = canvas.getContext("webgpu");

    device.addEventListener("uncapturederror", function(event) { event.preventDefault(); });

    context.configure({ device: device, format: "bgra8unorm" });
    render(device, context, [0, 1, 0, 1]);

    let screen = await readScreen();

    assertPixel(screen(40, 30), [0, 255, 0, 255], "What was drawn");

    render(device, context, [1, 0, 0, 1]);
    device.destroy();
    await device.lost;

    // Nothing throws : what is done with a lost device does nothing
    Assert(context.getCurrentTexture() instanceof GPUTexture, "A lost device still gives a texture");
    render(device, context, [0, 0, 1, 1]);
    screen = await readScreen();

    const color = screen(40, 30);

    Assert(color[2] == 0, "Nothing new is shown, got " + color);
    Assert(context.getCurrentTexture() instanceof GPUTexture, "Frame after frame");

    // Configured again with a device that works
    const other = await getDevice();

    context.configure({ device: other, format: "bgra8unorm" });
    render(other, context, [0, 0, 1, 1]);
    screen = await readScreen();
    assertPixel(screen(40, 30), [0, 0, 255, 255], "Another device draws in it");

    canvas.removeFromParent();
    await noError(other);
});

test("canvases that are dropped", async function() {
    const device = await getDevice();

    // With a texture that waits, on the window or not
    for (let i = 0; i < 40; i++) {
        const canvas = i % 2 ? createCanvas() : new Canvas(32, 32);
        const context = canvas.getContext("webgpu");

        context.configure({ device: device, format: i % 4 < 2 ? "bgra8unorm" : "rgba16float" });
        render(device, context, [1, 0, 0, 1]);

        if (i % 2) {
            if (i % 3 == 0) {
                await new Promise(function(resolve) { requestAnimationFrame(resolve); });
            }

            canvas.removeFromParent();
        }
    }

    await new Promise(function(resolve) { setTimeout(resolve, 50); });
    await noError(device);
});
// }}}

// {{{ Pictures as textures
// A texture copyExternalImageToTexture() can write in, and that can be read
function pictureTexture(device, width, height, format) {
    return device.createTexture({
        size: [width, height],
        format: format || "rgba8unorm",
        usage: GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC
    });
}

// A file with an image of 24 bits, from rows of [r, g, b] : resolves with the Image
function loadPicture(rows) {
    const width = rows[0].length, height = rows.length, stride = (width * 3 + 3) & ~3;
    const bmp = new DataView(new ArrayBuffer(54 + stride * height));

    bmp.setUint16(0, 0x424D);
    bmp.setUint32(2, bmp.byteLength, true);
    bmp.setUint32(10, 54, true);
    bmp.setUint32(14, 40, true);
    bmp.setInt32(18, width, true);
    bmp.setInt32(22, height, true);
    bmp.setUint16(26, 1, true);
    bmp.setUint16(28, 24, true);
    rows.forEach(function(row, y) {
        row.forEach(function(color, x) {
            for (let c = 0; c < 3; c++) {
                bmp.setUint8(54 + (height - 1 - y) * stride + x * 3 + c, color[2 - c]);
            }
        });
    });

    const file = new File("webgpu_test.bmp");

    file.openSync("w+");
    file.writeSync(bmp.buffer);
    file.closeSync();

    return new Promise(function(resolve, reject) {
        const img = new Image();

        img.onload = function() {
            file.rm();
            resolve(img);
        };
        img.onerror = function(ev) {
            file.rm();
            reject(new Error("Failed to load the image : " + ev.error));
        };
        img.src = "webgpu_test.bmp";
    });
}

test("pictures as textures : pixels", async function() {
    const device = await getDevice();
    const RED = [255, 0, 0, 128], GREEN = [0, 255, 0, 255], BLUE = [0, 0, 255, 255], WHITE = [255, 255, 255, 0];
    // Like an ImageData : 2x2, not premultiplied
    const picture = {
        width: 2,
        height: 2,
        data: new Uint8ClampedArray([].concat(RED, GREEN, BLUE, WHITE))
    };

    let texture = pictureTexture(device, 2, 2);

    device.queue.copyExternalImageToTexture({ source: picture }, { texture: texture }, [2, 2]);

    let pixel = await readTexture(device, texture);

    assertPixel(pixel(0, 0), RED, "The first pixel, as it is");
    assertPixel(pixel(1, 0), GREEN, "The second");
    assertPixel(pixel(0, 1), BLUE, "The third");
    assertPixel(pixel(1, 1), WHITE, "The fourth, transparent with its color");

    // Premultiplied when asked
    device.queue.copyExternalImageToTexture({ source: picture }, { texture: texture, premultipliedAlpha: true },
                                            { width: 2, height: 2 });
    pixel = await readTexture(device, texture);
    assertPixel(pixel(0, 0), [128, 0, 0, 128], "Premultiplied");
    assertPixel(pixel(1, 0), GREEN, "Opaque pixels don't change");
    assertPixel(pixel(1, 1), [0, 0, 0, 0], "A transparent pixel has no color");

    // The bottom row first
    device.queue.copyExternalImageToTexture({ source: picture, flipY: true }, { texture: texture }, [2, 2]);
    pixel = await readTexture(device, texture);
    assertPixel(pixel(0, 0), BLUE, "flipY : the last row is the first");
    assertPixel(pixel(0, 1), RED, "flipY : the first row is the last");
    assertPixel(pixel(1, 1), GREEN, "flipY : the columns stay");

    // A part of the source, to a place of the texture
    texture.destroy();
    texture = pictureTexture(device, 4, 4);
    device.queue.copyExternalImageToTexture({ source: picture, origin: [1, 0] },
                                            { texture: texture, origin: { x: 2, y: 1 } }, [1, 2]);
    pixel = await readTexture(device, texture);
    assertPixel(pixel(2, 1), GREEN, "The second column of the source, at 2,1");
    assertPixel(pixel(2, 2), WHITE, "And its second row under it");
    assertPixel(pixel(1, 1), [0, 0, 0, 0], "Nothing before");
    assertPixel(pixel(3, 1), [0, 0, 0, 0], "Nothing after");
    assertPixel(pixel(2, 0), [0, 0, 0, 0], "Nothing over");

    device.queue.copyExternalImageToTexture({ source: picture, origin: { x: 0, y: 1 } }, { texture: texture }, [2, 1]);
    pixel = await readTexture(device, texture);
    assertPixel(pixel(0, 0), BLUE, "The second row of the source, origin as a dictionary");
    assertPixel(pixel(1, 0), WHITE, "The second row of the source, its second pixel");

    // To other formats : the bytes of the source are colors, not what the texture stores
    const bgra = pictureTexture(device, 2, 2, "bgra8unorm");

    device.queue.copyExternalImageToTexture({ source: picture }, { texture: bgra }, [2, 2]);
    pixel = await readTexture(device, bgra);
    assertPixel(pixel(0, 0), [0, 0, 255, 128], "bgra8unorm stores red last");

    const srgb = pictureTexture(device, 2, 2, "rgba8unorm-srgb");
    const gray = { width: 1, height: 1, data: new Uint8ClampedArray([128, 128, 128, 255]) };

    device.queue.copyExternalImageToTexture({ source: gray }, { texture: srgb }, [1, 1]);
    pixel = await readTexture(device, srgb);
    assertPixel(pixel(0, 0), [128, 128, 128, 255], "An sRGB texture stores what the picture has");

    // A mip level
    const levels = device.createTexture({
        size: [4, 4],
        mipLevelCount: 2,
        format: "rgba8unorm",
        usage: GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC
    });

    device.queue.copyExternalImageToTexture({ source: picture }, { texture: levels, mipLevel: 1 }, [2, 2]);
    await noError(device);

    // Nothing to copy : checked, and nothing is done
    device.queue.copyExternalImageToTexture({ source: picture, origin: [2, 2] }, { texture: texture }, [0, 0]);
    device.queue.copyExternalImageToTexture({ source: picture }, { texture: texture }, [2]);
    device.queue.copyExternalImageToTexture({ source: picture }, { texture: texture }, { width: 0 });
    await noError(device);

    // The ImageData of a 2D context
    const canvas = new Canvas(4, 4);
    const ctx = canvas.getContext("2d");

    ctx.fillStyle = "rgb(0, 0, 255)";
    ctx.fillRect(0, 0, 4, 4);

    const data = ctx.getImageData(0, 0, 2, 2);

    Assert(data instanceof ImageData, "An ImageData");
    device.queue.copyExternalImageToTexture({ source: data }, { texture: texture }, [2, 2]);
    pixel = await readTexture(device, texture);
    assertPixel(pixel(1, 1), BLUE, "The pixels of an ImageData");
    await noError(device);
});

test("pictures as textures : images and canvases", async function() {
    const device = await getDevice();
    const img = await loadPicture([[[255, 0, 0], [0, 255, 0], [0, 0, 255]],
                                   [[255, 255, 0], [0, 255, 255], [255, 0, 255]]]);
    let texture = pictureTexture(device, 3, 2);

    // An image
    device.queue.copyExternalImageToTexture({ source: img }, { texture: texture }, [img.width, img.height]);

    let pixel = await readTexture(device, texture);

    assertPixel(pixel(0, 0), [255, 0, 0, 255], "The first pixel of the image");
    assertPixel(pixel(2, 0), [0, 0, 255, 255], "The end of its first row");
    assertPixel(pixel(0, 1), [255, 255, 0, 255], "Its second row");
    assertPixel(pixel(2, 1), [255, 0, 255, 255], "Its last pixel");

    device.queue.copyExternalImageToTexture({ source: img, origin: [1, 1], flipY: true }, { texture: texture }, [2, 1]);
    pixel = await readTexture(device, texture);
    assertPixel(pixel(0, 0), [0, 255, 255, 255], "A part of the image");
    assertPixel(pixel(1, 0), [255, 0, 255, 255], "A part of the image, its second pixel");
    texture.destroy();

    // A 2D canvas : its pixels are the ones of the display, premultiplied
    const size = 8 * RATIO;
    const canvas = new Canvas(8, 8);
    const ctx = canvas.getContext("2d");

    ctx.fillStyle = "rgb(255, 0, 0)";
    ctx.fillRect(0, 0, 4, 8);
    ctx.fillStyle = "rgba(0, 255, 0, 0.5)";
    ctx.fillRect(4, 0, 4, 4);

    texture = pictureTexture(device, size, size);
    device.queue.copyExternalImageToTexture({ source: canvas }, { texture: texture }, [size, size]);
    pixel = await readTexture(device, texture);
    assertPixel(pixel(RATIO, RATIO), [255, 0, 0, 255], "The left of the canvas");
    assertPixel(pixel(6 * RATIO, RATIO), [0, 255, 0, 128], "A translucent color, not premultiplied");
    assertPixel(pixel(6 * RATIO, 6 * RATIO), [0, 0, 0, 0], "Where nothing was drawn");

    device.queue.copyExternalImageToTexture({ source: canvas }, { texture: texture, premultipliedAlpha: true },
                                            [size, size]);
    pixel = await readTexture(device, texture);
    assertPixel(pixel(6 * RATIO, RATIO), [0, 128, 0, 128], "A translucent color, premultiplied");

    // Nothing of an image or of a canvas : checked, and nothing is done
    device.queue.copyExternalImageToTexture({ source: canvas }, { texture: texture }, [0, size]);
    device.queue.copyExternalImageToTexture({ source: img, origin: [3, 2] }, { texture: texture }, { width: 0, height: 0 });
    pixel = await readTexture(device, texture);
    assertPixel(pixel(6 * RATIO, RATIO), [0, 128, 0, 128], "An empty copy changes nothing");

    // What is drawn after is in the next copy
    ctx.fillStyle = "rgb(0, 0, 255)";
    ctx.fillRect(0, 0, 8, 8);
    device.queue.copyExternalImageToTexture({ source: canvas, origin: [size / 2, size / 2] }, { texture: texture },
                                            [size / 2, size / 2]);
    pixel = await readTexture(device, texture);
    assertPixel(pixel(1, 1), [0, 0, 255, 255], "The canvas as it is now");
    assertPixel(pixel(size - 1, 1), [0, 128, 0, 128], "The rest of the texture is left");
    texture.destroy();

    // A WebGL canvas : its first row is its top
    const scene = new Canvas(8, 8);
    const gl = scene.getContext("webgl");

    if (gl) {
        const w = gl.drawingBufferWidth || 8 * RATIO, h = gl.drawingBufferHeight || 8 * RATIO;

        gl.clearColor(1, 0.5, 0, 1);
        gl.clear(gl.COLOR_BUFFER_BIT);
        gl.enable(gl.SCISSOR_TEST);
        // The bottom left quarter, in the coordinates of OpenGL
        gl.scissor(0, 0, w / 2, h / 2);
        gl.clearColor(0, 0, 1, 1);
        gl.clear(gl.COLOR_BUFFER_BIT);
        gl.disable(gl.SCISSOR_TEST);

        texture = pictureTexture(device, w, h);
        device.queue.copyExternalImageToTexture({ source: scene }, { texture: texture }, [w, h]);
        pixel = await readTexture(device, texture);
        assertPixel(pixel(1, 1), [255, 128, 0, 255], "The top of a WebGL canvas");
        assertPixel(pixel(1, h - 2), [0, 0, 255, 255], "Its bottom left");
        assertPixel(pixel(w - 2, h - 2), [255, 128, 0, 255], "Its bottom right");
        texture.destroy();
    }

    await noError(device);
});

test("pictures as textures : what is refused", async function() {
    const device = await getDevice();
    const picture = { width: 2, height: 2, data: new Uint8ClampedArray(16) };
    const texture = pictureTexture(device, 2, 2);
    const queue = device.queue;
    let error;

    // Not a picture
    Assert(thrown(function() { queue.copyExternalImageToTexture({}, { texture: texture }, [1, 1]); })
           instanceof TypeError, "A source is required");
    Assert(thrown(function() { queue.copyExternalImageToTexture({ source: 12 }, { texture: texture }, [1, 1]); })
           instanceof TypeError, "A number isn't a picture");
    Assert(thrown(function() { queue.copyExternalImageToTexture({ source: {} }, { texture: texture }, [1, 1]); })
           instanceof TypeError, "An object without pixels isn't a picture");
    Assert(thrown(function() { queue.copyExternalImageToTexture({ source: picture }, {}, [1, 1]); })
           instanceof TypeError, "A texture is required");
    Assert(thrown(function() {
        queue.copyExternalImageToTexture({ source: picture }, { texture: texture, colorSpace: "rec2020" }, [1, 1]);
    }) instanceof TypeError, "A color space that doesn't exist");
    Assert(thrown(function() {
        queue.copyExternalImageToTexture({ source: picture, origin: [0, 0, 0] }, { texture: texture }, [1, 1]);
    }) instanceof TypeError, "An origin has two values");
    Assert(thrown(function() { queue.copyExternalImageToTexture({ source: picture }, { texture: texture }, []); })
           instanceof TypeError, "A size has a width");

    // Out of the source
    error = thrown(function() { queue.copyExternalImageToTexture({ source: picture }, { texture: texture }, [3, 1]); });
    Assert.equal(error && error.name, "OperationError", "Wider than the source");
    error = thrown(function() {
        queue.copyExternalImageToTexture({ source: picture, origin: [0, 2] }, { texture: texture }, [1, 1]);
    });
    Assert.equal(error && error.name, "OperationError", "Under the source");
    error = thrown(function() {
        queue.copyExternalImageToTexture({ source: picture }, { texture: texture }, [1, 1, 2]);
    });
    Assert.equal(error && error.name, "OperationError", "Two layers");
    error = thrown(function() {
        queue.copyExternalImageToTexture({ source: { width: 2, height: 2, data: new Uint8ClampedArray(15) } },
                                         { texture: texture }, [2, 2]);
    });
    Assert.equal(error && error.name, "OperationError", "Less data than the size says");

    // Sources that have nothing
    error = thrown(function() {
        queue.copyExternalImageToTexture({ source: new Image() }, { texture: texture }, [1, 1]);
    });
    Assert.equal(error && error.name, "InvalidStateError", "An image that isn't loaded");
    error = thrown(function() {
        queue.copyExternalImageToTexture({ source: new Canvas(4, 4) }, { texture: texture }, [1, 1]);
    });
    Assert.equal(error && error.name, "InvalidStateError", "A canvas without context");

    const drawn = new Canvas(4, 4);

    drawn.getContext("webgpu");
    Assert(thrown(function() { queue.copyExternalImageToTexture({ source: drawn }, { texture: texture }, [1, 1]); })
           instanceof TypeError, "A canvas with a webgpu context isn't a source yet");

    await noError(device);

    // What the device refuses : out of the texture, a texture that can't be a target
    device.pushErrorScope("validation");
    queue.copyExternalImageToTexture({ source: picture }, { texture: texture, origin: [1, 1] }, [2, 2]);
    error = await device.popErrorScope();
    Assert(error instanceof GPUValidationError, "Out of the texture");

    const plain = device.createTexture({ size: [2, 2], format: "rgba8unorm", usage: GPUTextureUsage.COPY_DST });

    device.pushErrorScope("validation");
    queue.copyExternalImageToTexture({ source: picture }, { texture: plain }, [2, 2]);
    error = await device.popErrorScope();
    Assert(error instanceof GPUValidationError, "A texture without RENDER_ATTACHMENT");

    const gone = pictureTexture(device, 2, 2);

    gone.destroy();
    device.pushErrorScope("validation");
    queue.copyExternalImageToTexture({ source: picture }, { texture: gone }, [2, 2]);
    error = await device.popErrorScope();
    Assert(error instanceof GPUValidationError, "A destroyed texture");

    await noError(device);
});
// }}}

})();
