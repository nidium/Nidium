/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSWebGLLegacy.h"

#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

#include "SystemInterface.h"

#include "Graphics/Image.h"
#include "Graphics/SkiaContext.h"
#include "Graphics/Canvas3DContext.h"
#include "Binding/JSCanvas.h"
#include "Binding/JSCanvas2DContext.h"

#ifdef NIDIUM_WEBGL_ANGLE
#include <string>

#include <angle_entry_points.h>
#endif

using Nidium::Frontend::Context;
using Nidium::Interface::SystemInterface;
using Nidium::Graphics::Image;
using Nidium::Graphics::GLContext;
using Nidium::Graphics::CanvasContext;
using Nidium::Graphics::Canvas3DContext;
using Nidium::Graphics::CanvasHandler;

namespace Nidium {
namespace Binding {

// {{{ Helper Macros
#ifdef NIDIUM_WEBGL_ANGLE
/*
    The context is a GLES one of ANGLE (see Graphics::ANGLEContext) : its
    functions are the GL_Xxx() ones, and it does by itself what WebGL has
    and OpenGL doesn't (formats, limits, names of the shaders).
*/
#define GL_CALL(IFACE, FN)         \
    do {                           \
        if ((IFACE)->useANGLE()) { \
            GL_##FN;               \
        }                          \
    } while (false);
#define GL_CALL_RET(IFACE, FN, RET) \
    do {                            \
        if ((IFACE)->useANGLE()) {  \
            (RET) = GL_##FN;        \
        }                           \
    } while (false);

/* The names of a shader are the ones the application gave */
#define SHADER_MAPPED_NAME(NAME) std::string(NAME)
#define SHADER_ORIGINAL_NAME(NAME) std::string(NAME)
#else
#define GL_CALL(IFACE, FN) NIDIUM_GL_CALL((IFACE)->getGLContext(), FN);
#define GL_CALL_RET(IFACE, FN, RET) NIDIUM_GL_CALL_RET((IFACE)->getGLContext(), FN, RET);

#define SHADER_MAPPED_NAME(NAME) Graphics::ShaderMappedName(NAME)
#define SHADER_ORIGINAL_NAME(NAME) Graphics::ShaderOriginalName(NAME)
#endif

#define NGL_JS_FN_DELETE_X(FUNC_NAME, RESOURCE_CLASS)                         \
    bool JSWebGLRenderingContext::JS_##FUNC_NAME(v8::Isolate *cx,               \
                                                 JSCallArgs &args)          \
    {                                                                         \
        v8::Local<v8::Object> obj;                                             \
        if (!args[0]->IsObject()) {                                            \
            JSUtils::ReportError(cx, "Invalid argument");                           \
            return false;                                                     \
        }                                                                     \
        JSWebGL##RESOURCE_CLASS *cppObj                                       \
            = JSWebGL##RESOURCE_CLASS::GetInstance(JSUtils::ToObjectOrNull(args[0])); \
        if (cppObj) {                                                         \
            cppObj->unbind();                                                 \
            return true;                                                      \
        } else {                                                              \
            JSUtils::ReportError(cx, "Invalid argument");                           \
            return false;                                                     \
        }                                                                     \
    }
/// }}}

// {{{ WebGLRenderingContext Methods & Constants definition
// clang-format off
JSFunctionSpec *JSWebGLRenderingContext::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, isContextLost),
        CLASSMAPPER_FN(JSWebGLRenderingContext, getExtension, 1),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, activeTexture),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, attachShader),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, bindAttribLocation),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, bindBuffer),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, bindFramebuffer),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, bindRenderbuffer),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, bindTexture),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, copyTexImage2D),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, copyTexSubImage2D),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, blendEquation),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, blendEquationSeparate),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, blendFunc),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, blendFuncSeparate),
        CLASSMAPPER_FN(JSWebGLRenderingContext, bufferData, 3),
        CLASSMAPPER_FN(JSWebGLRenderingContext, bufferSubData, 3),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, clear),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, clearColor),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, clearDepth),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, clearStencil),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, colorMask),
        CLASSMAPPER_FN(JSWebGLRenderingContext, compileShader, 1),
        CLASSMAPPER_FN(JSWebGLRenderingContext, texImage2D, 6),
        CLASSMAPPER_FN(JSWebGLRenderingContext, createBuffer, 0),
        CLASSMAPPER_FN(JSWebGLRenderingContext, createFramebuffer, 0),
        CLASSMAPPER_FN(JSWebGLRenderingContext, createRenderbuffer, 0),
        CLASSMAPPER_FN(JSWebGLRenderingContext, createProgram, 0),
        CLASSMAPPER_FN(JSWebGLRenderingContext, createShader, 1),
        CLASSMAPPER_FN(JSWebGLRenderingContext, createTexture, 0),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, cullFace),
        CLASSMAPPER_FN(JSWebGLRenderingContext, deleteBuffer, 1),
        CLASSMAPPER_FN(JSWebGLRenderingContext, deleteFramebuffer, 1),
        CLASSMAPPER_FN(JSWebGLRenderingContext, deleteProgram, 1),
        CLASSMAPPER_FN(JSWebGLRenderingContext, deleteRenderbuffer, 1),
        CLASSMAPPER_FN(JSWebGLRenderingContext, deleteShader, 1),
        CLASSMAPPER_FN(JSWebGLRenderingContext, deleteTexture, 1),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, depthFunc),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, depthMask),
        CLASSMAPPER_FN(JSWebGLRenderingContext, depthRange, 2),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, detachShader),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, disable),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, disableVertexAttribArray),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, drawArrays),
        CLASSMAPPER_FN(JSWebGLRenderingContext, drawElements, 4),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, enable),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, enableVertexAttribArray),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, finish),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, flush),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, framebufferRenderbuffer),
        CLASSMAPPER_FN(JSWebGLRenderingContext, framebufferTexture2D, 5),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, frontFace),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, generateMipmap),
        CLASSMAPPER_FN(JSWebGLRenderingContext, getActiveAttrib, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, getActiveUniform, 2),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, getAttribLocation),
        CLASSMAPPER_FN(JSWebGLRenderingContext, getParameter, 1),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, getProgramParameter),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, getProgramInfoLog),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, getShaderParameter),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, getShaderInfoLog),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, getUniformLocation),
        CLASSMAPPER_FN(JSWebGLRenderingContext, getShaderPrecisionFormat, 2),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, lineWidth),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, linkProgram),
        CLASSMAPPER_FN(JSWebGLRenderingContext, pixelStorei, 2),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, renderbufferStorage),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, scissor),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, shaderSource),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, texParameteri),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform1f, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform1fv, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform1i, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform1iv, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform2f, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform2fv, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform2i, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform2iv, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform3f, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform3fv, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform3i, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform3iv, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform4f, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform4fv, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform4i, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniform4iv, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniformMatrix2fv, 3),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniformMatrix3fv, 3),
        CLASSMAPPER_FN(JSWebGLRenderingContext, uniformMatrix4fv, 3),
        CLASSMAPPER_FN(JSWebGLRenderingContext, vertexAttrib1f, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, vertexAttrib1fv, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, vertexAttrib2f, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, vertexAttrib2fv, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, vertexAttrib3f, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, vertexAttrib3fv, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, vertexAttrib4f, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, vertexAttrib4fv, 2),
        CLASSMAPPER_FN(JSWebGLRenderingContext, vertexAttribPointer, 6),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, viewport),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, useProgram),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, getError),
        CLASSMAPPER_FN_TYPED(JSWebGLRenderingContext, swapBuffer),
        JS_FS_END
    };

    return funcs;
}

