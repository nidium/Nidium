---
title: GPU
description: "WebGPU, as on the web (https://www.w3.org/TR/webgpu/), drawing with Dawn on Metal, or on Direct3D 12 on Windows: navigator.gpu in a standard application, and __nidium__.gpu in any application (undefined when nidium is built without NIDIUM_WEBGPU)"
group: WebGL and WebGPU
---

# GPU

WebGPU, as on the web (https://www.w3.org/TR/webgpu/), drawing with Dawn on Metal, or on Direct3D 12 on Windows. Use `navigator.gpu` in a standard application, or `__nidium__.gpu` in any application. Both are `undefined` when nidium is built without `NIDIUM_WEBGPU`, which is the case on Linux.

The classes and constants of the specification are globals (`GPUDevice`, `GPUBuffer`, `GPUTexture`, `GPUBufferUsage`, `GPUTextureUsage`, `GPUValidationError`...), with their standard methods. Shaders are written in WGSL. WebGPU is only available in the main context, not in threads.

Differences from a browser:

- `GPUDevice.importExternalTexture()` throws: a video can't be a texture without a copy. Use `GPUQueue.copyExternalImageToTexture()` to copy its frame.
- The compatibility mode (`featureLevel: "compatibility"`) and `compilationHints` are ignored.
- A value of the wrong type throws a `TypeError` that names the member. Errors from WebGPU go to the error scopes, then to the `uncapturederror` event of the device, then to the console.

The guide covers more: [WebGPU](../guide/graphics/webgpu.md).

```js
var gpu = __nidium__.gpu;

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
});
```

## Methods

### getPreferredCanvasFormat()

```ts
getPreferredCanvasFormat(): string
```

Returns the texture format that is the fastest to draw a canvas with: `"bgra8unorm"`.

See also: [`GPUCanvasContext.configure()`](gpucanvascontext.md#configure)

### requestAdapter()

```ts
requestAdapter(options?: object): Promise<GPUAdapter | null>
```

Requests the system GPU. The promise resolves to a `GPUAdapter`, or null if there is none.

- `options`: `powerPreference` (`"low-power"` or `"high-performance"`) and `forceFallbackAdapter`
- Returns: a promise for the adapter
