/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSWebGL.h"

#ifdef NIDIUM_WEBGL_ANGLE

/*
    What isn't generated of the binding of WebGL (see JSWebGL.h) : the
    objects, what the context keeps of the state of OpenGL, and the methods
    the IDL can't pair with a function of OpenGL. The natives that call them
    are generated (tools/webgl), with the conversions of their arguments.

    What WebGL asks that OpenGL ES doesn't do is mostly done by ANGLE : its
    context has the validation of WebGL (EGL_CONTEXT_WEBGL_COMPATIBILITY_ANGLE).
    Left to this file : whose object is whose, the objects that are deleted,
    the errors of its own, the parameters of pixelStorei() that are WebGL's,
    and everything that returns a JS value.
*/

#include <algorithm>
#include <cmath>
#include <cstring>

#include "Binding/JSCanvas.h"
#include "Binding/JSCanvas2DContext.h"
#include "Binding/JSImage.h"
#include "Binding/JSWebGLCall.h"
#include "Graphics/Image.h"
#include "Graphics/SkiaContext.h"

#include "include/core/SkImage.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkSurface.h"

#include <js/Symbol.h>

/* KHR_debug, for NIDIUM_WEBGL_DEBUG : the headers of the system don't have its callback type */
extern "C" {
typedef void (*NidiumGLDebugCallback)(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length,
                                      const GLchar *message, const void *userParam);
void GL_DebugMessageCallbackKHR(NidiumGLDebugCallback callback, const void *userParam);
}

using Nidium::Graphics::CanvasHandler;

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

// {{{ Runtime
namespace WebGL {

bool NotA(JSContext *cx, const char *what, const char *expected)
{
    std::string message = std::string(what) + " is not a " + expected;

    return JSUtils::ThrowTypeError(cx, message.c_str());
}

bool MissingArguments(JSContext *cx, unsigned required, unsigned given)
{
    std::string message = std::to_string(required) + " argument" + (required > 1 ? "s" : "") + " required, "
                          + std::to_string(given) + " given";

    return JSUtils::ThrowTypeError(cx, message.c_str());
}

bool ToItems(JSContext *cx, JS::HandleValue v, JS::MutableHandleValueVector items, const char *what)
{
    JS::RootedValue item(cx);
    bool isArray = false;

    if (!v.isObject()) {
        return NotA(cx, what, "list");
    }

    if (!JS::IsArrayObject(cx, v, &isArray)) {
        return false;
    }

    if (isArray) {
        /* What nearly everything gives : read without its iterator */
        JS::RootedObject array(cx, &v.toObject());
        uint32_t length;

        if (!JS::GetArrayLength(cx, array, &length) || !items.reserve(length)) {
            return false;
        }

        for (uint32_t i = 0; i < length; i++) {
            if (!JS_GetElement(cx, array, i, &item)) {
                return false;
            }

            items.infallibleAppend(item);
        }

        return true;
    }

    JS::ForOfIterator iterator(cx);

    if (!iterator.init(v, JS::ForOfIterator::AllowNonIterable)) {
        return false;
    }

    if (!iterator.valueIsIterable()) {
        return NotA(cx, what, "list");
    }

    while (true) {
        bool done;

        if (!iterator.next(&item, &done)) {
            return false;
        }

        if (done) {
            return true;
        }

        if (!items.append(item)) {
            return false;
        }
    }
}

bool Bytes::from(JSContext *cx, JS::HandleValue v, bool nullable, bool views, const char *what)
{
    if (v.isNullOrUndefined() && nullable) {
        return true;
    }

    if (v.isObject()) {
        JSObject *obj = &v.toObject();

        if (JS_IsArrayBufferViewObject(obj)
            || (!views && (JS::IsArrayBufferObject(obj) || JS::IsSharedArrayBufferObject(obj)))) {
            m_Object = obj;

            return true;
        }
    }

    return NotA(cx, what, views ? "view of a buffer (a typed array, a DataView)" : "buffer, nor a view of one");
}

uint8_t *Bytes::data() const
{
    JS::AutoCheckCannotGC nogc;
    bool shared;
    size_t length;
    uint8_t *data = nullptr;

    if (!m_Object) {
        return nullptr;
    }

    if (JS_IsArrayBufferViewObject(m_Object)) {
        return static_cast<uint8_t *>(JS_GetArrayBufferViewData(m_Object, &shared, nogc));
    }

    if (JS::IsArrayBufferObject(m_Object)) {
        JS::GetArrayBufferLengthAndData(m_Object, &length, &shared, &data);
    } else {
        JS::GetSharedArrayBufferLengthAndData(m_Object, &length, &shared, &data);
    }

    return data;
}

size_t Bytes::length() const
{
    bool shared;
    size_t length = 0;
    uint8_t *data;

    if (!m_Object) {
        return 0;
    }

    if (JS_IsArrayBufferViewObject(m_Object)) {
        return JS_GetArrayBufferViewByteLength(m_Object);
    }

    if (JS::IsArrayBufferObject(m_Object)) {
        JS::GetArrayBufferLengthAndData(m_Object, &length, &shared, &data);
    } else {
        JS::GetSharedArrayBufferLengthAndData(m_Object, &length, &shared, &data);
    }

    return length;
}

JS::Scalar::Type Bytes::type() const
{
    if (m_Object && JS_IsTypedArrayObject(m_Object)) {
        return JS_GetArrayBufferViewType(m_Object);
    }

    return JS::Scalar::MaxTypedArrayViewType;
}

size_t Bytes::elementSize() const
{
    JS::Scalar::Type type = this->type();

    return type == JS::Scalar::MaxTypedArrayViewType ? 1 : JS::Scalar::byteSize(type);
}

const bool Debugging = getenv("NIDIUM_WEBGL_DEBUG") != nullptr;

void DebugEnter(JSContext *cx, const JS::CallArgs &args, WebGLContext *context)
{
    JS::RootedString name(cx);
    JS::RootedFunction function(cx, JS_ValueToFunction(cx, args.calleev()));

    if (function && JS_GetFunctionId(cx, function, &name) && name) {
        JS::UniqueChars chars = JS_EncodeStringToUTF8(cx, name);

        context->debugEnter(chars ? chars.get() : "?");
    } else {
        JS_ClearPendingException(cx);
        context->debugEnter("?");
    }
}

void DebugLeave(WebGLContext *context)
{
    context->debugLeave();
}

WebGLContext *ContextOf(JSContext *cx, JS::HandleValue thisv)
{
    if (thisv.isObject()) {
        if (JSWebGLRenderingContext *context = JSWebGLRenderingContext::GetInstance(&thisv.toObject())) {
            context->calledFrom(nullptr);

            return context;
        }
    }

    JSUtils::ThrowTypeError(cx, "Illegal invocation : not a WebGLRenderingContext");

    return nullptr;
}

WebGLContext *ContextOfExtension(JSContext *cx, JS::HandleValue thisv, int extension)
{
    if (thisv.isObject()) {
        JSWebGLExtension *object = JSWebGLExtension::GetInstance(&thisv.toObject());

        if (object && object->m_Index == extension) {
            object->m_Context->calledFrom(object);

            return object->m_Context;
        }
    }

    JSUtils::ThrowTypeError(cx, "Illegal invocation : not the object of this extension");

    return nullptr;
}

} // namespace WebGL
// }}}

// {{{ Helpers
static void Trace(JSTracer *trc, JS::Heap<JSObject *> &object, const char *name)
{
    if (object) {
        JS::TraceEdge(trc, &object, name);
    }
}

static JSObject *NewFloat32Array(JSContext *cx, const GLfloat *values, size_t count)
{
    JS::RootedObject array(cx, JS_NewFloat32Array(cx, count));

    if (array) {
        JS::AutoCheckCannotGC nogc;
        bool shared;

        memcpy(JS_GetFloat32ArrayData(array, &shared, nogc), values, count * sizeof(GLfloat));
    }

    return array;
}

static JSObject *NewInt32Array(JSContext *cx, const GLint *values, size_t count)
{
    JS::RootedObject array(cx, JS_NewInt32Array(cx, count));

    if (array) {
        JS::AutoCheckCannotGC nogc;
        bool shared;

        memcpy(JS_GetInt32ArrayData(array, &shared, nogc), values, count * sizeof(GLint));
    }

    return array;
}

static JSObject *NewUint32Array(JSContext *cx, const GLint *values, size_t count)
{
    JS::RootedObject array(cx, JS_NewUint32Array(cx, count));

    if (array) {
        JS::AutoCheckCannotGC nogc;
        bool shared;

        memcpy(JS_GetUint32ArrayData(array, &shared, nogc), values, count * sizeof(GLint));
    }

    return array;
}

static JSObject *NewBooleanArray(JSContext *cx, const GLint *values, size_t count)
{
    JS::RootedValueVector items(cx);

    for (size_t i = 0; i < count; i++) {
        if (!items.append(JS::BooleanValue(values[i] != 0))) {
            return nullptr;
        }
    }

    return JS::NewArrayObject(cx, items);
}

/* A name in a list of names separated by spaces, as OpenGL gives its extensions */
static bool HasWord(const char *list, const char *word)
{
    size_t length = strlen(word);

    for (const char *found = list ? strstr(list, word) : nullptr; found != nullptr; found = strstr(found + 1, word)) {
        if ((found == list || found[-1] == ' ') && (found[length] == ' ' || found[length] == '\0')) {
            return true;
        }
    }

    return false;
}

static JS::Value ObjectOrNull(JSObject *object)
{
    return object ? JS::ObjectValue(*object) : JS::NullValue();
}

static bool DefineValue(JSContext *cx, JS::HandleObject object, const char *name, JS::HandleValue value)
{
    return JS_DefineProperty(cx, object, name, value, JSPROP_ENUMERATE | JSPROP_READONLY | JSPROP_PERMANENT);
}

static bool DefineNumber(JSContext *cx, JS::HandleObject object, const char *name, double number)
{
    JS::RootedValue value(cx, JS::NumberValue(number));

    return DefineValue(cx, object, name, value);
}

static bool DefineConstants(JSContext *cx, JS::HandleObject object, const WebGL::Constant *constants)
{
    for (; constants->name != nullptr; constants++) {
        if (!DefineNumber(cx, object, constants->name, constants->value)) {
            return false;
        }
    }

    return true;
}
// }}}

// {{{ Objects
WebGLObject::WebGLObject(WebGLContext *context, Type type, GLuint id) : m_Context(context), m_Type(type), m_Id(id)
{
    /* Made by a lost context : the object of none */
    if (!context) {
        return;
    }

    m_Next = context->m_Objects;

    if (m_Next) {
        m_Next->m_Previous = this;
    }

    context->m_Objects            = this;
    context->m_Names[type][id] = this;
}

WebGLObject::~WebGLObject()
{
    /* Nothing is left of the objects of a context that went first */
    if (m_Context) {
        m_Context->forget(this);
    }
}

void JSWebGLShader::trace(JSTracer *trc)
{
    if (m_Source) {
        JS::TraceEdge(trc, &m_Source, "WebGLShader source");
    }
}

void JSWebGLProgram::trace(JSTracer *trc)
{
    Trace(trc, m_Shaders[0], "WebGLProgram shader");
    Trace(trc, m_Shaders[1], "WebGLProgram shader");
}

void JSWebGLFramebuffer::trace(JSTracer *trc)
{
    for (auto &attachment : m_Attachments) {
        Trace(trc, attachment.second, "WebGLFramebuffer attachment");
    }
}

void WebGLVertexArrayState::trace(JSTracer *trc)
{
    Trace(trc, elements, "vertex array elements");

    for (auto &buffer : attributes) {
        Trace(trc, buffer, "vertex array attribute");
    }
}

JSWebGLUniformLocation::JSWebGLUniformLocation(JSWebGLProgram *program, GLint location, const std::string &name)
    : m_Program(program->jsObject()), m_Links(program->m_Links), m_Location(location), m_Name(name)
{
}

void JSWebGLUniformLocation::jsTrace(class JSTracer *trc)
{
    Trace(trc, m_Program, "WebGLUniformLocation program");
}

JSWebGLProgram *JSWebGLUniformLocation::program() const
{
    return JSWebGLProgram::GetInstance(m_Program);
}

void JSWebGLExtension::RegisterObject(JSContext *cx)
{
    JS::RootedObject global(cx, JS::CurrentGlobalOrNull(cx));

    /* No interface object : the extensions of WebGL have none */
    if (JSWebGLExtension::ExposeClass<0>(cx, "WebGLExtension")) {
        JS_DeleteProperty(cx, global, "WebGLExtension");
    }
}

void JSWebGLExtension::jsTrace(class JSTracer *trc)
{
    Trace(trc, m_ContextObject, "WebGLExtension context");
}
// }}}

// {{{ Context
WebGLContext::WebGLContext(CanvasHandler *handler, struct JSContext *cx, int width, int height,
                           Interface::UIInterface *ui, const Attributes &attributes, int version)
    : Graphics::Canvas3DContext(handler, cx, width, height, ui, attributes), m_Version(version)
{
    this->setup();
}

void WebGLContext::setup()
{
    size_t count = 0;

    GL(GetIntegerv(WGL::MAX_VERTEX_ATTRIBS, &m_MaxVertexAttribs));
    GL(GetIntegerv(WGL::MAX_COMBINED_TEXTURE_IMAGE_UNITS, &m_MaxTextureUnits));

    /* Also for a context that is restored : nothing of the one before is kept */
    m_DefaultVertexArray = WebGLVertexArrayState();
    m_DefaultVertexArray.resize(m_MaxVertexAttribs);
    m_Textures.clear();
    m_Textures.resize(static_cast<size_t>(m_MaxTextureUnits) * 2);

    Extensions(&count);
    m_Extensions.resize(count);

    this->updateExtensions();

    if (WebGL::Debugging && this->useANGLE()) {
        /* ANGLE says why it refuses a call, right when it does */
        if (!HasWord(reinterpret_cast<const char *>(GL_GetString(kGL_EXTENSIONS)), "GL_KHR_debug")) {
            GL_RequestExtensionANGLE("GL_KHR_debug");
        }

        GL_Enable(0x92E0 /* GL_DEBUG_OUTPUT_KHR */);
        GL_Enable(0x8242 /* GL_DEBUG_OUTPUT_SYNCHRONOUS_KHR */);
        static bool listed = false;

        if (!listed) {
            listed = true;
            fprintf(stderr, "WebGL: enabled: %s\nWebGL: can be enabled: %s\n", GL_GetString(kGL_EXTENSIONS),
                    GL_GetString(kGL_REQUESTABLE_EXTENSIONS_ANGLE));
        }

        GL_DebugMessageCallbackKHR(
            [](GLenum, GLenum, GLuint, GLenum, GLsizei, const GLchar *message, const void *context) {
                static_cast<WebGLContext *>(const_cast<void *>(context))->debugMessage(message);
            },
            this);
    }
}

WebGLContext::~WebGLContext()
{
    /* The names of its objects go with the context of OpenGL */
    for (WebGLObject *object = m_Objects; object != nullptr; object = object->m_Next) {
        object->m_Context = nullptr;
    }
}