NidiumConstDoubleSpec *JSWebGLRenderingContext::ListConstDoubles()
{
    static NidiumConstDoubleSpec constDoubles[] = {
        //{NGL_ES_VERSION_2_0, "ES_VERSION_2_0", 0, {0, 0, 0}},
        {"DEPTH_BUFFER_BIT", NGL_DEPTH_BUFFER_BIT},
        {"STENCIL_BUFFER_BIT", NGL_STENCIL_BUFFER_BIT},
        {"COLOR_BUFFER_BIT", NGL_COLOR_BUFFER_BIT},
        {"POINTS", NGL_POINTS},
        {"LINES", NGL_LINES},
        {"LINE_LOOP", NGL_LINE_LOOP},
        {"LINE_STRIP", NGL_LINE_STRIP},
        {"TRIANGLES", NGL_TRIANGLES},
        {"TRIANGLE_STRIP", NGL_TRIANGLE_STRIP},
        {"TRIANGLE_FAN", NGL_TRIANGLE_FAN},
        {"ZERO", NGL_ZERO},
        {"ONE", NGL_ONE},
        {"SRC_COLOR", NGL_SRC_COLOR},
        {"ONE_MINUS_SRC_COLOR", NGL_ONE_MINUS_SRC_COLOR},
        {"SRC_ALPHA", NGL_SRC_ALPHA},
        {"ONE_MINUS_SRC_ALPHA", NGL_ONE_MINUS_SRC_ALPHA},
        {"DST_ALPHA", NGL_DST_ALPHA},
        {"ONE_MINUS_DST_ALPHA", NGL_ONE_MINUS_DST_ALPHA},
        {"DST_COLOR", NGL_DST_COLOR},
        {"ONE_MINUS_DST_COLOR", NGL_ONE_MINUS_DST_COLOR},
        {"SRC_ALPHA_SATURATE", NGL_SRC_ALPHA_SATURATE},
        {"FUNC_ADD", NGL_FUNC_ADD},
        {"BLEND_EQUATION", NGL_BLEND_EQUATION},
        {"BLEND_EQUATION_RGB", NGL_BLEND_EQUATION_RGB},
        {"BLEND_EQUATION_ALPHA", NGL_BLEND_EQUATION_ALPHA},
        {"FUNC_SUBTRACT", NGL_FUNC_SUBTRACT},
        {"FUNC_REVERSE_SUBTRACT", NGL_FUNC_REVERSE_SUBTRACT},
        {"BLEND_DST_RGB", NGL_BLEND_DST_RGB},
        {"BLEND_SRC_RGB", NGL_BLEND_SRC_RGB},
        {"BLEND_DST_ALPHA", NGL_BLEND_DST_ALPHA},
        {"BLEND_SRC_ALPHA", NGL_BLEND_SRC_ALPHA},
        {"CONSTANT_COLOR", NGL_CONSTANT_COLOR},
        {"ONE_MINUS_CONSTANT_COLOR", NGL_ONE_MINUS_CONSTANT_COLOR},
        {"CONSTANT_ALPHA", NGL_CONSTANT_ALPHA},
        {"ONE_MINUS_CONSTANT_ALPHA", NGL_ONE_MINUS_CONSTANT_ALPHA},
        {"BLEND_COLOR", NGL_BLEND_COLOR},
        {"ARRAY_BUFFER", NGL_ARRAY_BUFFER},
        {"ELEMENT_ARRAY_BUFFER", NGL_ELEMENT_ARRAY_BUFFER},
        {"ARRAY_BUFFER_BINDING", NGL_ARRAY_BUFFER_BINDING},
        {"ELEMENT_ARRAY_BUFFER_BINDING", NGL_ELEMENT_ARRAY_BUFFER_BINDING},
        {"STREAM_DRAW", NGL_STREAM_DRAW},
        {"STATIC_DRAW", NGL_STATIC_DRAW},
        {"DYNAMIC_DRAW", NGL_DYNAMIC_DRAW},
        {"BUFFER_SIZE", NGL_BUFFER_SIZE},
        {"BUFFER_USAGE", NGL_BUFFER_USAGE},
        {"CURRENT_VERTEX_ATTRIB", NGL_CURRENT_VERTEX_ATTRIB},
        {"FRONT", NGL_FRONT},
        {"BACK", NGL_BACK},
        {"FRONT_AND_BACK", NGL_FRONT_AND_BACK},
        {"TEXTURE_2D", NGL_TEXTURE_2D},
        {"CULL_FACE", NGL_CULL_FACE},
        {"BLEND", NGL_BLEND},
        {"DITHER", NGL_DITHER},
        {"STENCIL_TEST", NGL_STENCIL_TEST},
        {"DEPTH_TEST", NGL_DEPTH_TEST},
        {"SCISSOR_TEST", NGL_SCISSOR_TEST},
        {"POLYGON_OFFSET_FILL", NGL_POLYGON_OFFSET_FILL},
        {"SAMPLE_ALPHA_TO_COVERAGE", NGL_SAMPLE_ALPHA_TO_COVERAGE},
        {"SAMPLE_COVERAGE", NGL_SAMPLE_COVERAGE},
        {"NO_ERROR", NGL_NO_ERROR},
        {"INVALID_ENUM", NGL_INVALID_ENUM},
        {"INVALID_VALUE", NGL_INVALID_VALUE},
        {"INVALID_OPERATION", NGL_INVALID_OPERATION},
        {"OUT_OF_MEMORY", NGL_OUT_OF_MEMORY},
        {"CW", NGL_CW},
        {"CCW", NGL_CCW},
        {"LINE_WIDTH", NGL_LINE_WIDTH},
        {"ALIASED_POINT_SIZE_RANGE", NGL_ALIASED_POINT_SIZE_RANGE},
        {"ALIASED_LINE_WIDTH_RANGE", NGL_ALIASED_LINE_WIDTH_RANGE},
        {"CULL_FACE_MODE", NGL_CULL_FACE_MODE},
        {"FRONT_FACE", NGL_FRONT_FACE},
        {"DEPTH_RANGE", NGL_DEPTH_RANGE},
        {"DEPTH_WRITEMASK", NGL_DEPTH_WRITEMASK},
        {"DEPTH_CLEAR_VALUE", NGL_DEPTH_CLEAR_VALUE},
        {"DEPTH_FUNC", NGL_DEPTH_FUNC},
        {"STENCIL_CLEAR_VALUE", NGL_STENCIL_CLEAR_VALUE},
        {"STENCIL_FUNC", NGL_STENCIL_FUNC},
        {"STENCIL_FAIL", NGL_STENCIL_FAIL},
        {"STENCIL_PASS_DEPTH_FAIL", NGL_STENCIL_PASS_DEPTH_FAIL},
        {"STENCIL_PASS_DEPTH_PASS", NGL_STENCIL_PASS_DEPTH_PASS},
        {"STENCIL_REF", NGL_STENCIL_REF},
        {"STENCIL_VALUE_MASK", NGL_STENCIL_VALUE_MASK},
        {"STENCIL_WRITEMASK", NGL_STENCIL_WRITEMASK},
        {"STENCIL_BACK_FUNC", NGL_STENCIL_BACK_FUNC},
        {"STENCIL_BACK_FAIL", NGL_STENCIL_BACK_FAIL},
        {"STENCIL_BACK_PASS_DEPTH_FAIL", NGL_STENCIL_BACK_PASS_DEPTH_FAIL},
        {"STENCIL_BACK_PASS_DEPTH_PASS", NGL_STENCIL_BACK_PASS_DEPTH_PASS},
        {"STENCIL_BACK_REF", NGL_STENCIL_BACK_REF},
        {"STENCIL_BACK_VALUE_MASK", NGL_STENCIL_BACK_VALUE_MASK},
        {"STENCIL_BACK_WRITEMASK", NGL_STENCIL_BACK_WRITEMASK},
        {"VIEWPORT", NGL_VIEWPORT},
        {"SCISSOR_BOX", NGL_SCISSOR_BOX},
        {"COLOR_CLEAR_VALUE", NGL_COLOR_CLEAR_VALUE},
        {"COLOR_WRITEMASK", NGL_COLOR_WRITEMASK},
        {"UNPACK_ALIGNMENT", NGL_UNPACK_ALIGNMENT},
        {"PACK_ALIGNMENT", NGL_PACK_ALIGNMENT},
        {"MAX_TEXTURE_SIZE", NGL_MAX_TEXTURE_SIZE},
        {"MAX_VIEWPORT_DIMS", NGL_MAX_VIEWPORT_DIMS},
        {"SUBPIXEL_BITS", NGL_SUBPIXEL_BITS},
        {"RED_BITS", NGL_RED_BITS},
        {"GREEN_BITS", NGL_GREEN_BITS},
        {"BLUE_BITS", NGL_BLUE_BITS},
        {"ALPHA_BITS", NGL_ALPHA_BITS},
        {"DEPTH_BITS", NGL_DEPTH_BITS},
        {"STENCIL_BITS", NGL_STENCIL_BITS},
        {"POLYGON_OFFSET_UNITS", NGL_POLYGON_OFFSET_UNITS},
        {"POLYGON_OFFSET_FACTOR", NGL_POLYGON_OFFSET_FACTOR},
        {"TEXTURE_BINDING_2D", NGL_TEXTURE_BINDING_2D},
        {"SAMPLE_BUFFERS", NGL_SAMPLE_BUFFERS},
        {"SAMPLES", NGL_SAMPLES},
        {"SAMPLE_COVERAGE_VALUE", NGL_SAMPLE_COVERAGE_VALUE},
        {"SAMPLE_COVERAGE_INVERT", NGL_SAMPLE_COVERAGE_INVERT},
        //{NGL_NUM_COMPRESSED_TEXTURE_FORMATS, "NUM_COMPRESSED_TEXTURE_FORMATS", JSPROP_ENUMERATE, {0,0, 0}},
        {"COMPRESSED_TEXTURE_FORMATS", NGL_COMPRESSED_TEXTURE_FORMATS},
        {"DONT_CARE", NGL_DONT_CARE},
        {"FASTEST", NGL_FASTEST},
        {"NICEST", NGL_NICEST},
        {"GENERATE_MIPMAP_HINT", NGL_GENERATE_MIPMAP_HINT},
        {"BYTE", NGL_BYTE},
        {"UNSIGNED_BYTE", NGL_UNSIGNED_BYTE},
        {"SHORT", NGL_SHORT},
        {"UNSIGNED_SHORT", NGL_UNSIGNED_SHORT},
        {"INT", NGL_INT},
        {"UNSIGNED_INT", NGL_UNSIGNED_INT},
        {"FLOAT", NGL_FLOAT},
        //{NGL_FIXED, "FIXED", JSPROP_ENUMERATE, {0, 0, 0}},
        {"DEPTH_COMPONENT", NGL_DEPTH_COMPONENT},
        {"ALPHA", NGL_ALPHA},
        {"RGB", NGL_RGB},
        {"RGBA", NGL_RGBA},
        {"LUMINANCE", NGL_LUMINANCE},
        {"LUMINANCE_ALPHA", NGL_LUMINANCE_ALPHA},
        {"UNSIGNED_SHORT_4_4_4_4", NGL_UNSIGNED_SHORT_4_4_4_4},
        {"UNSIGNED_SHORT_5_5_5_1", NGL_UNSIGNED_SHORT_5_5_5_1},
        {"UNSIGNED_SHORT_5_6_5", NGL_UNSIGNED_SHORT_5_6_5},
        {"FRAGMENT_SHADER", NGL_FRAGMENT_SHADER},
        {"VERTEX_SHADER", NGL_VERTEX_SHADER},
        {"MAX_VERTEX_ATTRIBS", NGL_MAX_VERTEX_ATTRIBS},
        {"MAX_VERTEX_UNIFORM_VECTORS", NGL_MAX_VERTEX_UNIFORM_VECTORS},
        {"MAX_VARYING_VECTORS", NGL_MAX_VARYING_VECTORS},
        {"MAX_COMBINED_TEXTURE_IMAGE_UNITS", NGL_MAX_COMBINED_TEXTURE_IMAGE_UNITS},
        {"MAX_VERTEX_TEXTURE_IMAGE_UNITS", NGL_MAX_VERTEX_TEXTURE_IMAGE_UNITS},
        {"MAX_TEXTURE_IMAGE_UNITS", NGL_MAX_TEXTURE_IMAGE_UNITS},
        {"MAX_FRAGMENT_UNIFORM_VECTORS", NGL_MAX_FRAGMENT_UNIFORM_VECTORS},
        {"SHADER_TYPE", NGL_SHADER_TYPE},
        {"DELETE_STATUS", NGL_DELETE_STATUS},
        {"LINK_STATUS", NGL_LINK_STATUS},
        {"VALIDATE_STATUS", NGL_VALIDATE_STATUS},
        {"ATTACHED_SHADERS", NGL_ATTACHED_SHADERS},
        {"ACTIVE_UNIFORMS", NGL_ACTIVE_UNIFORMS},
        //{NGL_ACTIVE_UNIFORM_MAX_LENGTH, "ACTIVE_UNIFORM_MAX_LENGTH",
        // JSPROP_ENUMERATE, {0, 0, 0}},
        {"ACTIVE_ATTRIBUTES", NGL_ACTIVE_ATTRIBUTES},
        //{NGL_ACTIVE_ATTRIBUTE_MAX_LENGTH, "ACTIVE_ATTRIBUTE_MAX_LENGTH",
        // JSPROP_ENUMERATE, {0, 0, 0}},
        {"SHADING_LANGUAGE_VERSION", NGL_SHADING_LANGUAGE_VERSION},
        {"CURRENT_PROGRAM", NGL_CURRENT_PROGRAM},
        {"NEVER", NGL_NEVER},
        {"LESS", NGL_LESS},
        {"EQUAL", NGL_EQUAL},
        {"LEQUAL", NGL_LEQUAL},
        {"GREATER", NGL_GREATER},
        {"NOTEQUAL", NGL_NOTEQUAL},
        {"GEQUAL", NGL_GEQUAL},
        {"ALWAYS", NGL_ALWAYS},
        {"KEEP", NGL_KEEP},
        {"REPLACE", NGL_REPLACE},
        {"INCR", NGL_INCR},
        {"DECR", NGL_DECR},
        {"INVERT", NGL_INVERT},
        {"INCR_WRAP", NGL_INCR_WRAP},
        {"DECR_WRAP", NGL_DECR_WRAP},
        {"VENDOR", NGL_VENDOR},
        {"RENDERER", NGL_RENDERER},
        {"VERSION", NGL_VERSION},
        //{NGL_EXTENSIONS, "EXTENSIONS", JSPROP_ENUMERATE, {0, 0, 0}},
        {"NEAREST", NGL_NEAREST},
        {"LINEAR", NGL_LINEAR},
        {"NEAREST_MIPMAP_NEAREST", NGL_NEAREST_MIPMAP_NEAREST},
        {"LINEAR_MIPMAP_NEAREST", NGL_LINEAR_MIPMAP_NEAREST},
        {"NEAREST_MIPMAP_LINEAR", NGL_NEAREST_MIPMAP_LINEAR},
        {"LINEAR_MIPMAP_LINEAR", NGL_LINEAR_MIPMAP_LINEAR},
        {"TEXTURE_MAG_FILTER", NGL_TEXTURE_MAG_FILTER},
        {"TEXTURE_MIN_FILTER", NGL_TEXTURE_MIN_FILTER},
        {"TEXTURE_WRAP_S", NGL_TEXTURE_WRAP_S},
        {"TEXTURE_WRAP_T", NGL_TEXTURE_WRAP_T},
        {"TEXTURE", NGL_TEXTURE},
        {"TEXTURE_CUBE_MAP", NGL_TEXTURE_CUBE_MAP},
        {"TEXTURE_BINDING_CUBE_MAP", NGL_TEXTURE_BINDING_CUBE_MAP},
        {"TEXTURE_CUBE_MAP_POSITIVE_X", NGL_TEXTURE_CUBE_MAP_POSITIVE_X},
        {"TEXTURE_CUBE_MAP_NEGATIVE_X", NGL_TEXTURE_CUBE_MAP_NEGATIVE_X},
        {"TEXTURE_CUBE_MAP_POSITIVE_Y", NGL_TEXTURE_CUBE_MAP_POSITIVE_Y},
        {"TEXTURE_CUBE_MAP_NEGATIVE_Y", NGL_TEXTURE_CUBE_MAP_NEGATIVE_Y},
        {"TEXTURE_CUBE_MAP_POSITIVE_Z", NGL_TEXTURE_CUBE_MAP_POSITIVE_Z},
        {"TEXTURE_CUBE_MAP_NEGATIVE_Z", NGL_TEXTURE_CUBE_MAP_NEGATIVE_Z},
        {"MAX_CUBE_MAP_TEXTURE_SIZE", NGL_MAX_CUBE_MAP_TEXTURE_SIZE},
        {"TEXTURE0", NGL_TEXTURE0},
        {"TEXTURE1", NGL_TEXTURE1},
        {"TEXTURE2", NGL_TEXTURE2},
        {"TEXTURE3", NGL_TEXTURE3},
        {"TEXTURE4", NGL_TEXTURE4},
        {"TEXTURE5", NGL_TEXTURE5},
        {"TEXTURE6", NGL_TEXTURE6},
        {"TEXTURE7", NGL_TEXTURE7},
        {"TEXTURE8", NGL_TEXTURE8},
        {"TEXTURE9", NGL_TEXTURE9},
        {"TEXTURE10", NGL_TEXTURE10},
        {"TEXTURE11", NGL_TEXTURE11},
        {"TEXTURE12", NGL_TEXTURE12},
        {"TEXTURE13", NGL_TEXTURE13},
        {"TEXTURE14", NGL_TEXTURE14},
        {"TEXTURE15", NGL_TEXTURE15},
        {"TEXTURE16", NGL_TEXTURE16},
        {"TEXTURE17", NGL_TEXTURE17},
        {"TEXTURE18", NGL_TEXTURE18},
        {"TEXTURE19", NGL_TEXTURE19},
        {"TEXTURE20", NGL_TEXTURE20},
        {"TEXTURE21", NGL_TEXTURE21},
        {"TEXTURE22", NGL_TEXTURE22},
        {"TEXTURE23", NGL_TEXTURE23},
        {"TEXTURE24", NGL_TEXTURE24},
        {"TEXTURE25", NGL_TEXTURE25},
        {"TEXTURE26", NGL_TEXTURE26},
        {"TEXTURE27", NGL_TEXTURE27},
        {"TEXTURE28", NGL_TEXTURE28},
        {"TEXTURE29", NGL_TEXTURE29},
        {"TEXTURE30", NGL_TEXTURE30},
        {"TEXTURE31", NGL_TEXTURE31},
        {"ACTIVE_TEXTURE", NGL_ACTIVE_TEXTURE},
        {"REPEAT", NGL_REPEAT},
        {"CLAMP_TO_EDGE", NGL_CLAMP_TO_EDGE},
        {"MIRRORED_REPEAT", NGL_MIRRORED_REPEAT},
        {"FLOAT_VEC2", NGL_FLOAT_VEC2},
        {"FLOAT_VEC3", NGL_FLOAT_VEC3},
        {"FLOAT_VEC4", NGL_FLOAT_VEC4},
        {"INT_VEC2", NGL_INT_VEC2},
        {"INT_VEC3", NGL_INT_VEC3},
        {"INT_VEC4", NGL_INT_VEC4},
        {"BOOL", NGL_BOOL},
        {"BOOL_VEC2", NGL_BOOL_VEC2},
        {"BOOL_VEC3", NGL_BOOL_VEC3},
        {"BOOL_VEC4", NGL_BOOL_VEC4},
        {"FLOAT_MAT2", NGL_FLOAT_MAT2},
        {"FLOAT_MAT3", NGL_FLOAT_MAT3},
        {"FLOAT_MAT4", NGL_FLOAT_MAT4},
        {"SAMPLER_2D", NGL_SAMPLER_2D},
        {"SAMPLER_CUBE", NGL_SAMPLER_CUBE},
        {"VERTEX_ATTRIB_ARRAY_ENABLED", NGL_VERTEX_ATTRIB_ARRAY_ENABLED},
        {"VERTEX_ATTRIB_ARRAY_SIZE", NGL_VERTEX_ATTRIB_ARRAY_SIZE},
        {"VERTEX_ATTRIB_ARRAY_STRIDE", NGL_VERTEX_ATTRIB_ARRAY_STRIDE},
        {"VERTEX_ATTRIB_ARRAY_TYPE", NGL_VERTEX_ATTRIB_ARRAY_TYPE},
        {"VERTEX_ATTRIB_ARRAY_NORMALIZED", NGL_VERTEX_ATTRIB_ARRAY_NORMALIZED},
        {"VERTEX_ATTRIB_ARRAY_POINTER", NGL_VERTEX_ATTRIB_ARRAY_POINTER},
        {"VERTEX_ATTRIB_ARRAY_BUFFER_BINDING", NGL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING},
        //{NGL_IMPLEMENTATION_COLOR_READ_TYPE, "IMPLEMENTATION_COLOR_READ_TYPE", JSPROP_ENUMERATE, {0, 0, 0}},
        //{NGL_IMPLEMENTATION_COLOR_READ_FORMAT, "IMPLEMENTATION_COLOR_READ_FORMAT", JSPROP_ENUMERATE, {0, 0, 0}},
        {"COMPILE_STATUS", NGL_COMPILE_STATUS},
        //{NGL_INFO_LOG_LENGTH, "INFO_LOG_LENGTH", JSPROP_ENUMERATE, {0, 0, 0}},
        //{NGL_SHADER_SOURCE_LENGTH, "SHADER_SOURCE_LENGTH", JSPROP_ENUMERATE, {0, 0, 0}},
        //{NGL_SHADER_COMPILER, "SHADER_COMPILER", JSPROP_ENUMERATE, {0, 0, 0}},
        {"LOW_FLOAT", NGL_LOW_FLOAT},
        {"MEDIUM_FLOAT", NGL_MEDIUM_FLOAT},
        {"HIGH_FLOAT", NGL_HIGH_FLOAT},
        {"LOW_INT", NGL_LOW_INT},
        {"MEDIUM_INT", NGL_MEDIUM_INT},
        {"HIGH_INT", NGL_HIGH_INT},
        {"FRAMEBUFFER", NGL_FRAMEBUFFER},
        {"RENDERBUFFER", NGL_RENDERBUFFER},
        {"RGBA4", NGL_RGBA4},
        {"RGB5_A1", NGL_RGB5_A1},
        {"RGB565", NGL_RGB565},
        {"DEPTH_COMPONENT16", NGL_DEPTH_COMPONENT16},
        {"STENCIL_INDEX", NGL_STENCIL_INDEX},
        {"STENCIL_INDEX8", NGL_STENCIL_INDEX8},
        {"DEPTH_STENCIL", NGL_DEPTH_STENCIL},
        {"RENDERBUFFER_WIDTH", NGL_RENDERBUFFER_WIDTH},
        {"RENDERBUFFER_HEIGHT", NGL_RENDERBUFFER_HEIGHT},
        {"RENDERBUFFER_INTERNAL_FORMAT", NGL_RENDERBUFFER_INTERNAL_FORMAT},
        {"RENDERBUFFER_RED_SIZE", NGL_RENDERBUFFER_RED_SIZE},
        {"RENDERBUFFER_GREEN_SIZE", NGL_RENDERBUFFER_GREEN_SIZE},
        {"RENDERBUFFER_BLUE_SIZE", NGL_RENDERBUFFER_BLUE_SIZE},
        {"RENDERBUFFER_ALPHA_SIZE", NGL_RENDERBUFFER_ALPHA_SIZE},
        {"RENDERBUFFER_DEPTH_SIZE", NGL_RENDERBUFFER_DEPTH_SIZE},
        {"RENDERBUFFER_STENCIL_SIZE", NGL_RENDERBUFFER_STENCIL_SIZE},
        {"FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE", NGL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE},
        {"FRAMEBUFFER_ATTACHMENT_OBJECT_NAME", NGL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME},
        {"FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL", NGL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL},
        {"FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE", NGL_FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE},
        {"COLOR_ATTACHMENT0", NGL_COLOR_ATTACHMENT0},
        {"DEPTH_ATTACHMENT", NGL_DEPTH_ATTACHMENT},
        {"STENCIL_ATTACHMENT", NGL_STENCIL_ATTACHMENT},
        {"DEPTH_STENCIL_ATTACHMENT", NGL_DEPTH_STENCIL_ATTACHMENT},
        {"NONE", NGL_NONE},
        {"FRAMEBUFFER_COMPLETE", NGL_FRAMEBUFFER_COMPLETE},
        {"FRAMEBUFFER_INCOMPLETE_ATTACHMENT", NGL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT},
        {"FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT", NGL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT},
        //{NGL_FRAMEBUFFER_INCOMPLETE_DIMENSIONS_EXT, "FRAMEBUFFER_INCOMPLETE_DIMENSIONS", JSPROP_ENUMERATE, {0, 0, 0}},
        {"FRAMEBUFFER_UNSUPPORTED", NGL_FRAMEBUFFER_UNSUPPORTED},
        {"FRAMEBUFFER_BINDING", NGL_FRAMEBUFFER_BINDING},
        {"RENDERBUFFER_BINDING", NGL_RENDERBUFFER_BINDING},
        {"MAX_RENDERBUFFER_SIZE", NGL_MAX_RENDERBUFFER_SIZE},
        {"INVALID_FRAMEBUFFER_OPERATION", NGL_INVALID_FRAMEBUFFER_OPERATION},
        {"UNPACK_FLIP_Y_WEBGL", NGL_UNPACK_FLIP_Y_WEBGL},
        {"UNPACK_PREMULTIPLY_ALPHA_WEBGL", NGL_UNPACK_PREMULTIPLY_ALPHA_WEBGL},
        {"CONTEXT_LOST_WEBGL", NGL_CONTEXT_LOST_WEBGL},
        {"UNPACK_COLORSPACE_CONVERSION_WEBGL", NGL_UNPACK_COLORSPACE_CONVERSION_WEBGL},
        {"BROWSER_DEFAULT_WEBGL", NGL_BROWSER_DEFAULT_WEBGL},
        { nullptr, 0}
    };

    return constDoubles;
}
// clang-format on
// }}}

