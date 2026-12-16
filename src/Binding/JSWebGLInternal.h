/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jswebglinternal_h__
#define binding_jswebglinternal_h__

/*
    What the two files of the binding of WebGL written by hand share
    (JSWebGL.cpp, JSWebGL2.cpp) : how they call OpenGL, what they make
    values of JS with, and the templates of WebGLContext.
*/

#include <algorithm>
#include <cstring>

#include "Binding/JSWebGL.h"
#include "Binding/JSWebGLCall.h"

namespace Nidium {
namespace Binding {

#define GL(FN) GL_CALL(this, FN)
#define GL_RET(FN, RET) GL_CALL_RET(this, FN, RET)
/* A call that can fail : true when OpenGL took it. Its error is one of the context, as any other */
#define GL_TRY(FN) this->attempt([&]() { GL_##FN; })

/* What the IDL of WebGL doesn't name */
static constexpr GLenum kGL_EXTENSIONS                     = 0x1F03;
static constexpr GLenum kGL_REQUESTABLE_EXTENSIONS_ANGLE   = 0x93A8;
static constexpr GLenum kGL_INFO_LOG_LENGTH                = 0x8B84;
static constexpr GLenum kGL_ACTIVE_UNIFORM_MAX_LENGTH      = 0x8B87;
static constexpr GLenum kGL_ACTIVE_ATTRIBUTE_MAX_LENGTH    = 0x8B8A;
static constexpr GLenum kGL_NUM_COMPRESSED_TEXTURE_FORMATS = 0x86A2;
static constexpr GLenum kGL_TRANSLATED_SHADER_SOURCE_LENGTH_ANGLE = 0x93A0;
static constexpr GLenum kGL_HALF_FLOAT_OES                 = 0x8D61;

namespace WebGL {
/* A sync object is a pointer for OpenGL : ANGLE makes it of a number, which is what an object keeps */
inline GLsync SyncOf(GLuint id)
{
    return reinterpret_cast<GLsync>(static_cast<uintptr_t>(id));
}

inline GLuint IdOfSync(GLsync sync)
{
    return static_cast<GLuint>(reinterpret_cast<uintptr_t>(sync));
}
} // namespace WebGL

// {{{ Values
static inline void Trace(JSTracer *trc, JSHeap<v8::Object> &object, const char *name)
{
    if (object) {
        object.trace(trc);
    }
}

static inline v8::Local<v8::Object> NewFloat32Array(v8::Isolate *cx, const GLfloat *values, size_t count)
{
    v8::Local<v8::Object> array = v8::Float32Array::New(v8::ArrayBuffer::New(cx, (count) * 4), 0, count);

    if (!array.IsEmpty()) {
        memcpy(static_cast<float *>(JSUtils::ViewData(array)), values, count * sizeof(GLfloat));
    }

    return array;
}

static inline v8::Local<v8::Object> NewInt32Array(v8::Isolate *cx, const GLint *values, size_t count)
{
    v8::Local<v8::Object> array = v8::Int32Array::New(v8::ArrayBuffer::New(cx, (count) * 4), 0, count);

    if (!array.IsEmpty()) {
        memcpy(static_cast<int32_t *>(JSUtils::ViewData(array)), values, count * sizeof(GLint));
    }

    return array;
}

static inline v8::Local<v8::Object> NewUint32Array(v8::Isolate *cx, const GLint *values, size_t count)
{
    v8::Local<v8::Object> array = v8::Uint32Array::New(v8::ArrayBuffer::New(cx, (count) * 4), 0, count);

    if (!array.IsEmpty()) {
        memcpy(static_cast<uint32_t *>(JSUtils::ViewData(array)), values, count * sizeof(GLint));
    }

    return array;
}

static inline v8::Local<v8::Object> NewBooleanArray(v8::Isolate *cx, const GLint *values, size_t count)
{
    std::vector<v8::Local<v8::Value>> items;

    for (size_t i = 0; i < count; i++) {
        items.push_back(v8::Boolean::New(cx, values[i] != 0)); if (false) {
            return {};
        }
    }

    return JSUtils::NewArray(cx, items);
}

/* A name in a list of names separated by spaces, as OpenGL gives its extensions */
static inline bool HasWord(const char *list, const char *word)
{
    size_t length = strlen(word);

    for (const char *found = list ? strstr(list, word) : nullptr; found != nullptr; found = strstr(found + 1, word)) {
        if ((found == list || found[-1] == ' ') && (found[length] == ' ' || found[length] == '\0')) {
            return true;
        }
    }

    return false;
}

static inline v8::Local<v8::Value> ObjectOrNull(v8::Local<v8::Object> object)
{
    if (object.IsEmpty()) {
        return v8::Null(v8::Isolate::GetCurrent());
    }

    return object;
}

static inline bool DefineValue(v8::Isolate *cx, v8::Local<v8::Object> object, const char *name, v8::Local<v8::Value> value)
{
    return JSUtils::DefineProperty(cx, object, name, value, JSPROP_ENUMERATE | JSPROP_READONLY | JSPROP_PERMANENT);
}

static inline bool DefineNumber(v8::Isolate *cx, v8::Local<v8::Object> object, const char *name, double number)
{
    v8::Local<v8::Value> value = v8::Number::New(cx, number);

    return DefineValue(cx, object, name, value);
}

static inline bool DefineConstants(v8::Isolate *cx, v8::Local<v8::Object> object, const WebGL::Constant *constants)
{
    for (; constants->name != nullptr; constants++) {
        if (!DefineNumber(cx, object, constants->name, constants->value)) {
            return false;
        }
    }

    return true;
}

/* What getActiveAttrib() and getActiveUniform() give : a name, a size and a type */
static inline v8::Local<v8::Object> NewActiveInfo(v8::Isolate *cx, const char *name, GLint size, GLenum type)
{
    v8::Local<v8::Object> info = JSWebGLActiveInfo::CreateObject(cx);
    v8::Local<v8::Value> text;

    if (info.IsEmpty()) {
        return {};
    }

    v8::Local<v8::String> string = JSUtils::NewString(cx, name);

    if (string.IsEmpty()) {
        return {};
    }

    text = string;

    if (!DefineValue(cx, info, "name", text) || !DefineNumber(cx, info, "size", size)
        || !DefineNumber(cx, info, "type", type)) {
        return {};
    }

    return info;
}
// }}}

// {{{ Templates of WebGLContext
template <typename F>
bool WebGLContext::attempt(F &&call)
{
    if (!this->useANGLE()) {
        return false;
    }

    /* The errors of the calls before aren't the ones of this one */
    this->drainErrors();
    call();

    return this->drainErrors() == 0;
}

template <typename T, typename... Args>
v8::Local<v8::Object> WebGLContext::wrap(v8::Isolate *cx, GLuint id, Args... args)
{
    /* A lost context makes objects too, which are nothing */
    if (m_Lost || id == 0) {
        return m_Lost ? T::CreateObject(cx, new T(nullptr, 0, args...)) : v8::Local<v8::Object>();
    }

    return T::CreateObject(cx, new T(this, id, args...));
}

template <typename T>
void WebGLContext::deleteObject(T *object, const char *function)
{
    if (!object) {
        return;
    }

    if (object->m_Context != this) {
        this->generateError(WGL::INVALID_OPERATION, "an object of another context");
        return;
    }

    if (object->m_Deleted || !this->useANGLE()) {
        return;
    }

    object->m_Deleted = true;
    this->deleteName(object->m_Type, object->m_Id);

    if (object->m_Type == WebGLObject::kProgram || object->m_Type == WebGLObject::kShader) {
        /* The program in use, a shader of a program : gone when they aren't used anymore */
        m_Zombies.push_back(object);
        this->sweepDeleted();
    } else {
        m_Names[object->m_Type].erase(object->m_Id);
        this->syncDeleted(object);
    }
}

template <typename T>
bool WebGLContext::isObject(T *object)
{
    GLboolean result = GL_FALSE;

    if (!object || object->m_Context != this || object->m_Id == 0 || m_Lost || !this->useANGLE()) {
        return false;
    }

    /* A program or a shader that was deleted is one until OpenGL doesn't use it anymore */
    if (object->m_Deleted && object->m_Type != WebGLObject::kProgram && object->m_Type != WebGLObject::kShader) {
        return false;
    }

    /* A name is an object once it was bound */
    switch (object->m_Type) {
        case WebGLObject::kBuffer: result = GL_IsBuffer(object->m_Id); break;
        case WebGLObject::kFramebuffer: result = GL_IsFramebuffer(object->m_Id); break;
        case WebGLObject::kProgram: result = GL_IsProgram(object->m_Id); break;
        case WebGLObject::kRenderbuffer: result = GL_IsRenderbuffer(object->m_Id); break;
        case WebGLObject::kShader: result = GL_IsShader(object->m_Id); break;
        case WebGLObject::kTexture: result = GL_IsTexture(object->m_Id); break;
        case WebGLObject::kVertexArray:
            result = m_Version == 1 ? GL_IsVertexArrayOES(object->m_Id) : GL_IsVertexArray(object->m_Id);
            break;
        case WebGLObject::kQuery: result = GL_IsQuery(object->m_Id); break;
        case WebGLObject::kSampler: result = GL_IsSampler(object->m_Id); break;
        case WebGLObject::kSync: result = GL_IsSync(WebGL::SyncOf(object->m_Id)); break;
        case WebGLObject::kTransformFeedback: result = GL_IsTransformFeedback(object->m_Id); break;
        default: break;
    }

    return result != GL_FALSE;
}
// }}}

} // namespace Binding
} // namespace Nidium

#endif