void WebGLContext::trace(JSTracer *trc)
{
    Trace(trc, m_ArrayBuffer, "WebGL array buffer");
    Trace(trc, m_Framebuffer, "WebGL framebuffer");
    Trace(trc, m_Renderbuffer, "WebGL renderbuffer");
    Trace(trc, m_Program, "WebGL program");
    Trace(trc, m_VertexArray, "WebGL vertex array");

    for (auto &texture : m_Textures) {
        Trace(trc, texture, "WebGL texture");
    }

    m_DefaultVertexArray.trace(trc);

    for (auto &extension : m_Extensions) {
        Trace(trc, extension.object, "WebGL extension");
    }
}

static const char *ErrorName(GLenum error)
{
    switch (error) {
        case WGL::INVALID_ENUM: return "INVALID_ENUM";
        case WGL::INVALID_VALUE: return "INVALID_VALUE";
        case WGL::INVALID_OPERATION: return "INVALID_OPERATION";
        case WGL::INVALID_FRAMEBUFFER_OPERATION: return "INVALID_FRAMEBUFFER_OPERATION";
        case WGL::OUT_OF_MEMORY: return "OUT_OF_MEMORY";
        case WGL::CONTEXT_LOST_WEBGL: return "CONTEXT_LOST_WEBGL";
        default: return "an error that isn't one of WebGL";
    }
}

void WebGLContext::debugEnter(const char *function)
{
    m_DebugFunction = function;
    m_DebugMessage.clear();
}

void WebGLContext::debugLeave()
{
    /* What OpenGL refused is told now, with the name of the method */
    if (!m_Lost) {
        this->drainErrors();
    }

    m_DebugFunction.clear();
}

void WebGLContext::debugMessage(const char *message)
{
    m_DebugMessage = message;
}

void WebGLContext::generateError(GLenum error, const char *message)
{
    if (WebGL::Debugging) {
        const char *text = message ? message : m_DebugMessage.c_str();

        fprintf(stderr, "WebGL: %s: %s%s%s\n", m_DebugFunction.empty() ? "?" : m_DebugFunction.c_str(),
                ErrorName(error), *text ? " : " : "", text);
        m_DebugMessage.clear();
    }

    /* As the flags of OpenGL : each error once until it's read */
    if (std::find(m_Errors.begin(), m_Errors.end(), error) == m_Errors.end()) {
        m_Errors.push_back(error);
    }
}

/* The errors OpenGL has are the ones of the context from now on */
int WebGLContext::drainErrors()
{
    int count = 0;

    if (!this->useANGLE()) {
        return 0;
    }

    /* Not for ever : a context that is lost for OpenGL keeps giving one */
    for (int i = 0; i < 8; i++) {
        GLenum error = GL_GetError();

        if (error == 0) {
            break;
        }

        this->generateError(error, nullptr);
        count++;
    }

    return count;
}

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

GLenum WebGLContext::getError(JSContext *cx)
{
    GLenum error = 0;

    if (m_Lost && !m_LostErrorGiven) {
        m_LostErrorGiven = true;

        return WGL::CONTEXT_LOST_WEBGL;
    }

    /* The ones of the binding : a lost context has them too (loseContext() twice) */
    if (!m_Errors.empty()) {
        error = m_Errors.front();
        m_Errors.erase(m_Errors.begin());

        return error;
    }

    if (m_Lost) {
        return 0;
    }

    GL_RET(GetError(), error);

    return error;
}

bool WebGLContext::isContextLost(JSContext *cx)
{
    return m_Lost;
}

/*
    WEBGL_lose_context. The context is lost at once : its objects are the
    ones of no context anymore, nothing is bound, no extension is enabled,
    and every method does what the IDL says for a lost context. The context
    of OpenGL stays until another one replaces it (the canvas shows what it
    had). The canvas is told later, from the loop (JSCanvas::onMessage()) :
    its webglcontextlost event, which a listener cancels to say that the
    context can be restored, then restoreContext() asks for it, and the
    canvas gets webglcontextrestored once it is.
*/
void WebGLContext::loseContext(JSContext *cx)
{
    if (m_Lost) {
        this->generateError(WGL::INVALID_OPERATION, "loseContext: the context is lost already");
        return;
    }

    for (WebGLObject *object = m_Objects; object != nullptr;) {
        WebGLObject *next = object->m_Next;

        object->m_Context  = nullptr;
        object->m_Previous = nullptr;
        object->m_Next     = nullptr;
        object             = next;
    }

    m_Objects = nullptr;
    m_Zombies.clear();

    for (auto &names : m_Names) {
        names.clear();
    }

    m_ArrayBuffer  = nullptr;
    m_Framebuffer  = nullptr;
    m_Renderbuffer = nullptr;
    m_Program      = nullptr;
    m_VertexArray  = nullptr;

    for (auto &texture : m_Textures) {
        texture = nullptr;
    }

    m_DefaultVertexArray = WebGLVertexArrayState();
    m_DefaultVertexArray.resize(m_MaxVertexAttribs);

    /*
        The objects of the extensions are lost for good, getExtension() makes
        others once the context is restored. But the one of this extension,
        which is what restores it.
    */
    size_t count = 0;
    const WebGL::ExtensionInfo *extensions = Extensions(&count);

    for (size_t i = 0; i < count; i++) {
        if (strcmp(extensions[i].name, "WEBGL_lose_context") == 0) {
            continue;
        }

        if (m_Extensions[i].object) {
            if (JSWebGLExtension *extension = JSWebGLExtension::GetInstance(m_Extensions[i].object)) {
                extension->m_Lost = true;
            }
        }

        m_Extensions[i].object  = nullptr;
        m_Extensions[i].enabled = false;
    }

    m_Errors.clear();
    m_Lost           = true;
    m_LostErrorGiven = false;
    m_Restorable     = false;
    m_Restoring      = false;

    if (m_Handler) {
        Core::Args args;

        m_Handler->fireEvent<CanvasHandler>(CanvasHandler::WEBGLCONTEXTLOST_EVENT, args, true);
    }
}

void WebGLContext::contextLostEventFired(bool prevented)
{
    m_Restorable = m_Lost && prevented;
}

void WebGLContext::restoreContext(JSContext *cx)
{
    if (!m_Lost) {
        this->generateError(WGL::INVALID_OPERATION, "restoreContext: the context isn't lost");
        return;
    }

    /* Asked twice : once is enough, and no error */
    if (m_Restoring) {
        return;
    }

    if (!m_Restorable) {
        this->generateError(WGL::INVALID_OPERATION,
                            "restoreContext: no listener of webglcontextlost called preventDefault()");
        return;
    }

    m_Restoring = true;

    if (m_Handler) {
        Core::Args args;

        m_Handler->fireEvent<CanvasHandler>(CanvasHandler::WEBGLCONTEXTRESTORED_EVENT, args, true);
    }
}

bool WebGLContext::restoreLostContext()
{
    if (!m_Lost || !this->recreateContext()) {
        return false;
    }

    m_Lost                   = false;
    m_LostErrorGiven         = false;
    m_Restorable             = false;
    m_Restoring              = false;
    m_UnpackFlipY            = false;
    m_UnpackPremultiplyAlpha = false;
    m_SizedFloatRGBA         = false;
    m_SizedFloatRGB          = false;
    m_UnpackColorspace       = WGL::BROWSER_DEFAULT_WEBGL;
    m_UnpackAlignment        = 4;
    m_PackAlignment          = 4;
    m_Errors.clear();

    this->setup();

    return true;
}

JSObject *WebGLContext::getContextAttributes(JSContext *cx)
{
    if (m_Lost) {
        return nullptr;
    }

    JS::RootedObject attributes(cx, JS_NewPlainObject(cx));
    /*
        What the drawing buffer is : what was asked for, but for what is drawn
        in it, which a canvas of nidium always keeps
    */
    const Attributes &has = this->getAttributes();
    const struct {
        const char *name;
        bool value;
    } values[] = {
        {"alpha", has.alpha}, {"depth", has.depth}, {"stencil", has.stencil}, {"antialias", has.antialias},
        {"premultipliedAlpha", has.premultipliedAlpha}, {"preserveDrawingBuffer", true},
        {"failIfMajorPerformanceCaveat", false}, {"desynchronized", false},
    };

    if (!attributes) {
        return nullptr;
    }

    for (const auto &value : values) {
        if (!JS_DefineProperty(cx, attributes, value.name, value.value ? JS::TrueHandleValue : JS::FalseHandleValue,
                               JSPROP_ENUMERATE)) {
            return nullptr;
        }
    }

    JS::RootedString preference(cx, JS_NewStringCopyZ(cx, "default"));

    if (!preference || !JS_DefineProperty(cx, attributes, "powerPreference", preference, JSPROP_ENUMERATE)) {
        return nullptr;
    }

    return attributes;
}

bool WebGLContext::getCanvas(JSContext *cx, JS::MutableHandleValue vp)
{
    CanvasHandler *handler = this->getHandler();

    vp.set(ObjectOrNull(handler ? handler->m_JsObj : nullptr));

    return true;
}

int WebGLContext::drawingBufferWidth()
{
    int width = 0, height = 0;

    this->getSize(&width, &height);

    /* A canvas without size has a buffer of one pixel */
    return nidium_max(width, 1);
}

int WebGLContext::drawingBufferHeight()
{
    int width = 0, height = 0;

    this->getSize(&width, &height);

    return nidium_max(height, 1);
}
// }}}

// {{{ Objects of the context
template <typename T, typename... Args>
JSObject *WebGLContext::wrap(JSContext *cx, GLuint id, Args... args)
{
    /* A lost context makes objects too, which are nothing */
    if (m_Lost || id == 0) {
        return m_Lost ? T::CreateObject(cx, new T(nullptr, 0, args...)) : nullptr;
    }

    return T::CreateObject(cx, new T(this, id, args...));
}

JSObject *WebGLContext::objectOf(WebGLObject::Type type, GLuint id)
{
    auto found = m_Names[type].find(id);

    return id == 0 || found == m_Names[type].end() ? nullptr : found->second->jsObject();
}

JSObject *WebGLContext::boundObject(WebGLObject::Type type, GLenum binding)
{
    GLint id = 0;

    GL(GetIntegerv(binding, &id));

    return this->objectOf(type, id);
}

bool WebGLContext::validate(WebGLObject *object, const char *function)
{
    if (object == nullptr) {
        return true;
    }

    if (object->m_Context != this) {
        this->generateError(WGL::INVALID_OPERATION, "an object of another context");
        return false;
    }

    if (object->m_Type == WebGLObject::kProgram || object->m_Type == WebGLObject::kShader) {
        /* OpenGL keeps a deleted program that is used, and its shaders : they are valid until then */
        if (object->m_Id == 0) {
            this->generateError(WGL::INVALID_VALUE, "an object that was deleted");
            return false;
        }
    } else if (object->m_Deleted) {
        this->generateError(WGL::INVALID_OPERATION, "an object that was deleted");
        return false;
    }

    return true;
}

bool WebGLContext::validate(JSWebGLUniformLocation *location, const char *function)
{
    if (location == nullptr) {
        return true;
    }

    JSWebGLProgram *program = location->program();

    /* The location of a uniform is for the program in use, as it was linked when it was asked */
    if (program == nullptr || program->m_Context != this || program->jsObject() != m_Program.get()
        || location->m_Links != program->m_Links) {
        this->generateError(WGL::INVALID_OPERATION, "the location isn't one of the program in use");
        return false;
    }

    return true;
}

static void DeleteName(WebGLObject::Type type, GLuint id)
{
    switch (type) {
        case WebGLObject::kBuffer: GL_DeleteBuffers(1, &id); break;
        case WebGLObject::kFramebuffer: GL_DeleteFramebuffers(1, &id); break;
        case WebGLObject::kProgram: GL_DeleteProgram(id); break;
        case WebGLObject::kRenderbuffer: GL_DeleteRenderbuffers(1, &id); break;
        case WebGLObject::kShader: GL_DeleteShader(id); break;
        case WebGLObject::kTexture: GL_DeleteTextures(1, &id); break;
        case WebGLObject::kVertexArray: GL_DeleteVertexArraysOES(1, &id); break;
        default: break;
    }
}

/* The object of JS is collected : nothing refers to it, OpenGL neither (what it uses is kept alive) */
void WebGLContext::forget(WebGLObject *object)
{
    if (object->m_Previous) {
        object->m_Previous->m_Next = object->m_Next;
    } else {
        m_Objects = object->m_Next;
    }

    if (object->m_Next) {
        object->m_Next->m_Previous = object->m_Previous;
    }

    m_Zombies.erase(std::remove(m_Zombies.begin(), m_Zombies.end(), object), m_Zombies.end());

    auto found = m_Names[object->m_Type].find(object->m_Id);

    if (found != m_Names[object->m_Type].end() && found->second == object) {
        m_Names[object->m_Type].erase(found);
    }

    if (!object->m_Deleted && object->m_Id != 0 && !m_Lost && this->useANGLE()) {
        DeleteName(object->m_Type, object->m_Id);
    }

    object->m_Context = nullptr;
}

/* What OpenGL unbinds when an object is deleted isn't bound for the context either */
void WebGLContext::syncDeleted(WebGLObject *object)
{
    JSObject *self = object->jsObject();
    JSWebGLFramebuffer *framebuffer = JSWebGLFramebuffer::GetInstance(m_Framebuffer);

    switch (object->m_Type) {
        case WebGLObject::kBuffer: {
            WebGLVertexArrayState &state = this->vertexArray();

            m_ArrayBuffer  = this->boundObject(WebGLObject::kBuffer, WGL::ARRAY_BUFFER_BINDING);
            state.elements = this->boundObject(WebGLObject::kBuffer, WGL::ELEMENT_ARRAY_BUFFER_BINDING);

            for (size_t i = 0; i < state.attributes.size(); i++) {
                if (state.attributes[i] == self) {
                    GLint id = 0;

                    GL(GetVertexAttribiv(i, WGL::VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &id));
                    state.attributes[i] = this->objectOf(WebGLObject::kBuffer, id);
                }
            }
            break;
        }
        case WebGLObject::kTexture:
            for (auto &texture : m_Textures) {
                if (texture == self) {
                    texture = nullptr;
                }
            }
            break;
        case WebGLObject::kRenderbuffer:
            m_Renderbuffer = this->boundObject(WebGLObject::kRenderbuffer, WGL::RENDERBUFFER_BINDING);
            break;
        case WebGLObject::kFramebuffer:
            m_Framebuffer = this->boundObject(WebGLObject::kFramebuffer, WGL::FRAMEBUFFER_BINDING);
            break;
        case WebGLObject::kVertexArray:
            m_VertexArray = this->boundObject(WebGLObject::kVertexArray, WGL::VERTEX_ARRAY_BINDING_OES);
            break;
        default:
            break;
    }

    /* It's detached from the framebuffer that is bound, not from the others */
    if (framebuffer && (object->m_Type == WebGLObject::kTexture || object->m_Type == WebGLObject::kRenderbuffer)) {
        std::vector<GLenum> attachments;

        for (auto &attachment : framebuffer->m_Attachments) {
            if (attachment.second == self) {
                attachments.push_back(attachment.first);
            }
        }

        for (GLenum attachment : attachments) {
            this->syncFramebufferAttachment(WGL::FRAMEBUFFER, attachment);
        }
    }
}