// {{{ WebGLResource Implementation
JSWebGLRenderingContext::~JSWebGLRenderingContext()
{
    /* The context of OpenGL is still there : its objects go with it */
    std::unordered_set<WebGLResource *> resources;

    resources.swap(m_Resources);

    for (WebGLResource *resource : resources) {
        resource->release();
    }
}

WebGLResource::~WebGLResource()
{
    this->release();
}

void WebGLResource::release()
{
    if (!m_WebGLCtx) {
        return;
    }

    m_WebGLCtx->m_Resources.erase(this);

    switch (m_Type) {
        case kProgram:
            GL_CALL(m_WebGLCtx, DeleteProgram(m_GlIdentifier));
            break;
        case kShader:
            GL_CALL(m_WebGLCtx, DeleteShader(m_GlIdentifier));
            break;
        case kTexture:
            GL_CALL(m_WebGLCtx, DeleteTextures(1, &m_GlIdentifier));
            break;
        case kBuffer:
            GL_CALL(m_WebGLCtx, DeleteBuffers(1, &m_GlIdentifier));
            break;
        case kVertexArray:
#ifndef NIDIUM_WEBGL_ANGLE
            GL_CALL(m_WebGLCtx, DeleteVertexArrays(1, &m_GlIdentifier));
#endif
            break;
        case kFramebuffer:
            GL_CALL(m_WebGLCtx, DeleteFramebuffers(1, &m_GlIdentifier));
            break;
        case kRenderbuffer:
            GL_CALL(m_WebGLCtx, DeleteRenderbuffers(1, &m_GlIdentifier));
            break;
        default:
            break;
    }

    m_WebGLCtx = nullptr;
}

void WebGLResource::bind()
{
    if (!m_WebGLCtx) return;

    JSUtils::SetSlot(m_WebGLCtx->getJSObject(), m_Type,
                       this->getJSObject());

    m_IsBound = true;
}

void WebGLResource::bindTo(GLenum target)
{
    if (!m_WebGLCtx) return;

    v8::Local<v8::Object> webglObj = m_WebGLCtx->getJSObject();
    v8::Local<v8::Value> slot = JSUtils::GetSlot(webglObj, m_Type);
    v8::Local<v8::Object> bindObject = JSUtils::ToObjectOrNull(slot);

    if (bindObject.IsEmpty()) {
        bindObject
            = JSUtils::NewObject(m_JSCx);
        JSUtils::SetSlot(webglObj, m_Type, bindObject);
    }

    v8::Local<v8::Value> val = this->getJSObject();

    char targetStr[16];
    snprintf(targetStr, 15, "%d", target);

    JSUtils::SetProperty(m_JSCx, bindObject, targetStr, val);

    m_IsBound = true;
    m_Target  = target;
}

void WebGLResource::unbind()
{
    if (!m_IsBound || !m_WebGLCtx) return;

    v8::Local<v8::Object> obj = m_WebGLCtx->getJSObject();

    if (m_Target != NGL_NONE) {
        WebGLResource::UnbindFrom(m_JSCx, obj, m_Type, m_Target);
    } else {
        WebGLResource::Unbind(obj, m_Type);
    }
}

void WebGLResource::Unbind(v8::Local<v8::Object> JSGLCtx, ResourceType type)
{
    JSUtils::SetSlot(JSGLCtx, type, v8::Null(v8::Isolate::GetCurrent()));
}

void WebGLResource::UnbindFrom(v8::Isolate *cx,
                               v8::Local<v8::Object> JSGLCtx,
                               ResourceType type,
                               GLenum target)
{
    char targetStr[11];
    snprintf(targetStr, 11, "%d", target);

    v8::Local<v8::Value> boundValue = JSUtils::GetSlot(JSGLCtx, type);
    if (boundValue->IsNullOrUndefined()) return;

    v8::Local<v8::Object> bound = JSUtils::ToObjectOrNull(boundValue);
    if (bound.IsEmpty()) return;

    JSUtils::SetProperty(cx, bound, targetStr, v8::Null(cx));
}
// }}}

// {{{ JSWebGLActiveInfo Implementation
v8::Local<v8::Object> JSWebGLActiveInfo::createObject(v8::Isolate *cx,
                                          GLint csize,
                                          GLenum ctype,
                                          const char *cname)
{
    v8::Local<v8::Object> obj = JSWebGLActiveInfo::CreateObject(cx, this);

    v8::Local<v8::Value> size;
    v8::Local<v8::Value> type;
    v8::Local<v8::Value> name;

    size = v8::Integer::New(cx, csize);
    type = v8::Number::New(cx, ctype);
    name = JSUtils::NewString(cx, cname);

    JSUtils::DefineProperty(cx, obj, "size", size,
                      JSPROP_READONLY | JSPROP_ENUMERATE | JSPROP_PERMANENT);
    JSUtils::DefineProperty(cx, obj, "type", type,
                      JSPROP_READONLY | JSPROP_ENUMERATE | JSPROP_PERMANENT);
    JSUtils::DefineProperty(cx, obj, "name", name,
                      JSPROP_READONLY | JSPROP_ENUMERATE | JSPROP_PERMANENT);
    return obj;
}
// }}}

