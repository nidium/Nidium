---
title: GPU
description: "WebGPU, as on the web (https://www.w3.org/TR/webgpu/), drawing with Dawn on Metal: navigator.gpu in a standard application, and __nidium__.gpu in any application (undefined when nidium was built without NIDIUM_WEBGPU)"
group: WebGL and WebGPU
products: [frontend]
---

# GPU

WebGPU, as on the web (https://www.w3.org/TR/webgpu/), drawing with Dawn on Metal: `navigator.gpu` in a standard application, and `__nidium__.gpu` in any application (`undefined` when nidium was built without `NIDIUM_WEBGPU`).

The classes and the constants of the specification are globals (`GPUDevice`, `GPUBuffer`, `GPUTexture`, `GPUBufferUsage`, `GPUTextureUsage`, `GPUValidationError`...), with the methods the specification gives them. Shaders are written in WGSL. Only the main context has it, not the threads.

What differs from a browser:

- `GPUDevice.importExternalTexture()` throws: a video isn't a texture without a copy. `GPUQueue.copyExternalImageToTexture()` copies its picture.
- The compatibility mode (`featureLevel: "compatibility"`) and `compilationHints` are ignored.
- What isn't of the right type throws a `TypeError` that names the member. What WebGPU refuses goes to the error scopes, then to the `uncapturederror` event of the device, then to the console.

The guide has more (Graphics, WebGPU).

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

The format of texture a canvas is drawn the fastest with: `"bgra8unorm"`.

See also: [`GPUCanvasContext.configure()`](gpucanvascontext.md#configure)

### requestAdapter()

```ts
requestAdapter(options?: object): Promise<void>
```

Asks for the GPU of the system. The promise gives a `GPUAdapter`, or null when there is none.

- `options`: `powerPreference` (`"low-power"` or `"high-performance"`) and `forceFallbackAdapter`
- Returns: a promise of the adapter

See also: [`getPreferredCanvasFormat()`](#getpreferredcanvasformat)
