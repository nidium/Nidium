# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""
    What generate.py can't deduce from the IDL of WebGL and the functions of
    OpenGL. A key is the name of a method ("bindBuffer"), or the one of its
    interface and its own ("WEBGL_draw_buffers.drawBuffersWEBGL") when the
    rule is for that one only. A rule nothing uses stops the generation.
"""

# Every table of this file, for the check of the rules that aren't used
TABLES = ("BY_HAND", "GL_FUNCTIONS", "LOST_RESULTS", "WHEN_LOST", "NO_VALIDATION", "PRECONDITIONS", "UNSUPPORTED",
          "UNSUPPORTED_INTERFACES", "ATTRIBUTES", "EXTENSIONS", "UNSUPPORTED_EXTENSIONS", "VALUES")

# The methods written by hand, in src/Binding/JSWebGL.cpp : the generated native converts the
# arguments, then calls a method of WebGLContext that has the name of the one of the IDL.
BY_HAND = {
    # The context
    "getContextAttributes": "a dictionary",
    "isContextLost": "the state of the binding",
    "getSupportedExtensions": "the extensions of rules.py that OpenGL has",
    "getExtension": "makes the object of an extension",
    "getError": "the errors of the binding come before the ones of OpenGL",
    "getParameter": "returns anything",
    "pixelStorei": "has parameters of WebGL that OpenGL doesn't know",
    "viewport": "the units of a canvas of nidium can be points",

    # Objects : made, deleted, and kept while OpenGL uses them
    "createBuffer": "makes an object", "createFramebuffer": "makes an object",
    "createProgram": "makes an object", "createRenderbuffer": "makes an object",
    "createShader": "makes an object", "createTexture": "makes an object",
    "deleteBuffer": "the object is marked", "deleteFramebuffer": "the object is marked",
    "deleteProgram": "the object is marked", "deleteRenderbuffer": "the object is marked",
    "deleteShader": "the object is marked", "deleteTexture": "the object is marked",
    "isBuffer": "false for what isn't of this context", "isFramebuffer": "false for what isn't of this context",
    "isProgram": "false for what isn't of this context", "isRenderbuffer": "false for what isn't of this context",
    "isShader": "false for what isn't of this context", "isTexture": "false for what isn't of this context",
    "bindBuffer": "the context keeps what is bound", "bindFramebuffer": "the context keeps what is bound",
    "bindRenderbuffer": "the context keeps what is bound", "bindTexture": "the context keeps what is bound",
    "useProgram": "the context keeps the program",
    "attachShader": "the program keeps its shaders", "detachShader": "the program keeps its shaders",
    "framebufferRenderbuffer": "the framebuffer keeps what is attached",
    "framebufferTexture2D": "the framebuffer keeps what is attached",
    "vertexAttribPointer": "the vertex array keeps the buffer",
    "linkProgram": "the locations of its uniforms aren't valid anymore",

    # What returns anything, an object or a string
    "getActiveAttrib": "makes a WebGLActiveInfo", "getActiveUniform": "makes a WebGLActiveInfo",
    "getAttachedShaders": "a list of objects",
    "getBufferParameter": "returns anything", "getFramebufferAttachmentParameter": "returns anything",
    "getProgramParameter": "returns anything", "getRenderbufferParameter": "returns anything",
    "getShaderParameter": "returns anything", "getTexParameter": "returns anything",
    "getUniform": "returns anything", "getVertexAttrib": "returns anything",
    "getVertexAttribOffset": "OpenGL gives a pointer",
    "getProgramInfoLog": "a string", "getShaderInfoLog": "a string", "getShaderSource": "a string",
    "getShaderPrecisionFormat": "makes a WebGLShaderPrecisionFormat",
    "getUniformLocation": "makes a WebGLUniformLocation",
    "shaderSource": "the source is kept, and checked as WebGL says",

    # Data
    "bufferData": "data", "bufferSubData": "data",
    "compressedTexImage2D": "data", "compressedTexSubImage2D": "data",
    "readPixels": "data", "texImage2D": "data, pictures", "texSubImage2D": "data, pictures",
    "uniform1fv": "a list", "uniform2fv": "a list", "uniform3fv": "a list", "uniform4fv": "a list",
    "uniform1iv": "a list", "uniform2iv": "a list", "uniform3iv": "a list", "uniform4iv": "a list",
    "uniformMatrix2fv": "a list", "uniformMatrix3fv": "a list", "uniformMatrix4fv": "a list",
    "vertexAttrib1fv": "a list", "vertexAttrib2fv": "a list", "vertexAttrib3fv": "a list",
    "vertexAttrib4fv": "a list",

    # Extensions
    "createVertexArrayOES": "makes an object", "deleteVertexArrayOES": "the object is marked",
    "isVertexArrayOES": "false for what isn't of this context", "bindVertexArrayOES": "the context keeps what is bound",
    "drawBuffersWEBGL": "a list",
    "multiDrawArraysWEBGL": "lists read from an offset", "multiDrawElementsWEBGL": "lists read from an offset",
    "multiDrawArraysInstancedWEBGL": "lists read from an offset",
    "multiDrawElementsInstancedWEBGL": "lists read from an offset",
    "loseContext": "the state of the binding", "restoreContext": "the state of the binding",
    "getTranslatedShaderSource": "a string",
    "getSupportedProfiles": "a list of strings",
}

# The functions of ANGLE that the code written by hand calls and that aren't of OpenGL ES 2.0 :
# they are declared in JSWebGLEntryPoints.h, with the ones the generated natives call
GL_BY_HAND = [
    "BindVertexArrayOES", "DeleteVertexArraysOES", "GenVertexArraysOES", "IsVertexArrayOES",
    "DrawBuffersEXT", "GetTranslatedShaderSourceANGLE",
    "MultiDrawArraysANGLE", "MultiDrawArraysInstancedANGLE", "MultiDrawElementsANGLE",
    "MultiDrawElementsInstancedANGLE",
    "ReadPixelsRobustANGLE", "TexImage2DRobustANGLE", "TexSubImage2DRobustANGLE",
]

# The functions of OpenGL whose name isn't the one of the method
GL_FUNCTIONS = {
    "polygonModeWEBGL": "PolygonModeANGLE",
    "clearDepth": "ClearDepthf",
    "depthRange": "DepthRangef",
}

# What a method returns on a lost context when it isn't null, false or 0 : a call of args.rval()
LOST_RESULTS = {
    "getAttribLocation": "setInt32(-1)",
    "checkFramebufferStatus": "setNumber(uint32_t(0x8CDD))",   # FRAMEBUFFER_UNSUPPORTED
    "getError": "setInt32(0)",
    # KHR_parallel_shader_compile : who waits for a shader must not wait for ever
    "getShaderParameter": "set(pname == WGL::COMPLETION_STATUS_KHR ? JS::TrueValue() : JS::NullValue())",
    "getProgramParameter": "set(pname == WGL::COMPLETION_STATUS_KHR ? JS::TrueValue() : JS::NullValue())",
}

# The methods that are called on a lost context too
WHEN_LOST = {
    "isContextLost": "says so",
    "getError": "CONTEXT_LOST_WEBGL, once",
    "getContextAttributes": "null, by hand",
    # Objects can be deleted, and nothing says so
    "isBuffer": "false", "isFramebuffer": "false", "isProgram": "false", "isRenderbuffer": "false",
    "isShader": "false", "isTexture": "false", "isVertexArrayOES": "false",
    # WEBGL_lose_context : what restores a context is called on a lost one, and a second loss is an error
    "loseContext": "INVALID_OPERATION", "restoreContext": "what it's for",
    # An object, which is the one of no context
    "createBuffer": "an object", "createFramebuffer": "an object", "createProgram": "an object",
    "createRenderbuffer": "an object", "createShader": "an object", "createTexture": "an object",
    "createVertexArrayOES": "an object",
}

# The methods that check the objects they are given themselves
NO_VALIDATION = {
    "deleteBuffer": "deleting twice is nothing", "deleteFramebuffer": "deleting twice is nothing",
    "deleteProgram": "deleting twice is nothing", "deleteRenderbuffer": "deleting twice is nothing",
    "deleteShader": "deleting twice is nothing", "deleteTexture": "deleting twice is nothing",
    "deleteVertexArrayOES": "deleting twice is nothing",
    "isBuffer": "false, no error", "isFramebuffer": "false, no error", "isProgram": "false, no error",
    "isRenderbuffer": "false, no error", "isShader": "false, no error", "isTexture": "false, no error",
    "isVertexArrayOES": "false, no error",
}

# What isn't there, and why
# What WebGL asks before a call and OpenGL doesn't check : an expression, a method of WebGLContext
# (JSWebGL.cpp) with the arguments of the method of the IDL, which makes the error and returns false.
# OpenGL has a texture 0 that is bound when none is : WebGL has no such texture.
TEXTURE = "textureIsBound(target, \"%s\")"
PRECONDITIONS = {name: TEXTURE % name for name in (
    "texImage2D", "texSubImage2D", "texParameterf", "texParameteri", "getTexParameter", "generateMipmap",
    "copyTexImage2D", "copyTexSubImage2D", "compressedTexImage2D", "compressedTexSubImage2D",
)}
PRECONDITIONS.update({
    "vertexAttribPointer": "arrayBufferIsBound(offset, \"vertexAttribPointer\")",
    "getUniformLocation": "uniformNameIsValid(name, \"getUniformLocation\")",
})

UNSUPPORTED = {
    "drawingBufferStorage": "the format of the drawing buffer is the one the window is drawn with",
}

UNSUPPORTED_INTERFACES = {
    "WebGL2RenderingContext": "not written yet",
}

# The attributes of the contexts : all written by hand (JSWebGL.cpp)
ATTRIBUTES = {
    "canvas": "the canvas of nidium (the element, in a standard application)",
    "drawingBufferWidth": "", "drawingBufferHeight": "",
    "drawingBufferFormat": "RGBA8", "drawingBufferColorSpace": "always srgb", "unpackColorSpace": "always srgb",
}

# The unions and the types of other specifications that a method written by hand gets as they are
VALUES = {
    "TexImageSource": "a picture : an Image, a canvas, or what has data, width and height",
}

# The extensions : what OpenGL (ANGLE) must have for each ("gl"). An extension is listed by
# getSupportedExtensions() when ANGLE can enable all of them.
# "gl" : the extensions of ANGLE it needs, all of them, which are enabled with it. "also" : the ones
# that are enabled with it when ANGLE has them (what the specification of the extension says it
# enables : a float texture can be drawn in when the GPU can, without asking for more).
FLOAT_BUFFERS = ["GL_CHROMIUM_color_buffer_float_rgba", "GL_CHROMIUM_color_buffer_float_rgb", "GL_EXT_float_blend"]

EXTENSIONS = {
    "ANGLE_instanced_arrays": {"gl": ["GL_ANGLE_instanced_arrays"]},
    "EXT_blend_minmax": {"gl": ["GL_EXT_blend_minmax"]},
    "EXT_color_buffer_half_float": {"gl": ["GL_OES_texture_half_float", "GL_EXT_color_buffer_half_float"]},
    "EXT_float_blend": {"gl": ["GL_EXT_float_blend"]},
    "EXT_frag_depth": {"gl": ["GL_EXT_frag_depth"]},
    "EXT_shader_texture_lod": {"gl": ["GL_EXT_shader_texture_lod"]},
    "EXT_sRGB": {"gl": ["GL_EXT_sRGB"]},
    "EXT_texture_filter_anisotropic": {"gl": ["GL_EXT_texture_filter_anisotropic"]},
    "KHR_parallel_shader_compile": {"gl": ["GL_KHR_parallel_shader_compile"]},
    "OES_element_index_uint": {"gl": ["GL_OES_element_index_uint"]},
    "OES_fbo_render_mipmap": {"gl": ["GL_OES_fbo_render_mipmap"]},
    "OES_standard_derivatives": {"gl": ["GL_OES_standard_derivatives"]},
    "OES_texture_float": {"gl": ["GL_OES_texture_float"], "also": FLOAT_BUFFERS},
    "OES_texture_float_linear": {"gl": ["GL_OES_texture_float_linear"]},
    "OES_texture_half_float": {"gl": ["GL_OES_texture_half_float"], "also": ["GL_EXT_color_buffer_half_float"]},
    "OES_texture_half_float_linear": {"gl": ["GL_OES_texture_half_float_linear"]},
    "OES_vertex_array_object": {"gl": ["GL_OES_vertex_array_object"]},
    "WEBGL_color_buffer_float": {"gl": ["GL_OES_texture_float", "GL_CHROMIUM_color_buffer_float_rgba"],
                                 "also": ["GL_CHROMIUM_color_buffer_float_rgb", "GL_EXT_float_blend"]},
    "WEBGL_compressed_texture_astc": {"gl": ["GL_KHR_texture_compression_astc_ldr"]},
    "WEBGL_compressed_texture_etc": {"gl": ["GL_ANGLE_compressed_texture_etc"]},
    "WEBGL_compressed_texture_etc1": {"gl": ["GL_OES_compressed_ETC1_RGB8_texture"]},
    "WEBGL_compressed_texture_pvrtc": {"gl": ["GL_IMG_texture_compression_pvrtc"]},
    "WEBGL_compressed_texture_s3tc": {"gl": ["GL_EXT_texture_compression_dxt1", "GL_ANGLE_texture_compression_dxt3",
                                             "GL_ANGLE_texture_compression_dxt5"]},
    "WEBGL_compressed_texture_s3tc_srgb": {"gl": ["GL_EXT_texture_compression_s3tc_srgb"]},
    "EXT_texture_compression_bptc": {"gl": ["GL_EXT_texture_compression_bptc"]},
    "EXT_texture_compression_rgtc": {"gl": ["GL_EXT_texture_compression_rgtc"]},
    "WEBGL_debug_renderer_info": {"gl": []},
    "WEBGL_debug_shaders": {"gl": ["GL_ANGLE_translated_shader_source"]},
    "WEBGL_depth_texture": {"gl": ["GL_ANGLE_depth_texture"]},
    "WEBGL_draw_buffers": {"gl": ["GL_EXT_draw_buffers"]},
    "WEBGL_lose_context": {"gl": []},
    "EXT_clip_control": {"gl": ["GL_EXT_clip_control"]},
    "EXT_depth_clamp": {"gl": ["GL_EXT_depth_clamp"]},
    "EXT_polygon_offset_clamp": {"gl": ["GL_EXT_polygon_offset_clamp"]},
    "EXT_texture_mirror_clamp_to_edge": {"gl": ["GL_EXT_texture_mirror_clamp_to_edge"]},
    "WEBGL_blend_func_extended": {"gl": ["GL_EXT_blend_func_extended"]},
    "WEBGL_polygon_mode": {"gl": ["GL_ANGLE_polygon_mode"]},
    # Its instanced calls are the ones of ANGLE_instanced_arrays, which it enables
    "WEBGL_multi_draw": {"gl": ["GL_ANGLE_multi_draw", "GL_ANGLE_instanced_arrays"]},
}

LATER = "not written yet"
WEBGL2 = "for WebGL 2, which isn't written yet"

UNSUPPORTED_EXTENSIONS = {
    "EXT_disjoint_timer_query": "timer queries tell about the GPU of who runs the application",
    "WEBGL_blend_equation_advanced_coherent": "a draft",
    "EXT_color_buffer_float": WEBGL2, "EXT_conservative_depth": WEBGL2, "EXT_disjoint_timer_query_webgl2": WEBGL2,
    "EXT_render_snorm": WEBGL2, "EXT_texture_norm16": WEBGL2, "NV_shader_noperspective_interpolation": WEBGL2,
    "OES_draw_buffers_indexed": WEBGL2, "OES_sample_variables": WEBGL2,
    "OES_shader_multisample_interpolation": WEBGL2, "OVR_multiview2": WEBGL2, "WEBGL_clip_cull_distance": WEBGL2,
    "WEBGL_draw_instanced_base_vertex_base_instance": WEBGL2,
    "WEBGL_multi_draw_instanced_base_vertex_base_instance": WEBGL2, "WEBGL_provoking_vertex": WEBGL2,
    "WEBGL_render_shared_exponent": WEBGL2, "WEBGL_shader_pixel_local_storage": WEBGL2,
    "WEBGL_stencil_texturing": WEBGL2,
}