// {{{ JSWebGLShader Implementation
void JSWebGLShader::setShaderSource(v8::Local<v8::String> str)
{
    this->freeShaderSource();
    JSAutoByteString source(this->getJSContext(), str);

    m_ShaderData.source = source.ptr() ? strdup(source.ptr()) : nullptr;
}

void JSWebGLShader::freeShaderSource()
{
    if (m_ShaderData.source) {
        free(const_cast<char *>(m_ShaderData.source));
        m_ShaderData.source = nullptr;
    }
}

JSWebGLShader::~JSWebGLShader()
{
    this->freeShaderSource();
}
// }}}

// {{{ WebGLRenderingContext Implementation
bool JSWebGLRenderingContext::JS_isContextLost()
{
    return false;
}

bool JSWebGLRenderingContext::JS_getExtension(v8::Isolate *cx, JSCallArgs &args)
{
    args.rval().setNull();

    return true;
}


void JSWebGLRenderingContext::JS_activeTexture(GLuint texture)
{
    GL_CALL(this, ActiveTexture(texture));
}

void JSWebGLRenderingContext::JS_attachShader(JSWebGLProgram &program, JSWebGLShader &shader)
{
    GL_CALL(this, AttachShader(program.id(), shader.id()));
}

void JSWebGLRenderingContext::JS_bindAttribLocation(v8::Isolate *cx, JSWebGLProgram &program, GLuint vertex, v8::Local<v8::String> name)
{
    JSAutoByteString cname(cx, name);

    GL_CALL(this, BindAttribLocation(program.id(), vertex,
                                     SHADER_MAPPED_NAME(cname.ptr()).c_str()));
}

void JSWebGLRenderingContext::JS_bindBuffer(v8::Isolate *cx, GLenum target, JSWebGLBuffer *buffer)
{
    if (buffer == nullptr) {
        v8::Local<v8::Object> thisobj = this->getJSObject();
        JSWebGLBuffer::UnbindFrom(cx, thisobj, WebGLResource::kBuffer, target);
        GL_CALL(this, BindBuffer(target, 0));

        return;
    }

    buffer->bindTo(target);

    GL_CALL(this, BindBuffer(target, buffer->id()));
}

void JSWebGLRenderingContext::JS_bindFramebuffer(v8::Isolate *cx, GLenum target, JSWebGLFramebuffer *buffer)
{
    if (buffer == nullptr) {
        /*
           Bind to the default framebuffer
       */
        v8::Local<v8::Object> thisobj = this->getJSObject();
        uint32_t fbo = this->getFrameBufferID();
        GL_CALL(this, BindFramebuffer(target, fbo));

        JSWebGLFramebuffer::UnbindFrom(cx, thisobj, WebGLResource::kFramebuffer,
                                       target);

        if (target != GL_READ_FRAMEBUFFER) {
            this->setDrawsInFramebuffer(false);
        }

        return;
    }

    buffer->bindTo(target);

    GL_CALL(this, BindFramebuffer(target, buffer->id()));

    if (target != GL_READ_FRAMEBUFFER) {
        this->setDrawsInFramebuffer(true);
    }
}

void JSWebGLRenderingContext::JS_bindRenderbuffer(v8::Isolate *cx, GLenum target, JSWebGLRenderbuffer *buffer)
{
    if (buffer == nullptr) {
        v8::Local<v8::Object> thisobj = this->getJSObject();
        GL_CALL(this, BindRenderbuffer(target, 0));
        JSWebGLRenderbuffer::UnbindFrom(cx, thisobj,
                                        WebGLResource::kRenderbuffer, target);
        return;
    }

    buffer->bindTo(target);

    GL_CALL(this, BindRenderbuffer(target, buffer->id()));
}

void JSWebGLRenderingContext::JS_bindTexture(v8::Isolate *cx, GLenum target, JSWebGLTexture *texture)
{
    if (!texture) {
        v8::Local<v8::Object> thisobj = this->getJSObject();
        GL_CALL(this, BindTexture(target, 0));
        JSWebGLTexture::UnbindFrom(cx, thisobj, WebGLResource::kTexture,
                                   target);
        return;
    }

    texture->bindTo(target);

    GL_CALL(this, BindTexture(target, texture->id()));
}

void JSWebGLRenderingContext::JS_copyTexImage2D(GLenum target, GLint level, GLenum internalFormat, GLint x, GLint y, GLsizei width, GLsizei height, GLint border)
{
    /*
        GL_CALL(this, CopyTexImage2D(target, level, internalFormat,
            x, y, width, height, border));
    */
}

void JSWebGLRenderingContext::JS_copyTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint x, GLint y, GLsizei width, GLsizei height)
{
    GL_CALL(this, CopyTexSubImage2D(target, level, xoffset, yoffset, x, y,
                                    width, height));
}

void JSWebGLRenderingContext::JS_blendEquation(GLuint mode)
{
    GL_CALL(this, BlendEquation(mode));
}

void JSWebGLRenderingContext::JS_blendEquationSeparate(GLuint modeRGB, GLenum modeAlpha)
{
    GL_CALL(this, BlendEquationSeparate(modeRGB, modeAlpha));
}

void JSWebGLRenderingContext::JS_blendFunc(GLenum sfactor, GLuint dfactor)
{
    GL_CALL(this, BlendFunc(sfactor, dfactor));
}

void JSWebGLRenderingContext::JS_blendFuncSeparate(GLuint srcRGB, GLuint dstRGB, GLenum srcAlpha, GLenum dstAlpha)
{
    GL_CALL(this, BlendFuncSeparate(srcRGB, dstRGB, srcAlpha, dstAlpha));
}


bool JSWebGLRenderingContext::JS_bufferData(v8::Isolate *cx, JSCallArgs &args)
{
    GLenum target;
    GLenum usage;

    v8::Local<v8::Object> array;
    if (!ConvertArgs(cx, args, 3, &target, &array, &usage)) {
        return false;
    }

    if (array.IsEmpty() || !array->IsTypedArray()) {
        JSUtils::ReportError(cx, "Invalid argument");
        return false;
    }

    GL_CALL(this, BufferData(target,
                        array.As<v8::ArrayBufferView>()->ByteLength(),
                        static_cast<uint8_t *>(JSUtils::ViewData(array)), usage));

    return true;
}

bool JSWebGLRenderingContext::JS_bufferSubData(v8::Isolate *cx,
                                               JSCallArgs &args)
{
    GLenum target;
    GLint offset;

    v8::Local<v8::Object> array;
    if (!ConvertArgs(cx, args, 3, &target, &offset, &array)) {
        return false;
    }

    if (array.IsEmpty() || !array->IsTypedArray()
        || !array->IsArrayBufferView()) {

        JSUtils::ReportError(cx, "Invalid argument");
        return false;
    }

    GL_CALL(this, BufferSubData(target, offset,
                            array.As<v8::ArrayBufferView>()->ByteLength(),
                            static_cast<uint8_t *>(JSUtils::ViewData(array))));

    return true;
}

void JSWebGLRenderingContext::JS_clear(GLbitfield bits)
{
    GL_CALL(this, Clear(bits | GL_DEPTH_BUFFER_BIT));
}

void JSWebGLRenderingContext::JS_clearColor(double r, double g, double b, double a)
{
    GL_CALL(this, ClearColor(r, g, b, a));
}

void JSWebGLRenderingContext::JS_clearDepth(double clampd)
{
#ifdef NIDIUM_WEBGL_ANGLE
    GL_CALL(this, ClearDepthf(clampd));
#else
    GL_CALL(this, ClearDepth(clampd));
#endif
}

void JSWebGLRenderingContext::JS_clearStencil(GLint s)
{
    GL_CALL(this, ClearStencil(s));
}

void JSWebGLRenderingContext::JS_colorMask(std::optional<bool> red, std::optional<bool> green, std::optional<bool> blue, std::optional<bool> alpha)
{
    /* What isn't given is written */
    GL_CALL(this, ColorMask(red.value_or(true) ? GL_TRUE : GL_FALSE,
                            green.value_or(true) ? GL_TRUE : GL_FALSE,
                            blue.value_or(true) ? GL_TRUE : GL_FALSE,
                            alpha.value_or(true) ? GL_TRUE : GL_FALSE));
}

bool JSWebGLRenderingContext::JS_compileShader(v8::Isolate *cx,
                                               JSCallArgs &args)
{
    JSWebGLShader *webglShader;
    const char *shaderStr;
    GLint shaderLen;
    GLenum err;

    v8::Local<v8::Object> shader;
    if (!ConvertArgs(cx, args, 1, &shader)) {
        return false;
    }

    webglShader = JSWebGLShader::GetInstance(shader);
    if (!webglShader) {
        JSUtils::ReportError(cx, "Invalid argument");
        return false;
    }

#ifdef NIDIUM_WEBGL_ANGLE
    /* ANGLE translates it, the errors are in the log of the shader */
    if (!webglShader->getShaderSource()) {
        JSUtils::ReportError(cx, "The shader has no source");
        return false;
    }

    shaderStr = strdup(webglShader->getShaderSource());
#else
    if (!(shaderStr = CanvasContext::ProcessShader(
              webglShader->getShaderSource(), webglShader->getShaderType()))) {
        JSUtils::ReportError(cx, "Failed to process the shader");
        return false;
    }
#endif

    shaderLen = strlen(shaderStr);

    GL_CALL(this, ShaderSource(webglShader->id(), 1, &shaderStr, &shaderLen));
    GL_CALL_RET(this, GetError(), err);
    if (err != 0) {
        JSUtils::ReportError(cx, "Failed to source the shader glError = %d", err);
        return false;
    }

    GL_CALL(this, CompileShader(webglShader->id()));

    webglShader->freeShaderSource();
    free((char *)shaderStr);

    return true;
}

bool JSWebGLRenderingContext::JS_createBuffer(v8::Isolate *cx, JSCallArgs &args)
{
    GLuint buffer;

    GL_CALL(this, GenBuffers(1, &buffer));

    JSWebGLBuffer *webglBuffer = new JSWebGLBuffer(buffer, this);
    v8::Local<v8::Object> ret = JSWebGLBuffer::CreateObject(cx, webglBuffer);

    args.rval().setObjectOrNull(ret);

    return true;
}

bool JSWebGLRenderingContext::JS_createFramebuffer(v8::Isolate *cx,
                                                   JSCallArgs &args)
{
    GLuint buffer;

    GL_CALL(this, GenFramebuffers(1, &buffer));

    JSWebGLFramebuffer *webglBuffer = new JSWebGLFramebuffer(buffer, this);
    v8::Local<v8::Object> ret = JSWebGLFramebuffer::CreateObject(cx, webglBuffer);

    args.rval().setObjectOrNull(ret);

    return true;
}

bool JSWebGLRenderingContext::JS_createRenderbuffer(v8::Isolate *cx,
                                                    JSCallArgs &args)
{
    GLuint buffer;

    GL_CALL(this, GenRenderbuffers(1, &buffer));

    JSWebGLRenderbuffer *webglBuffer = new JSWebGLRenderbuffer(buffer, this);
    v8::Local<v8::Object> ret = JSWebGLRenderbuffer::CreateObject(cx, webglBuffer);

    args.rval().setObjectOrNull(ret);

    return true;
}

bool JSWebGLRenderingContext::JS_createProgram(v8::Isolate *cx,
                                               JSCallArgs &args)
{
    GLuint program;

    GL_CALL_RET(this, CreateProgram(), program);

    JSWebGLProgram *webglProgram = new JSWebGLProgram(program, this);
    v8::Local<v8::Object> ret = JSWebGLProgram::CreateObject(cx, webglProgram);

    args.rval().setObjectOrNull(ret);

    return true;
}

bool JSWebGLRenderingContext::JS_createShader(v8::Isolate *cx, JSCallArgs &args)
{
    GLenum type;
    GLuint cshader;

    if (!ConvertArgs(cx, args, 1, &type)) {
        return false;
    }

    if (type != NGL_VERTEX_SHADER && type != NGL_FRAGMENT_SHADER) {
        JSUtils::ReportError(cx, "Invalid shader type");
        return false;
    }

    GL_CALL_RET(this, CreateShader(type), cshader);

    JSWebGLShader *webglShader = new JSWebGLShader(type, cshader, this);
    v8::Local<v8::Object> ret = JSWebGLShader::CreateObject(cx, webglShader);

    args.rval().setObjectOrNull(ret);

    return true;
}

