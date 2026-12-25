/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSWebGL.h"

#ifdef NIDIUM_WEBGL_ANGLE

/*
    What WebGL 2 adds to WebGL 1, written by hand : the methods of
    WebGL2RenderingContext that tools/webgl/generate.py can't pair with a
    function of OpenGL ES 3 (rules.BY_HAND says why for each). A context of
    WebGL 2 is the WebGLContext of JSWebGL.cpp on a context of OpenGL ES 3.0 :
    what the two versions share is there, pictures and pixels included.
*/

#include <string>
#include <vector>

#include <ape_timers_next.h>

#include "Binding/JSWebGLInternal.h"
#include "Binding/NidiumJS.h"

namespace Nidium {
namespace Binding {

static constexpr GLenum kGL_NUM_SAMPLE_COUNTS                       = 0x9380;
static constexpr GLenum kGL_UNIFORM_BLOCK_NAME_LENGTH               = 0x8A41;
static constexpr GLenum kGL_TRANSFORM_FEEDBACK_VARYING_MAX_LENGTH   = 0x8C76;
static constexpr GLbitfield kGL_MAP_READ_BIT                        = 0x0001;

// {{{ Turns of the loop
static uint64_t g_Turn  = 1;
static bool g_TurnTimer = false;

static int NextTurn(void *arg)
{
    g_Turn++;
    g_TurnTimer = false;

    return 0;
}

uint64_t WebGL::Turn()
{
    /* A timer : it runs once what runs now has returned to the loop */
    if (!g_TurnTimer) {
        g_TurnTimer = true;
        APE_timer_create(NidiumJS::GetNet(), 0, NextTurn, nullptr);
    }

    return g_Turn;
}
// }}}

// {{{ getParameter
v8::Local<v8::Value> WebGLContext::getParameter2(v8::Isolate *cx, GLenum pname, bool *known)
{
    GLint value     = 0;
    GLint64 big     = 0;
    GLfloat number  = 0;
    GLboolean flag  = GL_FALSE;

    *known = true;

    switch (pname) {
        case WGL::FRAGMENT_SHADER_DERIVATIVE_HINT:
        case WGL::MAX_3D_TEXTURE_SIZE:
        case WGL::MAX_ARRAY_TEXTURE_LAYERS:
        case WGL::MAX_COLOR_ATTACHMENTS:
        case WGL::MAX_COMBINED_UNIFORM_BLOCKS:
        case WGL::MAX_DRAW_BUFFERS:
        case WGL::MAX_ELEMENTS_INDICES:
        case WGL::MAX_ELEMENTS_VERTICES:
        case WGL::MAX_FRAGMENT_INPUT_COMPONENTS:
        case WGL::MAX_FRAGMENT_UNIFORM_BLOCKS:
        case WGL::MAX_FRAGMENT_UNIFORM_COMPONENTS:
        case WGL::MAX_PROGRAM_TEXEL_OFFSET:
        case WGL::MAX_SAMPLES:
        case WGL::MAX_TRANSFORM_FEEDBACK_INTERLEAVED_COMPONENTS:
        case WGL::MAX_TRANSFORM_FEEDBACK_SEPARATE_ATTRIBS:
        case WGL::MAX_TRANSFORM_FEEDBACK_SEPARATE_COMPONENTS:
        case WGL::MAX_UNIFORM_BUFFER_BINDINGS:
        case WGL::MAX_VARYING_COMPONENTS:
        case WGL::MAX_VERTEX_OUTPUT_COMPONENTS:
        case WGL::MAX_VERTEX_UNIFORM_BLOCKS:
        case WGL::MAX_VERTEX_UNIFORM_COMPONENTS:
        case WGL::MIN_PROGRAM_TEXEL_OFFSET:
        case WGL::PACK_ROW_LENGTH:
        case WGL::PACK_SKIP_PIXELS:
        case WGL::PACK_SKIP_ROWS:
        case WGL::UNIFORM_BUFFER_OFFSET_ALIGNMENT:
        case WGL::UNPACK_IMAGE_HEIGHT:
        case WGL::UNPACK_ROW_LENGTH:
        case WGL::UNPACK_SKIP_IMAGES:
        case WGL::UNPACK_SKIP_PIXELS:
        case WGL::UNPACK_SKIP_ROWS:
            return GL_TRY(GetIntegerv(pname, &value)) ? v8::Integer::New(cx, value) : v8::Null(cx);

        /* A constant of OpenGL */
        case WGL::READ_BUFFER:
            return GL_TRY(GetIntegerv(pname, &value)) ? v8::Number::New(cx, static_cast<uint32_t>(value)) : v8::Null(cx);

        /* More than 32 bits can be */
        case WGL::MAX_ELEMENT_INDEX:
        case WGL::MAX_SERVER_WAIT_TIMEOUT:
        case WGL::MAX_COMBINED_FRAGMENT_UNIFORM_COMPONENTS:
        case WGL::MAX_COMBINED_VERTEX_UNIFORM_COMPONENTS:
        case WGL::MAX_UNIFORM_BLOCK_SIZE:
            return GL_TRY(GetInteger64v(pname, &big)) ? v8::Number::New(cx, static_cast<double>(big)) : v8::Null(cx);

        /* clientWaitSync() never waits : the loop would */
        case WGL::MAX_CLIENT_WAIT_TIMEOUT_WEBGL:
            return v8::Integer::New(cx, 0);

        case WGL::MAX_TEXTURE_LOD_BIAS:
            return GL_TRY(GetFloatv(pname, &number)) ? v8::Number::New(cx, number) : v8::Null(cx);

        case WGL::RASTERIZER_DISCARD:
        case WGL::TRANSFORM_FEEDBACK_ACTIVE:
        case WGL::TRANSFORM_FEEDBACK_PAUSED:
            return GL_TRY(GetBooleanv(pname, &flag)) ? v8::Boolean::New(cx, flag != GL_FALSE) : v8::Null(cx);

        /* Objects */
        case WGL::COPY_READ_BUFFER_BINDING:
        case WGL::COPY_WRITE_BUFFER_BINDING:
        case WGL::PIXEL_PACK_BUFFER_BINDING:
        case WGL::PIXEL_UNPACK_BUFFER_BINDING:
        case WGL::TRANSFORM_FEEDBACK_BUFFER_BINDING:
        case WGL::UNIFORM_BUFFER_BINDING:
            return ObjectOrNull(this->boundObject(WebGLObject::kBuffer, pname));
        case WGL::READ_FRAMEBUFFER_BINDING:
            return ObjectOrNull(this->boundObject(WebGLObject::kFramebuffer, pname));
        case WGL::SAMPLER_BINDING:
            return ObjectOrNull(this->boundObject(WebGLObject::kSampler, pname));
        case WGL::TEXTURE_BINDING_2D_ARRAY:
        case WGL::TEXTURE_BINDING_3D:
            return ObjectOrNull(this->boundObject(WebGLObject::kTexture, pname));
        case WGL::TRANSFORM_FEEDBACK_BINDING:
            return ObjectOrNull(this->boundObject(WebGLObject::kTransformFeedback, pname));
        case WGL::VERTEX_ARRAY_BINDING:
            return ObjectOrNull(this->boundObject(WebGLObject::kVertexArray, pname));

        /* The extensions of WebGL 2 */
        case WGL::MAX_CLIP_DISTANCES_WEBGL:
        case WGL::MAX_CULL_DISTANCES_WEBGL:
        case WGL::MAX_COMBINED_CLIP_AND_CULL_DISTANCES_WEBGL:
            if (this->extensionEnabled("WEBGL_clip_cull_distance")) {
                return GL_TRY(GetIntegerv(pname, &value)) ? v8::Integer::New(cx, value) : v8::Null(cx);
            }
            break;
        case WGL::FRAGMENT_INTERPOLATION_OFFSET_BITS_OES:
            if (this->extensionEnabled("OES_shader_multisample_interpolation")) {
                return GL_TRY(GetIntegerv(pname, &value)) ? v8::Integer::New(cx, value) : v8::Null(cx);
            }
            break;
        case WGL::MIN_FRAGMENT_INTERPOLATION_OFFSET_OES:
        case WGL::MAX_FRAGMENT_INTERPOLATION_OFFSET_OES:
            if (this->extensionEnabled("OES_shader_multisample_interpolation")) {
                return GL_TRY(GetFloatv(pname, &number)) ? v8::Number::New(cx, number) : v8::Null(cx);
            }
            break;
        case WGL::PROVOKING_VERTEX_WEBGL:
            if (this->extensionEnabled("WEBGL_provoking_vertex")) {
                return GL_TRY(GetIntegerv(pname, &value)) ? v8::Number::New(cx, static_cast<uint32_t>(value))
                                                          : v8::Null(cx);
            }
            break;

        default:
            if (pname >= WGL::DRAW_BUFFER0 && pname <= WGL::DRAW_BUFFER15) {
                return GL_TRY(GetIntegerv(pname, &value)) ? v8::Number::New(cx, static_cast<uint32_t>(value))
                                                          : v8::Null(cx);
            }

            if (pname >= WGL::CLIP_DISTANCE0_WEBGL && pname <= WGL::CLIP_DISTANCE7_WEBGL
                && this->extensionEnabled("WEBGL_clip_cull_distance")) {
                return GL_TRY(GetBooleanv(pname, &flag)) ? v8::Boolean::New(cx, flag != GL_FALSE) : v8::Null(cx);
            }
            break;
    }

    *known = false;

    return v8::Null(cx);
}

v8::Local<v8::Value> WebGLContext::getIndexedParameter(v8::Isolate *cx, GLenum target, GLuint index)
{
    GLint id    = 0;
    GLint64 big = 0;

    switch (target) {
        case WGL::TRANSFORM_FEEDBACK_BUFFER_BINDING:
        case WGL::UNIFORM_BUFFER_BINDING: {
            /* What the binding keeps : a buffer that was deleted is still the one of a transform feedback */
            std::vector<JSHeap<v8::Object>> &buffers
                = target == WGL::UNIFORM_BUFFER_BINDING ? m_UniformBuffers : this->feedbackBuffers();

            if (index >= buffers.size()) {
                this->generateError(WGL::INVALID_VALUE, "getIndexedParameter: not a binding point");
                return v8::Null(cx);
            }

            return ObjectOrNull(buffers[index]);
        }
        case WGL::TRANSFORM_FEEDBACK_BUFFER_SIZE:
        case WGL::TRANSFORM_FEEDBACK_BUFFER_START:
        case WGL::UNIFORM_BUFFER_SIZE:
        case WGL::UNIFORM_BUFFER_START:
            return GL_TRY(GetInteger64i_v(target, index, &big)) ? v8::Number::New(cx, static_cast<double>(big))
                                                                : v8::Null(cx);
        /* OES_draw_buffers_indexed : the blending and the mask of one draw buffer */
        case WGL::BLEND_EQUATION_RGB:
        case WGL::BLEND_EQUATION_ALPHA:
        case WGL::BLEND_SRC_RGB:
        case WGL::BLEND_SRC_ALPHA:
        case WGL::BLEND_DST_RGB:
        case WGL::BLEND_DST_ALPHA:
            if (this->extensionEnabled("OES_draw_buffers_indexed")) {
                return GL_TRY(GetIntegeri_v(target, index, &id)) ? v8::Number::New(cx, static_cast<uint32_t>(id))
                                                                 : v8::Null(cx);
            }
            break;
        case WGL::COLOR_WRITEMASK:
            if (this->extensionEnabled("OES_draw_buffers_indexed")) {
                GLint mask[4] = {0, 0, 0, 0};

                return GL_TRY(GetIntegeri_v(target, index, mask)) ? ObjectOrNull(NewBooleanArray(cx, mask, 4))
                                                                  : v8::Null(cx);
            }
            break;
        default:
            break;
    }

    this->generateError(WGL::INVALID_ENUM, "getIndexedParameter: not a parameter");

    return v8::Null(cx);
}

// }}}

// {{{ Buffers
std::vector<JSHeap<v8::Object>> &WebGLContext::feedbackBuffers()
{
    JSWebGLTransformFeedback *feedback = JSWebGLTransformFeedback::GetInstance(m_TransformFeedback.get());

    return feedback ? feedback->m_Buffers : m_FeedbackBuffers;
}

void WebGLContext::syncIndexedBuffer(GLenum target, GLuint index)
{
    bool uniform = target == WGL::UNIFORM_BUFFER;
    std::vector<JSHeap<v8::Object>> &buffers = uniform ? m_UniformBuffers : this->feedbackBuffers();
    GLint id = 0;

    if ((!uniform && target != WGL::TRANSFORM_FEEDBACK_BUFFER) || index >= buffers.size()) {
        return;
    }

    GL(GetIntegeri_v(uniform ? WGL::UNIFORM_BUFFER_BINDING : WGL::TRANSFORM_FEEDBACK_BUFFER_BINDING, index, &id));

    buffers[index] = this->objectOf(WebGLObject::kBuffer, id);
}

void WebGLContext::bindBufferBase(v8::Isolate *cx, GLenum target, GLuint index, JSWebGLBuffer *buffer)
{
    GL(BindBufferBase(target, index, buffer ? buffer->id() : 0));

    /* It's bound to the target too */
    this->syncBuffer(target);
    this->syncIndexedBuffer(target, index);
}

void WebGLContext::bindBufferRange(v8::Isolate *cx, GLenum target, GLuint index, JSWebGLBuffer *buffer, int64_t offset,
                                   int64_t size)
{
    GL(BindBufferRange(target, index, buffer ? buffer->id() : 0, static_cast<GLintptr>(offset),
                       static_cast<GLsizeiptr>(size)));

    this->syncBuffer(target);
    this->syncIndexedBuffer(target, index);
}

void WebGLContext::bufferData(v8::Isolate *cx, GLenum target, WebGL::Bytes &srcData, GLenum usage, uint64_t srcOffset,
                              GLuint length)
{
    uint8_t *data = nullptr;
    size_t bytes  = 0;

    if (this->viewRange(srcData, srcOffset, length, &data, &bytes, "bufferData")) {
        GL(BufferData(target, bytes, data, usage));
    }
}

void WebGLContext::bufferSubData(v8::Isolate *cx, GLenum target, int64_t dstByteOffset, WebGL::Bytes &srcData,
                                 uint64_t srcOffset, GLuint length)
{
    uint8_t *data = nullptr;
    size_t bytes  = 0;

    if (this->viewRange(srcData, srcOffset, length, &data, &bytes, "bufferSubData")) {
        GL(BufferSubData(target, static_cast<GLintptr>(dstByteOffset), bytes, data));
    }
}

/* What a buffer has : OpenGL ES gives it as memory that is mapped, WebGL as a copy */
void WebGLContext::getBufferSubData(v8::Isolate *cx, GLenum target, int64_t srcByteOffset, WebGL::Bytes &dstBuffer,
                                    uint64_t dstOffset, GLuint length)
{
    uint8_t *data = nullptr;
    size_t bytes  = 0;
    GLint64 size  = 0;
    void *mapped  = nullptr;

    if (!this->viewRange(dstBuffer, dstOffset, length, &data, &bytes, "getBufferSubData")) {
        return;
    }

    /* Not a target, or no buffer there */
    if (!GL_TRY(GetBufferParameteri64v(target, WGL::BUFFER_SIZE, &size))) {
        return;
    }

    if (static_cast<uint64_t>(srcByteOffset) > static_cast<uint64_t>(size)
        || bytes > static_cast<uint64_t>(size) - static_cast<uint64_t>(srcByteOffset)) {
        this->generateError(WGL::INVALID_VALUE, "getBufferSubData: more than the buffer has");
        return;
    }

    if (bytes == 0) {
        return;
    }

    if (!this->attempt([&]() { mapped = GL_MapBufferRange(target, srcByteOffset, bytes, kGL_MAP_READ_BIT); })
        || mapped == nullptr) {
        return;
    }

    memcpy(data, mapped, bytes);
    GL(UnmapBuffer(target));
}
// }}}

// {{{ Framebuffers
void WebGLContext::framebufferTextureLayer(v8::Isolate *cx, GLenum target, GLenum attachment, JSWebGLTexture *texture,
                                           GLint level, GLint layer)
{
    if (this->attachmentIsValid(attachment, "framebufferTextureLayer")
        && GL_TRY(FramebufferTextureLayer(target, attachment, texture ? texture->id() : 0, level, layer))) {
        this->syncFramebufferAttachment(target, attachment);
    }
}

void WebGLContext::invalidateFramebuffer(v8::Isolate *cx, GLenum target, const std::vector<uint32_t> &attachments)
{
    GL(InvalidateFramebuffer(target, attachments.size(), attachments.data()));
}

void WebGLContext::invalidateSubFramebuffer(v8::Isolate *cx, GLenum target, const std::vector<uint32_t> &attachments,
                                            GLint x, GLint y, GLsizei width, GLsizei height)
{
    GL(InvalidateSubFramebuffer(target, attachments.size(), attachments.data(), x, y, width, height));
}

void WebGLContext::drawBuffers(v8::Isolate *cx, const std::vector<uint32_t> &buffers)
{
    GL(DrawBuffers(buffers.size(), buffers.data()));
}

/* What one buffer is cleared with : 4 numbers for a color, one for the depth or the stencil */
template <typename T>
static bool ClearValues(WebGLContext *context, GLenum buffer, const WebGL::List<T> &values, uint64_t srcOffset,
                        const T **data)
{
    size_t needed = buffer == WGL::COLOR ? 4 : 1;

    if (srcOffset > values.length() || values.length() - srcOffset < needed) {
        context->generateError(WGL::INVALID_VALUE, "the list is too short");
        return false;
    }

    *data = values.data() + srcOffset;

    return true;
}

void WebGLContext::clearBufferfv(v8::Isolate *cx, GLenum buffer, GLint drawbuffer, const WebGL::List<float> &values,
                                 uint64_t srcOffset)
{
    const float *data = nullptr;

    if (ClearValues(this, buffer, values, srcOffset, &data)) {
        GL(ClearBufferfv(buffer, drawbuffer, data));
    }
}

void WebGLContext::clearBufferiv(v8::Isolate *cx, GLenum buffer, GLint drawbuffer, const WebGL::List<int32_t> &values,
                                 uint64_t srcOffset)
{
    const int32_t *data = nullptr;

    if (ClearValues(this, buffer, values, srcOffset, &data)) {
        GL(ClearBufferiv(buffer, drawbuffer, data));
    }
}

void WebGLContext::clearBufferuiv(v8::Isolate *cx, GLenum buffer, GLint drawbuffer, const WebGL::List<uint32_t> &values,
                                  uint64_t srcOffset)
{
    const uint32_t *data = nullptr;

    if (ClearValues(this, buffer, values, srcOffset, &data)) {
        GL(ClearBufferuiv(buffer, drawbuffer, data));
    }
}

/* The numbers of samples a renderbuffer of a format can have, the most first */
v8::Local<v8::Value> WebGLContext::getInternalformatParameter(v8::Isolate *cx, GLenum target, GLenum internalformat, GLenum pname)
{
    GLint count = 0;

    if (pname != WGL::SAMPLES) {
        this->generateError(WGL::INVALID_ENUM, "getInternalformatParameter: not a parameter");
        return v8::Null(cx);
    }

    if (target != WGL::RENDERBUFFER) {
        this->generateError(WGL::INVALID_ENUM, "getInternalformatParameter: not a target");
        return v8::Null(cx);
    }

    /* The formats a renderbuffer can have : OpenGL answers for anything */
    bool known = false, integers = false;

    switch (internalformat) {
        case WGL::R8: case WGL::RG8: case WGL::RGB8: case WGL::RGB565: case WGL::RGBA8: case WGL::SRGB8_ALPHA8:
        case WGL::RGB5_A1: case WGL::RGBA4: case WGL::RGB10_A2: case WGL::DEPTH_COMPONENT16:
        case WGL::DEPTH_COMPONENT24: case WGL::DEPTH_COMPONENT32F: case WGL::DEPTH24_STENCIL8:
        case WGL::DEPTH32F_STENCIL8: case WGL::STENCIL_INDEX8:
            known = true;
            break;
        case WGL::R8UI: case WGL::R8I: case WGL::R16UI: case WGL::R16I: case WGL::R32UI: case WGL::R32I:
        case WGL::RG8UI: case WGL::RG8I: case WGL::RG16UI: case WGL::RG16I: case WGL::RG32UI: case WGL::RG32I:
        case WGL::RGBA8UI: case WGL::RGBA8I: case WGL::RGB10_A2UI: case WGL::RGBA16UI: case WGL::RGBA16I:
        case WGL::RGBA32UI: case WGL::RGBA32I:
            /* Integers have one sample */
            known = integers = true;
            break;
        case WGL::R16F: case WGL::RG16F: case WGL::RGBA16F:
            known = this->extensionEnabled("EXT_color_buffer_float")
                    || this->extensionEnabled("EXT_color_buffer_half_float");
            break;
        case WGL::R32F: case WGL::RG32F: case WGL::RGBA32F: case WGL::R11F_G11F_B10F:
            known = this->extensionEnabled("EXT_color_buffer_float");
            break;
        case WGL::R16_EXT: case WGL::RG16_EXT: case WGL::RGBA16_EXT:
            known = this->extensionEnabled("EXT_texture_norm16");
            break;
        case WGL::R8_SNORM: case WGL::RG8_SNORM: case WGL::RGBA8_SNORM:
            known = this->extensionEnabled("EXT_render_snorm");
            break;
        case WGL::R16_SNORM_EXT: case WGL::RG16_SNORM_EXT: case WGL::RGBA16_SNORM_EXT:
            known = this->extensionEnabled("EXT_render_snorm") && this->extensionEnabled("EXT_texture_norm16");
            break;
        case WGL::RGB9_E5:
            known = this->extensionEnabled("WEBGL_render_shared_exponent");
            break;
        default:
            break;
    }

    if (!known) {
        this->generateError(WGL::INVALID_ENUM, "getInternalformatParameter: not a format of a renderbuffer");
        return v8::Null(cx);
    }

    if (integers) {
        return ObjectOrNull(NewInt32Array(cx, &count, 0));
    }

    if (!GL_TRY(GetInternalformativ(target, internalformat, kGL_NUM_SAMPLE_COUNTS, 1, &count))) {
        return v8::Null(cx);
    }

    std::vector<GLint> samples(std::max(count, 1));

    if (count > 0 && !GL_TRY(GetInternalformativ(target, internalformat, WGL::SAMPLES, count, samples.data()))) {
        return v8::Null(cx);
    }

    return ObjectOrNull(NewInt32Array(cx, samples.data(), std::max(count, 0)));
}
// }}}

// {{{ Textures
/*
    The pixels of a texture come from an array, from a picture, or from the
    buffer that is bound to PIXEL_UNPACK_BUFFER (|pboOffset| is where in it) :
    the first two are in JSWebGL.cpp (texImageData(), texImageSource()).
*/
#define FROM_BUFFER(NAME)                                                                                           \
    if (!this->pixelBufferIs(WGL::PIXEL_UNPACK_BUFFER, true, NAME)                                                  \
        || !this->unpackIsValid(width, height, strstr(NAME, "3D") != nullptr, NAME)) {                              \
        return;                                                                                                     \
    }                                                                                                               \
                                                                                                                    \
    if (m_UnpackFlipY || m_UnpackPremultiplyAlpha) {                                                                \
        this->generateError(WGL::INVALID_OPERATION,                                                                 \
                            NAME ": UNPACK_FLIP_Y_WEBGL and UNPACK_PREMULTIPLY_ALPHA_WEBGL aren't for a buffer");   \
        return;                                                                                                     \
    }

static const void *Offset(int64_t offset)
{
    return reinterpret_cast<const void *>(static_cast<intptr_t>(offset));
}

void WebGLContext::texImage2D(v8::Isolate *cx, GLenum target, GLint level, GLint internalformat, GLsizei width,
                              GLsizei height, GLint border, GLenum format, GLenum type, int64_t pboOffset)
{
    FROM_BUFFER("texImage2D")

    GL(TexImage2D(target, level, internalformat, width, height, border, format, type, Offset(pboOffset)));
}

void WebGLContext::texImage2D(v8::Isolate *cx, GLenum target, GLint level, GLint internalformat, GLsizei width,
                              GLsizei height, GLint border, GLenum format, GLenum type, v8::Local<v8::Value> source)
{
    this->texImageSource(cx, target, level, internalformat, width, height, 1, border, format, type, source, false, 0,
                         0, 0, "texImage2D");
}

void WebGLContext::texImage2D(v8::Isolate *cx, GLenum target, GLint level, GLint internalformat, GLsizei width,
                              GLsizei height, GLint border, GLenum format, GLenum type, WebGL::Bytes &srcData,
                              uint64_t srcOffset)
{
    this->texImageData(target, level, internalformat, width, height, 1, border, format, type, srcData, srcOffset,
                       false, 0, 0, 0, "texImage2D");
}

void WebGLContext::texSubImage2D(v8::Isolate *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                 GLsizei width, GLsizei height, GLenum format, GLenum type, int64_t pboOffset)
{
    FROM_BUFFER("texSubImage2D")

    GL(TexSubImage2D(target, level, xoffset, yoffset, width, height, format, type, Offset(pboOffset)));
}

void WebGLContext::texSubImage2D(v8::Isolate *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                 GLsizei width, GLsizei height, GLenum format, GLenum type, v8::Local<v8::Value> source)
{
    this->texImageSource(cx, target, level, 0, width, height, 1, 0, format, type, source, true, xoffset, yoffset, 0,
                         "texSubImage2D");
}

void WebGLContext::texSubImage2D(v8::Isolate *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                 GLsizei width, GLsizei height, GLenum format, GLenum type, WebGL::Bytes &srcData,
                                 uint64_t srcOffset)
{
    this->texImageData(target, level, 0, width, height, 1, 0, format, type, srcData, srcOffset, true, xoffset, yoffset,
                       0, "texSubImage2D");
}

void WebGLContext::texImage3D(v8::Isolate *cx, GLenum target, GLint level, GLint internalformat, GLsizei width,
                              GLsizei height, GLsizei depth, GLint border, GLenum format, GLenum type,
                              int64_t pboOffset)
{
    FROM_BUFFER("texImage3D")

    GL(TexImage3D(target, level, internalformat, width, height, depth, border, format, type, Offset(pboOffset)));
}

void WebGLContext::texImage3D(v8::Isolate *cx, GLenum target, GLint level, GLint internalformat, GLsizei width,
                              GLsizei height, GLsizei depth, GLint border, GLenum format, GLenum type,
                              v8::Local<v8::Value> source)
{
    this->texImageSource(cx, target, level, internalformat, width, height, depth, border, format, type, source, false,
                         0, 0, 0, "texImage3D");
}

void WebGLContext::texImage3D(v8::Isolate *cx, GLenum target, GLint level, GLint internalformat, GLsizei width,
                              GLsizei height, GLsizei depth, GLint border, GLenum format, GLenum type,
                              WebGL::Bytes &srcData)
{
    this->texImageData(target, level, internalformat, width, height, depth, border, format, type, srcData, 0, false,
                       0, 0, 0, "texImage3D");
}

void WebGLContext::texImage3D(v8::Isolate *cx, GLenum target, GLint level, GLint internalformat, GLsizei width,
                              GLsizei height, GLsizei depth, GLint border, GLenum format, GLenum type,
                              WebGL::Bytes &srcData, uint64_t srcOffset)
{
    this->texImageData(target, level, internalformat, width, height, depth, border, format, type, srcData, srcOffset,
                       false, 0, 0, 0, "texImage3D");
}

void WebGLContext::texSubImage3D(v8::Isolate *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                 GLint zoffset, GLsizei width, GLsizei height, GLsizei depth, GLenum format,
                                 GLenum type, int64_t pboOffset)
{
    FROM_BUFFER("texSubImage3D")

    GL(TexSubImage3D(target, level, xoffset, yoffset, zoffset, width, height, depth, format, type,
                     Offset(pboOffset)));
}

void WebGLContext::texSubImage3D(v8::Isolate *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                 GLint zoffset, GLsizei width, GLsizei height, GLsizei depth, GLenum format,
                                 GLenum type, v8::Local<v8::Value> source)
{
    this->texImageSource(cx, target, level, 0, width, height, depth, 0, format, type, source, true, xoffset, yoffset,
                         zoffset, "texSubImage3D");
}

void WebGLContext::texSubImage3D(v8::Isolate *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                 GLint zoffset, GLsizei width, GLsizei height, GLsizei depth, GLenum format,
                                 GLenum type, WebGL::Bytes &srcData, uint64_t srcOffset)
{
    this->texImageData(target, level, 0, width, height, depth, 0, format, type, srcData, srcOffset, true, xoffset,
                       yoffset, zoffset, "texSubImage3D");
}

/* Compressed : from the buffer that is bound, or a part of an array (OpenGL checks its size) */
#define COMPRESSED_FROM_BUFFER(NAME)                                                \
    if (!this->pixelBufferIs(WGL::PIXEL_UNPACK_BUFFER, true, NAME)) {               \
        return;                                                                     \
    }

#define COMPRESSED_FROM_ARRAY(NAME)                                                 \
    uint8_t *data = nullptr;                                                        \
    size_t bytes  = 0;                                                              \
                                                                                    \
    if (!this->pixelBufferIs(WGL::PIXEL_UNPACK_BUFFER, false, NAME)                 \
        || !this->viewRange(srcData, srcOffset, srcLengthOverride, &data, &bytes, NAME)) { \
        return;                                                                     \
    }

void WebGLContext::compressedTexImage2D(v8::Isolate *cx, GLenum target, GLint level, GLenum internalformat,
                                        GLsizei width, GLsizei height, GLint border, GLsizei imageSize, int64_t offset)
{
    COMPRESSED_FROM_BUFFER("compressedTexImage2D")

    GL(CompressedTexImage2D(target, level, internalformat, width, height, border, imageSize, Offset(offset)));
}

void WebGLContext::compressedTexImage2D(v8::Isolate *cx, GLenum target, GLint level, GLenum internalformat,
                                        GLsizei width, GLsizei height, GLint border, WebGL::Bytes &srcData,
                                        uint64_t srcOffset, GLuint srcLengthOverride)
{
    COMPRESSED_FROM_ARRAY("compressedTexImage2D")

    GL(CompressedTexImage2D(target, level, internalformat, width, height, border, bytes, data));
}

void WebGLContext::compressedTexSubImage2D(v8::Isolate *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                           GLsizei width, GLsizei height, GLenum format, GLsizei imageSize,
                                           int64_t offset)
{
    COMPRESSED_FROM_BUFFER("compressedTexSubImage2D")

    GL(CompressedTexSubImage2D(target, level, xoffset, yoffset, width, height, format, imageSize, Offset(offset)));
}

void WebGLContext::compressedTexSubImage2D(v8::Isolate *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                           GLsizei width, GLsizei height, GLenum format, WebGL::Bytes &srcData,
                                           uint64_t srcOffset, GLuint srcLengthOverride)
{
    COMPRESSED_FROM_ARRAY("compressedTexSubImage2D")

    GL(CompressedTexSubImage2D(target, level, xoffset, yoffset, width, height, format, bytes, data));
}

void WebGLContext::compressedTexImage3D(v8::Isolate *cx, GLenum target, GLint level, GLenum internalformat,
                                        GLsizei width, GLsizei height, GLsizei depth, GLint border, GLsizei imageSize,
                                        int64_t offset)
{
    COMPRESSED_FROM_BUFFER("compressedTexImage3D")

    GL(CompressedTexImage3D(target, level, internalformat, width, height, depth, border, imageSize, Offset(offset)));
}

void WebGLContext::compressedTexImage3D(v8::Isolate *cx, GLenum target, GLint level, GLenum internalformat,
                                        GLsizei width, GLsizei height, GLsizei depth, GLint border,
                                        WebGL::Bytes &srcData, uint64_t srcOffset, GLuint srcLengthOverride)
{
    COMPRESSED_FROM_ARRAY("compressedTexImage3D")

    GL(CompressedTexImage3D(target, level, internalformat, width, height, depth, border, bytes, data));
}

void WebGLContext::compressedTexSubImage3D(v8::Isolate *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                           GLint zoffset, GLsizei width, GLsizei height, GLsizei depth, GLenum format,
                                           GLsizei imageSize, int64_t offset)
{
    COMPRESSED_FROM_BUFFER("compressedTexSubImage3D")

    GL(CompressedTexSubImage3D(target, level, xoffset, yoffset, zoffset, width, height, depth, format, imageSize,
                               Offset(offset)));
}

void WebGLContext::compressedTexSubImage3D(v8::Isolate *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                           GLint zoffset, GLsizei width, GLsizei height, GLsizei depth, GLenum format,
                                           WebGL::Bytes &srcData, uint64_t srcOffset, GLuint srcLengthOverride)
{
    COMPRESSED_FROM_ARRAY("compressedTexSubImage3D")

    GL(CompressedTexSubImage3D(target, level, xoffset, yoffset, zoffset, width, height, depth, format, bytes, data));
}
// }}}

// {{{ Uniforms
template <typename T>
bool WebGLContext::listRange(const WebGL::List<T> &list, uint64_t srcOffset, GLuint srcLength, const T **data,
                             size_t *length)
{
    size_t total = list.length();

    if (srcOffset > total || srcLength > total - srcOffset) {
        this->generateError(WGL::INVALID_VALUE, "the range isn't in the list");
        return false;
    }

    *length = srcLength > 0 ? srcLength : total - srcOffset;
    *data   = list.data() + srcOffset;

    return true;
}

template <typename T>
void WebGLContext::uniformRange(JSWebGLUniformLocation *location, const WebGL::List<T> &values, uint64_t srcOffset,
                                GLuint srcLength, int components, void (*set)(GLint, GLsizei, const T *))
{
    const T *data = nullptr;
    size_t length = 0;

    /* No location : the uniform isn't in the program, which isn't an error */
    if (location == nullptr || !this->listRange(values, srcOffset, srcLength, &data, &length)) {
        return;
    }

    if (length == 0 || length % components != 0) {
        this->generateError(WGL::INVALID_VALUE, "the list isn't a number of vectors");
        return;
    }

    if (this->useANGLE()) {
        set(location->location(), length / components, data);
    }
}

void WebGLContext::uniformMatrixRange(JSWebGLUniformLocation *location, bool transpose,
                                      const WebGL::List<float> &values, uint64_t srcOffset, GLuint srcLength,
                                      int components, void (*set)(GLint, GLsizei, GLboolean, const GLfloat *))
{
    const float *data = nullptr;
    size_t length     = 0;

    if (location == nullptr || !this->listRange(values, srcOffset, srcLength, &data, &length)) {
        return;
    }

    if (length == 0 || length % components != 0) {
        this->generateError(WGL::INVALID_VALUE, "the list isn't a number of matrices");
        return;
    }

    if (this->useANGLE()) {
        set(location->location(), length / components, transpose, data);
    }
}

#define UNIFORM_RANGE(SUFFIX, TYPE, COMPONENTS)                                                                     \
    void WebGLContext::uniform##SUFFIX(v8::Isolate *cx, JSWebGLUniformLocation *location,                             \
                                       const WebGL::List<TYPE> &data, uint64_t srcOffset, GLuint srcLength)         \
    {                                                                                                               \
        this->uniformRange<TYPE>(location, data, srcOffset, srcLength, COMPONENTS, GL_Uniform##SUFFIX);             \
    }

UNIFORM_RANGE(1fv, float, 1)
UNIFORM_RANGE(2fv, float, 2)
UNIFORM_RANGE(3fv, float, 3)
UNIFORM_RANGE(4fv, float, 4)
UNIFORM_RANGE(1iv, int32_t, 1)
UNIFORM_RANGE(2iv, int32_t, 2)
UNIFORM_RANGE(3iv, int32_t, 3)
UNIFORM_RANGE(4iv, int32_t, 4)
UNIFORM_RANGE(1uiv, uint32_t, 1)
UNIFORM_RANGE(2uiv, uint32_t, 2)
UNIFORM_RANGE(3uiv, uint32_t, 3)
UNIFORM_RANGE(4uiv, uint32_t, 4)

#define UNIFORM_MATRIX_RANGE(SUFFIX, COMPONENTS)                                                                    \
    void WebGLContext::uniformMatrix##SUFFIX(v8::Isolate *cx, JSWebGLUniformLocation *location, bool transpose,       \
                                             const WebGL::List<float> &data, uint64_t srcOffset, GLuint srcLength)  \
    {                                                                                                               \
        this->uniformMatrixRange(location, transpose, data, srcOffset, srcLength, COMPONENTS,                       \
                                 GL_UniformMatrix##SUFFIX);                                                         \
    }

UNIFORM_MATRIX_RANGE(2fv, 4)
UNIFORM_MATRIX_RANGE(3fv, 9)
UNIFORM_MATRIX_RANGE(4fv, 16)
UNIFORM_MATRIX_RANGE(2x3fv, 6)
UNIFORM_MATRIX_RANGE(3x2fv, 6)
UNIFORM_MATRIX_RANGE(2x4fv, 8)
UNIFORM_MATRIX_RANGE(4x2fv, 8)
UNIFORM_MATRIX_RANGE(3x4fv, 12)
UNIFORM_MATRIX_RANGE(4x3fv, 12)

static v8::Local<v8::Object> NewNumberArray(v8::Isolate *cx, const std::vector<double> &numbers)
{
    std::vector<v8::Local<v8::Value>> items;

    for (double number : numbers) {
        items.push_back(v8::Number::New(cx, number)); if (false) {
            return {};
        }
    }

    return JSUtils::NewArray(cx, items);
}

v8::Local<v8::Object> WebGLContext::getUniformIndices(v8::Isolate *cx, JSWebGLProgram *program,
                                          const std::vector<std::string> &uniformNames)
{
    std::vector<const GLchar *> names;
    std::vector<GLuint> indices(std::max<size_t>(uniformNames.size(), 1));

    for (const std::string &name : uniformNames) {
        names.push_back(name.c_str());
    }

    if (!GL_TRY(GetUniformIndices(program->id(), names.size(), names.data(), indices.data()))) {
        return {};
    }

    return NewNumberArray(cx, std::vector<double>(indices.begin(), indices.begin() + names.size()));
}

v8::Local<v8::Value> WebGLContext::getActiveUniforms(v8::Isolate *cx, JSWebGLProgram *program,
                                          const std::vector<uint32_t> &uniformIndices, GLenum pname)
{
    std::vector<GLint> values(std::max<size_t>(uniformIndices.size(), 1));
    std::vector<v8::Local<v8::Value>> items;

    switch (pname) {
        case WGL::UNIFORM_TYPE:
        case WGL::UNIFORM_SIZE:
        case WGL::UNIFORM_BLOCK_INDEX:
        case WGL::UNIFORM_OFFSET:
        case WGL::UNIFORM_ARRAY_STRIDE:
        case WGL::UNIFORM_MATRIX_STRIDE:
        case WGL::UNIFORM_IS_ROW_MAJOR:
            break;
        default:
            /* OpenGL has the length of the names too, which WebGL doesn't need */
            this->generateError(WGL::INVALID_ENUM, "getActiveUniforms: not a parameter");
            return v8::Null(cx);
    }

    if (!GL_TRY(GetActiveUniformsiv(program->id(), uniformIndices.size(), uniformIndices.data(), pname,
                                    values.data()))) {
        return v8::Null(cx);
    }

    for (size_t i = 0; i < uniformIndices.size(); i++) {
        v8::Local<v8::Value> item;

        if (pname == WGL::UNIFORM_IS_ROW_MAJOR) {
            item = v8::Boolean::New(cx, values[i] != 0);
        } else if (pname == WGL::UNIFORM_TYPE || pname == WGL::UNIFORM_SIZE) {
            item = v8::Number::New(cx, static_cast<uint32_t>(values[i]));
        } else {
            item = v8::Integer::New(cx, values[i]);
        }

        items.push_back(item); if (false) {
            return v8::Null(cx);
        }
    }

    return ObjectOrNull(JSUtils::NewArray(cx, items));
}

v8::Local<v8::Value> WebGLContext::getActiveUniformBlockParameter(v8::Isolate *cx, JSWebGLProgram *program,
                                                       GLuint uniformBlockIndex, GLenum pname)
{
    GLint value = 0;

    if (!this->programIsLinked(program, "getActiveUniformBlockParameter")) {
        return v8::Null(cx);
    }

    switch (pname) {
        case WGL::UNIFORM_BLOCK_BINDING:
        case WGL::UNIFORM_BLOCK_DATA_SIZE:
        case WGL::UNIFORM_BLOCK_ACTIVE_UNIFORMS:
            return GL_TRY(GetActiveUniformBlockiv(program->id(), uniformBlockIndex, pname, &value))
                       ? v8::Number::New(cx, static_cast<uint32_t>(value))
                       : v8::Null(cx);
        case WGL::UNIFORM_BLOCK_REFERENCED_BY_VERTEX_SHADER:
        case WGL::UNIFORM_BLOCK_REFERENCED_BY_FRAGMENT_SHADER:
            return GL_TRY(GetActiveUniformBlockiv(program->id(), uniformBlockIndex, pname, &value))
                       ? v8::Boolean::New(cx, value != 0)
                       : v8::Null(cx);
        case WGL::UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES: {
            if (!GL_TRY(GetActiveUniformBlockiv(program->id(), uniformBlockIndex, WGL::UNIFORM_BLOCK_ACTIVE_UNIFORMS,
                                                &value))) {
                return v8::Null(cx);
            }

            std::vector<GLint> indices(std::max(value, 1));

            if (value > 0
                && !GL_TRY(GetActiveUniformBlockiv(program->id(), uniformBlockIndex, pname, indices.data()))) {
                return v8::Null(cx);
            }

            return ObjectOrNull(NewUint32Array(cx, indices.data(), std::max(value, 0)));
        }
        default:
            this->generateError(WGL::INVALID_ENUM, "getActiveUniformBlockParameter: not a parameter");
            return v8::Null(cx);
    }
}

v8::Local<v8::String> WebGLContext::getActiveUniformBlockName(v8::Isolate *cx, JSWebGLProgram *program, GLuint uniformBlockIndex)
{
    GLint length    = 0;
    GLsizei written = 0;

    if (!this->programIsLinked(program, "getActiveUniformBlockName")) {
        return {};
    }

    if (!GL_TRY(GetActiveUniformBlockiv(program->id(), uniformBlockIndex, kGL_UNIFORM_BLOCK_NAME_LENGTH, &length))) {
        return {};
    }

    std::vector<char> name(std::max(length, 1) + 1);

    GL(GetActiveUniformBlockName(program->id(), uniformBlockIndex, name.size(), &written, name.data()));

    return JSUtils::NewString(cx, std::string(name.data(), written).c_str());
}
// }}}

// {{{ Vertex attributes and arrays
void WebGLContext::vertexAttribI4iv(v8::Isolate *cx, GLuint index, const WebGL::List<int32_t> &values)
{
    if (values.length() < 4) {
        this->generateError(WGL::INVALID_VALUE, "vertexAttribI4iv: the list is too short");
        return;
    }

    GL(VertexAttribI4iv(index, values.data()));
    this->attribValueIs(index, WGL::INT);
}

void WebGLContext::vertexAttribI4uiv(v8::Isolate *cx, GLuint index, const WebGL::List<uint32_t> &values)
{
    if (values.length() < 4) {
        this->generateError(WGL::INVALID_VALUE, "vertexAttribI4uiv: the list is too short");
        return;
    }

    GL(VertexAttribI4uiv(index, values.data()));
    this->attribValueIs(index, WGL::UNSIGNED_INT);
}

void WebGLContext::vertexAttribIPointer(v8::Isolate *cx, GLuint index, GLint size, GLenum type, GLsizei stride,
                                        int64_t offset)
{
    if (!GL_TRY(VertexAttribIPointer(index, size, type, stride, Offset(offset)))) {
        return;
    }

    WebGLVertexArrayState &state = this->vertexArray();

    if (index < state.attributes.size()) {
        /* The attribute reads the buffer that is bound now */
        state.attributes[index] = m_ArrayBuffer;
        state.normalized[index] = false;
    }
}

v8::Local<v8::Object> WebGLContext::createVertexArray(v8::Isolate *cx)
{
    GLuint id = 0;

    if (!m_Lost) {
        GL(GenVertexArrays(1, &id));
    }

    v8::Local<v8::Object> object = this->wrap<JSWebGLVertexArrayObject>(cx, id);

    if (!object.IsEmpty() && !m_Lost) {
        JSWebGLVertexArrayObject::GetInstance(object)->m_State.resize(m_MaxVertexAttribs);
    }

    return object;
}

void WebGLContext::deleteVertexArray(v8::Isolate *cx, JSWebGLVertexArrayObject *vertexArray)
{
    this->deleteObject(vertexArray, "deleteVertexArray");
}

bool WebGLContext::isVertexArray(v8::Isolate *cx, JSWebGLVertexArrayObject *vertexArray)
{
    return this->isObject(vertexArray);
}

void WebGLContext::bindVertexArray(v8::Isolate *cx, JSWebGLVertexArrayObject *array)
{
    GL(BindVertexArray(array ? array->id() : 0));

    m_VertexArray = this->boundObject(WebGLObject::kVertexArray, WGL::VERTEX_ARRAY_BINDING);
}
// }}}

// {{{ Queries
v8::Local<v8::Object> WebGLContext::createQuery(v8::Isolate *cx)
{
    GLuint id = 0;

    if (!m_Lost) {
        GL(GenQueries(1, &id));
    }

    return this->wrap<JSWebGLQuery>(cx, id);
}

void WebGLContext::deleteQuery(v8::Isolate *cx, JSWebGLQuery *query)
{
    /* One that runs is ended first */
    if (query && query->m_Context == this && !query->m_Deleted && query->m_Target != 0) {
        GL(EndQuery(query->m_Target));
        m_Queries.erase(query->m_Target);
        query->m_Target = 0;
    }

    this->deleteObject(query, "deleteQuery");
}

bool WebGLContext::isQuery(v8::Isolate *cx, JSWebGLQuery *query)
{
    return this->isObject(query);
}

void WebGLContext::beginQuery(v8::Isolate *cx, GLenum target, JSWebGLQuery *query)
{
    if (GL_TRY(BeginQuery(target, query->id()))) {
        /* A query that runs is kept, as OpenGL keeps it */
        m_Queries[target] = query->jsObject();
        query->m_Target   = target;
    }
}

void WebGLContext::endQuery(v8::Isolate *cx, GLenum target)
{
    if (!GL_TRY(EndQuery(target))) {
        return;
    }

    auto found = m_Queries.find(target);

    if (found == m_Queries.end()) {
        return;
    }

    if (JSWebGLQuery *query = JSWebGLQuery::GetInstance(found->second)) {
        query->m_Target = 0;
        /* Its result comes in another turn of the loop */
        query->m_Turn = WebGL::Turn();
    }

    m_Queries.erase(found);
}

v8::Local<v8::Object> WebGLContext::getQuery(v8::Isolate *cx, GLenum target, GLenum pname)
{
    GLint id = 0;

    if (pname != WGL::CURRENT_QUERY) {
        this->generateError(WGL::INVALID_ENUM, "getQuery: not a parameter");
        return {};
    }

    if (!GL_TRY(GetQueryiv(target, pname, &id))) {
        return {};
    }

    return this->objectOf(WebGLObject::kQuery, id);
}

v8::Local<v8::Value> WebGLContext::getQueryParameter(v8::Isolate *cx, JSWebGLQuery *query, GLenum pname)
{
    GLuint available = 0, result = 0;

    if (pname != WGL::QUERY_RESULT && pname != WGL::QUERY_RESULT_AVAILABLE) {
        this->generateError(WGL::INVALID_ENUM, "getQueryParameter: not a parameter");
        return v8::Null(cx);
    }

    /* An error for a query that runs, or that never ran */
    if (!GL_TRY(GetQueryObjectuiv(query->id(), WGL::QUERY_RESULT_AVAILABLE, &available))) {
        return v8::Null(cx);
    }

    /* Nothing is there in the turn of the loop it ended in : who waits for it in a loop would wait for ever */
    if (query->m_Turn == WebGL::Turn()) {
        available = 0;
    }

    if (pname == WGL::QUERY_RESULT_AVAILABLE) {
        return v8::Boolean::New(cx, available != 0);
    }

    if (available) {
        GL(GetQueryObjectuiv(query->id(), WGL::QUERY_RESULT, &result));
    }

    return v8::Number::New(cx, result);
}
// }}}

// {{{ Samplers
v8::Local<v8::Object> WebGLContext::createSampler(v8::Isolate *cx)
{
    GLuint id = 0;

    if (!m_Lost) {
        GL(GenSamplers(1, &id));
    }

    return this->wrap<JSWebGLSampler>(cx, id);
}

void WebGLContext::deleteSampler(v8::Isolate *cx, JSWebGLSampler *sampler)
{
    this->deleteObject(sampler, "deleteSampler");
}

bool WebGLContext::isSampler(v8::Isolate *cx, JSWebGLSampler *sampler)
{
    return this->isObject(sampler);
}

void WebGLContext::bindSampler(v8::Isolate *cx, GLuint unit, JSWebGLSampler *sampler)
{
    if (GL_TRY(BindSampler(unit, sampler ? sampler->id() : 0)) && unit < m_Samplers.size()) {
        m_Samplers[unit] = sampler ? sampler->jsObject() : v8::Local<v8::Object>();
    }
}

v8::Local<v8::Value> WebGLContext::getSamplerParameter(v8::Isolate *cx, JSWebGLSampler *sampler, GLenum pname)
{
    GLint value    = 0;
    GLfloat number = 0;

    switch (pname) {
        case WGL::TEXTURE_COMPARE_FUNC:
        case WGL::TEXTURE_COMPARE_MODE:
        case WGL::TEXTURE_MAG_FILTER:
        case WGL::TEXTURE_MIN_FILTER:
        case WGL::TEXTURE_WRAP_R:
        case WGL::TEXTURE_WRAP_S:
        case WGL::TEXTURE_WRAP_T:
            return GL_TRY(GetSamplerParameteriv(sampler->id(), pname, &value))
                       ? v8::Number::New(cx, static_cast<uint32_t>(value))
                       : v8::Null(cx);
        case WGL::TEXTURE_MAX_ANISOTROPY_EXT:
            if (!this->extensionEnabled("EXT_texture_filter_anisotropic")) {
                break;
            }
            [[fallthrough]];
        case WGL::TEXTURE_MAX_LOD:
        case WGL::TEXTURE_MIN_LOD:
            return GL_TRY(GetSamplerParameterfv(sampler->id(), pname, &number)) ? v8::Number::New(cx, number)
                                                                               : v8::Null(cx);
        default:
            break;
    }

    this->generateError(WGL::INVALID_ENUM, "getSamplerParameter: not a parameter");

    return v8::Null(cx);
}
// }}}

// {{{ Sync objects
v8::Local<v8::Object> WebGLContext::fenceSync(v8::Isolate *cx, GLenum condition, GLbitfield flags)
{
    GLsync sync = nullptr;

    if (!this->attempt([&]() { sync = GL_FenceSync(condition, flags); }) || sync == nullptr) {
        return {};
    }

    v8::Local<v8::Object> object = this->wrap<JSWebGLSync>(cx, WebGL::IdOfSync(sync));

    if (!object.IsEmpty()) {
        JSWebGLSync::GetInstance(object)->m_Turn = WebGL::Turn();
    }

    return object;
}

bool WebGLContext::isSync(v8::Isolate *cx, JSWebGLSync *sync)
{
    return this->isObject(sync);
}

void WebGLContext::deleteSync(v8::Isolate *cx, JSWebGLSync *sync)
{
    this->deleteObject(sync, "deleteSync");
}

/*
    A sync object isn't signaled in the turn of the loop it was made in, and
    what it tells doesn't change during one : WebGL asks for it, so that the
    same code does the same with every GPU.
*/
GLenum WebGLContext::clientWaitSync(v8::Isolate *cx, JSWebGLSync *sync, GLbitfield flags, uint64_t timeout)
{
    GLenum result = WGL::WAIT_FAILED;

    /* MAX_CLIENT_WAIT_TIMEOUT_WEBGL is 0 : waiting here would stop the loop */
    if (timeout > 0) {
        this->generateError(WGL::INVALID_OPERATION, "clientWaitSync: the timeout is more than MAX_CLIENT_WAIT_TIMEOUT_WEBGL");
        return WGL::WAIT_FAILED;
    }

#ifdef _WIN32
    /*
        Direct3D 11 can keep the end of its commands until something else is sent : asked without a flush,
        the sync object of a page that only waits for it may never be done
    */
    flags |= WGL::SYNC_FLUSH_COMMANDS_BIT;
#endif

    if (!this->attempt([&]() { result = GL_ClientWaitSync(WebGL::SyncOf(sync->id()), flags, 0); })) {
        return WGL::WAIT_FAILED;
    }

    if (result == WGL::ALREADY_SIGNALED || result == WGL::CONDITION_SATISFIED) {
        if (!sync->m_Signaled && sync->m_Turn == WebGL::Turn()) {
            return WGL::TIMEOUT_EXPIRED;
        }

        sync->m_Signaled = true;
    }

    return result;
}

void WebGLContext::waitSync(v8::Isolate *cx, JSWebGLSync *sync, GLbitfield flags, int64_t timeout)
{
    /* Nothing to wait for : what is drawn after is drawn after */
    GL(WaitSync(WebGL::SyncOf(sync->id()), flags, static_cast<GLuint64>(timeout)));
}

v8::Local<v8::Value> WebGLContext::getSyncParameter(v8::Isolate *cx, JSWebGLSync *sync, GLenum pname)
{
    GLint value    = 0;
    GLsizei length = 0;

    switch (pname) {
        case WGL::OBJECT_TYPE:
        case WGL::SYNC_STATUS:
        case WGL::SYNC_CONDITION:
        case WGL::SYNC_FLAGS:
            break;
        default:
            this->generateError(WGL::INVALID_ENUM, "getSyncParameter: not a parameter");
            return v8::Null(cx);
    }

    if (!GL_TRY(GetSynciv(WebGL::SyncOf(sync->id()), pname, 1, &length, &value))) {
        return v8::Null(cx);
    }

    if (pname == WGL::SYNC_STATUS) {
#ifdef _WIN32
        /* ANGLE asks without a flush, see clientWaitSync() */
        GLenum waited = WGL::TIMEOUT_EXPIRED;

        if (value != static_cast<GLint>(WGL::SIGNALED)
            && this->attempt([&]() {
                   waited = GL_ClientWaitSync(WebGL::SyncOf(sync->id()), WGL::SYNC_FLUSH_COMMANDS_BIT, 0);
               })
            && (waited == WGL::ALREADY_SIGNALED || waited == WGL::CONDITION_SATISFIED)) {
            value = WGL::SIGNALED;
        }
#endif

        if (value == static_cast<GLint>(WGL::SIGNALED) && !sync->m_Signaled && sync->m_Turn == WebGL::Turn()) {
            value = WGL::UNSIGNALED;
        } else if (value == static_cast<GLint>(WGL::SIGNALED)) {
            sync->m_Signaled = true;
        }
    }

    return v8::Number::New(cx, static_cast<uint32_t>(value));
}
// }}}

// {{{ Transform feedback
v8::Local<v8::Object> WebGLContext::createTransformFeedback(v8::Isolate *cx)
{
    GLuint id = 0;

    if (!m_Lost) {
        GL(GenTransformFeedbacks(1, &id));
    }

    v8::Local<v8::Object> object = this->wrap<JSWebGLTransformFeedback>(cx, id);

    if (!object.IsEmpty() && !m_Lost) {
        JSWebGLTransformFeedback::GetInstance(object)->m_Buffers.resize(m_FeedbackBuffers.size());
    }

    return object;
}

void WebGLContext::deleteTransformFeedback(v8::Isolate *cx, JSWebGLTransformFeedback *tf)
{
    GLuint id = tf ? tf->id() : 0;

    if (tf == nullptr) {
        return;
    }

    if (tf->m_Context != this) {
        this->generateError(WGL::INVALID_OPERATION, "an object of another context");
        return;
    }

    /* OpenGL refuses to delete one that runs */
    if (tf->m_Deleted || !GL_TRY(DeleteTransformFeedbacks(1, &id))) {
        return;
    }

    tf->m_Deleted = true;
    m_Names[WebGLObject::kTransformFeedback].erase(id);
    this->syncDeleted(tf);
}

bool WebGLContext::isTransformFeedback(v8::Isolate *cx, JSWebGLTransformFeedback *tf)
{
    return this->isObject(tf);
}

void WebGLContext::bindTransformFeedback(v8::Isolate *cx, GLenum target, JSWebGLTransformFeedback *tf)
{
    GL(BindTransformFeedback(target, tf ? tf->id() : 0));

    m_TransformFeedback = this->boundObject(WebGLObject::kTransformFeedback, WGL::TRANSFORM_FEEDBACK_BINDING);
    this->syncBuffer(WGL::TRANSFORM_FEEDBACK_BUFFER);
}

void WebGLContext::transformFeedbackVaryings(v8::Isolate *cx, JSWebGLProgram *program,
                                             const std::vector<std::string> &varyings, GLenum bufferMode)
{
    std::vector<const GLchar *> names;

    for (const std::string &name : varyings) {
        names.push_back(name.c_str());
    }

    GL(TransformFeedbackVaryings(program->id(), names.size(), names.data(), bufferMode));
}

v8::Local<v8::Object> WebGLContext::getTransformFeedbackVarying(v8::Isolate *cx, JSWebGLProgram *program, GLuint index)
{
    GLint longest  = 0, size = 0;
    GLsizei length = 0;
    GLenum type    = 0;

    GL(GetProgramiv(program->id(), kGL_TRANSFORM_FEEDBACK_VARYING_MAX_LENGTH, &longest));

    std::vector<char> name(std::max(longest, 1) + 1);

    if (!GL_TRY(GetTransformFeedbackVarying(program->id(), index, name.size(), &length, &size, &type, name.data()))) {
        return {};
    }

    return NewActiveInfo(cx, std::string(name.data(), length).c_str(), size, type);
}
// }}}

} // namespace Binding
} // namespace Nidium

#endif
