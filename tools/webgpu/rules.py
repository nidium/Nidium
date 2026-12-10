"""
    Where webgpu.idl and dawn.json differ : what generate.py can't pair alone.

    Every entry is used, or the generation stops : an entry that an update of
    Dawn or of the specification made useless has to be removed.
"""

# What of dawn.json the Dawn nidium builds has (the rest is for Emscripten, Android...)
ENABLED_TAGS = {"dawn", "native"}

# Interfaces whose object of Dawn has another name
OBJECTS = {
    "GPU": "instance",
}

# Interfaces that aren't objects of Dawn : entirely in JSWebGPU.cpp
HANDWRITTEN = {
    # Plain objects made from structures of Dawn
    "GPUSupportedLimits", "GPUSupportedFeatures", "WGSLLanguageFeatures", "GPUAdapterInfo",
    "GPUCompilationMessage", "GPUCompilationInfo", "GPUDeviceLostInfo",
    # Classes of JS
    "GPUError", "GPUValidationError", "GPUOutOfMemoryError", "GPUInternalError", "GPUPipelineError",
    "GPUUncapturedErrorEvent",
    # The context of a canvas
    "GPUCanvasContext",
}

# Classes with members of their own, declared in JSWebGPURuntime.h : what they are a subclass of
STATES = {
    "GPU": "InstanceState",
    "GPUAdapter": "AdapterState",
    "GPUDevice": "DeviceState",
    "GPUBuffer": "BufferState",
    "GPUQueue": "QueueState",
}

# Classes with addEventListener() and the others (ClassMapperWithEvents)
EVENT_TARGETS = {
    "GPUDevice",
}

# Methods and attributes written by hand : "Interface.name", or "Mixin.name" for all that include it
CUSTOM = {
    # Promises
    "GPU.requestAdapter", "GPUAdapter.requestDevice", "GPUDevice.lost", "GPUDevice.popErrorScope",
    "GPUDevice.createComputePipelineAsync", "GPUDevice.createRenderPipelineAsync",
    "GPUBuffer.mapAsync", "GPUShaderModule.getCompilationInfo", "GPUQueue.onSubmittedWorkDone",
    # Objects that are always the same, made from structures
    "GPU.wgslLanguageFeatures", "GPUAdapter.features", "GPUAdapter.limits", "GPUAdapter.info",
    "GPUDevice.features", "GPUDevice.limits", "GPUDevice.adapterInfo", "GPUDevice.queue",
    # The canvases
    "GPU.getPreferredCanvasFormat",
    # The memory of a buffer, as ArrayBuffers that end with unmap()
    "GPUBuffer.getMappedRange", "GPUBuffer.unmap", "GPUBuffer.destroy",
    # Its promise has to be told
    "GPUDevice.destroy",
    # Data given as a view, with an offset and a size counted in its elements
    "GPUQueue.writeBuffer", "GPUQueue.writeTexture", "GPUBindingCommandsMixin.setImmediates",
    # Pictures of nidium (images, canvases) : read, then copied by Dawn as a browser does
    "GPUQueue.copyExternalImageToTexture",
    # Several forms
    "GPUCommandEncoder.copyBufferToBuffer", "GPUBindingCommandsMixin.setBindGroup",
    # The event handler is a plain property (ClassMapperWithEvents reads it)
    "GPUTexture.textureBindingViewDimension",
}

# Left out of the classes
IGNORED = {
    # A property anyone can set, read by fireJSEvent()
    "GPUDevice.onuncapturederror",
}

# Methods that throw
UNSUPPORTED = {
    # Video frames as textures
    "GPUDevice.importExternalTexture",
}

# Members of dictionaries converted by hand : "Dictionary.member" (the dictionary that declares it)
CUSTOM_MEMBERS = {
    # A buffer, a sampler, a texture, its view, or {buffer, offset, size}
    "GPUBindGroupEntry.resource",
    # A record : name, value
    "GPUProgrammableStage.constants",
    # The source is a structure chained to the descriptor
    "GPUShaderModuleDescriptor.code",
    # A record : name, value
    "GPUDeviceDescriptor.requiredLimits",
    # A string that isn't an enum of the IDL
    "GPURequestAdapterOptions.featureLevel",
    # Structures chained to their descriptor
    "GPURenderPassDescriptor.maxDrawCount",
    "GPUTextureViewDescriptor.swizzle",
}

# Members that are read by nobody
IGNORED_MEMBERS = {
    # Hints : Dawn has none
    "GPUShaderModuleDescriptor.compilationHints",
    # WebXR
    "GPURequestAdapterOptions.xrCompatible",
    # The compatibility mode
    "GPUTextureDescriptor.textureBindingViewDimension",
}

# Members that throw when they are given
UNSUPPORTED_MEMBERS = {
    "GPUBindGroupLayoutEntry.externalTexture",
}

# Members that are elsewhere in the structure of Dawn : "Dictionary.member" (the dictionary
# that is converted) to their path
MEMBER_PATHS = {
    "GPUTexelCopyBufferInfo.offset": "layout.offset",
    "GPUTexelCopyBufferInfo.bytesPerRow": "layout.bytesPerRow",
    "GPUTexelCopyBufferInfo.rowsPerImage": "layout.rowsPerImage",
}

# (type of the IDL, type of Dawn) : the function of JSWebGPURuntime.h that converts
TYPES = {
    # The view of a whole texture is made for it
    ("(GPUTexture or GPUTextureView)", "texture view"): "ToTextureView",
    # "auto" is no layout
    ("(GPUPipelineLayout or GPUAutoLayoutMode)", "pipeline layout"): "ToPipelineLayout",
}

# Converters the code written by hand calls : (dictionary or union, structure of Dawn)
CONVERTERS = [
    ("GPURequestAdapterOptions", "request adapter options"),
    ("GPUDeviceDescriptor", "device descriptor"),
    ("GPUComputePipelineDescriptor", "compute pipeline descriptor"),
    ("GPURenderPipelineDescriptor", "render pipeline descriptor"),
    ("GPUTexelCopyTextureInfo", "texel copy texture info"),
    ("GPUTexelCopyBufferLayout", "texel copy buffer layout"),
    ("GPUExtent3D", "extent 3D"),
]

# Enums the code written by hand converts : (enum of the IDL, enum of Dawn)
ENUMS = [
    ("GPUFeatureName", "feature name"),
    ("GPUTextureFormat", "texture format"),
    ("GPUDeviceLostReason", "device lost reason"),
    ("GPUCompilationMessageType", "compilation message type"),
    ("GPUErrorFilter", "error filter"),
]

# The tables whose entries all have to be used
TABLES = ["OBJECTS", "HANDWRITTEN", "STATES", "EVENT_TARGETS", "CUSTOM", "IGNORED", "UNSUPPORTED", "CUSTOM_MEMBERS",
          "IGNORED_MEMBERS", "UNSUPPORTED_MEMBERS", "MEMBER_PATHS", "TYPES"]