bool JSWebGLRenderingContext::JS_createTexture(v8::Isolate *cx,
                                               JSCallArgs &args)
{
    GLuint texture;

    GL_CALL(this, GenTextures(1, &texture));

    JSWebGLTexture *webglTexture = new JSWebGLTexture(texture, this);
    v8::Local<v8::Object> ret = JSWebGLTexture::CreateObject(cx, webglTexture);

    args.rval().setObjectOrNull(ret);

    return true;
}

void JSWebGLRenderingContext::JS_cullFace(GLuint mode)
{
    GL_CALL(this, CullFace(mode));
}

NGL_JS_FN_DELETE_X(deleteBuffer, Buffer)
NGL_JS_FN_DELETE_X(deleteFramebuffer, Framebuffer)
NGL_JS_FN_DELETE_X(deleteProgram, Program)
NGL_JS_FN_DELETE_X(deleteRenderbuffer, Renderbuffer)
NGL_JS_FN_DELETE_X(deleteTexture, Texture)
NGL_JS_FN_DELETE_X(deleteShader, Shader)

void JSWebGLRenderingContext::JS_depthFunc(GLenum func)
{
    GL_CALL(this, DepthFunc((GLenum)func));
}

void JSWebGLRenderingContext::JS_depthMask(bool flag)
{
    GL_CALL(this, DepthMask((GLboolean)flag));
}

bool JSWebGLRenderingContext::JS_depthRange(v8::Isolate *cx, JSCallArgs &args)
{
    double zNear;
    double zFar;

    if (!ConvertArgs(cx, args, 2, &zNear, &zFar)) {
        return false;
    }

    JSUtils::ReportError(cx, "not implemented");
    return false;

    // GL_CALL(this, DepthRange(zNear, zFar));

    return true;
}

void JSWebGLRenderingContext::JS_detachShader(v8::Local<v8::Object> program, v8::Local<v8::Object> shader)
{
    // FIXME : Should we free the c++ object ?
    // FIXME : glDetachShader not implemented in skia
    // GL_CALL(this, DetachShader(program.id(), shader.id()));
}

void JSWebGLRenderingContext::JS_disable(GLenum cap)
{
    GL_CALL(this, Disable(cap));
}

void JSWebGLRenderingContext::JS_disableVertexAttribArray(GLuint attr)
{
    GL_CALL(this, DisableVertexAttribArray(attr));
}

void JSWebGLRenderingContext::JS_drawArrays(GLenum mode, GLint first, GLsizei count)
{
    GL_CALL(this, DrawArrays(mode, first, count));
}

bool JSWebGLRenderingContext::JS_drawElements(v8::Isolate *cx, JSCallArgs &args)
{
    GLenum mode;
    GLsizei count;
    GLenum type;
    GLint offset;

    if (!ConvertArgs(cx, args, 4, &mode, &count, &type, &offset)) {
        return false;
    }

    if (offset + count < offset || offset + count < count) {
        JSUtils::ReportError(cx, "Overflow in drawElements");
        return false;
    }

    GL_CALL(this, DrawElements(mode, count, type, (void *)(intptr_t)offset));

    return true;
}

void JSWebGLRenderingContext::JS_enable(GLuint bits)
{
    GL_CALL(this, Enable(bits));
}

void JSWebGLRenderingContext::JS_enableVertexAttribArray(GLuint attr)
{
    GL_CALL(this, EnableVertexAttribArray(attr));
}

void JSWebGLRenderingContext::JS_finish()
{
    GL_CALL(this, Finish());
}

void JSWebGLRenderingContext::JS_flush()
{
    GL_CALL(this, Flush());
}

v8::Local<v8::Object> JSWebGLRenderingContext::JS_getUniformLocation(v8::Isolate *cx, JSWebGLProgram &program, v8::Local<v8::String> name)
{
    GLint location;
    JSAutoByteString cname(cx, name);

    GL_CALL_RET(this, GetUniformLocation(program.id(),
                                         SHADER_MAPPED_NAME(cname.ptr()).c_str()), location);

    if (location < 0) {
        return {};
    }

    return JSWebGLUniformLocation::CreateObject(
        cx, new JSWebGLUniformLocation(location));
}

bool JSWebGLRenderingContext::JS_getShaderPrecisionFormat(v8::Isolate *cx,
                                                          JSCallArgs &args)
{
#define SET_PROP(prop, val) JSUtils::SetProperty(cx, obj, prop, val)
    GLenum shaderType, precisionType;
    GLint crange[2];
    GLint cprecision;

    if (!ConvertArgs(cx, args, 2, &shaderType, &precisionType)) {
        return false;
    }

    v8::Local<v8::Object> obj = JSWebGLShaderPrecisionFormat::CreateObject(
                                 cx, new JSWebGLShaderPrecisionFormat());

    // Since getShaderPrecisionFormat is not available everywhere...
    // (Taken from mozilla GLContext.h)
    crange[0]  = 24;
    crange[1]  = 24;
    cprecision = 0;
    switch (precisionType) {
        case NGL_LOW_FLOAT:
        case NGL_MEDIUM_FLOAT:
        case NGL_HIGH_FLOAT:
            // Assume IEEE 754 precision
            crange[0]  = 127;
            crange[1]  = 127;
            cprecision = 23;
            break;
        case NGL_LOW_INT:
        case NGL_MEDIUM_INT:
        case NGL_HIGH_INT:
            // Some (most) hardware only supports single-precision
            // floating-point
            // numbers,
            // which can accurately represent integers up to +/-16777216
            crange[0]  = 24;
            crange[1]  = 24;
            cprecision = 0;
            break;
        default:
            JSUtils::ReportError(cx, "Invalid precision specified");
            return false;
    }

    v8::Local<v8::Value> rangeMin = v8::Integer::New(cx, crange[0]);
    v8::Local<v8::Value> rangeMax = v8::Integer::New(cx, crange[1]);
    v8::Local<v8::Value> precision = v8::Integer::New(cx, cprecision);

    SET_PROP("rangeMin", rangeMin);
    SET_PROP("rangeMax", rangeMax);
    SET_PROP("precision", precision);

    args.rval().setObjectOrNull(obj);

    return true;
#undef SET_PROP
}

void JSWebGLRenderingContext::JS_framebufferRenderbuffer(GLenum target, GLenum attachement, GLenum renderbuffertarget, JSWebGLRenderbuffer &renderbuffer)
{
    GL_CALL(this,
            FramebufferRenderbuffer(target, attachement, renderbuffertarget,
                                    renderbuffer.id()));
}

bool JSWebGLRenderingContext::JS_framebufferTexture2D(v8::Isolate *cx,
                                                      JSCallArgs &args)
{
    GLenum target, attachement, textarget;
    GLint level;
    JSWebGLTexture *webglTexture;

    v8::Local<v8::Object> texture;
    if (!ConvertArgs(cx, args, 5, &target, &attachement, &textarget, &texture, &level)) {
        return false;
    }

    webglTexture = JSWebGLTexture::GetInstance(texture);
    if (!webglTexture) {
        JSUtils::ReportError(cx, "Invalid argument");
        return false;
    }

    GL_CALL(this, FramebufferTexture2D(target, attachement, textarget,
                                       webglTexture->id(), level));

    GLenum status;
    GL_CALL_RET(this, CheckFramebufferStatus(GL_FRAMEBUFFER), status);

    switch (status) {
        case GL_FRAMEBUFFER_COMPLETE:
            break;
        case GL_FRAMEBUFFER_UNSUPPORTED:
            JSUtils::ReportError(cx, "FBO unsupported");
            return false;
        default:
            JSUtils::ReportError(cx, "FBO fatal error wat %d\n", status);
            return false;
    }

    return true;
}

void JSWebGLRenderingContext::JS_frontFace(GLuint mode)
{
    GL_CALL(this, FrontFace(mode));
}

void JSWebGLRenderingContext::JS_generateMipmap(GLenum target)
{
    GL_CALL(this, GenerateMipmap(target));
}

bool JSWebGLRenderingContext::JS_getActiveAttrib(v8::Isolate *cx,
                                                 JSCallArgs &args)
{
    JSWebGLProgram *webglProgram;
    char name[2048];
    unsigned int type = 0;
    unsigned int index;
    int size = 0;

    v8::Local<v8::Object> program;
    if (!ConvertArgs(cx, args, 2, &program, &index)) {
        return false;
    }

    webglProgram = JSWebGLProgram::GetInstance(program);
    if (!webglProgram) {
        JSUtils::ReportError(cx, "Invalid argument");
        return false;
    }

    int err = 0;
    int len;

    name[0] = '\0';

    // Drops the previous errors
    GL_CALL_RET(this, GetError(), err);

    GL_CALL(this, GetActiveAttrib(webglProgram->id(), index, 2048, &len, &size, &type,
                                  name));

    GL_CALL_RET(this, GetError(), err);
    if (err != 0) {
        args.rval().setNull();
        return true;
    }


    JSWebGLActiveInfo *webglActiveInfo = new JSWebGLActiveInfo();
    v8::Local<v8::Object> obj = webglActiveInfo->createObject(cx, size, type,
                             SHADER_ORIGINAL_NAME(name).c_str());

    args.rval().setObjectOrNull(obj);

    return true;
}

bool JSWebGLRenderingContext::JS_getActiveUniform(v8::Isolate *cx,
                                                  JSCallArgs &args)
{
    JSWebGLProgram *webglProgram;
    GLuint index;

    char name[2048];
    GLsizei length;
    GLint size;
    GLenum type;

    v8::Local<v8::Object> program;
    if (!ConvertArgs(cx, args, 2, &program, &index)) {
        return false;
    }

    webglProgram = JSWebGLProgram::GetInstance(program);

    int err = 0;

    name[0] = '\0';

    // Drops the previous errors
    GL_CALL_RET(this, GetError(), err);

    GL_CALL(this, GetActiveUniform(webglProgram->id(), index, 2048, &length, &size,
                                   &type, name));
    GL_CALL_RET(this, GetError(), err);
    if (err != 0) {
        args.rval().setNull();
        return true;
    }

    JSWebGLActiveInfo *webglActiveInfo = new JSWebGLActiveInfo();
    v8::Local<v8::Object> obj = webglActiveInfo->createObject(cx, size, type,
                             SHADER_ORIGINAL_NAME(name).c_str());

    args.rval().setObjectOrNull(obj);

    return true;
}

int32_t JSWebGLRenderingContext::JS_getAttribLocation(v8::Isolate *cx, JSWebGLProgram &program, v8::Local<v8::String> attr)
{
    GLint location;
    JSAutoByteString cattr(cx, attr);

    GL_CALL_RET(this, GetAttribLocation(program.id(),
                                        SHADER_MAPPED_NAME(cattr.ptr()).c_str()), location);

    return location;
}