/* A program or a shader OpenGL kept after it was deleted may be gone now : its name can be another's */
void WebGLContext::sweepDeleted()
{
    if (m_Zombies.empty() || !this->useANGLE()) {
        return;
    }

    for (size_t i = 0; i < m_Zombies.size();) {
        WebGLObject *object = m_Zombies[i];
        bool alive = object->m_Type == WebGLObject::kProgram ? GL_IsProgram(object->m_Id) : GL_IsShader(object->m_Id);

        if (alive) {
            i++;
            continue;
        }

        m_Names[object->m_Type].erase(object->m_Id);
        object->m_Id = 0;
        m_Zombies.erase(m_Zombies.begin() + i);
    }
}

template <typename T>
void WebGLContext::deleteObject(T *object, const char *function)
{
    if (object == nullptr) {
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
    DeleteName(object->m_Type, object->m_Id);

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

    if (object == nullptr || object->m_Context != this || object->m_Id == 0 || m_Lost || !this->useANGLE()) {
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
        case WebGLObject::kVertexArray: result = GL_IsVertexArrayOES(object->m_Id); break;
        default: break;
    }

    return result != GL_FALSE;
}

JSObject *WebGLContext::createBuffer(JSContext *cx)
{
    GLuint id = 0;

    if (!m_Lost) {
        GL(GenBuffers(1, &id));
    }

    return this->wrap<JSWebGLBuffer>(cx, id);
}

JSObject *WebGLContext::createFramebuffer(JSContext *cx)
{
    GLuint id = 0;

    if (!m_Lost) {
        GL(GenFramebuffers(1, &id));
    }

    return this->wrap<JSWebGLFramebuffer>(cx, id);
}

JSObject *WebGLContext::createProgram(JSContext *cx)
{
    GLuint id = 0;

    if (!m_Lost) {
        GL_RET(CreateProgram(), id);
    }

    return this->wrap<JSWebGLProgram>(cx, id);
}

JSObject *WebGLContext::createRenderbuffer(JSContext *cx)
{
    GLuint id = 0;

    if (!m_Lost) {
        GL(GenRenderbuffers(1, &id));
    }

    return this->wrap<JSWebGLRenderbuffer>(cx, id);
}

JSObject *WebGLContext::createShader(JSContext *cx, GLenum type)
{
    GLuint id = 0;

    /* INVALID_ENUM, and null, for what isn't a kind of shader */
    if (!m_Lost) {
        GL_RET(CreateShader(type), id);
    }

    return this->wrap<JSWebGLShader>(cx, id, type);
}

JSObject *WebGLContext::createTexture(JSContext *cx)
{
    GLuint id = 0;

    if (!m_Lost) {
        GL(GenTextures(1, &id));
    }

    return this->wrap<JSWebGLTexture>(cx, id);
}

JSObject *WebGLContext::createVertexArrayOES(JSContext *cx)
{
    GLuint id = 0;

    /*
        Called on a lost context, and on the object of an extension that was
        lost with it (the context that is restored doesn't have the extension
        until it's asked for again) : an object, which is the one of no context
    */
    if (m_Lost || m_FromLostExtension || !this->extensionEnabled("OES_vertex_array_object")) {
        return JSWebGLVertexArrayObjectOES::CreateObject(cx, new JSWebGLVertexArrayObjectOES(nullptr, 0));
    }

    GL(GenVertexArraysOES(1, &id));

    JS::RootedObject object(cx, this->wrap<JSWebGLVertexArrayObjectOES>(cx, id));

    if (object) {
        JSWebGLVertexArrayObjectOES::GetInstance(object)->m_State.resize(m_MaxVertexAttribs);
    }

    return object;
}

void WebGLContext::deleteBuffer(JSContext *cx, JSWebGLBuffer *buffer)
{
    this->deleteObject(buffer, "deleteBuffer");
}

void WebGLContext::deleteFramebuffer(JSContext *cx, JSWebGLFramebuffer *framebuffer)
{
    this->deleteObject(framebuffer, "deleteFramebuffer");
}

void WebGLContext::deleteProgram(JSContext *cx, JSWebGLProgram *program)
{
    this->deleteObject(program, "deleteProgram");
}

void WebGLContext::deleteRenderbuffer(JSContext *cx, JSWebGLRenderbuffer *renderbuffer)
{
    this->deleteObject(renderbuffer, "deleteRenderbuffer");
}

void WebGLContext::deleteShader(JSContext *cx, JSWebGLShader *shader)
{
    this->deleteObject(shader, "deleteShader");
}

void WebGLContext::deleteTexture(JSContext *cx, JSWebGLTexture *texture)
{
    this->deleteObject(texture, "deleteTexture");
}

void WebGLContext::deleteVertexArrayOES(JSContext *cx, JSWebGLVertexArrayObjectOES *arrayObject)
{
    this->deleteObject(arrayObject, "deleteVertexArrayOES");
}

bool WebGLContext::isBuffer(JSContext *cx, JSWebGLBuffer *buffer)
{
    return this->isObject(buffer);
}

bool WebGLContext::isFramebuffer(JSContext *cx, JSWebGLFramebuffer *framebuffer)
{
    return this->isObject(framebuffer);
}

bool WebGLContext::isProgram(JSContext *cx, JSWebGLProgram *program)
{
    return this->isObject(program);
}

bool WebGLContext::isRenderbuffer(JSContext *cx, JSWebGLRenderbuffer *renderbuffer)
{
    return this->isObject(renderbuffer);
}

bool WebGLContext::isShader(JSContext *cx, JSWebGLShader *shader)
{
    return this->isObject(shader);
}

bool WebGLContext::isTexture(JSContext *cx, JSWebGLTexture *texture)
{
    return this->isObject(texture);
}

bool WebGLContext::isVertexArrayOES(JSContext *cx, JSWebGLVertexArrayObjectOES *arrayObject)
{
    return this->isObject(arrayObject);
}
// }}}

// {{{ What is bound
/*
    The context keeps the objects OpenGL uses, as OpenGL keeps them : an
    application can drop a buffer it bound and still draw with it. What is
    kept is what OpenGL says is bound after each call, not what was asked.
*/
WebGLVertexArrayState &WebGLContext::vertexArray()
{
    JSWebGLVertexArrayObjectOES *array = JSWebGLVertexArrayObjectOES::GetInstance(m_VertexArray);

    return array ? array->m_State : m_DefaultVertexArray;
}

void WebGLContext::bindBuffer(JSContext *cx, GLenum target, JSWebGLBuffer *buffer)
{
    GL(BindBuffer(target, buffer ? buffer->id() : 0));

    if (target == WGL::ARRAY_BUFFER) {
        m_ArrayBuffer = this->boundObject(WebGLObject::kBuffer, WGL::ARRAY_BUFFER_BINDING);
    } else if (target == WGL::ELEMENT_ARRAY_BUFFER) {
        this->vertexArray().elements = this->boundObject(WebGLObject::kBuffer, WGL::ELEMENT_ARRAY_BUFFER_BINDING);
    }
}

void WebGLContext::bindFramebuffer(JSContext *cx, GLenum target, JSWebGLFramebuffer *framebuffer)
{
    GL(BindFramebuffer(target, framebuffer ? framebuffer->id() : 0));

    m_Framebuffer = this->boundObject(WebGLObject::kFramebuffer, WGL::FRAMEBUFFER_BINDING);
}

void WebGLContext::bindRenderbuffer(JSContext *cx, GLenum target, JSWebGLRenderbuffer *renderbuffer)
{
    GL(BindRenderbuffer(target, renderbuffer ? renderbuffer->id() : 0));

    m_Renderbuffer = this->boundObject(WebGLObject::kRenderbuffer, WGL::RENDERBUFFER_BINDING);
}

void WebGLContext::bindTexture(JSContext *cx, GLenum target, JSWebGLTexture *texture)
{
    GLint unit = WGL::TEXTURE0;

    GL(BindTexture(target, texture ? texture->id() : 0));

    if (target != WGL::TEXTURE_2D && target != WGL::TEXTURE_CUBE_MAP) {
        return;
    }

    GL(GetIntegerv(WGL::ACTIVE_TEXTURE, &unit));

    size_t slot = static_cast<size_t>(unit - WGL::TEXTURE0) * 2 + (target == WGL::TEXTURE_CUBE_MAP ? 1 : 0);

    if (slot < m_Textures.size()) {
        m_Textures[slot] = this->boundObject(
            WebGLObject::kTexture, target == WGL::TEXTURE_2D ? WGL::TEXTURE_BINDING_2D : WGL::TEXTURE_BINDING_CUBE_MAP);
    }
}

void WebGLContext::bindVertexArrayOES(JSContext *cx, JSWebGLVertexArrayObjectOES *arrayObject)
{
    GL(BindVertexArrayOES(arrayObject ? arrayObject->id() : 0));

    m_VertexArray = this->boundObject(WebGLObject::kVertexArray, WGL::VERTEX_ARRAY_BINDING_OES);
}

void WebGLContext::useProgram(JSContext *cx, JSWebGLProgram *program)
{
    GL(UseProgram(program ? program->id() : 0));

    m_Program = this->boundObject(WebGLObject::kProgram, WGL::CURRENT_PROGRAM);
    /* The program that was in use may have been deleted */
    this->sweepDeleted();
}

static void SyncShaders(WebGLContext *context, JSWebGLProgram *program,
                        JSObject *(*objectOf)(WebGLContext *, GLuint))
{
    GLuint shaders[2] = {0, 0};
    GLsizei count     = 0;

    GL_CALL(context, GetAttachedShaders(program->id(), 2, &count, shaders));

    for (int i = 0; i < 2; i++) {
        program->m_Shaders[i] = i < count ? objectOf(context, shaders[i]) : nullptr;
    }
}

void WebGLContext::attachShader(JSContext *cx, JSWebGLProgram *program, JSWebGLShader *shader)
{
    GL(AttachShader(program->id(), shader->id()));

    SyncShaders(this, program, [](WebGLContext *context, GLuint id) {
        return context->objectOf(WebGLObject::kShader, id);
    });
}

void WebGLContext::detachShader(JSContext *cx, JSWebGLProgram *program, JSWebGLShader *shader)
{
    GL(DetachShader(program->id(), shader->id()));

    SyncShaders(this, program, [](WebGLContext *context, GLuint id) {
        return context->objectOf(WebGLObject::kShader, id);
    });
    /* A deleted shader is gone with its last program */
    this->sweepDeleted();
}

void WebGLContext::linkProgram(JSContext *cx, JSWebGLProgram *program)
{
    /* The locations of its uniforms are the ones of another program now */
    program->m_Links++;

    GL(LinkProgram(program->id()));
}

/* What OpenGL says is attached to the framebuffer that is bound */
void WebGLContext::syncFramebufferAttachment(GLenum target, GLenum attachment)
{
    JSWebGLFramebuffer *framebuffer = JSWebGLFramebuffer::GetInstance(m_Framebuffer);
    GLint type = 0, name = 0;

    if (framebuffer == nullptr
        || !GL_TRY(GetFramebufferAttachmentParameteriv(target, attachment, WGL::FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,
                                                       &type))) {
        return;
    }

    if (type != WGL::TEXTURE && type != WGL::RENDERBUFFER) {
        framebuffer->m_Attachments.erase(attachment);
        return;
    }

    GL(GetFramebufferAttachmentParameteriv(target, attachment, WGL::FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &name));

    framebuffer->m_Attachments[attachment]
        = this->objectOf(type == WGL::TEXTURE ? WebGLObject::kTexture : WebGLObject::kRenderbuffer, name);
}

void WebGLContext::framebufferRenderbuffer(JSContext *cx, GLenum target, GLenum attachment, GLenum renderbuffertarget,
                                           JSWebGLRenderbuffer *renderbuffer)
{
    if (!this->attachmentIsValid(attachment, "framebufferRenderbuffer")) {
        return;
    }

    if (GL_TRY(FramebufferRenderbuffer(target, attachment, renderbuffertarget, renderbuffer ? renderbuffer->id() : 0))) {
        this->syncFramebufferAttachment(target, attachment);
    }
}

void WebGLContext::framebufferTexture2D(JSContext *cx, GLenum target, GLenum attachment, GLenum textarget,
                                        JSWebGLTexture *texture, GLint level)
{
    if (!this->attachmentIsValid(attachment, "framebufferTexture2D")) {
        return;
    }

    if (GL_TRY(FramebufferTexture2D(target, attachment, textarget, texture ? texture->id() : 0, level))) {
        this->syncFramebufferAttachment(target, attachment);
    }
}

void WebGLContext::vertexAttribPointer(JSContext *cx, GLuint index, GLint size, GLenum type, bool normalized,
                                       GLsizei stride, int64_t offset)
{
    if (!GL_TRY(VertexAttribPointer(index, size, type, normalized, stride,
                                    reinterpret_cast<const void *>(static_cast<intptr_t>(offset))))) {
        return;
    }

    WebGLVertexArrayState &state = this->vertexArray();

    if (index < state.attributes.size()) {
        /* The attribute reads the buffer that is bound now */
        state.attributes[index] = m_ArrayBuffer;
        state.normalized[index] = normalized;
    }
}
// }}}

// {{{ What WebGL checks and OpenGL doesn't
bool WebGLContext::textureIsBound(GLenum target, const char *function)
{
    GLint unit = WGL::TEXTURE0;
    size_t slot;

    switch (target) {
        case WGL::TEXTURE_2D:
            slot = 0;
            break;
        case WGL::TEXTURE_CUBE_MAP:
            slot = 1;
            break;
        case WGL::TEXTURE_CUBE_MAP_POSITIVE_X:
        case WGL::TEXTURE_CUBE_MAP_NEGATIVE_X:
        case WGL::TEXTURE_CUBE_MAP_POSITIVE_Y:
        case WGL::TEXTURE_CUBE_MAP_NEGATIVE_Y:
        case WGL::TEXTURE_CUBE_MAP_POSITIVE_Z:
        case WGL::TEXTURE_CUBE_MAP_NEGATIVE_Z:
            if (!strstr(function, "Image")) {
                /* A face is a target for what gives an image (texImage2D()...), not for the others */
                return true;
            }

            slot = 1;
            break;
        default:
            /* Not a target : OpenGL says so */
            return true;
    }

    GL(GetIntegerv(WGL::ACTIVE_TEXTURE, &unit));
    slot += static_cast<size_t>(unit - WGL::TEXTURE0) * 2;

    if (slot >= m_Textures.size() || !m_Textures[slot]) {
        this->generateError(WGL::INVALID_OPERATION, "no texture is bound to the target");
        return false;
    }

    return true;
}

/* Without a buffer the offset would be a pointer to the vertices, which WebGL doesn't have */
bool WebGLContext::arrayBufferIsBound(int64_t offset, const char *function)
{
    if (offset != 0 && !m_ArrayBuffer) {
        this->generateError(WGL::INVALID_OPERATION, "no buffer is bound to ARRAY_BUFFER");
        return false;
    }

    return true;
}

bool WebGLContext::depthFormatIsValid(GLenum format, GLint level, bool data, bool sub, const char *function)
{
    if (format != WGL::DEPTH_COMPONENT && format != WGL::DEPTH_STENCIL) {
        return true;
    }

    if (!this->extensionEnabled("WEBGL_depth_texture")) {
        this->generateError(WGL::INVALID_ENUM, "depth textures need the WEBGL_depth_texture extension");
        return false;
    }

    /* One level, and nothing to put in it but what is drawn */
    if (level != 0 || data || sub) {
        this->generateError(WGL::INVALID_OPERATION, "a depth texture has one level, and no data can be given for it");
        return false;
    }

    return true;
}

bool WebGLContext::attachmentIsValid(GLenum attachment, const char *function)
{
    GLint max = 1;

    if (attachment <= WGL::COLOR_ATTACHMENT0 || attachment > WGL::COLOR_ATTACHMENT15_WEBGL) {
        /* Not one of the color ones that an extension adds : OpenGL knows */
        return true;
    }

    if (this->extensionEnabled("WEBGL_draw_buffers")) {
        GL(GetIntegerv(WGL::MAX_COLOR_ATTACHMENTS_WEBGL, &max));
    }

    if (attachment >= WGL::COLOR_ATTACHMENT0 + static_cast<GLenum>(max)) {
        this->generateError(WGL::INVALID_ENUM, "not an attachment point");
        return false;
    }

    return true;
}

bool WebGLContext::uniformNameIsValid(JS::HandleString name, const char *function)
{
    /* The longest name of WebGL 1 (1024 in WebGL 2) */
    if (JS_GetStringLength(name) > (m_Version == 1 ? 256u : 1024u)) {
        this->generateError(WGL::INVALID_VALUE, "the name is too long");
        return false;
    }

    return true;
}
// }}}

// {{{ State
void WebGLContext::viewport(JSContext *cx, GLint x, GLint y, GLsizei width, GLsizei height)
{
    /* The units of a canvas of nidium that follows its layout are points */
    float ratio = this->getPixelRatio();

    if (ratio == 1) {
        GL(Viewport(x, y, width, height));
    } else {
        GL(Viewport(x * ratio, y * ratio, width * ratio, height * ratio));
    }
}

void WebGLContext::pixelStorei(JSContext *cx, GLenum pname, GLint param)
{
    switch (pname) {
        case WGL::UNPACK_FLIP_Y_WEBGL:
            m_UnpackFlipY = param != 0;
            break;
        case WGL::UNPACK_PREMULTIPLY_ALPHA_WEBGL:
            m_UnpackPremultiplyAlpha = param != 0;
            break;
        case WGL::UNPACK_COLORSPACE_CONVERSION_WEBGL:
            if (static_cast<GLenum>(param) != WGL::BROWSER_DEFAULT_WEBGL && param != WGL::NONE) {
                this->generateError(WGL::INVALID_VALUE, "pixelStorei: not a color space conversion");
                return;
            }

            m_UnpackColorspace = param;
            break;
        case WGL::PACK_ALIGNMENT:
        case WGL::UNPACK_ALIGNMENT:
            if (param != 1 && param != 2 && param != 4 && param != 8) {
                this->generateError(WGL::INVALID_VALUE, "pixelStorei: an alignment is 1, 2, 4 or 8");
                return;
            }

            (pname == WGL::PACK_ALIGNMENT ? m_PackAlignment : m_UnpackAlignment) = param;
            GL(PixelStorei(pname, param));
            break;
        default:
            this->generateError(WGL::INVALID_ENUM, "pixelStorei: not a parameter");
            break;
    }
}
// }}}

// {{{ getParameter
JS::Value WebGLContext::getParameter(JSContext *cx, GLenum pname)
{
    GLint ints[4]     = {0, 0, 0, 0};
    GLfloat floats[4] = {0, 0, 0, 0};

    switch (pname) {
        /* Numbers */
        case WGL::ACTIVE_TEXTURE:
        case WGL::ALPHA_BITS:
        case WGL::BLEND_DST_ALPHA:
        case WGL::BLEND_DST_RGB:
        case WGL::BLEND_EQUATION_ALPHA:
        case WGL::BLEND_EQUATION_RGB:
        case WGL::BLEND_SRC_ALPHA:
        case WGL::BLEND_SRC_RGB:
        case WGL::BLUE_BITS:
        case WGL::CULL_FACE_MODE:
        case WGL::DEPTH_BITS:
        case WGL::DEPTH_FUNC:
        case WGL::FRONT_FACE:
        case WGL::GENERATE_MIPMAP_HINT:
        case WGL::GREEN_BITS:
        case WGL::IMPLEMENTATION_COLOR_READ_FORMAT:
        case WGL::IMPLEMENTATION_COLOR_READ_TYPE:
        case WGL::MAX_COMBINED_TEXTURE_IMAGE_UNITS:
        case WGL::MAX_CUBE_MAP_TEXTURE_SIZE:
        case WGL::MAX_FRAGMENT_UNIFORM_VECTORS:
        case WGL::MAX_RENDERBUFFER_SIZE:
        case WGL::MAX_TEXTURE_IMAGE_UNITS:
        case WGL::MAX_TEXTURE_SIZE:
        case WGL::MAX_VARYING_VECTORS:
        case WGL::MAX_VERTEX_ATTRIBS:
        case WGL::MAX_VERTEX_TEXTURE_IMAGE_UNITS:
        case WGL::MAX_VERTEX_UNIFORM_VECTORS:
        case WGL::PACK_ALIGNMENT:
        case WGL::RED_BITS:
        case WGL::SAMPLE_BUFFERS:
        case WGL::SAMPLES:
        case WGL::STENCIL_BACK_FAIL:
        case WGL::STENCIL_BACK_FUNC:
        case WGL::STENCIL_BACK_PASS_DEPTH_FAIL:
        case WGL::STENCIL_BACK_PASS_DEPTH_PASS:
        case WGL::STENCIL_BACK_REF:
        case WGL::STENCIL_BITS:
        case WGL::STENCIL_CLEAR_VALUE:
        case WGL::STENCIL_FAIL:
        case WGL::STENCIL_FUNC:
        case WGL::STENCIL_PASS_DEPTH_FAIL:
        case WGL::STENCIL_PASS_DEPTH_PASS:
        case WGL::STENCIL_REF:
        case WGL::SUBPIXEL_BITS:
        case WGL::UNPACK_ALIGNMENT:
            return GL_TRY(GetIntegerv(pname, ints)) ? JS::Int32Value(ints[0]) : JS::NullValue();

        /* Masks : the 32 bits, not a negative number */
        case WGL::STENCIL_BACK_VALUE_MASK:
        case WGL::STENCIL_BACK_WRITEMASK:
        case WGL::STENCIL_VALUE_MASK:
        case WGL::STENCIL_WRITEMASK:
            return GL_TRY(GetIntegerv(pname, ints)) ? JS::NumberValue(static_cast<uint32_t>(ints[0])) : JS::NullValue();

        case WGL::DEPTH_CLEAR_VALUE:
        case WGL::LINE_WIDTH:
        case WGL::POLYGON_OFFSET_FACTOR:
        case WGL::POLYGON_OFFSET_UNITS:
        case WGL::SAMPLE_COVERAGE_VALUE:
            return GL_TRY(GetFloatv(pname, floats)) ? JS::NumberValue(floats[0]) : JS::NullValue();

        case WGL::BLEND:
        case WGL::CULL_FACE:
        case WGL::DEPTH_TEST:
        case WGL::DEPTH_WRITEMASK:
        case WGL::DITHER:
        case WGL::POLYGON_OFFSET_FILL:
        case WGL::SAMPLE_ALPHA_TO_COVERAGE:
        case WGL::SAMPLE_COVERAGE:
        case WGL::SAMPLE_COVERAGE_INVERT:
        case WGL::SCISSOR_TEST:
        case WGL::STENCIL_TEST: {
            GLboolean value = GL_FALSE;

            return GL_TRY(GetBooleanv(pname, &value)) ? JS::BooleanValue(value != GL_FALSE) : JS::NullValue();
        }

        /* What pixelStorei() has that OpenGL doesn't know */
        case WGL::UNPACK_FLIP_Y_WEBGL:
            return JS::BooleanValue(m_UnpackFlipY);
        case WGL::UNPACK_PREMULTIPLY_ALPHA_WEBGL:
            return JS::BooleanValue(m_UnpackPremultiplyAlpha);
        case WGL::UNPACK_COLORSPACE_CONVERSION_WEBGL:
            return JS::NumberValue(m_UnpackColorspace);

        /* Lists */
        case WGL::ALIASED_LINE_WIDTH_RANGE:
        case WGL::ALIASED_POINT_SIZE_RANGE:
        case WGL::DEPTH_RANGE:
            return GL_TRY(GetFloatv(pname, floats)) ? ObjectOrNull(NewFloat32Array(cx, floats, 2)) : JS::NullValue();
        case WGL::BLEND_COLOR:
        case WGL::COLOR_CLEAR_VALUE:
            return GL_TRY(GetFloatv(pname, floats)) ? ObjectOrNull(NewFloat32Array(cx, floats, 4)) : JS::NullValue();
        case WGL::MAX_VIEWPORT_DIMS:
            return GL_TRY(GetIntegerv(pname, ints)) ? ObjectOrNull(NewInt32Array(cx, ints, 2)) : JS::NullValue();
        case WGL::SCISSOR_BOX:
        case WGL::VIEWPORT:
            return GL_TRY(GetIntegerv(pname, ints)) ? ObjectOrNull(NewInt32Array(cx, ints, 4)) : JS::NullValue();
        case WGL::COLOR_WRITEMASK: {
            GLboolean values[4] = {0, 0, 0, 0};

            if (!GL_TRY(GetBooleanv(pname, values))) {
                return JS::NullValue();
            }

            for (int i = 0; i < 4; i++) {
                ints[i] = values[i];
            }

            return ObjectOrNull(NewBooleanArray(cx, ints, 4));
        }
        case WGL::COMPRESSED_TEXTURE_FORMATS: {
            GLint count = 0;

            GL(GetIntegerv(kGL_NUM_COMPRESSED_TEXTURE_FORMATS, &count));

            std::vector<GLint> formats(std::max(count, 1));

            if (count > 0) {
                GL(GetIntegerv(pname, formats.data()));
            }

            return ObjectOrNull(NewUint32Array(cx, formats.data(), count));
        }

        /* Objects */
        case WGL::ARRAY_BUFFER_BINDING:
            return ObjectOrNull(this->boundObject(WebGLObject::kBuffer, pname));
        case WGL::ELEMENT_ARRAY_BUFFER_BINDING:
            /* The one of the vertex array : it can have been deleted while another array was bound */
            return ObjectOrNull(this->vertexArray().elements);
        case WGL::CURRENT_PROGRAM:
            return ObjectOrNull(this->boundObject(WebGLObject::kProgram, pname));
        case WGL::FRAMEBUFFER_BINDING:
            return ObjectOrNull(this->boundObject(WebGLObject::kFramebuffer, pname));
        case WGL::RENDERBUFFER_BINDING:
            return ObjectOrNull(this->boundObject(WebGLObject::kRenderbuffer, pname));
        case WGL::TEXTURE_BINDING_2D:
        case WGL::TEXTURE_BINDING_CUBE_MAP:
            return ObjectOrNull(this->boundObject(WebGLObject::kTexture, pname));

        /* What WebGL is, not what draws it : WEBGL_debug_renderer_info tells that */
        case WGL::VENDOR:
            return JS::StringValue(JS_NewStringCopyZ(cx, "nidium"));
        case WGL::RENDERER:
            return JS::StringValue(JS_NewStringCopyZ(cx, "nidium WebGL"));
        case WGL::VERSION:
        case WGL::SHADING_LANGUAGE_VERSION: {
            const GLubyte *text = nullptr;

            GL_RET(GetString(pname), text);

            std::string version = std::string(pname == WGL::VERSION ? "WebGL 1.0 (" : "WebGL GLSL ES 1.0 (")
                                  + (text ? reinterpret_cast<const char *>(text) : "") + ")";

            return JS::StringValue(JSUtils::NewString(cx, version.c_str()));
        }

        default:
            break;
    }

    /* The parameters of the extensions that are enabled */
    return this->extensionParameter(cx, pname);
}

JS::Value WebGLContext::extensionParameter(JSContext *cx, GLenum pname)
{
    GLint value    = 0;
    GLfloat number = 0;
    auto enabled = [&](const char *name) { return this->extensionEnabled(name); };

    switch (pname) {
        case WGL::VERTEX_ARRAY_BINDING_OES:
            if (enabled("OES_vertex_array_object")) {
                return ObjectOrNull(this->boundObject(WebGLObject::kVertexArray, pname));
            }
            break;
        case WGL::FRAGMENT_SHADER_DERIVATIVE_HINT_OES:
            if (enabled("OES_standard_derivatives")) {
                return GL_TRY(GetIntegerv(pname, &value)) ? JS::Int32Value(value) : JS::NullValue();
            }
            break;
        case WGL::MAX_TEXTURE_MAX_ANISOTROPY_EXT:
            if (enabled("EXT_texture_filter_anisotropic")) {
                return GL_TRY(GetFloatv(pname, &number)) ? JS::NumberValue(number) : JS::NullValue();
            }
            break;
        case WGL::UNMASKED_VENDOR_WEBGL:
        case WGL::UNMASKED_RENDERER_WEBGL:
            if (enabled("WEBGL_debug_renderer_info")) {
                const GLubyte *text = nullptr;

                GL_RET(GetString(pname == WGL::UNMASKED_VENDOR_WEBGL ? WGL::VENDOR : WGL::RENDERER), text);

                return JS::StringValue(JSUtils::NewString(cx, text ? reinterpret_cast<const char *>(text) : ""));
            }
            break;
        case WGL::MAX_COLOR_ATTACHMENTS_WEBGL:
        case WGL::MAX_DRAW_BUFFERS_WEBGL:
            if (enabled("WEBGL_draw_buffers")) {
                return GL_TRY(GetIntegerv(pname, &value)) ? JS::Int32Value(value) : JS::NullValue();
            }
            break;
        case WGL::CLIP_ORIGIN_EXT:
        case WGL::CLIP_DEPTH_MODE_EXT:
            if (enabled("EXT_clip_control")) {
                return GL_TRY(GetIntegerv(pname, &value)) ? JS::NumberValue(static_cast<uint32_t>(value))
                                                          : JS::NullValue();
            }
            break;
        case WGL::POLYGON_MODE_WEBGL:
            if (enabled("WEBGL_polygon_mode")) {
                return GL_TRY(GetIntegerv(pname, &value)) ? JS::NumberValue(static_cast<uint32_t>(value))
                                                          : JS::NullValue();
            }
            break;
        case WGL::MAX_DUAL_SOURCE_DRAW_BUFFERS_WEBGL:
            if (enabled("WEBGL_blend_func_extended")) {
                return GL_TRY(GetIntegerv(pname, &value)) ? JS::Int32Value(value) : JS::NullValue();
            }
            break;
        case WGL::POLYGON_OFFSET_CLAMP_EXT:
            if (enabled("EXT_polygon_offset_clamp")) {
                return GL_TRY(GetFloatv(pname, &number)) ? JS::NumberValue(number) : JS::NullValue();
            }
            break;
        case WGL::DEPTH_CLAMP_EXT:
        case WGL::POLYGON_OFFSET_LINE_WEBGL:
            if (enabled(pname == WGL::DEPTH_CLAMP_EXT ? "EXT_depth_clamp" : "WEBGL_polygon_mode")) {
                GLboolean flag = GL_FALSE;

                return GL_TRY(GetBooleanv(pname, &flag)) ? JS::BooleanValue(flag != GL_FALSE) : JS::NullValue();
            }
            break;
        default:
            if (pname >= WGL::DRAW_BUFFER0_WEBGL && pname <= WGL::DRAW_BUFFER15_WEBGL && enabled("WEBGL_draw_buffers")) {
                return GL_TRY(GetIntegerv(pname, &value)) ? JS::Int32Value(value) : JS::NullValue();
            }
            break;
    }

    this->generateError(WGL::INVALID_ENUM, "getParameter: not a parameter");

    return JS::NullValue();
}
// }}}

// {{{ What tells about the objects
JS::Value WebGLContext::getBufferParameter(JSContext *cx, GLenum target, GLenum pname)
{
    GLint value = 0;

    if (pname != WGL::BUFFER_SIZE && pname != WGL::BUFFER_USAGE) {
        this->generateError(WGL::INVALID_ENUM, "getBufferParameter: not a parameter");
        return JS::NullValue();
    }

    return GL_TRY(GetBufferParameteriv(target, pname, &value)) ? JS::Int32Value(value) : JS::NullValue();
}

JS::Value WebGLContext::getFramebufferAttachmentParameter(JSContext *cx, GLenum target, GLenum attachment,
                                                          GLenum pname)
{
    GLint value = 0;

    if (!GL_TRY(GetFramebufferAttachmentParameteriv(target, attachment, pname, &value))) {
        return JS::NullValue();
    }

    if (pname == WGL::FRAMEBUFFER_ATTACHMENT_OBJECT_NAME) {
        JSWebGLFramebuffer *framebuffer = JSWebGLFramebuffer::GetInstance(m_Framebuffer);

        if (framebuffer == nullptr) {
            return JS::NullValue();
        }

        /* What is attached may be deleted : its name is then nobody's, or somebody else's */
        auto found = framebuffer->m_Attachments.find(attachment);

        return found == framebuffer->m_Attachments.end() ? JS::NullValue() : ObjectOrNull(found->second);
    }

    return JS::Int32Value(value);
}

JS::Value WebGLContext::getProgramParameter(JSContext *cx, JSWebGLProgram *program, GLenum pname)
{
    GLint value = 0;

    switch (pname) {
        case WGL::DELETE_STATUS:
        case WGL::LINK_STATUS:
        case WGL::VALIDATE_STATUS:
            return GL_TRY(GetProgramiv(program->id(), pname, &value)) ? JS::BooleanValue(value != 0) : JS::NullValue();
        case WGL::ATTACHED_SHADERS:
        case WGL::ACTIVE_ATTRIBUTES:
        case WGL::ACTIVE_UNIFORMS:
            return GL_TRY(GetProgramiv(program->id(), pname, &value)) ? JS::Int32Value(value) : JS::NullValue();
        case WGL::COMPLETION_STATUS_KHR:
            if (this->extensionEnabled("KHR_parallel_shader_compile")) {
                return GL_TRY(GetProgramiv(program->id(), pname, &value)) ? JS::BooleanValue(value != 0)
                                                                         : JS::NullValue();
            }
            [[fallthrough]];
        default:
            this->generateError(WGL::INVALID_ENUM, "getProgramParameter: not a parameter");
            return JS::NullValue();
    }
}

JS::Value WebGLContext::getShaderParameter(JSContext *cx, JSWebGLShader *shader, GLenum pname)
{
    GLint value = 0;

    switch (pname) {
        case WGL::COMPLETION_STATUS_KHR:
            if (!this->extensionEnabled("KHR_parallel_shader_compile")) {
                this->generateError(WGL::INVALID_ENUM, "getShaderParameter: not a parameter");
                return JS::NullValue();
            }
            [[fallthrough]];
        case WGL::DELETE_STATUS:
        case WGL::COMPILE_STATUS:
            return GL_TRY(GetShaderiv(shader->id(), pname, &value)) ? JS::BooleanValue(value != 0) : JS::NullValue();
        case WGL::SHADER_TYPE:
            return GL_TRY(GetShaderiv(shader->id(), pname, &value)) ? JS::Int32Value(value) : JS::NullValue();
        default:
            this->generateError(WGL::INVALID_ENUM, "getShaderParameter: not a parameter");
            return JS::NullValue();
    }
}

JS::Value WebGLContext::getRenderbufferParameter(JSContext *cx, GLenum target, GLenum pname)
{
    GLint value = 0;

    switch (pname) {
        case WGL::RENDERBUFFER_WIDTH:
        case WGL::RENDERBUFFER_HEIGHT:
        case WGL::RENDERBUFFER_INTERNAL_FORMAT:
        case WGL::RENDERBUFFER_RED_SIZE:
        case WGL::RENDERBUFFER_GREEN_SIZE:
        case WGL::RENDERBUFFER_BLUE_SIZE:
        case WGL::RENDERBUFFER_ALPHA_SIZE:
        case WGL::RENDERBUFFER_DEPTH_SIZE:
        case WGL::RENDERBUFFER_STENCIL_SIZE:
            break;
        default:
            /* ANGLE has more of them than WebGL */
            this->generateError(WGL::INVALID_ENUM, "getRenderbufferParameter: not a parameter");
            return JS::NullValue();
    }

    return GL_TRY(GetRenderbufferParameteriv(target, pname, &value)) ? JS::Int32Value(value) : JS::NullValue();
}

JS::Value WebGLContext::getTexParameter(JSContext *cx, GLenum target, GLenum pname)
{
    GLint value    = 0;
    GLfloat number = 0;

    switch (pname) {
        case WGL::TEXTURE_MAG_FILTER:
        case WGL::TEXTURE_MIN_FILTER:
        case WGL::TEXTURE_WRAP_S:
        case WGL::TEXTURE_WRAP_T:
            return GL_TRY(GetTexParameteriv(target, pname, &value)) ? JS::Int32Value(value) : JS::NullValue();
        case WGL::TEXTURE_MAX_ANISOTROPY_EXT:
            if (this->extensionEnabled("EXT_texture_filter_anisotropic")) {
                return GL_TRY(GetTexParameterfv(target, pname, &number)) ? JS::NumberValue(number) : JS::NullValue();
            }
            break;
        default:
            break;
    }

    /* ANGLE has more of them than WebGL */
    this->generateError(WGL::INVALID_ENUM, "getTexParameter: not a parameter");

    return JS::NullValue();
}

JS::Value WebGLContext::getVertexAttrib(JSContext *cx, GLuint index, GLenum pname)
{
    GLint value       = 0;
    GLfloat floats[4] = {0, 0, 0, 0};

    switch (pname) {
        case WGL::VERTEX_ATTRIB_ARRAY_BUFFER_BINDING: {
            /* What is kept, not the name OpenGL has : the one of a buffer that was deleted is nobody's */
            WebGLVertexArrayState &state = this->vertexArray();

            return GL_TRY(GetVertexAttribiv(index, pname, &value)) && value != 0 && index < state.attributes.size()
                       ? ObjectOrNull(state.attributes[index])
                       : JS::NullValue();
        }
        case WGL::VERTEX_ATTRIB_ARRAY_NORMALIZED: {
            WebGLVertexArrayState &state = this->vertexArray();

            return GL_TRY(GetVertexAttribiv(index, pname, &value))
                       ? JS::BooleanValue(index < state.normalized.size() && state.normalized[index])
                       : JS::NullValue();
        }
        case WGL::VERTEX_ATTRIB_ARRAY_ENABLED:
            return GL_TRY(GetVertexAttribiv(index, pname, &value)) ? JS::BooleanValue(value != 0) : JS::NullValue();
        case WGL::CURRENT_VERTEX_ATTRIB:
            return GL_TRY(GetVertexAttribfv(index, pname, floats)) ? ObjectOrNull(NewFloat32Array(cx, floats, 4))
                                                                   : JS::NullValue();
        default:
            /* The size, the stride, the type, and what the extensions add (their divisor) */
            return GL_TRY(GetVertexAttribiv(index, pname, &value)) ? JS::Int32Value(value) : JS::NullValue();
    }
}

int64_t WebGLContext::getVertexAttribOffset(JSContext *cx, GLuint index, GLenum pname)
{
    void *pointer = nullptr;

    GL(GetVertexAttribPointerv(index, pname, &pointer));

    return static_cast<int64_t>(reinterpret_cast<intptr_t>(pointer));
}

JSObject *WebGLContext::getShaderPrecisionFormat(JSContext *cx, GLenum shadertype, GLenum precisiontype)
{
    GLint range[2] = {0, 0}, precision = 0;

    if (!GL_TRY(GetShaderPrecisionFormat(shadertype, precisiontype, range, &precision))) {
        return nullptr;
    }

    JS::RootedObject format(cx, JSWebGLShaderPrecisionFormat::CreateObject(cx));

    if (!format || !DefineNumber(cx, format, "rangeMin", range[0]) || !DefineNumber(cx, format, "rangeMax", range[1])
        || !DefineNumber(cx, format, "precision", precision)) {
        return nullptr;
    }

    return format;
}

/* What getActiveAttrib() and getActiveUniform() give : a name, a size and a type */
static JSObject *NewActiveInfo(JSContext *cx, const char *name, GLint size, GLenum type)
{
    JS::RootedObject info(cx, JSWebGLActiveInfo::CreateObject(cx));
    JS::RootedValue text(cx);

    if (!info) {
        return nullptr;
    }

    JSString *string = JSUtils::NewString(cx, name);

    if (!string) {
        return nullptr;
    }

    text.setString(string);

    if (!DefineValue(cx, info, "name", text) || !DefineNumber(cx, info, "size", size)
        || !DefineNumber(cx, info, "type", type)) {
        return nullptr;
    }

    return info;
}

JSObject *WebGLContext::getActiveAttrib(JSContext *cx, JSWebGLProgram *program, GLuint index)
{
    GLint longest = 0, size = 0;
    GLsizei length = 0;
    GLenum type    = 0;

    GL(GetProgramiv(program->id(), kGL_ACTIVE_ATTRIBUTE_MAX_LENGTH, &longest));

    std::vector<char> name(std::max(longest, 1) + 1);

    if (!GL_TRY(GetActiveAttrib(program->id(), index, name.size(), &length, &size, &type, name.data()))) {
        return nullptr;
    }

    return NewActiveInfo(cx, name.data(), size, type);
}

JSObject *WebGLContext::getActiveUniform(JSContext *cx, JSWebGLProgram *program, GLuint index)
{
    GLint longest = 0, size = 0;
    GLsizei length = 0;
    GLenum type    = 0;

    GL(GetProgramiv(program->id(), kGL_ACTIVE_UNIFORM_MAX_LENGTH, &longest));

    std::vector<char> name(std::max(longest, 1) + 1);

    if (!GL_TRY(GetActiveUniform(program->id(), index, name.size(), &length, &size, &type, name.data()))) {
        return nullptr;
    }

    return NewActiveInfo(cx, name.data(), size, type);
}

JSObject *WebGLContext::getAttachedShaders(JSContext *cx, JSWebGLProgram *program)
{
    JS::RootedValueVector shaders(cx);

    for (auto &shader : program->m_Shaders) {
        if (shader && !shaders.append(JS::ObjectValue(*shader))) {
            return nullptr;
        }
    }

    return JS::NewArrayObject(cx, shaders);
}

JSString *WebGLContext::getProgramInfoLog(JSContext *cx, JSWebGLProgram *program)
{
    GLint length = 0;
    GLsizei written = 0;

    GL(GetProgramiv(program->id(), kGL_INFO_LOG_LENGTH, &length));

    std::vector<char> log(std::max(length, 1) + 1);

    GL(GetProgramInfoLog(program->id(), log.size(), &written, log.data()));

    return JSUtils::NewString(cx, log.data(), written);
}

JSString *WebGLContext::getShaderInfoLog(JSContext *cx, JSWebGLShader *shader)
{
    GLint length = 0;
    GLsizei written = 0;

    GL(GetShaderiv(shader->id(), kGL_INFO_LOG_LENGTH, &length));

    std::vector<char> log(std::max(length, 1) + 1);

    GL(GetShaderInfoLog(shader->id(), log.size(), &written, log.data()));

    return JSUtils::NewString(cx, log.data(), written);
}

JSString *WebGLContext::getShaderSource(JSContext *cx, JSWebGLShader *shader)
{
    return shader->m_Source ? shader->m_Source.get() : JS_GetEmptyString(cx);
}

void WebGLContext::shaderSource(JSContext *cx, JSWebGLShader *shader, JS::HandleString source)
{
    JS::UniqueChars chars = JS_EncodeStringToUTF8(cx, source);

    if (!chars) {
        return;
    }

    const char *text = chars.get();
    GLint length     = strlen(text);

    /* ANGLE refuses what WebGL does (the characters that aren't of GLSL, out of the comments) */
    if (GL_TRY(ShaderSource(shader->id(), 1, &text, &length))) {
        shader->m_Source = source;
    }
}

JSString *WebGLContext::getTranslatedShaderSource(JSContext *cx, JSWebGLShader *shader)
{
    GLint length = 0;
    GLsizei written = 0;

    GL(GetShaderiv(shader->id(), kGL_TRANSLATED_SHADER_SOURCE_LENGTH_ANGLE, &length));

    std::vector<char> text(std::max(length, 1) + 1);

    GL(GetTranslatedShaderSourceANGLE(shader->id(), text.size(), &written, text.data()));

    return JSUtils::NewString(cx, text.data(), written);
}
// }}}

// {{{ Uniforms and attributes
JSObject *WebGLContext::getUniformLocation(JSContext *cx, JSWebGLProgram *program, JS::HandleString name)
{
    JS::UniqueChars chars = JS_EncodeStringToUTF8(cx, name);
    GLint location        = -1;

    if (!chars) {
        return nullptr;
    }

    if (!GL_TRY(GetUniformLocation(program->id(), chars.get())) || !this->useANGLE()) {
        return nullptr;
    }

    location = GL_GetUniformLocation(program->id(), chars.get());

    if (location < 0) {
        return nullptr;
    }

    return JSWebGLUniformLocation::CreateObject(cx, new JSWebGLUniformLocation(program, location, chars.get()));
}

/* The type of the uniform a location was asked for by its name : "light", "lights[2]", "lights[2].color" */
static GLenum UniformType(WebGLContext *context, GLuint program, const std::string &asked)
{
    GLint count = 0, longest = 0;

    GL_CALL(context, GetProgramiv(program, WGL::ACTIVE_UNIFORMS, &count));
    GL_CALL(context, GetProgramiv(program, kGL_ACTIVE_UNIFORM_MAX_LENGTH, &longest));

    std::vector<char> buffer(std::max(longest, 1) + 1);

    for (GLint i = 0; i < count; i++) {
        GLsizei length = 0;
        GLint size     = 0;
        GLenum type    = 0;

        GL_CALL(context, GetActiveUniform(program, i, buffer.size(), &length, &size, &type, buffer.data()));

        std::string name(buffer.data(), length);

        if (name == asked) {
            return type;
        }

        /* An array is listed once, as its first element */
        if (name.size() > 3 && name.compare(name.size() - 3, 3, "[0]") == 0) {
            std::string base = name.substr(0, name.size() - 3);

            if (asked == base || (asked.size() > base.size() + 2 && asked.compare(0, base.size() + 1, base + "[") == 0
                                  && asked.back() == ']'
                                  && asked.find(']', base.size()) == asked.size() - 1)) {
                return type;
            }
        }
    }

    return 0;
}

JS::Value WebGLContext::getUniform(JSContext *cx, JSWebGLProgram *program, JSWebGLUniformLocation *location)
{
    GLfloat floats[16];
    GLint ints[4] = {0, 0, 0, 0};
    int count     = 0;
    enum { kFloat, kInt, kBool } kind = kFloat;

    if (location->program() != program || location->m_Links != program->m_Links) {
        this->generateError(WGL::INVALID_OPERATION, "getUniform: the location isn't one of this program");
        return JS::NullValue();
    }

    switch (UniformType(this, program->id(), location->m_Name)) {
        case WGL::FLOAT: count = 1; break;
        case WGL::FLOAT_VEC2: count = 2; break;
        case WGL::FLOAT_VEC3: count = 3; break;
        case WGL::FLOAT_VEC4: count = 4; break;
        case WGL::FLOAT_MAT2: count = 4; break;
        case WGL::FLOAT_MAT3: count = 9; break;
        case WGL::FLOAT_MAT4: count = 16; break;
        case WGL::INT:
        case WGL::SAMPLER_2D:
        case WGL::SAMPLER_CUBE: kind = kInt; count = 1; break;
        case WGL::INT_VEC2: kind = kInt; count = 2; break;
        case WGL::INT_VEC3: kind = kInt; count = 3; break;
        case WGL::INT_VEC4: kind = kInt; count = 4; break;
        case WGL::BOOL: kind = kBool; count = 1; break;
        case WGL::BOOL_VEC2: kind = kBool; count = 2; break;
        case WGL::BOOL_VEC3: kind = kBool; count = 3; break;
        case WGL::BOOL_VEC4: kind = kBool; count = 4; break;
        default:
            this->generateError(WGL::INVALID_OPERATION, "getUniform: the uniform isn't found");
            return JS::NullValue();
    }

    if (kind == kFloat) {
        if (!GL_TRY(GetUniformfv(program->id(), location->location(), floats))) {
            return JS::NullValue();
        }

        return count == 1 ? JS::NumberValue(floats[0]) : ObjectOrNull(NewFloat32Array(cx, floats, count));
    }

    if (!GL_TRY(GetUniformiv(program->id(), location->location(), ints))) {
        return JS::NullValue();
    }

    if (kind == kInt) {
        return count == 1 ? JS::Int32Value(ints[0]) : ObjectOrNull(NewInt32Array(cx, ints, count));
    }

    return count == 1 ? JS::BooleanValue(ints[0] != 0) : ObjectOrNull(NewBooleanArray(cx, ints, count));
}

template <typename T>
void WebGLContext::uniformValues(JSWebGLUniformLocation *location, const WebGL::List<T> &values, int components,
                                 const char *function, void (*set)(GLint, GLsizei, const T *))
{
    size_t length = values.length();

    /* No location : the uniform isn't in the program, which isn't an error */
    if (location == nullptr) {
        return;
    }

    if (length == 0 || length % components != 0) {
        this->generateError(WGL::INVALID_VALUE, "the list isn't a number of vectors");
        return;
    }

    if (this->useANGLE()) {
        set(location->location(), length / components, values.data());
    }
}

void WebGLContext::uniformMatrix(JSWebGLUniformLocation *location, bool transpose, const WebGL::List<float> &values,
                                 int size, const char *function,
                                 void (*set)(GLint, GLsizei, GLboolean, const GLfloat *))
{
    size_t length = values.length();

    if (location == nullptr) {
        return;
    }

    if (length == 0 || length % (size * size) != 0) {
        this->generateError(WGL::INVALID_VALUE, "the list isn't a number of matrices");
        return;
    }

    if (this->useANGLE()) {
        /* OpenGL ES 2 refuses to transpose, as WebGL 1 does */
        set(location->location(), length / (size * size), transpose, values.data());
    }
}

void WebGLContext::vertexAttribValues(GLuint index, const WebGL::List<float> &values, int components,
                                      const char *function, void (*set)(GLuint, const GLfloat *))
{
    if (values.length() < static_cast<size_t>(components)) {
        this->generateError(WGL::INVALID_VALUE, "the list is too short");
        return;
    }

    if (this->useANGLE()) {
        set(index, values.data());
    }
}

#define UNIFORM_LIST(SUFFIX, TYPE, COMPONENTS)                                                                    \
    void WebGLContext::uniform##SUFFIX(JSContext *cx, JSWebGLUniformLocation *location, const WebGL::List<TYPE> &v) \
    {                                                                                                             \
        this->uniformValues<TYPE>(location, v, COMPONENTS, "uniform" #SUFFIX, GL_Uniform##SUFFIX);                 \
    }

UNIFORM_LIST(1fv, float, 1)
UNIFORM_LIST(2fv, float, 2)
UNIFORM_LIST(3fv, float, 3)
UNIFORM_LIST(4fv, float, 4)
UNIFORM_LIST(1iv, int32_t, 1)
UNIFORM_LIST(2iv, int32_t, 2)
UNIFORM_LIST(3iv, int32_t, 3)
UNIFORM_LIST(4iv, int32_t, 4)

void WebGLContext::uniformMatrix2fv(JSContext *cx, JSWebGLUniformLocation *location, bool transpose,
                                    const WebGL::List<float> &value)
{
    this->uniformMatrix(location, transpose, value, 2, "uniformMatrix2fv", GL_UniformMatrix2fv);
}

void WebGLContext::uniformMatrix3fv(JSContext *cx, JSWebGLUniformLocation *location, bool transpose,
                                    const WebGL::List<float> &value)
{
    this->uniformMatrix(location, transpose, value, 3, "uniformMatrix3fv", GL_UniformMatrix3fv);
}

void WebGLContext::uniformMatrix4fv(JSContext *cx, JSWebGLUniformLocation *location, bool transpose,
                                    const WebGL::List<float> &value)
{
    this->uniformMatrix(location, transpose, value, 4, "uniformMatrix4fv", GL_UniformMatrix4fv);
}

void WebGLContext::vertexAttrib1fv(JSContext *cx, GLuint index, const WebGL::List<float> &values)
{
    this->vertexAttribValues(index, values, 1, "vertexAttrib1fv", GL_VertexAttrib1fv);
}

void WebGLContext::vertexAttrib2fv(JSContext *cx, GLuint index, const WebGL::List<float> &values)
{
    this->vertexAttribValues(index, values, 2, "vertexAttrib2fv", GL_VertexAttrib2fv);
}

void WebGLContext::vertexAttrib3fv(JSContext *cx, GLuint index, const WebGL::List<float> &values)
{
    this->vertexAttribValues(index, values, 3, "vertexAttrib3fv", GL_VertexAttrib3fv);
}

void WebGLContext::vertexAttrib4fv(JSContext *cx, GLuint index, const WebGL::List<float> &values)
{
    this->vertexAttribValues(index, values, 4, "vertexAttrib4fv", GL_VertexAttrib4fv);
}
// }}}

// {{{ Buffers
void WebGLContext::bufferData(JSContext *cx, GLenum target, int64_t size, GLenum usage)
{
    if (size < 0) {
        this->generateError(WGL::INVALID_VALUE, "bufferData: a negative size");
        return;
    }

    /* Filled with zeros (EGL_ROBUST_RESOURCE_INITIALIZATION_ANGLE) */
    GL(BufferData(target, static_cast<GLsizeiptr>(size), nullptr, usage));
}

void WebGLContext::bufferData(JSContext *cx, GLenum target, WebGL::Bytes &data, GLenum usage)
{
    if (data.isNull()) {
        this->generateError(WGL::INVALID_VALUE, "bufferData: no data");
        return;
    }

    GL(BufferData(target, data.length(), data.data(), usage));
}

void WebGLContext::bufferSubData(JSContext *cx, GLenum target, int64_t offset, WebGL::Bytes &data)
{
    if (offset < 0) {
        this->generateError(WGL::INVALID_VALUE, "bufferSubData: a negative offset");
        return;
    }

    GL(BufferSubData(target, static_cast<GLintptr>(offset), data.length(), data.data()));
}
// }}}

// {{{ Pixels
/*
    The pixels of a call, as they are given to OpenGL. WebGL has two
    parameters OpenGL doesn't (pixelStorei()) : the rows are given the last
    one first (UNPACK_FLIP_Y_WEBGL), and the colors multiplied by their alpha
    (UNPACK_PREMULTIPLY_ALPHA_WEBGL). Both are done here, on a copy.
*/
struct WebGLContext::Pixels {
    /* RGBA, 8 bits, the top row first : what a picture is read as */
    std::vector<uint8_t> rgba;
    int width  = 0;
    int height = 0;
    /* What OpenGL gets */
    std::vector<uint8_t> converted;
};

/* The components of a format, 0 for one this file doesn't know */
static int ComponentsOf(GLenum format)
{
    switch (format) {
        case WGL::ALPHA:
        case WGL::LUMINANCE:
            return 1;
        case WGL::LUMINANCE_ALPHA:
            return 2;
        case WGL::RGB:
        case WGL::SRGB_EXT:
            return 3;
        case WGL::RGBA:
        case WGL::SRGB_ALPHA_EXT:
            return 4;
        default:
            return 0;
    }
}

/* The bytes of a pixel, 0 for what this file doesn't know */
static int BytesPerPixel(GLenum format, GLenum type)
{
    int components = ComponentsOf(format);

    switch (type) {
        case WGL::UNSIGNED_BYTE:
            return components;
        case WGL::UNSIGNED_SHORT_5_6_5:
        case WGL::UNSIGNED_SHORT_4_4_4_4:
        case WGL::UNSIGNED_SHORT_5_5_5_1:
            return 2;
        case WGL::FLOAT:
            return components * 4;
        case kGL_HALF_FLOAT_OES:
            return components * 2;
        default:
            return 0;
    }
}

/* The typed array a type of pixels is given (and read) with */
static bool ArrayMatchesType(JS::Scalar::Type array, GLenum type)
{
    switch (type) {
        case WGL::UNSIGNED_BYTE:
            return array == JS::Scalar::Uint8 || array == JS::Scalar::Uint8Clamped;
        case WGL::UNSIGNED_SHORT_5_6_5:
        case WGL::UNSIGNED_SHORT_4_4_4_4:
        case WGL::UNSIGNED_SHORT_5_5_5_1:
        case WGL::UNSIGNED_SHORT:
        case kGL_HALF_FLOAT_OES:
            return array == JS::Scalar::Uint16;
        case WGL::UNSIGNED_INT:
        case WGL::UNSIGNED_INT_24_8_WEBGL:
            return array == JS::Scalar::Uint32;
        case WGL::FLOAT:
            return array == JS::Scalar::Float32;
        default:
            /* Not a type : OpenGL says so */
            return true;
    }
}

static uint16_t FloatToHalf(float value)
{
    uint32_t bits;

    memcpy(&bits, &value, sizeof(bits));

    uint32_t sign     = (bits >> 16) & 0x8000;
    int32_t exponent  = static_cast<int32_t>((bits >> 23) & 0xff) - 127 + 15;
    uint32_t mantissa = bits & 0x7fffff;

    if (exponent <= 0) {
        if (exponent < -10) {
            return sign;
        }

        mantissa = (mantissa | 0x800000) >> (1 - exponent);

        return sign | ((mantissa + 0x1000) >> 13);
    }

    if (exponent >= 31) {
        return sign | 0x7c00;
    }

    return sign | (exponent << 10) | ((mantissa + 0x1000) >> 13);
}

/* A row of RGBA pixels of 8 bits, written as |format| and |type|. False for what isn't known */
static bool PackRow(const uint8_t *in, uint8_t *out, int width, GLenum format, GLenum type)
{
    int components = ComponentsOf(format);

    if (components == 0) {
        return false;
    }

    for (int x = 0; x < width; x++, in += 4) {
        uint8_t r = in[0], g = in[1], b = in[2], a = in[3];
        uint8_t values[4];

        switch (format) {
            case WGL::ALPHA: values[0] = a; break;
            case WGL::LUMINANCE: values[0] = r; break;
            case WGL::LUMINANCE_ALPHA: values[0] = r; values[1] = a; break;
            default: values[0] = r; values[1] = g; values[2] = b; values[3] = a; break;
        }

        switch (type) {
            case WGL::UNSIGNED_BYTE:
                memcpy(out, values, components);
                out += components;
                break;
            case WGL::UNSIGNED_SHORT_5_6_5: {
                uint16_t packed = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);

                memcpy(out, &packed, 2);
                out += 2;
                break;
            }
            case WGL::UNSIGNED_SHORT_4_4_4_4: {
                uint16_t packed = ((r >> 4) << 12) | ((g >> 4) << 8) | ((b >> 4) << 4) | (a >> 4);

                memcpy(out, &packed, 2);
                out += 2;
                break;
            }
            case WGL::UNSIGNED_SHORT_5_5_5_1: {
                uint16_t packed = ((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | (a >> 7);

                memcpy(out, &packed, 2);
                out += 2;
                break;
            }
            case WGL::FLOAT:
                for (int i = 0; i < components; i++) {
                    float value = values[i] / 255.f;

                    memcpy(out, &value, 4);
                    out += 4;
                }
                break;
            case kGL_HALF_FLOAT_OES:
                for (int i = 0; i < components; i++) {
                    uint16_t value = FloatToHalf(values[i] / 255.f);

                    memcpy(out, &value, 2);
                    out += 2;
                }
                break;
            default:
                return false;
        }
    }

    return true;
}

static void Premultiply(uint8_t *rgba, size_t pixels)
{
    for (size_t i = 0; i < pixels; i++, rgba += 4) {
        unsigned alpha = rgba[3];

        if (alpha != 255) {
            rgba[0] = (rgba[0] * alpha + 127) / 255;
            rgba[1] = (rgba[1] * alpha + 127) / 255;
            rgba[2] = (rgba[2] * alpha + 127) / 255;
        }
    }
}

static void Unpremultiply(uint8_t *rgba, size_t pixels)
{
    for (size_t i = 0; i < pixels; i++, rgba += 4) {
        unsigned alpha = rgba[3];

        if (alpha != 255 && alpha != 0) {
            rgba[0] = std::min(255u, (rgba[0] * 255 + alpha / 2) / alpha);
            rgba[1] = std::min(255u, (rgba[1] * 255 + alpha / 2) / alpha);
            rgba[2] = std::min(255u, (rgba[2] * 255 + alpha / 2) / alpha);
        }
    }
}

/* The pixels of an image of Skia, with the alpha WebGL asks for */
static bool ReadImage(SkImage *image, bool premultiplied, std::vector<uint8_t> *out)
{
    size_t rowBytes = static_cast<size_t>(image->width()) * 4;

    out->resize(rowBytes * image->height());

    if (out->empty()) {
        return true;
    }

    SkImageInfo info = SkImageInfo::Make(image->width(), image->height(), kRGBA_8888_SkColorType,
                                         premultiplied ? kPremul_SkAlphaType : kUnpremul_SkAlphaType);

    return image->readPixels(Graphics::SkiaContext::GetGrContext(), info, out->data(), rowBytes, 0, 0);
}

/*
    A picture : an Image of nidium, a canvas (2D, WebGL), or pixels as an
    ImageData has them ({ data, width, height }). The elements of the DOM give
    one of these (html.js). False with an exception for what isn't a picture,
    with an error of WebGL for one that has no pixels yet.
*/
bool WebGLContext::readSource(JSContext *cx, JS::HandleValue source, Pixels *pixels, const char *function)
{
    if (!source.isObject()) {
        return WebGL::NotA(cx, "source", "picture (an Image, a canvas, an ImageData)");
    }

    JS::RootedObject obj(cx, &source.toObject());

    if (JSImage::InstanceOf(obj)) {
        Graphics::Image *image = JSImage::JSObjectToImage(obj);

        if (!image || !image->m_Image) {
            this->generateError(WGL::INVALID_OPERATION, "the image isn't loaded");
            return false;
        }

        pixels->width  = image->m_Image->width();
        pixels->height = image->m_Image->height();

        if (!ReadImage(image->m_Image.get(), m_UnpackPremultiplyAlpha, &pixels->rgba)) {
            this->generateError(WGL::INVALID_OPERATION, "the pixels of the image can't be read");
            return false;
        }

        return true;
    }

    if (JSCanvas::InstanceOf(obj)) {
        CanvasHandler *handler            = JSCanvas::GetInstance(obj)->getHandler();
        Graphics::CanvasContext *context = handler ? handler->getContext() : nullptr;

        if (context && context->getContextType() == Graphics::CanvasContext::CONTEXT_2D) {
            sk_sp<SkSurface> surface = static_cast<Canvas2DContext *>(context)->getSkiaContext()->getSurface();
            sk_sp<SkImage> image     = surface ? surface->makeImageSnapshot() : nullptr;

            if (!image || !ReadImage(image.get(), m_UnpackPremultiplyAlpha, &pixels->rgba)) {
                this->generateError(WGL::INVALID_OPERATION, "the pixels of the canvas can't be read");
                return false;
            }

            pixels->width  = image->width();
            pixels->height = image->height();

            return true;
        }

        if (context && context->getContextType() == Graphics::CanvasContext::CONTEXT_WEBGL) {
            /* The pixels of its framebuffer : the bottom row first, premultiplied unless it was asked not to */
            bool premultiplied =
                static_cast<Graphics::Canvas3DContext *>(context)->getAttributes().premultipliedAlpha;
            int width = 0, height = 0;
            uint8_t *data = context->getPixels();

            context->getSize(&width, &height);

            if (!data) {
                this->generateError(WGL::INVALID_OPERATION, "the pixels of the canvas can't be read");
                return false;
            }

            size_t rowBytes = static_cast<size_t>(width) * 4;

            pixels->width  = width;
            pixels->height = height;
            pixels->rgba.resize(rowBytes * height);

            for (int row = 0; row < height; row++) {
                memcpy(&pixels->rgba[row * rowBytes], data + (height - 1 - row) * rowBytes, rowBytes);
            }

            if (premultiplied && !m_UnpackPremultiplyAlpha) {
                Unpremultiply(pixels->rgba.data(), static_cast<size_t>(width) * height);
            } else if (!premultiplied && m_UnpackPremultiplyAlpha) {
                Premultiply(pixels->rgba.data(), static_cast<size_t>(width) * height);
            }

            /* Reading it bound its framebuffer */
            this->useANGLE();

            return true;
        }

        this->generateError(WGL::INVALID_OPERATION, "the canvas has nothing to read");

        return false;
    }

    /* An ImageData : { data, width, height }, not premultiplied */
    JS::RootedValue data(cx), value(cx);
    uint32_t width = 0, height = 0;

    if (!JS_GetProperty(cx, obj, "data", &data)) {
        return false;
    }

    if (!data.isObject() || !JS_IsTypedArrayObject(&data.toObject())) {
        return WebGL::NotA(cx, "source", "picture (an Image, a canvas, an ImageData)");
    }

    if (!JS_GetProperty(cx, obj, "width", &value) || !JS::ToUint32(cx, value, &width)
        || !JS_GetProperty(cx, obj, "height", &value) || !JS::ToUint32(cx, value, &height)) {
        return false;
    }

    JS::RootedObject array(cx, &data.toObject());
    size_t length = static_cast<size_t>(width) * height * 4;

    if (JS_GetArrayBufferViewByteLength(array) < length) {
        this->generateError(WGL::INVALID_OPERATION, "the data is shorter than its size says");
        return false;
    }

    pixels->width  = width;
    pixels->height = height;
    pixels->rgba.resize(length);

    {
        JS::AutoCheckCannotGC nogc;
        bool shared;

        if (length > 0) {
            memcpy(pixels->rgba.data(), JS_GetArrayBufferViewData(array, &shared, nogc), length);
        }
    }

    if (m_UnpackPremultiplyAlpha) {
        Premultiply(pixels->rgba.data(), static_cast<size_t>(width) * height);
    }

    return true;
}

/* The pixels of a picture as OpenGL takes them for a format and a type : rows without padding */
bool WebGLContext::convertPixels(Pixels *pixels, GLenum format, GLenum type, const char *function)
{
    int bytes = BytesPerPixel(format, type);
    size_t rowBytes = static_cast<size_t>(pixels->width) * 4;

    if (bytes == 0) {
        /* Not something a picture is given as : OpenGL says which error it is */
        pixels->converted = pixels->rgba;
        return true;
    }

    pixels->converted.resize(static_cast<size_t>(pixels->width) * pixels->height * bytes);

    for (int row = 0; row < pixels->height; row++) {
        int from = m_UnpackFlipY ? pixels->height - 1 - row : row;

        if (!PackRow(&pixels->rgba[from * rowBytes], &pixels->converted[static_cast<size_t>(row) * pixels->width * bytes],
                     pixels->width, format, type)) {
            pixels->converted = pixels->rgba;
            return true;
        }
    }

    return true;
}

/*
    The data of a call that gives pixels from a typed array, as OpenGL takes
    it : where it is, or a copy when WebGL asks for what OpenGL doesn't do.
    False (and an error) when the array isn't the one of the type.
*/
bool WebGLContext::preparePixels(WebGL::Bytes &data, GLsizei width, GLsizei height, GLenum format, GLenum type,
                                 std::vector<uint8_t> *copy, const uint8_t **out, size_t *length,
                                 const char *function)
{
    *out    = data.data();
    *length = data.length();

    if (data.isNull()) {
        return true;
    }

    if (data.type() != JS::Scalar::MaxTypedArrayViewType && !ArrayMatchesType(data.type(), type)) {
        this->generateError(WGL::INVALID_OPERATION, "the array isn't the one of the type of the pixels");
        return false;
    }

    int bytes = BytesPerPixel(format, type);

    if ((!m_UnpackFlipY && !m_UnpackPremultiplyAlpha) || bytes == 0 || width <= 0 || height <= 0) {
        return true;
    }

    size_t rowBytes = static_cast<size_t>(width) * bytes;
    size_t stride   = (rowBytes + m_UnpackAlignment - 1) / m_UnpackAlignment * m_UnpackAlignment;

    if (*length < stride * (height - 1) + rowBytes) {
        /* Too short : OpenGL says so */
        return true;
    }

    copy->resize(stride * height);

    for (GLsizei row = 0; row < height; row++) {
        GLsizei from = m_UnpackFlipY ? height - 1 - row : row;

        memcpy(copy->data() + row * stride, *out + from * stride, rowBytes);
    }

    if (m_UnpackPremultiplyAlpha && type == WGL::UNSIGNED_BYTE && (format == WGL::RGBA || format == WGL::SRGB_ALPHA_EXT)) {
        for (GLsizei row = 0; row < height; row++) {
            Premultiply(copy->data() + row * stride, width);
        }
    } else if (m_UnpackPremultiplyAlpha && type == WGL::UNSIGNED_BYTE && format == WGL::LUMINANCE_ALPHA) {
        for (GLsizei row = 0; row < height; row++) {
            uint8_t *pixel = copy->data() + row * stride;

            for (GLsizei x = 0; x < width; x++, pixel += 2) {
                pixel[0] = (pixel[0] * pixel[1] + 127) / 255;
            }
        }
    } else if (m_UnpackPremultiplyAlpha && type == WGL::UNSIGNED_SHORT_4_4_4_4) {
        for (GLsizei row = 0; row < height; row++) {
            uint8_t *pixel = copy->data() + row * stride;

            for (GLsizei x = 0; x < width; x++, pixel += 2) {
                uint16_t value;

                memcpy(&value, pixel, 2);

                unsigned a = value & 0xf;
                unsigned r = ((value >> 12) & 0xf) * a / 15, g = ((value >> 8) & 0xf) * a / 15,
                         b = ((value >> 4) & 0xf) * a / 15;

                value = (r << 12) | (g << 8) | (b << 4) | a;
                memcpy(pixel, &value, 2);
            }
        }
    } else if (m_UnpackPremultiplyAlpha && type == WGL::UNSIGNED_SHORT_5_5_5_1) {
        for (GLsizei row = 0; row < height; row++) {
            uint8_t *pixel = copy->data() + row * stride;

            for (GLsizei x = 0; x < width; x++, pixel += 2) {
                uint16_t value;

                memcpy(&value, pixel, 2);

                if ((value & 1) == 0) {
                    value = 0;
                    memcpy(pixel, &value, 2);
                }
            }
        }
    } else if (m_UnpackPremultiplyAlpha && type == WGL::FLOAT && format == WGL::RGBA) {
        for (GLsizei row = 0; row < height; row++) {
            uint8_t *pixel = copy->data() + row * stride;

            for (GLsizei x = 0; x < width; x++, pixel += 16) {
                float values[4];

                memcpy(values, pixel, 16);
                values[0] *= values[3];
                values[1] *= values[3];
                values[2] *= values[3];
                memcpy(pixel, values, 16);
            }
        }
    }

    *out    = copy->data();
    *length = copy->size();

    return true;
}

void WebGLContext::texImage2D(JSContext *cx, GLenum target, GLint level, GLint internalformat, GLsizei width,
                              GLsizei height, GLint border, GLenum format, GLenum type, WebGL::Bytes &pixels)
{
    std::vector<uint8_t> copy;
    const uint8_t *data = nullptr;
    size_t length       = 0;

    if (!this->depthFormatIsValid(format, level, !pixels.isNull(), false, "texImage2D")
        || !this->preparePixels(pixels, width, height, format, type, &copy, &data, &length, "texImage2D")) {
        return;
    }

    if (!this->sizedFormat(&internalformat, type)) {
        return;
    }

    /* Checks that the data is long enough. Without data the texture is filled with zeros */
    GL(TexImage2DRobustANGLE(target, level, internalformat, width, height, border, format, type, length, data));
}

/*
    WebGL 1 only has formats without size (RGBA with FLOAT), and OpenGL only
    draws in a float texture that has one (RGBA32F), which ANGLE takes once
    its extension for that is enabled (with OES_texture_float, when it can
    be). Given for the other, as Chrome does : such a texture can then be
    attached to a framebuffer, what WEBGL_color_buffer_float is about.
    False : a sized format, which the application can't give itself.
*/
bool WebGLContext::sizedFormat(GLint *internalformat, GLenum type)
{
    if (*internalformat == static_cast<GLint>(WGL::RGBA32F) || *internalformat == static_cast<GLint>(WGL::RGB32F)) {
        this->generateError(WGL::INVALID_VALUE, "not an internal format of WebGL 1");
        return false;
    }

    if (type == WGL::FLOAT) {
        if (*internalformat == static_cast<GLint>(WGL::RGBA) && m_SizedFloatRGBA) {
            *internalformat = WGL::RGBA32F;
        } else if (*internalformat == static_cast<GLint>(WGL::RGB) && m_SizedFloatRGB) {
            *internalformat = WGL::RGB32F;
        }
    }

    return true;
}

void WebGLContext::texImage2D(JSContext *cx, GLenum target, GLint level, GLint internalformat, GLenum format,
                              GLenum type, JS::HandleValue source)
{
    Pixels pixels;

    if (!this->depthFormatIsValid(format, level, true, false, "texImage2D")
        || !this->readSource(cx, source, &pixels, "texImage2D")
        || !this->convertPixels(&pixels, format, type, "texImage2D")
        || !this->sizedFormat(&internalformat, type)) {
        return;
    }

    /* The rows of what was converted have no padding */
    GL(PixelStorei(WGL::UNPACK_ALIGNMENT, 1));
    GL(TexImage2DRobustANGLE(target, level, internalformat, pixels.width, pixels.height, 0, format, type,
                             pixels.converted.size(), pixels.converted.data()));
    GL(PixelStorei(WGL::UNPACK_ALIGNMENT, m_UnpackAlignment));
}

void WebGLContext::texSubImage2D(JSContext *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                 GLsizei width, GLsizei height, GLenum format, GLenum type, WebGL::Bytes &pixels)
{
    std::vector<uint8_t> copy;
    const uint8_t *data = nullptr;
    size_t length       = 0;

    if (pixels.isNull()) {
        this->generateError(WGL::INVALID_VALUE, "texSubImage2D: no pixels");
        return;
    }

    if (!this->depthFormatIsValid(format, level, true, true, "texSubImage2D")
        || !this->preparePixels(pixels, width, height, format, type, &copy, &data, &length, "texSubImage2D")) {
        return;
    }

    GL(TexSubImage2DRobustANGLE(target, level, xoffset, yoffset, width, height, format, type, length, data));
}

void WebGLContext::texSubImage2D(JSContext *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                 GLenum format, GLenum type, JS::HandleValue source)
{
    Pixels pixels;

    if (!this->depthFormatIsValid(format, level, true, true, "texSubImage2D")
        || !this->readSource(cx, source, &pixels, "texSubImage2D")
        || !this->convertPixels(&pixels, format, type, "texSubImage2D")) {
        return;
    }

    GL(PixelStorei(WGL::UNPACK_ALIGNMENT, 1));
    GL(TexSubImage2DRobustANGLE(target, level, xoffset, yoffset, pixels.width, pixels.height, format, type,
                                pixels.converted.size(), pixels.converted.data()));
    GL(PixelStorei(WGL::UNPACK_ALIGNMENT, m_UnpackAlignment));
}

void WebGLContext::compressedTexImage2D(JSContext *cx, GLenum target, GLint level, GLenum internalformat,
                                        GLsizei width, GLsizei height, GLint border, WebGL::Bytes &data)
{
    /* OpenGL checks that the data has the size of an image of this format */
    GL(CompressedTexImage2D(target, level, internalformat, width, height, border, data.length(), data.data()));
}

void WebGLContext::compressedTexSubImage2D(JSContext *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                           GLsizei width, GLsizei height, GLenum format, WebGL::Bytes &data)
{
    GL(CompressedTexSubImage2D(target, level, xoffset, yoffset, width, height, format, data.length(), data.data()));
}

void WebGLContext::readPixels(JSContext *cx, GLint x, GLint y, GLsizei width, GLsizei height, GLenum format,
                              GLenum type, WebGL::Bytes &pixels)
{
    GLsizei length = 0, columns = 0, rows = 0;

    if (pixels.isNull()) {
        this->generateError(WGL::INVALID_VALUE, "readPixels: no array to read in");
        return;
    }

    if (pixels.type() == JS::Scalar::MaxTypedArrayViewType || !ArrayMatchesType(pixels.type(), type)) {
        this->generateError(WGL::INVALID_OPERATION, "readPixels: the array isn't the one of the type of the pixels");
        return;
    }

    /* Checks that the array is long enough ; what is out of the framebuffer is left as it is */
    GL(ReadPixelsRobustANGLE(x, y, width, height, format, type, pixels.length(), &length, &columns, &rows,
                             pixels.data()));
}
// }}}

// {{{ Extensions
/* An extension is supported when ANGLE has, or can enable, all that it needs */
void WebGLContext::updateExtensions()
{
    size_t count = 0;
    const WebGL::ExtensionInfo *extensions = Extensions(&count);
    const GLubyte *enabled = nullptr, *requestable = nullptr;

    GL_RET(GetString(kGL_EXTENSIONS), enabled);
    GL_RET(GetString(kGL_REQUESTABLE_EXTENSIONS_ANGLE), requestable);

    for (size_t i = 0; i < count; i++) {
        bool supported = (extensions[i].versions & m_Version) != 0;

        for (const char *const *name = extensions[i].gl; supported && *name != nullptr; name++) {
            supported = HasWord(reinterpret_cast<const char *>(enabled), *name)
                        || HasWord(reinterpret_cast<const char *>(requestable), *name);
        }

        m_Extensions[i].supported = supported;
    }
}

bool WebGLContext::extensionEnabled(const char *name) const
{
    size_t count = 0;
    const WebGL::ExtensionInfo *extensions = Extensions(&count);

    for (size_t i = 0; i < count; i++) {
        if (strcmp(extensions[i].name, name) == 0) {
            return this->extensionEnabled(i);
        }
    }

    return false;
}

bool WebGLContext::enableExtension(int index)
{
    size_t count = 0;
    const WebGL::ExtensionInfo *extensions = Extensions(&count);

    if (!m_Extensions[index].supported) {
        return false;
    }

    if (!m_Extensions[index].enabled) {
        const GLubyte *enabled = nullptr;

        GL_RET(GetString(kGL_EXTENSIONS), enabled);

        const GLubyte *requestable = nullptr;

        GL_RET(GetString(kGL_REQUESTABLE_EXTENSIONS_ANGLE), requestable);

        for (const char *const *name = extensions[index].gl; *name != nullptr; name++) {
            /* What is enabled already can't be asked for : an error */
            if (!HasWord(reinterpret_cast<const char *>(enabled), *name)) {
                GL(RequestExtensionANGLE(*name));
            }
        }

        for (const char *const *name = extensions[index].also; *name != nullptr; name++) {
            if (!HasWord(reinterpret_cast<const char *>(enabled), *name)
                && HasWord(reinterpret_cast<const char *>(requestable), *name)) {
                GL(RequestExtensionANGLE(*name));
            }
        }

        m_Extensions[index].enabled = true;

        GL_RET(GetString(kGL_EXTENSIONS), enabled);
        m_SizedFloatRGBA = HasWord(reinterpret_cast<const char *>(enabled), "GL_CHROMIUM_color_buffer_float_rgba");
        m_SizedFloatRGB  = HasWord(reinterpret_cast<const char *>(enabled), "GL_CHROMIUM_color_buffer_float_rgb");
    }

    return true;
}

JSObject *WebGLContext::getSupportedExtensions(JSContext *cx)
{
    size_t count = 0;
    const WebGL::ExtensionInfo *extensions = Extensions(&count);
    JS::RootedValueVector names(cx);

    for (size_t i = 0; i < count; i++) {
        if (!m_Extensions[i].supported) {
            continue;
        }

        JSString *name = JS_NewStringCopyZ(cx, extensions[i].name);

        if (!name || !names.append(JS::StringValue(name))) {
            return nullptr;
        }
    }

    return JS::NewArrayObject(cx, names);
}

JSObject *WebGLContext::getExtension(JSContext *cx, JS::HandleString name)
{
    size_t count = 0;
    const WebGL::ExtensionInfo *extensions = Extensions(&count);
    JS::UniqueChars chars = JS_EncodeStringToUTF8(cx, name);

    if (!chars) {
        return nullptr;
    }

    for (size_t i = 0; i < count; i++) {
        /* Their names are compared without case */
        if (strcasecmp(extensions[i].name, chars.get()) != 0 || !this->enableExtension(i)) {
            continue;
        }

        /* The same object each time */
        if (m_Extensions[i].object) {
            return m_Extensions[i].object;
        }

        JS::RootedObject self(cx, this->getJSInstance());
        JS::RootedObject object(cx, JSWebGLExtension::CreateObject(cx, new JSWebGLExtension(this, self, i)));
        JS::RootedString tag(cx, JS_NewStringCopyZ(cx, extensions[i].name));
        JS::RootedId tagId(cx, JS::PropertyKey::Symbol(JS::GetWellKnownSymbol(cx, JS::SymbolCode::toStringTag)));

        if (!object || !tag || !DefineConstants(cx, object, extensions[i].constants)
            || !JS_DefineFunctions(cx, object, extensions[i].methods)
            || !JS_DefinePropertyById(cx, object, tagId, tag, JSPROP_READONLY)) {
            return nullptr;
        }

        m_Extensions[i].object = object;

        return object;
    }

    return nullptr;
}

JSObject *WebGLContext::getSupportedProfiles(JSContext *cx)
{
    JS::RootedValueVector profiles(cx);
    const GLubyte *enabled = nullptr;

    GL_RET(GetString(kGL_EXTENSIONS), enabled);

    for (const char *profile : {"ldr", "hdr"}) {
        std::string needed = std::string("GL_KHR_texture_compression_astc_") + profile;

        if (!HasWord(reinterpret_cast<const char *>(enabled), needed.c_str())) {
            continue;
        }

        JSString *name = JS_NewStringCopyZ(cx, profile);

        if (!name || !profiles.append(JS::StringValue(name))) {
            return nullptr;
        }
    }

    return JS::NewArrayObject(cx, profiles);
}

void WebGLContext::drawBuffersWEBGL(JSContext *cx, const std::vector<uint32_t> &buffers)
{
    GL(DrawBuffersEXT(buffers.size(), buffers.data()));
}

/*
    WEBGL_multi_draw : several draws in one call, each list read from an
    offset. What the lists must have is checked here, ANGLE checks each draw.
*/
const int32_t *WebGLContext::drawList(const WebGL::List<int32_t> &list, uint64_t offset, GLsizei drawcount,
                                      const char *function)
{
    if (drawcount < 0) {
        this->generateError(WGL::INVALID_VALUE, "a negative number of draws");
        return nullptr;
    }

    if (offset > list.length() || static_cast<uint64_t>(drawcount) > list.length() - offset) {
        this->generateError(WGL::INVALID_OPERATION, "a list that is shorter than its offset and the number of draws");
        return nullptr;
    }

    /* Never null : an empty list is a valid one */
    static const int32_t none = 0;

    return list.length() == 0 ? &none : list.data() + offset;
}

void WebGLContext::multiDrawArraysWEBGL(JSContext *cx, GLenum mode, const WebGL::List<int32_t> &firstsList,
                                        uint64_t firstsOffset, const WebGL::List<int32_t> &countsList,
                                        uint64_t countsOffset, GLsizei drawcount)
{
    const int32_t *firsts = this->drawList(firstsList, firstsOffset, drawcount, "multiDrawArraysWEBGL");
    const int32_t *counts = firsts ? this->drawList(countsList, countsOffset, drawcount, "multiDrawArraysWEBGL")
                                   : nullptr;

    if (counts) {
        GL(MultiDrawArraysANGLE(mode, firsts, counts, drawcount));
    }
}

void WebGLContext::multiDrawArraysInstancedWEBGL(JSContext *cx, GLenum mode, const WebGL::List<int32_t> &firstsList,
                                                 uint64_t firstsOffset, const WebGL::List<int32_t> &countsList,
                                                 uint64_t countsOffset,
                                                 const WebGL::List<int32_t> &instanceCountsList,
                                                 uint64_t instanceCountsOffset, GLsizei drawcount)
{
    const char *function    = "multiDrawArraysInstancedWEBGL";
    const int32_t *firsts   = this->drawList(firstsList, firstsOffset, drawcount, function);
    const int32_t *counts   = firsts ? this->drawList(countsList, countsOffset, drawcount, function) : nullptr;
    const int32_t *instances
        = counts ? this->drawList(instanceCountsList, instanceCountsOffset, drawcount, function) : nullptr;

    if (instances) {
        GL(MultiDrawArraysInstancedANGLE(mode, firsts, counts, instances, drawcount));
    }
}

/* The offsets in the element buffer, as the pointers OpenGL takes */
static std::vector<const void *> ElementOffsets(const int32_t *offsets, GLsizei drawcount)
{
    std::vector<const void *> indices(drawcount);

    for (GLsizei i = 0; i < drawcount; i++) {
        indices[i] = reinterpret_cast<const void *>(static_cast<intptr_t>(offsets[i]));
    }

    return indices;
}

void WebGLContext::multiDrawElementsWEBGL(JSContext *cx, GLenum mode, const WebGL::List<int32_t> &countsList,
                                          uint64_t countsOffset, GLenum type,
                                          const WebGL::List<int32_t> &offsetsList, uint64_t offsetsOffset,
                                          GLsizei drawcount)
{
    const int32_t *counts  = this->drawList(countsList, countsOffset, drawcount, "multiDrawElementsWEBGL");
    const int32_t *offsets = counts ? this->drawList(offsetsList, offsetsOffset, drawcount, "multiDrawElementsWEBGL")
                                    : nullptr;

    if (offsets) {
        std::vector<const void *> indices = ElementOffsets(offsets, drawcount);

        GL(MultiDrawElementsANGLE(mode, counts, type, indices.data(), drawcount));
    }
}

void WebGLContext::multiDrawElementsInstancedWEBGL(JSContext *cx, GLenum mode,
                                                   const WebGL::List<int32_t> &countsList, uint64_t countsOffset,
                                                   GLenum type, const WebGL::List<int32_t> &offsetsList,
                                                   uint64_t offsetsOffset,
                                                   const WebGL::List<int32_t> &instanceCountsList,
                                                   uint64_t instanceCountsOffset, GLsizei drawcount)
{
    const char *function   = "multiDrawElementsInstancedWEBGL";
    const int32_t *counts  = this->drawList(countsList, countsOffset, drawcount, function);
    const int32_t *offsets = counts ? this->drawList(offsetsList, offsetsOffset, drawcount, function) : nullptr;
    const int32_t *instances
        = offsets ? this->drawList(instanceCountsList, instanceCountsOffset, drawcount, function) : nullptr;

    if (instances) {
        std::vector<const void *> indices = ElementOffsets(offsets, drawcount);

        GL(MultiDrawElementsInstancedANGLE(mode, counts, type, indices.data(), instances, drawcount));
    }
}
// }}}

// {{{ Registration
bool JSWebGLRenderingContext::JSGetter_canvas(JSContext *cx, JS::MutableHandleValue vp)
{
    return this->getCanvas(cx, vp);
}

bool JSWebGLRenderingContext::JSGetter_drawingBufferWidth(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setInt32(this->drawingBufferWidth());

    return true;
}

bool JSWebGLRenderingContext::JSGetter_drawingBufferHeight(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setInt32(this->drawingBufferHeight());

    return true;
}

bool JSWebGLRenderingContext::JSGetter_drawingBufferFormat(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setNumber(WGL::RGBA8);

    return true;
}

/* The colors of nidium are sRGB : the only color space there is */
bool JSWebGLRenderingContext::JSGetter_drawingBufferColorSpace(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setString(JS_NewStringCopyZ(cx, "srgb"));

    return true;
}

bool JSWebGLRenderingContext::JSSetter_drawingBufferColorSpace(JSContext *cx, JS::MutableHandleValue vp)
{
    return true;
}

bool JSWebGLRenderingContext::JSGetter_unpackColorSpace(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setString(JS_NewStringCopyZ(cx, "srgb"));

    return true;
}

bool JSWebGLRenderingContext::JSSetter_unpackColorSpace(JSContext *cx, JS::MutableHandleValue vp)
{
    return true;
}

JSFunctionSpec *JSWebGLRenderingContext::ListMethods()
{
    return const_cast<JSFunctionSpec *>(WebGLContext::WebGLMethods());
}

JSPropertySpec *JSWebGLRenderingContext::ListProperties()
{
    static JSPropertySpec properties[] = {
        CLASSMAPPER_PROP_G(JSWebGLRenderingContext, canvas),
        CLASSMAPPER_PROP_G(JSWebGLRenderingContext, drawingBufferWidth),
        CLASSMAPPER_PROP_G(JSWebGLRenderingContext, drawingBufferHeight),
        CLASSMAPPER_PROP_G(JSWebGLRenderingContext, drawingBufferFormat),
        CLASSMAPPER_PROP_GS(JSWebGLRenderingContext, drawingBufferColorSpace),
        CLASSMAPPER_PROP_GS(JSWebGLRenderingContext, unpackColorSpace),
        JS_PS_END
    };

    return properties;
}

void JSWebGLRenderingContext::RegisterObject(JSContext *cx)
{
    JS::RootedObject constructor(cx);
    JS::RootedObject prototype(cx, JSWebGLRenderingContext::ExposeClass<0>(cx, "WebGLRenderingContext"));

    if (!prototype || !(constructor = JS_GetConstructor(cx, prototype))) {
        return;
    }

    /* The constants are on the interface and on its objects */
    DefineConstants(cx, prototype, WebGLContext::WebGLConstants());
    DefineConstants(cx, constructor, WebGLContext::WebGLConstants());
}

void JSWebGLRenderingContext::RegisterAllObjects(JSContext *cx)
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
    JSWebGLVertexArrayObjectOES::RegisterObject(cx);
    JSWebGLExtension::RegisterObject(cx);
}
// }}}

} // namespace Binding
} // namespace Nidium

#endif