bool JSWebGLRenderingContext::JS_getParameter(v8::Isolate *cx, JSCallArgs &args)
{
    GLenum name;
    v8::Local<v8::Value> value;

    if (!ConvertArgs(cx, args, 1, &name)) {
        return false;
    }

    switch (name) {
        // String
        case NGL_VENDOR:
        case NGL_RENDERER:
        case NGL_VERSION:
        case NGL_SHADING_LANGUAGE_VERSION: {
            const GLubyte *cstr;
            GL_CALL_RET(this, GetString(name), cstr);
            v8::Local<v8::String> str = JSUtils::NewString(cx, (const char *)cstr);
            value = str;

            break;
        }
        case NGL_CULL_FACE_MODE:
        case NGL_FRONT_FACE:
        case NGL_ACTIVE_TEXTURE:
        case NGL_STENCIL_FUNC:
        case NGL_STENCIL_FAIL:
        case NGL_STENCIL_PASS_DEPTH_FAIL:
        case NGL_STENCIL_PASS_DEPTH_PASS:
        case NGL_STENCIL_BACK_FUNC:
        case NGL_STENCIL_BACK_FAIL:
        case NGL_STENCIL_BACK_PASS_DEPTH_FAIL:
        case NGL_STENCIL_BACK_PASS_DEPTH_PASS:
        case NGL_DEPTH_FUNC:
        case NGL_BLEND_SRC_RGB:
        case NGL_BLEND_SRC_ALPHA:
        case NGL_BLEND_DST_RGB:
        case NGL_BLEND_DST_ALPHA:
        case NGL_BLEND_EQUATION_RGB:
        case NGL_BLEND_EQUATION_ALPHA:
        case NGL_GENERATE_MIPMAP_HINT: {
            GLint i = 0;
            GL_CALL(this, GetIntegerv(name, &i));
            value = v8::Number::New(cx, uint32_t(i));
            break;
        }
        // Not available in the core profile, see Canvas3DContext::createFBO()
        case NGL_RED_BITS:
        case NGL_GREEN_BITS:
        case NGL_BLUE_BITS:
        case NGL_ALPHA_BITS:
        case NGL_STENCIL_BITS:
            value = v8::Integer::New(cx, 8);
            break;
        case NGL_DEPTH_BITS:
            value = v8::Integer::New(cx, 24);
            break;

#ifndef NIDIUM_WEBGL_ANGLE
        // The limits given to the shader translator (ANGLE has them, as GLES does)
        case NGL_MAX_VERTEX_UNIFORM_VECTORS:
        case NGL_MAX_FRAGMENT_UNIFORM_VECTORS:
        case NGL_MAX_VARYING_VECTORS: {
            const ShBuiltInResources *resources
                = Frontend::Context::GetObject<Frontend::Context>(cx)->getShaderResources();

            value = v8::Integer::New(cx, name == NGL_MAX_VERTEX_UNIFORM_VECTORS
                               ? resources->MaxVertexUniformVectors
                               : name == NGL_MAX_FRAGMENT_UNIFORM_VECTORS
                                     ? resources->MaxFragmentUniformVectors
                                     : resources->MaxVaryingVectors);
            break;
        }
#endif

        // int
#ifdef NIDIUM_WEBGL_ANGLE
        case NGL_MAX_VERTEX_UNIFORM_VECTORS:
        case NGL_MAX_FRAGMENT_UNIFORM_VECTORS:
        case NGL_MAX_VARYING_VECTORS:
#endif
        case NGL_STENCIL_CLEAR_VALUE:
        case NGL_STENCIL_REF:
        case NGL_STENCIL_BACK_REF:
        case NGL_UNPACK_ALIGNMENT:
        case NGL_PACK_ALIGNMENT:
        case NGL_SUBPIXEL_BITS:
        case NGL_MAX_TEXTURE_SIZE:
        case NGL_MAX_CUBE_MAP_TEXTURE_SIZE:
        case NGL_SAMPLE_BUFFERS:
        case NGL_SAMPLES:
        case NGL_MAX_VERTEX_ATTRIBS:
        case NGL_MAX_COMBINED_TEXTURE_IMAGE_UNITS:
        case NGL_MAX_VERTEX_TEXTURE_IMAGE_UNITS:
        case NGL_MAX_TEXTURE_IMAGE_UNITS:
        case NGL_MAX_RENDERBUFFER_SIZE:
            // case NGL_NUM_COMPRESSED_TEXTURE_FORMATS:
            {
                GLint i = 0;
                GL_CALL(this, GetIntegerv(name, &i));
                value = v8::Integer::New(cx, i);
                break;
            }
        case NGL_COMPRESSED_TEXTURE_FORMATS: {
            GLint length;
            GLint *textures;
            uint32_t *data;

            GL_CALL(this,
                    GetIntegerv(GL_NUM_COMPRESSED_TEXTURE_FORMATS, &length));
            v8::Local<v8::Object> obj = v8::Uint32Array::New(v8::ArrayBuffer::New(cx, (length) * 4), 0, length);
            textures = (GLint *)malloc(sizeof(GLint) * length);

            if (obj.IsEmpty() || !textures) {
                if (textures != NULL) {
                    free(textures);
                }
                JSUtils::ReportOutOfMemory(cx);
                return false;
            }

            GL_CALL(this, GetIntegerv(GL_COMPRESSED_TEXTURE_FORMATS, textures));

            {
                data = static_cast<uint32_t *>(JSUtils::ViewData(obj));
            }
            memcpy(data, textures, length * sizeof(GLint));
            free(textures);

            value = JSUtils::ObjectOrNullValue(cx, obj);
            break;
        }

        // unsigned int
        case NGL_STENCIL_BACK_VALUE_MASK:
        case NGL_STENCIL_BACK_WRITEMASK:
        case NGL_STENCIL_VALUE_MASK:
        case NGL_STENCIL_WRITEMASK: {
            GLint i = 0; // the GL api (glGetIntegerv) only does signed ints
            GL_CALL(this, GetIntegerv(name, &i));
            GLuint i_unsigned(i); // this is where -1 becomes 2^32-1
            double i_double(
                i_unsigned); // pass as FP value to allow large values
                             // such as 2^32-1.
            value = v8::Number::New(cx, i_double);
            break;
        }

// float
        case NGL_DEPTH_CLEAR_VALUE:
        case NGL_LINE_WIDTH:
        case NGL_POLYGON_OFFSET_FACTOR:
        case NGL_POLYGON_OFFSET_UNITS:
        case NGL_SAMPLE_COVERAGE_VALUE: {
            GLfloat f = 0.f;
            GL_CALL(this, GetFloatv(name, &f));
            value = v8::Number::New(cx, f);
            break;
        }

        // bool
        case NGL_BLEND:
        case NGL_DEPTH_TEST:
        case NGL_STENCIL_TEST:
        case NGL_CULL_FACE:
        case NGL_DITHER:
        case NGL_POLYGON_OFFSET_FILL:
        case NGL_SCISSOR_TEST:
        case NGL_SAMPLE_COVERAGE_INVERT:
        case NGL_DEPTH_WRITEMASK: {
            GLboolean b = 0;
            GL_CALL(this, GetBooleanv(name, &b));
            value = v8::Boolean::New(cx, b);
            break;
        }

        // bool, WebGL-specific
        case NGL_UNPACK_FLIP_Y_WEBGL:
            value = v8::Boolean::New(cx, this->hasFlag(Canvas3DContext::kUNPACK_FLIP_Y_WEBGL_Flag));
            break;
        case NGL_UNPACK_PREMULTIPLY_ALPHA_WEBGL:
            value = v8::Boolean::New(cx, this->hasFlag(
                Canvas3DContext::kUNPACK_PREMULTIPLY_ALPHA_WEBGL_Flag));
            break;

        // uint, WebGL-specific
        case NGL_UNPACK_COLORSPACE_CONVERSION_WEBGL:
            value = v8::Integer::New(cx, GL_NONE);
            break;

        // Complex values
        case NGL_DEPTH_RANGE:              // 2 floats
        case NGL_ALIASED_POINT_SIZE_RANGE: // 2 floats
        case NGL_ALIASED_LINE_WIDTH_RANGE: // 2 floats
        {
            GLfloat fv[2] = { 0 };
            v8::Local<v8::Object> obj = v8::Float32Array::New(v8::ArrayBuffer::New(cx, (2) * 4), 0, 2);
            float *data;

            if (obj.IsEmpty()) {
                JSUtils::ReportOutOfMemory(cx);
                return false;
            }

#ifdef NIDIUM_WEBGL_ANGLE
            GL_CALL(this, GetFloatv(name, fv));
#else
            // It has another name in the core profile
            GL_CALL(this, GetFloatv(name == NGL_ALIASED_POINT_SIZE_RANGE
                                        ? GL_POINT_SIZE_RANGE
                                        : name, fv));
#endif

            {
                data = static_cast<float *>(JSUtils::ViewData(obj));
            }
            memcpy(data, fv, 2 * sizeof(float));
            value = JSUtils::ObjectOrNullValue(cx, obj);
            break;
        }

        case NGL_COLOR_CLEAR_VALUE: // 4 floats
        case NGL_BLEND_COLOR:       // 4 floats
        {
            GLfloat fv[4] = { 0 };
            v8::Local<v8::Object> obj = v8::Float32Array::New(v8::ArrayBuffer::New(cx, (4) * 4), 0, 4);
            float *data;

            if (obj.IsEmpty()) {
                JSUtils::ReportOutOfMemory(cx);
                return false;
            }

            GL_CALL(this, GetFloatv(name, fv));

            {
                data = static_cast<float *>(JSUtils::ViewData(obj));
            }
            memcpy(data, fv, 4 * sizeof(GLfloat));
            value = JSUtils::ObjectOrNullValue(cx, obj);
            break;
        }

        case NGL_MAX_VIEWPORT_DIMS: // 2 ints
        {
            GLint iv[2] = { 0 };
            v8::Local<v8::Object> obj = v8::Int32Array::New(v8::ArrayBuffer::New(cx, (2) * 4), 0, 2);
            int32_t *data;

            if (obj.IsEmpty()) {
                JSUtils::ReportOutOfMemory(cx);
                return false;
            }

            GL_CALL(this, GetIntegerv(name, iv));

            {
                data = static_cast<int32_t *>(JSUtils::ViewData(obj));
            }
            memcpy(data, iv, 2 * sizeof(GLint));
            value = JSUtils::ObjectOrNullValue(cx, obj);
            break;
        }

        case NGL_SCISSOR_BOX: // 4 ints
        case NGL_VIEWPORT:    // 4 ints
        {
            GLint iv[4] = { 0 };
            v8::Local<v8::Object> obj = v8::Int32Array::New(v8::ArrayBuffer::New(cx, (4) * 4), 0, 4);
            int32_t *data;

            if (obj.IsEmpty()) {
                JSUtils::ReportOutOfMemory(cx);
                return false;
            }

            GL_CALL(this, GetIntegerv(name, iv));
            {
                data = static_cast<int32_t *>(JSUtils::ViewData(obj));
            }
            memcpy(data, iv, 4 * sizeof(GLint));
            value = JSUtils::ObjectOrNullValue(cx, obj);
            break;
        }

        case NGL_COLOR_WRITEMASK: // 4 bools
        {
            GLboolean gl_bv[4] = { 0 };

            GL_CALL(this, GetBooleanv(name, gl_bv));
            v8::Local<v8::Object> obj = JSUtils::NewArray(cx, 4);
            if (obj.IsEmpty()) {
                JSUtils::ReportOutOfMemory(cx);
                return false;
            }
            size_t i;
            for (i = 0; i < 4; i++) {
                v8::Local<v8::Value> bVal = v8::Boolean::New(cx, (bool)gl_bv[i]);
                JSUtils::SetElement(cx, obj, static_cast<uint32_t>(i), bVal);
            }
            value = JSUtils::ObjectOrNullValue(cx, obj);
            break;
        }

        // TODO
        case NGL_ARRAY_BUFFER_BINDING:
        case NGL_ELEMENT_ARRAY_BUFFER_BINDING:
        case NGL_RENDERBUFFER_BINDING:
        case NGL_FRAMEBUFFER_BINDING:
        case NGL_CURRENT_PROGRAM:
        case NGL_TEXTURE_BINDING_2D:
        case NGL_TEXTURE_BINDING_CUBE_MAP:
            value = v8::Null(cx);
            break;

        default:
            JSUtils::ReportError(cx, "getParameter invalue value");
            return false;
    }

    args.rval().set(value);

    return true;
}

v8::Local<v8::Value> JSWebGLRenderingContext::JS_getProgramParameter(JSWebGLProgram &program, GLenum param)
{
    GLint status;

    GL_CALL(this, GetProgramiv(program.id(), param, &status));

    switch (param) {
        case GL_DELETE_STATUS:
        case GL_LINK_STATUS:
        case GL_VALIDATE_STATUS:
            return v8::Boolean::New(m_Cx, (bool)(GLboolean)status);
        default:
            return v8::Integer::New(m_Cx, status);
    }
}

v8::Local<v8::String> JSWebGLRenderingContext::JS_getProgramInfoLog(v8::Isolate *cx, JSWebGLProgram &program)
{
    GLsizei max;
    GLsizei length;
    GLchar *clog;

    GL_CALL(this, GetProgramiv(program.id(), GL_INFO_LOG_LENGTH, &max));

    clog = (GLchar *)malloc(max);
    GL_CALL(this, GetProgramInfoLog(program.id(), max, &length, clog));
    v8::Local<v8::String> log = JSUtils::NewStringLatin1(cx, clog, length);
    free(clog);

    return log;
}

int32_t JSWebGLRenderingContext::JS_getShaderParameter(JSWebGLShader &shader, GLenum pname)
{
    GLint param;

    GL_CALL(this, GetShaderiv(shader.id(), pname, &param));

    return param;
}

v8::Local<v8::String> JSWebGLRenderingContext::JS_getShaderInfoLog(v8::Isolate *cx, JSWebGLShader &shader)
{
    GLsizei length;
    GLsizei max;
    GLchar *clog;

    GL_CALL(this, GetShaderiv(shader.id(), GL_INFO_LOG_LENGTH, &max));

    clog = (GLchar *)malloc(max);
    GL_CALL(this, GetShaderInfoLog(shader.id(), max, &length, clog));
    v8::Local<v8::String> log = JSUtils::NewStringLatin1(cx, clog, length);
    free(clog);

    return log;
}

void JSWebGLRenderingContext::JS_lineWidth(double width)
{
    /* Wide lines don't exist in the core profile, and are optional in WebGL */
    GL_CALL(this, LineWidth(width > 1 ? 1.f : (GLfloat)width));
}

void JSWebGLRenderingContext::JS_linkProgram(JSWebGLProgram &program)
{
    GL_CALL(this, LinkProgram(program.id()));
}

bool JSWebGLRenderingContext::JS_pixelStorei(v8::Isolate *cx, JSCallArgs &args)
{
    GLuint param;
    GLint value;

    if (!ConvertArgs(cx, args, 2, &param, &value)) {
        return false;
    }

    switch (param) {
        case NGL_UNPACK_FLIP_Y_WEBGL: {
            if (value) {
                this->addFlag(Canvas3DContext::kUNPACK_FLIP_Y_WEBGL_Flag);
            } else {
                this->removeFlag(Canvas3DContext::kUNPACK_FLIP_Y_WEBGL_Flag);
            }
            break;
        }
        case NGL_UNPACK_PREMULTIPLY_ALPHA_WEBGL: {
            if (value) {
                this->addFlag(
                    Canvas3DContext::kUNPACK_PREMULTIPLY_ALPHA_WEBGL_Flag);
            } else {
                this->removeFlag(
                    Canvas3DContext::kUNPACK_PREMULTIPLY_ALPHA_WEBGL_Flag);
            }
            break;
        }
        case NGL_UNPACK_COLORSPACE_CONVERSION_WEBGL:
            JSUtils::ReportError(cx, "Not implemented");
            return false;
            break;
        default:
            GL_CALL(this, PixelStorei(param, value));
            break;
    }

    return true;
}

void JSWebGLRenderingContext::JS_renderbufferStorage(GLenum target, GLenum internalFormat, GLsizei width, GLsizei height)
{
    GL_CALL(this, RenderbufferStorage(target, internalFormat, width, height));
}

void JSWebGLRenderingContext::JS_scissor(GLint x, GLint y, GLsizei width, GLsizei height)
{
    GL_CALL(this, Scissor(x, y, width, height));
}

void JSWebGLRenderingContext::JS_shaderSource(JSWebGLShader &shader, v8::Local<v8::String> source)
{
    shader.setShaderSource(source);
}

#ifndef NIDIUM_WEBGL_ANGLE
/*
    Textures with only a luminance and/or an alpha channel don't exist in the core
    profile. Store them in the red & green channels, and let the GPU read them from there.
*/
static void ConvertTextureFormat(GLenum format,
                                 GLint *internalFormat,
                                 GLenum *uploadFormat,
                                 GLint swizzle[4])
{
    static const struct
    {
        GLenum format;
        GLint internalFormat;
        GLenum uploadFormat;
        GLint swizzle[4];
    } formats[] = {
        { NGL_LUMINANCE, GL_R8, GL_RED, { GL_RED, GL_RED, GL_RED, GL_ONE } },
        { NGL_ALPHA, GL_R8, GL_RED, { GL_ZERO, GL_ZERO, GL_ZERO, GL_RED } },
        { NGL_LUMINANCE_ALPHA, GL_RG8, GL_RG, { GL_RED, GL_RED, GL_RED, GL_GREEN } },
    };

    for (auto &it : formats) {
        if (it.format == format) {
            *internalFormat = it.internalFormat;
            *uploadFormat   = it.uploadFormat;
            memcpy(swizzle, it.swizzle, sizeof(it.swizzle));
            return;
        }
    }

    static const GLint identity[4] = { GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA };

    *uploadFormat = format;
    memcpy(swizzle, identity, sizeof(identity));
}
#endif

bool JSWebGLRenderingContext::JS_texImage2D(v8::Isolate *cx, JSCallArgs &args)
{
    GLenum target;
    GLint level;
    GLint internalFormat;
    GLenum format;
    GLenum type;
    int width, height;

    if (args.length() == 9) {
        GLint border;
        void *pixels = NULL;

        v8::Local<v8::Object> array;
        if (!ConvertArgs(cx, args, 9, &target, &level, &internalFormat, &width, &height, &border, &format, &type, &array)) {
            return false;
        }


        // null : only allocate the texture
        if (!array.IsEmpty() && !array->IsTypedArray()) {
            JSUtils::ReportError(cx, "Invalid array (not a typed array)");
            return false;
        }

        GLenum uploadFormat;

#ifdef NIDIUM_WEBGL_ANGLE
        /* GLES has the luminance and alpha formats */
        uploadFormat = format;
#else
        GLint swizzle[4];

        ConvertTextureFormat(format, &internalFormat, &uploadFormat, swizzle);

        GL_CALL(this, TexParameteriv(target == NGL_TEXTURE_2D ? GL_TEXTURE_2D
                                                              : GL_TEXTURE_CUBE_MAP,
                                     GL_TEXTURE_SWIZZLE_RGBA, swizzle));
#endif


        if (!array.IsEmpty()) {
            pixels = static_cast<uint8_t *>(JSUtils::ViewData(array));
        }

        GL_CALL(this, TexImage2D(target, level, internalFormat, width, height,
                                 border, uploadFormat, type, pixels));
    } else {
        unsigned char *pixels;
        v8::Local<v8::Object> image;

        if (!ConvertArgs(cx, args, 6, &target, &level, &internalFormat, &format, &type, &image)
            || image.IsEmpty()) {
            JSUtils::ReportError(cx, "texImage2D() invalid arguments");
            return false;
        }

        if (JSImage::InstanceOf(image)) {
            JSImage *nimg;

            nimg = JSImage::GetInstance(image);
            if (!nimg || !nimg->getImage()) {
                JSUtils::ReportError(cx,
                               !nimg ? "Invalid Image object"
                                     : "No Image data (is the image loaded?)");
                return false;
            }

            width  = nimg->getImage()->getWidth();
            height = nimg->getImage()->getHeight();

            // Image are always decoded to RGBA
            format         = NGL_RGBA;
            internalFormat = NGL_RGBA;

            pixels
                = (unsigned char *)malloc(nimg->getImage()->getSize());

            if (!nimg->getImage()->readPixels(pixels,
                this->hasFlag(Canvas3DContext::kUNPACK_FLIP_Y_WEBGL_Flag),
                this->hasFlag(Canvas3DContext::kUNPACK_PREMULTIPLY_ALPHA_WEBGL_Flag))) {

                JSUtils::ReportError(cx, "Failed to read image data");
                return false;
            }

        } else if (!image.IsEmpty() && JSCanvas::InstanceOf(image)) {
            JSCanvas *jsCanvas = JSCanvas::GetInstance(image);
            CanvasHandler *handler
                = static_cast<CanvasHandler *>(jsCanvas->getHandler());
            Canvas2DContext *ctx
                = static_cast<Canvas2DContext *>(handler->getContext());

            width  = handler->getComputedWidth();
            height = handler->getComputedHeight();

            // Canvas are always RGBA
            format         = NGL_RGBA;
            internalFormat = NGL_RGBA;

            pixels = (unsigned char *)malloc(width * height * 4);

            ctx->getSkiaContext()->readPixels(0, 0, width, height, pixels);
        } else {
            JSUtils::ReportError(cx, "Unsupported or invalid image data");
            return false;
        }

        GL_CALL(this, TexImage2D(target, level, internalFormat, width, height,
                                 0, format, type, pixels));

        free(pixels);
    }

    return true;
}


void JSWebGLRenderingContext::JS_texParameteri(GLuint target, GLuint pname, GLuint param)
{
    GL_CALL(this, TexParameteri(target, pname, param));
}

// {{{ Helpers for uniformXXX, uniformMatrixXXX, vertexAttribXXX
static JSWebGLUniformLocation *NGL_uniformLocation(v8::Isolate *cx,
                                                   v8::Local<v8::Value> val)
{
    JSWebGLUniformLocation *webglLocation = nullptr;

    if (val->IsObject()) {
        v8::Local<v8::Object> location = val.As<v8::Object>();
        webglLocation = JSWebGLUniformLocation::GetInstance(location);
    }

    if (!webglLocation) {
        JSUtils::ReportError(cx, "Invalid argument");
    }

    return webglLocation;
}

/*
    Gives the content of |val| : a typed array of the right type, or a plain
    array that is converted to one. |holder| owns the data, the caller must
    not run JS until it's done with it.
*/
template <typename T, typename IsFn, typename NewFn, typename DataFn>
static bool NGL_arrayData(v8::Isolate *cx, v8::Local<v8::Value> val,
                          v8::Local<v8::Object> *holder, T **data,
                          GLsizei *length, const char *typeName, IsFn isType,
                          NewFn newFromArray, DataFn getData)
{
    bool isarray = false;

    if (val->IsObject()) {
        v8::Local<v8::Object> array = val.As<v8::Object>();

        if (isType(array)) {
            *holder = array;
        } else {
            if (!JSUtils::IsArrayObject(cx, array, &isarray)) {
                return false;
            }
            if (isarray) {
                *holder = newFromArray(cx, array);
                if (holder->IsEmpty()) {
                    return false;
                }
            }
        }
    }

    if (holder->IsEmpty()) {
        JSUtils::ReportError(cx, "Array is not a %s array", typeName);
        return false;
    }

    *data   = static_cast<T *>(getData(*holder));
    *length = static_cast<GLsizei>(holder->As<v8::TypedArray>()->Length());

    return true;
}

static bool NGL_floatArray(v8::Isolate *cx, v8::Local<v8::Value> val,
                           v8::Local<v8::Object> *holder, GLfloat **data,
                           GLsizei *length)
{
    return NGL_arrayData(cx, val, holder, data, length, "Float32",
        [](v8::Local<v8::Object> obj) { return obj->IsFloat32Array(); },
        [](v8::Isolate *cx, v8::Local<v8::Object> arr) {
            return JSUtils::NewTypedArrayFrom<v8::Float32Array>(cx, arr);
        },
        [](v8::Local<v8::Object> obj) {
            return static_cast<float *>(JSUtils::ViewData(obj));
        });
}

static bool NGL_intArray(v8::Isolate *cx, v8::Local<v8::Value> val,
                         v8::Local<v8::Object> *holder, GLint **data,
                         GLsizei *length)
{
    return NGL_arrayData(cx, val, holder, data, length, "Int32",
        [](v8::Local<v8::Object> obj) { return obj->IsInt32Array(); },
        [](v8::Isolate *cx, v8::Local<v8::Object> arr) {
            return JSUtils::NewTypedArrayFrom<v8::Int32Array>(cx, arr);
        },
        [](v8::Local<v8::Object> obj) {
            return static_cast<int32_t *>(JSUtils::ViewData(obj));
        });
}

bool NGL_uniformxf(Canvas3DContext *glctx,
                   v8::Isolate *cx,
                   JSCallArgs &args,
                   int nb)
{
    double v[4] = { 0., 0., 0., 0. };

    if (nb < 1 || nb > 4 || args.length() < static_cast<unsigned>(nb) + 1) {
        JSUtils::ReportError(cx, "uniform%df() needs %d arguments", nb, nb + 1);
        return false;
    }

    JSWebGLUniformLocation *webglLocation = NGL_uniformLocation(cx, args[0]);
    if (!webglLocation) {
        return false;
    }

    for (int i = 0; i < nb; i++) {
        if (!JSUtils::ToNumber(cx, args[i + 1], &v[i])) {
            return false;
        }
    }

    GLfloat x = static_cast<GLfloat>(v[0]), y = static_cast<GLfloat>(v[1]),
            z = static_cast<GLfloat>(v[2]), w = static_cast<GLfloat>(v[3]);

    switch (nb) {
        case 1:
            GL_CALL(glctx, Uniform1f(webglLocation->get(), x));
            break;
        case 2:
            GL_CALL(glctx, Uniform2f(webglLocation->get(), x, y));
            break;
        case 3:
            GL_CALL(glctx, Uniform3f(webglLocation->get(), x, y, z));
            break;
        case 4:
            GL_CALL(glctx, Uniform4f(webglLocation->get(), x, y, z, w));
            break;
    }

    return true;
}

bool NGL_uniformxfv(Canvas3DContext *glctx,
                    v8::Isolate *cx,
                    JSCallArgs &args,
                    int nb)
{
    GLsizei length;
    GLfloat *carray;
    v8::Local<v8::Object> holder;

    JSWebGLUniformLocation *webglLocation = NGL_uniformLocation(cx, args.get(0));
    if (!webglLocation
        || !NGL_floatArray(cx, args.get(1), &holder, &carray, &length)) {
        return false;
    }

    switch (nb) {
        case 1:
            GL_CALL(glctx, Uniform1fv(webglLocation->get(), length, carray));
            break;
        case 2:
            GL_CALL(glctx,
                    Uniform2fv(webglLocation->get(), length / 2, carray));
            break;
        case 3:
            GL_CALL(glctx,
                    Uniform3fv(webglLocation->get(), length / 3, carray));
            break;
        case 4:
            GL_CALL(glctx,
                    Uniform4fv(webglLocation->get(), length / 4, carray));
            break;
    }

    return true;
}

bool NGL_uniformxi(Canvas3DContext *glctx,
                   v8::Isolate *cx,
                   JSCallArgs &args,
                   int nb)
{
    int32_t v[4] = { 0, 0, 0, 0 };

    if (nb < 1 || nb > 4 || args.length() < static_cast<unsigned>(nb) + 1) {
        JSUtils::ReportError(cx, "uniform%di() needs %d arguments", nb, nb + 1);
        return false;
    }

    JSWebGLUniformLocation *webglLocation = NGL_uniformLocation(cx, args[0]);
    if (!webglLocation) {
        return false;
    }

    for (int i = 0; i < nb; i++) {
        if (!JSUtils::ToInt32(cx, args[i + 1], &v[i])) {
            return false;
        }
    }

    switch (nb) {
        case 1:
            GL_CALL(glctx, Uniform1i(webglLocation->get(), v[0]));
            break;
        case 2:
            GL_CALL(glctx, Uniform2i(webglLocation->get(), v[0], v[1]));
            break;
        case 3:
            GL_CALL(glctx, Uniform3i(webglLocation->get(), v[0], v[1], v[2]));
            break;
        case 4:
            GL_CALL(glctx,
                    Uniform4i(webglLocation->get(), v[0], v[1], v[2], v[3]));
            break;
    }

    return true;
}

bool NGL_uniformxiv(Canvas3DContext *glctx,
                    v8::Isolate *cx,
                    JSCallArgs &args,
                    int nb)
{
    GLsizei length;
    GLint *carray;
    v8::Local<v8::Object> holder;

    JSWebGLUniformLocation *webglLocation = NGL_uniformLocation(cx, args.get(0));
    if (!webglLocation
        || !NGL_intArray(cx, args.get(1), &holder, &carray, &length)) {
        return false;
    }

    if (nb == 1) {
        GL_CALL(glctx, Uniform1iv(webglLocation->get(), length, carray));
    } else if (nb == 2) {
        GL_CALL(glctx, Uniform2iv(webglLocation->get(), length / 2, carray));
    } else if (nb == 3) {
        GL_CALL(glctx, Uniform3iv(webglLocation->get(), length / 3, carray));
    } else if (nb == 4) {
        GL_CALL(glctx, Uniform4iv(webglLocation->get(), length / 4, carray));
    }

    return true;
}

bool NGL_uniformMatrixxfv(Canvas3DContext *glctx,
                          v8::Isolate *cx,
                          JSCallArgs &args,
                          int nb)
{
    GLsizei length;
    GLfloat *carray;
    v8::Local<v8::Object> holder;

    JSWebGLUniformLocation *webglLocation = NGL_uniformLocation(cx, args.get(0));
    if (!webglLocation) {
        return false;
    }

    GLboolean transpose = JSUtils::ToBoolean(cx, args.get(1));

    if (!NGL_floatArray(cx, args.get(2), &holder, &carray, &length)) {
        return false;
    }

    /* Number of matrices in the array */
    GLsizei count = length / (nb * nb);

    switch (nb) {
        case 2:
            GL_CALL(glctx, UniformMatrix2fv(webglLocation->get(), count,
                                            transpose, carray));
            break;
        case 3:
            GL_CALL(glctx, UniformMatrix3fv(webglLocation->get(), count,
                                            transpose, carray));
            break;
        case 4:
            GL_CALL(glctx, UniformMatrix4fv(webglLocation->get(), count,
                                            transpose, carray));
            break;
    }

    return true;
}

bool NGL_vertexAttribxf(Canvas3DContext *glctx,
                        v8::Isolate *cx,
                        JSCallArgs &args,
                        int nb)
{
    GLuint index;
    double v[4] = { 0., 0., 0., 0. };

    if (nb < 1 || nb > 4 || args.length() < static_cast<unsigned>(nb) + 1) {
        JSUtils::ReportError(cx, "vertexAttrib%df() needs %d arguments", nb,
                           nb + 1);
        return false;
    }

    if (!JSUtils::ToUint32(cx, args[0], &index)) {
        return false;
    }

    for (int i = 0; i < nb; i++) {
        if (!JSUtils::ToNumber(cx, args[i + 1], &v[i])) {
            return false;
        }
    }

    GLfloat v0 = static_cast<GLfloat>(v[0]), v1 = static_cast<GLfloat>(v[1]),
            v2 = static_cast<GLfloat>(v[2]), v3 = static_cast<GLfloat>(v[3]);

    switch (nb) {
        case 1:
            GL_CALL(glctx, VertexAttrib1f(index, v0));
            break;
        case 2:
            GL_CALL(glctx, VertexAttrib2f(index, v0, v1));
            break;
        case 3:
            GL_CALL(glctx, VertexAttrib3f(index, v0, v1, v2));
            break;
        case 4:
            GL_CALL(glctx, VertexAttrib4f(index, v0, v1, v2, v3));
            break;
    }

    return true;
}

bool NGL_vertexAttribxfv(Canvas3DContext *glctx,
                         v8::Isolate *cx,
                         JSCallArgs &args,
                         int nb)
{
    GLuint index;
    GLfloat *carray;
    GLsizei length;
    v8::Local<v8::Object> holder;

    if (!args.get(0)->IsNumber()) {
        JSUtils::ReportError(cx, "Invalid argument");
        return false;
    }

    if (!JSUtils::ToUint32(cx, args[0], &index)
        || !NGL_floatArray(cx, args.get(1), &holder, &carray, &length)) {
        return false;
    }

    if (length < nb) {
        JSUtils::ReportError(cx, "vertexAttrib%dfv() needs an array of %d values",
                           nb, nb);
        return false;
    }

    switch (nb) {
        case 1:
            GL_CALL(glctx, VertexAttrib1fv(index, carray));
            break;
        case 2:
            GL_CALL(glctx, VertexAttrib2fv(index, carray));
            break;
        case 3:
            GL_CALL(glctx, VertexAttrib3fv(index, carray));
            break;
        case 4:
            GL_CALL(glctx, VertexAttrib4fv(index, carray));
            break;
    }

    return true;
}
// }}}

bool JSWebGLRenderingContext::JS_uniform1f(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxf(this, cx, args, 1);
}

bool JSWebGLRenderingContext::JS_uniform1fv(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxfv(this, cx, args, 1);
}

bool JSWebGLRenderingContext::JS_uniform1i(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxi(this, cx, args, 1);
}

bool JSWebGLRenderingContext::JS_uniform1iv(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxiv(this, cx, args, 1);
}

bool JSWebGLRenderingContext::JS_uniform2f(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxf(this, cx, args, 2);
}

bool JSWebGLRenderingContext::JS_uniform2fv(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxfv(this, cx, args, 2);
}

bool JSWebGLRenderingContext::JS_uniform2i(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxi(this, cx, args, 2);
}

bool JSWebGLRenderingContext::JS_uniform2iv(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxiv(this, cx, args, 2);
}

bool JSWebGLRenderingContext::JS_uniform3f(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxf(this, cx, args, 3);
}

bool JSWebGLRenderingContext::JS_uniform3fv(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxfv(this, cx, args, 3);
}

bool JSWebGLRenderingContext::JS_uniform3i(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxi(this, cx, args, 3);
}

bool JSWebGLRenderingContext::JS_uniform3iv(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxiv(this, cx, args, 3);
}

bool JSWebGLRenderingContext::JS_uniform4f(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxf(this, cx, args, 4);
}

bool JSWebGLRenderingContext::JS_uniform4fv(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxfv(this, cx, args, 4);
}

bool JSWebGLRenderingContext::JS_uniform4i(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxi(this, cx, args, 4);
}

bool JSWebGLRenderingContext::JS_uniform4iv(v8::Isolate *cx, JSCallArgs &args)
{
    return NGL_uniformxiv(this, cx, args, 4);
}

bool JSWebGLRenderingContext::JS_uniformMatrix2fv(v8::Isolate *cx,
                                                  JSCallArgs &args)
{
    return NGL_uniformMatrixxfv(this, cx, args, 2);
}

bool JSWebGLRenderingContext::JS_uniformMatrix3fv(v8::Isolate *cx,
                                                  JSCallArgs &args)
{
    return NGL_uniformMatrixxfv(this, cx, args, 3);
}

bool JSWebGLRenderingContext::JS_uniformMatrix4fv(v8::Isolate *cx,
                                                  JSCallArgs &args)
{
    return NGL_uniformMatrixxfv(this, cx, args, 4);
}

bool JSWebGLRenderingContext::JS_vertexAttrib1f(v8::Isolate *cx,
                                                JSCallArgs &args)
{
    return NGL_vertexAttribxf(this, cx, args, 1);
}

bool JSWebGLRenderingContext::JS_vertexAttrib1fv(v8::Isolate *cx,
                                                 JSCallArgs &args)
{
    return NGL_vertexAttribxfv(this, cx, args, 1);
}

bool JSWebGLRenderingContext::JS_vertexAttrib2f(v8::Isolate *cx,
                                                JSCallArgs &args)
{
    return NGL_vertexAttribxf(this, cx, args, 2);
}

bool JSWebGLRenderingContext::JS_vertexAttrib2fv(v8::Isolate *cx,
                                                 JSCallArgs &args)
{
    return NGL_vertexAttribxfv(this, cx, args, 2);
}

bool JSWebGLRenderingContext::JS_vertexAttrib3f(v8::Isolate *cx,
                                                JSCallArgs &args)
{
    return NGL_vertexAttribxf(this, cx, args, 3);
}

bool JSWebGLRenderingContext::JS_vertexAttrib3fv(v8::Isolate *cx,
                                                 JSCallArgs &args)
{
    return NGL_vertexAttribxfv(this, cx, args, 3);
}

bool JSWebGLRenderingContext::JS_vertexAttrib4f(v8::Isolate *cx,
                                                JSCallArgs &args)
{
    return NGL_vertexAttribxf(this, cx, args, 4);
}

bool JSWebGLRenderingContext::JS_vertexAttrib4fv(v8::Isolate *cx,
                                                 JSCallArgs &args)
{
    return NGL_vertexAttribxfv(this, cx, args, 4);
}

bool JSWebGLRenderingContext::JS_vertexAttribPointer(v8::Isolate *cx,
                                                     JSCallArgs &args)
{
    GLuint attr;
    GLint size;
    GLenum type;
    GLsizei stride;
    GLint offset;
    bool normalized;

    if (!ConvertArgs(cx, args, 6, &attr, &size, &type, &normalized, &stride, &offset)) {
        return false;
    }

    if (offset + size < offset || offset + size < size) {
        JSUtils::ReportError(cx, "Overflow in vertexAttribPointer");
        return false;
    }

    GL_CALL(this, VertexAttribPointer(attr, size, type, (GLboolean)normalized,
                                      stride, (void *)(intptr_t)offset));

    return true;
}

void JSWebGLRenderingContext::JS_useProgram(v8::Isolate *cx, JSWebGLProgram *program)
{
    if (!program) {
        v8::Local<v8::Object> thisobj = this->getJSObject();
        JSWebGLProgram::Unbind(thisobj, WebGLResource::kProgram);
        GL_CALL(this, UseProgram(0));
        return;
    }

    program->bind();

    GL_CALL(this, UseProgram(program->id()));
}

void JSWebGLRenderingContext::JS_viewport(GLint x, GLint y, GLint w, GLint h)
{
    this->setViewport(x, y, w, h);
}

uint32_t JSWebGLRenderingContext::JS_getError()
{
    GLenum err;

    GL_CALL_RET(this, GetError(), err);

    return err;
}

void JSWebGLRenderingContext::JS_swapBuffer()
{
}

void JSWebGLRenderingContext::RegisterObject(v8::Isolate *cx)
{
    v8::Local<v8::Value> ctor;
    v8::Local<v8::Object> obj = JSWebGLRenderingContext::ExposeClass<0>(
                cx, "WebGLRenderingContext",
                NIDIUM_JSCLASS_HAS_SLOTS(WebGLResource::kResources_end));

    if (obj.IsEmpty() || !JSUtils::GetProperty(cx, obj, "constructor", &ctor)
        || !ctor->IsObject()) {
        return;
    }

    JSUtils::DefineConstDoubles(cx, obj, JSWebGLRenderingContext::ListConstDoubles());
    JSUtils::DefineConstDoubles(cx, ctor.As<v8::Object>(),
                          JSWebGLRenderingContext::ListConstDoubles());
}

void JSWebGLRenderingContext::RegisterAllObjects(v8::Isolate *cx)
{
    JSWebGLRenderingContext::RegisterObject(cx);
    JSWebGLBuffer::RegisterObject(cx);
    JSWebGLFramebuffer::RegisterObject(cx);
    JSWebGLProgram::RegisterObject(cx);
    JSWebGLRenderbuffer::RegisterObject(cx);
    JSWebGLShader::RegisterObject(cx);
    JSWebGLTexture::RegisterObject(cx);
    JSWebGLUniformLocation::RegisterObject(cx);
    JSWebGLShaderPrecisionFormat::RegisterObject(cx);
    JSWebGLActiveInfo::RegisterObject(cx);
}
// }}}

} // namespace Nidium
} // namespace Binding
