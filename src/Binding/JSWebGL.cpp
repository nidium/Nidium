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
#include "Binding/JSWebGLInternal.h"
#include "Graphics/Image.h"
#include "Graphics/SkiaContext.h"
#include "Graphics/SkiaGPU.h"

#include "include/core/SkImage.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkSurface.h"


/* KHR_debug, for NIDIUM_WEBGL_DEBUG : the headers of the system don't have its callback type */
extern "C" {
typedef void (*NidiumGLDebugCallback)(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length,
                                      const GLchar *message, const void *userParam);
void GL_DebugMessageCallbackKHR(NidiumGLDebugCallback callback, const void *userParam);
}

using Nidium::Graphics::CanvasHandler;

namespace Nidium {
namespace Binding {

// {{{ Runtime
namespace WebGL {

bool NotA(v8::Isolate *cx, const char *what, const char *expected)
{
    std::string message = std::string(what) + " is not a " + expected;

    return JSUtils::ThrowTypeError(cx, message.c_str());
}

bool MissingArguments(v8::Isolate *cx, unsigned required, unsigned given)
{
    std::string message = std::to_string(required) + " argument" + (required > 1 ? "s" : "") + " required, "
                          + std::to_string(given) + " given";

    return JSUtils::ThrowTypeError(cx, message.c_str());
}

bool ToItems(v8::Isolate *cx, v8::Local<v8::Value> v, std::vector<v8::Local<v8::Value>> *items, const char *what)
{
    if (!v->IsObject()) {
        return NotA(cx, what, "list");
    }

    if (v->IsArray()) {
        /* What nearly everything gives : read without its iterator */
        v8::Local<v8::Array> array = v.As<v8::Array>();
        uint32_t length            = array->Length();

        items->reserve(length);

        for (uint32_t i = 0; i < length; i++) {
            v8::Local<v8::Value> item;

            if (!JSUtils::GetElement(cx, array, i, &item)) {
                return false;
            }

            items->push_back(item);
        }

        return true;
    }

    bool iterable = false;

    if (!JSUtils::Items(cx, v, items, &iterable)) {
        return iterable ? false : NotA(cx, what, "list");
    }

    return true;
}

bool Bytes::from(v8::Isolate *cx, v8::Local<v8::Value> v, bool nullable, bool views, const char *what)
{
    if (v->IsNullOrUndefined() && nullable) {
        return true;
    }

    if (v->IsObject()) {
        v8::Local<v8::Object> obj = v.As<v8::Object>();

        if (obj->IsArrayBufferView()
            || (!views && (obj->IsArrayBuffer() || obj->IsSharedArrayBuffer()))) {
            m_Object = obj;

            return true;
        }
    }

    return NotA(cx, what, views ? "view of a buffer (a typed array, a DataView)" : "buffer, nor a view of one");
}

uint8_t *Bytes::data() const
{
    if (m_Object.IsEmpty()) {
        return nullptr;
    }

    if (m_Object->IsArrayBufferView()) {
        return static_cast<uint8_t *>(JSUtils::ViewData(m_Object));
    }

    if (m_Object->IsArrayBuffer()) {
        return static_cast<uint8_t *>(m_Object.As<v8::ArrayBuffer>()->Data());
    }

    return static_cast<uint8_t *>(m_Object.As<v8::SharedArrayBuffer>()->Data());
}

size_t Bytes::length() const
{
    if (m_Object.IsEmpty()) {
        return 0;
    }

    if (m_Object->IsArrayBufferView()) {
        return m_Object.As<v8::ArrayBufferView>()->ByteLength();
    }

    if (m_Object->IsArrayBuffer()) {
        return m_Object.As<v8::ArrayBuffer>()->ByteLength();
    }

    return m_Object.As<v8::SharedArrayBuffer>()->ByteLength();
}

const bool Debugging = getenv("NIDIUM_WEBGL_DEBUG") != nullptr;

void DebugEnter(v8::Isolate *cx, const JSCallArgs &args, WebGLContext *context)
{
    /* The data of a method is its name */
    v8::Local<v8::Data> name = args.info().DataV2();

    if (!name.IsEmpty() && name->IsValue() && name.As<v8::Value>()->IsString()) {
        JSAutoByteString chars(cx, name.As<v8::String>());

        context->debugEnter(chars.ptr() ? chars.ptr() : "?");
    } else {
        context->debugEnter("?");
    }
}

void DebugLeave(WebGLContext *context)
{
    context->debugLeave();
}

WebGLContext *ContextOf(v8::Isolate *cx, v8::Local<v8::Value> thisv, int version)
{
    if (thisv->IsObject()) {
        WebGLContext *context = nullptr;

        if (version == 1) {
            context = JSWebGLRenderingContext::GetInstance(thisv.As<v8::Object>());
        } else {
            context = JSWebGL2RenderingContext::GetInstance(thisv.As<v8::Object>());
        }

        if (context) {
            context->calledFrom(nullptr);

            return context;
        }
    }

    JSUtils::ThrowTypeError(cx, version == 1 ? "Illegal invocation : not a WebGLRenderingContext"
                                             : "Illegal invocation : not a WebGL2RenderingContext");

    return nullptr;
}

WebGLContext *ContextOfExtension(v8::Isolate *cx, v8::Local<v8::Value> thisv, int extension)
{
    if (thisv->IsObject()) {
        JSWebGLExtension *object = JSWebGLExtension::GetInstance(thisv.As<v8::Object>());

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
        m_Source.trace(trc);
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

void JSWebGLTransformFeedback::trace(JSTracer *trc)
{
    Trace(trc, m_Program, "WebGLTransformFeedback program");

    for (auto &buffer : m_Buffers) {
        Trace(trc, buffer, "WebGLTransformFeedback buffer");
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
    : m_Links(program->m_Links), m_Location(location), m_Name(name)
{
}

void JSWebGLUniformLocation::jsTrace(JSTracer *trc)
{
    Trace(trc, m_Program, "WebGLUniformLocation program");
}

JSWebGLProgram *JSWebGLUniformLocation::program() const
{
    return JSWebGLProgram::GetInstance(m_Program);
}

void JSWebGLExtension::RegisterObject(v8::Isolate *cx)
{
    v8::Local<v8::Object> global = cx->GetCurrentContext()->Global();

    /* No interface object : the extensions of WebGL have none */
    if (!JSWebGLExtension::ExposeClass<0>(cx, "WebGLExtension").IsEmpty()) {
        JSUtils::DeleteProperty(cx, global, "WebGLExtension");
    }
}

void JSWebGLExtension::jsTrace(JSTracer *trc)
{
    Trace(trc, m_ContextObject, "WebGLExtension context");
}
// }}}

// {{{ Context
/* The targets a texture unit has : 2D, cube map, and in WebGL 2 3D and 2D array */
static constexpr size_t kTextureTargets = 4;
static constexpr GLenum kGL_PRIMITIVE_RESTART_FIXED_INDEX = 0x8D69;

static Graphics::WebGLAttributes WithVersion(Graphics::WebGLAttributes attributes, int version)
{
    attributes.version = version;

    return attributes;
}

WebGLContext::WebGLContext(CanvasHandler *handler, v8::Isolate *cx, int width, int height,
                           Interface::UIInterface *ui, const Attributes &attributes, int version)
    : Graphics::Canvas3DContext(handler, cx, width, height, ui, WithVersion(attributes, version)),
      m_Version(version)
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
    m_Textures.resize(static_cast<size_t>(m_MaxTextureUnits) * kTextureTargets);
    m_AttribTypes.assign(m_MaxVertexAttribs, WGL::FLOAT);

    if (m_Version == 2) {
        GLint uniformBuffers = 0, feedbackBuffers = 0;

        GL(GetIntegerv(WGL::MAX_UNIFORM_BUFFER_BINDINGS, &uniformBuffers));
        GL(GetIntegerv(WGL::MAX_TRANSFORM_FEEDBACK_SEPARATE_ATTRIBS, &feedbackBuffers));

        m_UniformBuffers.clear();
        m_UniformBuffers.resize(uniformBuffers);
        m_FeedbackBuffers.clear();
        m_FeedbackBuffers.resize(feedbackBuffers);
        m_Samplers.clear();
        m_Samplers.resize(m_MaxTextureUnits);
    }

    m_ReadFramebuffer   = nullptr;
    m_TransformFeedback = nullptr;
    m_Buffers.clear();
    m_Queries.clear();
    m_DepthStencilRenderbuffers.clear();

    if (m_Version == 2) {
        /* In WebGL 2 the index that is all ones always starts a primitive again, and nothing turns that off */
        GL(Enable(kGL_PRIMITIVE_RESTART_FIXED_INDEX));
    }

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
    for (WebGLObject *object = m_Objects; object; object = object->m_Next) {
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

    Trace(trc, m_ReadFramebuffer, "WebGL read framebuffer");
    Trace(trc, m_TransformFeedback, "WebGL transform feedback");

    for (auto &buffer : m_Buffers) {
        Trace(trc, buffer.second, "WebGL buffer");
    }

    for (auto &buffer : m_UniformBuffers) {
        Trace(trc, buffer, "WebGL uniform buffer");
    }

    for (auto &buffer : m_FeedbackBuffers) {
        Trace(trc, buffer, "WebGL transform feedback buffer");
    }

    for (auto &sampler : m_Samplers) {
        Trace(trc, sampler, "WebGL sampler");
    }

    for (auto &query : m_Queries) {
        Trace(trc, query.second, "WebGL query");
    }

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

GLenum WebGLContext::getError(v8::Isolate *cx)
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

bool WebGLContext::isContextLost(v8::Isolate *cx)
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
void WebGLContext::loseContext(v8::Isolate *cx)
{
    if (m_Lost) {
        this->generateError(WGL::INVALID_OPERATION, "loseContext: the context is lost already");
        return;
    }

    for (WebGLObject *object = m_Objects; object;) {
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

    m_ReadFramebuffer   = nullptr;
    m_TransformFeedback = nullptr;
    m_Buffers.clear();
    m_Queries.clear();

    for (auto *list : {&m_UniformBuffers, &m_FeedbackBuffers, &m_Samplers}) {
        for (auto &object : *list) {
            object = nullptr;
        }
    }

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

    if (m_DeviceLost && m_Restorable) {
        this->restoreContext(nullptr);
    }
}

void WebGLContext::deviceLost()
{
    if (!m_Lost) {
        this->loseContext(nullptr);
        m_DeviceLost = true;
    }
}

void WebGLContext::restoreContext(v8::Isolate *cx)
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
    m_DeviceLost             = false;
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

v8::Local<v8::Object> WebGLContext::getContextAttributes(v8::Isolate *cx)
{
    if (m_Lost) {
        return {};
    }

    v8::Local<v8::Object> attributes = JSUtils::NewObject(cx);
    /* What the drawing buffer is : what was asked for */
    const Attributes &has = this->getAttributes();
    const struct {
        const char *name;
        bool value;
    } values[] = {
        {"alpha", has.alpha}, {"depth", has.depth}, {"stencil", has.stencil}, {"antialias", has.antialias},
        {"premultipliedAlpha", has.premultipliedAlpha}, {"preserveDrawingBuffer", has.preserveDrawingBuffer},
        {"failIfMajorPerformanceCaveat", false}, {"desynchronized", false},
    };

    if (attributes.IsEmpty()) {
        return {};
    }

    for (const auto &value : values) {
        if (!JSUtils::DefineProperty(cx, attributes, value.name, value.value ? v8::True(cx) : v8::False(cx),
                               JSPROP_ENUMERATE)) {
            return {};
        }
    }

    v8::Local<v8::String> preference = JSUtils::NewString(cx, "default");

    if (preference.IsEmpty() || !JSUtils::DefineProperty(cx, attributes, "powerPreference", preference, JSPROP_ENUMERATE)) {
        return {};
    }

    return attributes;
}

bool WebGLContext::getCanvas(v8::Isolate *cx, JSRval vp)
{
    CanvasHandler *handler = this->getHandler();

    vp.setObjectOrNull(handler ? handler->m_JsObj.get(cx) : v8::Local<v8::Object>());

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
v8::Local<v8::Object> WebGLContext::objectOf(WebGLObject::Type type, GLuint id)
{
    auto found = m_Names[type].find(id);

    return id == 0 || found == m_Names[type].end() ? v8::Local<v8::Object>() : found->second->jsObject();
}

v8::Local<v8::Object> WebGLContext::boundObject(WebGLObject::Type type, GLenum binding)
{
    GLint id = 0;

    GL(GetIntegerv(binding, &id));

    return this->objectOf(type, id);
}

bool WebGLContext::validate(WebGLObject *object, const char *function)
{
    if (!object) {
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

void WebGLContext::deleteName(WebGLObject::Type type, GLuint id)
{
    switch (type) {
        case WebGLObject::kBuffer: GL_DeleteBuffers(1, &id); break;
        case WebGLObject::kFramebuffer: GL_DeleteFramebuffers(1, &id); break;
        case WebGLObject::kProgram: GL_DeleteProgram(id); break;
        case WebGLObject::kRenderbuffer:
            GL_DeleteRenderbuffers(1, &id);
            m_DepthStencilRenderbuffers.erase(id);
            break;
        case WebGLObject::kShader: GL_DeleteShader(id); break;
        case WebGLObject::kTexture: GL_DeleteTextures(1, &id); break;
        case WebGLObject::kVertexArray:
            /* The extension of WebGL 1 isn't one of OpenGL ES 3 */
            if (m_Version == 1) {
                GL_DeleteVertexArraysOES(1, &id);
            } else {
                GL_DeleteVertexArrays(1, &id);
            }
            break;
        case WebGLObject::kQuery: GL_DeleteQueries(1, &id); break;
        case WebGLObject::kSampler: GL_DeleteSamplers(1, &id); break;
        case WebGLObject::kSync: GL_DeleteSync(WebGL::SyncOf(id)); break;
        case WebGLObject::kTransformFeedback: GL_DeleteTransformFeedbacks(1, &id); break;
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
        this->deleteName(object->m_Type, object->m_Id);
    }

    object->m_Context = nullptr;
}

/* What OpenGL unbinds when an object is deleted isn't bound for the context either */
void WebGLContext::syncDeleted(WebGLObject *object)
{
    v8::Local<v8::Object> self = object->jsObject();

    switch (object->m_Type) {
        case WebGLObject::kBuffer: {
            WebGLVertexArrayState &state = this->vertexArray();

            m_ArrayBuffer  = this->boundObject(WebGLObject::kBuffer, WGL::ARRAY_BUFFER_BINDING);
            state.elements = this->boundObject(WebGLObject::kBuffer, WGL::ELEMENT_ARRAY_BUFFER_BINDING);

            if (m_Version == 2) {
                std::vector<JSHeap<v8::Object>> &feedback = this->feedbackBuffers();

                for (GLenum target : {WGL::COPY_READ_BUFFER, WGL::COPY_WRITE_BUFFER, WGL::PIXEL_PACK_BUFFER,
                                      WGL::PIXEL_UNPACK_BUFFER, WGL::TRANSFORM_FEEDBACK_BUFFER, WGL::UNIFORM_BUFFER}) {
                    this->syncBuffer(target);
                }

                for (size_t i = 0; i < m_UniformBuffers.size(); i++) {
                    if (m_UniformBuffers[i] == self) {
                        this->syncIndexedBuffer(WGL::UNIFORM_BUFFER, i);
                    }
                }

                for (size_t i = 0; i < feedback.size(); i++) {
                    if (feedback[i] == self) {
                        this->syncIndexedBuffer(WGL::TRANSFORM_FEEDBACK_BUFFER, i);
                    }
                }
            }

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
            this->setDrawsInFramebuffer(m_Framebuffer != nullptr);

            if (m_Version == 2) {
                m_ReadFramebuffer = this->boundObject(WebGLObject::kFramebuffer, WGL::READ_FRAMEBUFFER_BINDING);
            }
            break;
        case WebGLObject::kVertexArray:
            m_VertexArray = this->boundObject(WebGLObject::kVertexArray, WGL::VERTEX_ARRAY_BINDING_OES);
            break;
        case WebGLObject::kSampler:
            for (auto &sampler : m_Samplers) {
                if (sampler == self) {
                    sampler = nullptr;
                }
            }
            break;
        case WebGLObject::kTransformFeedback:
            m_TransformFeedback
                = this->boundObject(WebGLObject::kTransformFeedback, WGL::TRANSFORM_FEEDBACK_BINDING);
            break;
        default:
            break;
    }

    /* It's detached from the framebuffers that are bound, not from the others */
    if (object->m_Type == WebGLObject::kTexture || object->m_Type == WebGLObject::kRenderbuffer) {
        JSWebGLFramebuffer *drawn = this->framebufferOf(WGL::FRAMEBUFFER);
        JSWebGLFramebuffer *read  = m_Version == 2 ? this->framebufferOf(WGL::READ_FRAMEBUFFER) : nullptr;

        for (JSWebGLFramebuffer *framebuffer : {drawn, read != drawn ? read : nullptr}) {
            std::vector<GLenum> attachments;

            if (!framebuffer) {
                continue;
            }

            for (auto &attachment : framebuffer->m_Attachments) {
                if (attachment.second == self) {
                    attachments.push_back(attachment.first);
                }
            }

            for (GLenum attachment : attachments) {
                this->syncFramebufferAttachment(framebuffer == drawn ? WGL::FRAMEBUFFER : WGL::READ_FRAMEBUFFER,
                                                attachment);
            }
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

v8::Local<v8::Object> WebGLContext::createBuffer(v8::Isolate *cx)
{
    GLuint id = 0;

    if (!m_Lost) {
        GL(GenBuffers(1, &id));
    }

    return this->wrap<JSWebGLBuffer>(cx, id);
}

v8::Local<v8::Object> WebGLContext::createFramebuffer(v8::Isolate *cx)
{
    GLuint id = 0;

    if (!m_Lost) {
        GL(GenFramebuffers(1, &id));
    }

    return this->wrap<JSWebGLFramebuffer>(cx, id);
}

v8::Local<v8::Object> WebGLContext::createProgram(v8::Isolate *cx)
{
    GLuint id = 0;

    if (!m_Lost) {
        GL_RET(CreateProgram(), id);
    }

    return this->wrap<JSWebGLProgram>(cx, id);
}

v8::Local<v8::Object> WebGLContext::createRenderbuffer(v8::Isolate *cx)
{
    GLuint id = 0;

    if (!m_Lost) {
        GL(GenRenderbuffers(1, &id));
    }

    return this->wrap<JSWebGLRenderbuffer>(cx, id);
}

v8::Local<v8::Object> WebGLContext::createShader(v8::Isolate *cx, GLenum type)
{
    GLuint id = 0;

    /* INVALID_ENUM, and null, for what isn't a kind of shader */
    if (!m_Lost) {
        GL_RET(CreateShader(type), id);
    }

    return this->wrap<JSWebGLShader>(cx, id, type);
}

v8::Local<v8::Object> WebGLContext::createTexture(v8::Isolate *cx)
{
    GLuint id = 0;

    if (!m_Lost) {
        GL(GenTextures(1, &id));
    }

    return this->wrap<JSWebGLTexture>(cx, id);
}

v8::Local<v8::Object> WebGLContext::createVertexArrayOES(v8::Isolate *cx)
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

    v8::Local<v8::Object> object = this->wrap<JSWebGLVertexArrayObjectOES>(cx, id);

    if (!object.IsEmpty()) {
        JSWebGLVertexArrayObjectOES::GetInstance(object)->m_State.resize(m_MaxVertexAttribs);
    }

    return object;
}

void WebGLContext::deleteBuffer(v8::Isolate *cx, JSWebGLBuffer *buffer)
{
    this->deleteObject(buffer, "deleteBuffer");
}

void WebGLContext::deleteFramebuffer(v8::Isolate *cx, JSWebGLFramebuffer *framebuffer)
{
    this->deleteObject(framebuffer, "deleteFramebuffer");
}

void WebGLContext::deleteProgram(v8::Isolate *cx, JSWebGLProgram *program)
{
    this->deleteObject(program, "deleteProgram");
}

void WebGLContext::deleteRenderbuffer(v8::Isolate *cx, JSWebGLRenderbuffer *renderbuffer)
{
    this->deleteObject(renderbuffer, "deleteRenderbuffer");
}

void WebGLContext::deleteShader(v8::Isolate *cx, JSWebGLShader *shader)
{
    this->deleteObject(shader, "deleteShader");
}

void WebGLContext::deleteTexture(v8::Isolate *cx, JSWebGLTexture *texture)
{
    this->deleteObject(texture, "deleteTexture");
}

void WebGLContext::deleteVertexArrayOES(v8::Isolate *cx, JSWebGLVertexArrayObjectOES *arrayObject)
{
    this->deleteObject(arrayObject, "deleteVertexArrayOES");
}

bool WebGLContext::isBuffer(v8::Isolate *cx, JSWebGLBuffer *buffer)
{
    return this->isObject(buffer);
}

bool WebGLContext::isFramebuffer(v8::Isolate *cx, JSWebGLFramebuffer *framebuffer)
{
    return this->isObject(framebuffer);
}

bool WebGLContext::isProgram(v8::Isolate *cx, JSWebGLProgram *program)
{
    return this->isObject(program);
}

bool WebGLContext::isRenderbuffer(v8::Isolate *cx, JSWebGLRenderbuffer *renderbuffer)
{
    return this->isObject(renderbuffer);
}

bool WebGLContext::isShader(v8::Isolate *cx, JSWebGLShader *shader)
{
    return this->isObject(shader);
}

bool WebGLContext::isTexture(v8::Isolate *cx, JSWebGLTexture *texture)
{
    return this->isObject(texture);
}

bool WebGLContext::isVertexArrayOES(v8::Isolate *cx, JSWebGLVertexArrayObjectOES *arrayObject)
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
    if (m_Version == 2) {
        JSWebGLVertexArrayObject *array = JSWebGLVertexArrayObject::GetInstance(m_VertexArray);

        return array ? array->m_State : m_DefaultVertexArray;
    }

    JSWebGLVertexArrayObjectOES *array = JSWebGLVertexArrayObjectOES::GetInstance(m_VertexArray);

    return array ? array->m_State : m_DefaultVertexArray;
}

bool WebGLContext::syncBuffer(GLenum target)
{
    GLenum binding = 0;

    switch (target) {
        case WGL::ARRAY_BUFFER:
            m_ArrayBuffer = this->boundObject(WebGLObject::kBuffer, WGL::ARRAY_BUFFER_BINDING);
            return true;
        case WGL::ELEMENT_ARRAY_BUFFER:
            this->vertexArray().elements = this->boundObject(WebGLObject::kBuffer, WGL::ELEMENT_ARRAY_BUFFER_BINDING);
            return true;
        case WGL::COPY_READ_BUFFER: binding = WGL::COPY_READ_BUFFER_BINDING; break;
        case WGL::COPY_WRITE_BUFFER: binding = WGL::COPY_WRITE_BUFFER_BINDING; break;
        case WGL::PIXEL_PACK_BUFFER: binding = WGL::PIXEL_PACK_BUFFER_BINDING; break;
        case WGL::PIXEL_UNPACK_BUFFER: binding = WGL::PIXEL_UNPACK_BUFFER_BINDING; break;
        case WGL::TRANSFORM_FEEDBACK_BUFFER: binding = WGL::TRANSFORM_FEEDBACK_BUFFER_BINDING; break;
        case WGL::UNIFORM_BUFFER: binding = WGL::UNIFORM_BUFFER_BINDING; break;
        default:
            return false;
    }

    if (m_Version != 2) {
        return false;
    }

    v8::Local<v8::Object> bound = this->boundObject(WebGLObject::kBuffer, binding);

    if (!bound.IsEmpty()) {
        m_Buffers[target] = bound;
    } else {
        m_Buffers.erase(target);
    }

    return true;
}

void WebGLContext::bindBuffer(v8::Isolate *cx, GLenum target, JSWebGLBuffer *buffer)
{
    GL(BindBuffer(target, buffer ? buffer->id() : 0));

    this->syncBuffer(target);
}

JSWebGLFramebuffer *WebGLContext::framebufferOf(GLenum target)
{
    return JSWebGLFramebuffer::GetInstance(m_Version == 2 && target == WGL::READ_FRAMEBUFFER ? m_ReadFramebuffer
                                                                                             : m_Framebuffer);
}

void WebGLContext::bindFramebuffer(v8::Isolate *cx, GLenum target, JSWebGLFramebuffer *framebuffer)
{
    GL(BindFramebuffer(target, framebuffer ? framebuffer->id() : 0));

    /* FRAMEBUFFER_BINDING is the one that is drawn in */
    m_Framebuffer = this->boundObject(WebGLObject::kFramebuffer, WGL::FRAMEBUFFER_BINDING);
    this->setDrawsInFramebuffer(m_Framebuffer != nullptr);

    if (m_Version == 2) {
        m_ReadFramebuffer = this->boundObject(WebGLObject::kFramebuffer, WGL::READ_FRAMEBUFFER_BINDING);
    }
}

void WebGLContext::bindRenderbuffer(v8::Isolate *cx, GLenum target, JSWebGLRenderbuffer *renderbuffer)
{
    GL(BindRenderbuffer(target, renderbuffer ? renderbuffer->id() : 0));

    m_Renderbuffer = this->boundObject(WebGLObject::kRenderbuffer, WGL::RENDERBUFFER_BINDING);
}

int WebGLContext::textureSlot(GLenum target)
{
    GLint unit = WGL::TEXTURE0;
    int which  = -1;

    switch (target) {
        case WGL::TEXTURE_2D: which = 0; break;
        case WGL::TEXTURE_CUBE_MAP: which = 1; break;
        case WGL::TEXTURE_3D: which = m_Version == 2 ? 2 : -1; break;
        case WGL::TEXTURE_2D_ARRAY: which = m_Version == 2 ? 3 : -1; break;
        default: break;
    }

    if (which < 0) {
        return -1;
    }

    GL(GetIntegerv(WGL::ACTIVE_TEXTURE, &unit));

    size_t slot = static_cast<size_t>(unit - WGL::TEXTURE0) * kTextureTargets + which;

    return slot < m_Textures.size() ? static_cast<int>(slot) : -1;
}

void WebGLContext::bindTexture(v8::Isolate *cx, GLenum target, JSWebGLTexture *texture)
{
    static const GLenum bindings[kTextureTargets] = {WGL::TEXTURE_BINDING_2D, WGL::TEXTURE_BINDING_CUBE_MAP,
                                                     WGL::TEXTURE_BINDING_3D, WGL::TEXTURE_BINDING_2D_ARRAY};

    GL(BindTexture(target, texture ? texture->id() : 0));

    int slot = this->textureSlot(target);

    if (slot >= 0) {
        m_Textures[slot] = this->boundObject(WebGLObject::kTexture, bindings[slot % kTextureTargets]);
    }
}

void WebGLContext::bindVertexArrayOES(v8::Isolate *cx, JSWebGLVertexArrayObjectOES *arrayObject)
{
    GL(BindVertexArrayOES(arrayObject ? arrayObject->id() : 0));

    m_VertexArray = this->boundObject(WebGLObject::kVertexArray, WGL::VERTEX_ARRAY_BINDING_OES);
}

void WebGLContext::useProgram(v8::Isolate *cx, JSWebGLProgram *program)
{
    GL(UseProgram(program ? program->id() : 0));

    m_Program = this->boundObject(WebGLObject::kProgram, WGL::CURRENT_PROGRAM);
    /* The program that was in use may have been deleted */
    this->sweepDeleted();
}

static void SyncShaders(WebGLContext *context, JSWebGLProgram *program,
                        v8::Local<v8::Object> (*objectOf)(WebGLContext *, GLuint))
{
    GLuint shaders[2] = {0, 0};
    GLsizei count     = 0;

    GL_CALL(context, GetAttachedShaders(program->id(), 2, &count, shaders));

    for (int i = 0; i < 2; i++) {
        program->m_Shaders[i] = i < count ? objectOf(context, shaders[i]) : v8::Local<v8::Object>();
    }
}

void WebGLContext::attachShader(v8::Isolate *cx, JSWebGLProgram *program, JSWebGLShader *shader)
{
    GL(AttachShader(program->id(), shader->id()));

    SyncShaders(this, program, [](WebGLContext *context, GLuint id) -> v8::Local<v8::Object> {
        return context->objectOf(WebGLObject::kShader, id);
    });
}

void WebGLContext::detachShader(v8::Isolate *cx, JSWebGLProgram *program, JSWebGLShader *shader)
{
    GL(DetachShader(program->id(), shader->id()));

    SyncShaders(this, program, [](WebGLContext *context, GLuint id) -> v8::Local<v8::Object> {
        return context->objectOf(WebGLObject::kShader, id);
    });
    /* A deleted shader is gone with its last program */
    this->sweepDeleted();
}

void WebGLContext::linkProgram(v8::Isolate *cx, JSWebGLProgram *program)
{
    /* The locations of its uniforms are the ones of another program now */
    program->m_Links++;

    GL(LinkProgram(program->id()));
}

/* What OpenGL says is attached to the framebuffer that is bound */
void WebGLContext::syncFramebufferAttachment(GLenum target, GLenum attachment)
{
    JSWebGLFramebuffer *framebuffer = this->framebufferOf(target);
    GLint type = 0, name = 0;

    if (framebuffer == nullptr) {
        return;
    }

    if (m_Version == 2 && attachment == WGL::DEPTH_STENCIL_ATTACHMENT) {
        /* For OpenGL ES 3 it's the two of them, and has nothing to tell when they differ */
        this->syncFramebufferAttachment(target, WGL::DEPTH_ATTACHMENT);
        this->syncFramebufferAttachment(target, WGL::STENCIL_ATTACHMENT);
        return;
    }

    if (!GL_TRY(GetFramebufferAttachmentParameteriv(target, attachment, WGL::FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,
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

void WebGLContext::framebufferRenderbuffer(v8::Isolate *cx, GLenum target, GLenum attachment, GLenum renderbuffertarget,
                                           JSWebGLRenderbuffer *renderbuffer)
{
    if (!this->attachmentIsValid(attachment, "framebufferRenderbuffer")) {
        return;
    }

    if (GL_TRY(FramebufferRenderbuffer(target, attachment, renderbuffertarget, renderbuffer ? renderbuffer->id() : 0))) {
        this->syncFramebufferAttachment(target, attachment);
    }
}

void WebGLContext::framebufferTexture2D(v8::Isolate *cx, GLenum target, GLenum attachment, GLenum textarget,
                                        JSWebGLTexture *texture, GLint level)
{
    if (!this->attachmentIsValid(attachment, "framebufferTexture2D")) {
        return;
    }

    if (GL_TRY(FramebufferTexture2D(target, attachment, textarget, texture ? texture->id() : 0, level))) {
        this->syncFramebufferAttachment(target, attachment);
    }
}

void WebGLContext::vertexAttribPointer(v8::Isolate *cx, GLuint index, GLint size, GLenum type, bool normalized,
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
    switch (target) {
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

            target = WGL::TEXTURE_CUBE_MAP;
            break;
        default:
            break;
    }

    int slot = this->textureSlot(target);
    bool volume = target == WGL::TEXTURE_3D || target == WGL::TEXTURE_2D_ARRAY;

    if (slot < 0 || (volume && strstr(function, "2D")) || (!volume && strstr(function, "3D"))) {
        /* Not a target, or not one of this method : OpenGL says so */
        return true;
    }

    if (!m_Textures[slot]) {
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
    /* WebGL 2 has depth textures, as OpenGL ES 3 has them */
    if (m_Version == 2 || (format != WGL::DEPTH_COMPONENT && format != WGL::DEPTH_STENCIL)) {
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

    /* Up to the last name OpenGL has for one (COLOR_ATTACHMENT31) */
    if (attachment <= WGL::COLOR_ATTACHMENT0 || attachment > WGL::COLOR_ATTACHMENT0 + 31) {
        /* Not one of the color ones that an extension, or WebGL 2, adds : OpenGL knows */
        return true;
    }

    if (m_Version == 2 || this->extensionEnabled("WEBGL_draw_buffers")) {
        /* For OpenGL ES 3 one that is past the last is another error than the one WebGL asks for */
        GL(GetIntegerv(WGL::MAX_COLOR_ATTACHMENTS_WEBGL, &max));
    }

    if (attachment >= WGL::COLOR_ATTACHMENT0 + static_cast<GLenum>(max)) {
        this->generateError(WGL::INVALID_ENUM, "not an attachment point");
        return false;
    }

    return true;
}

bool WebGLContext::uniformNameIsValid(v8::Local<v8::String> name, const char *function)
{
    /* The longest name of WebGL 1 (1024 in WebGL 2) */
    if (static_cast<unsigned>(name->Length()) > (m_Version == 1 ? 256u : 1024u)) {
        this->generateError(WGL::INVALID_VALUE, "the name is too long");
        return false;
    }

    return true;
}
// }}}

// {{{ State
void WebGLContext::viewport(v8::Isolate *cx, GLint x, GLint y, GLsizei width, GLsizei height)
{
    if (this->useANGLE()) {
        this->setViewport(x, y, width, height);
    }
}

void WebGLContext::pixelStorei(v8::Isolate *cx, GLenum pname, GLint param)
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
        default: {
            /* WebGL 2 : the ones of OpenGL ES 3, kept to be put back after what sets them */
            GLint *kept = nullptr;

            switch (m_Version == 2 ? pname : 0) {
                case WGL::UNPACK_ROW_LENGTH: kept = &m_UnpackRowLength; break;
                case WGL::UNPACK_SKIP_ROWS: kept = &m_UnpackSkipRows; break;
                case WGL::UNPACK_SKIP_PIXELS: kept = &m_UnpackSkipPixels; break;
                case WGL::UNPACK_IMAGE_HEIGHT: kept = &m_UnpackImageHeight; break;
                case WGL::UNPACK_SKIP_IMAGES: kept = &m_UnpackSkipImages; break;
                case WGL::PACK_ROW_LENGTH: kept = &m_PackRowLength; break;
                case WGL::PACK_SKIP_ROWS: kept = &m_PackSkipRows; break;
                case WGL::PACK_SKIP_PIXELS: kept = &m_PackSkipPixels; break;
                default: break;
            }

            if (kept == nullptr) {
                this->generateError(WGL::INVALID_ENUM, "pixelStorei: not a parameter");
            } else if (param < 0) {
                this->generateError(WGL::INVALID_VALUE, "pixelStorei: a negative number");
            } else {
                *kept = param;
                GL(PixelStorei(pname, param));
            }
            break;
        }
    }
}
// }}}

// {{{ getParameter
v8::Local<v8::Value> WebGLContext::getParameter(v8::Isolate *cx, GLenum pname)
{
    GLint ints[4]     = {0, 0, 0, 0};
    GLfloat floats[4] = {0, 0, 0, 0};

    if (m_Version == 2) {
        /* What WebGL 2 adds, and what it has that were extensions */
        bool known     = false;
        v8::Local<v8::Value> value = this->getParameter2(cx, pname, &known);

        if (known) {
            return value;
        }
    }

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
            return GL_TRY(GetIntegerv(pname, ints)) ? v8::Integer::New(cx, ints[0]) : v8::Null(cx);

        /* Masks : the 32 bits, not a negative number */
        case WGL::STENCIL_BACK_VALUE_MASK:
        case WGL::STENCIL_BACK_WRITEMASK:
        case WGL::STENCIL_VALUE_MASK:
        case WGL::STENCIL_WRITEMASK:
            return GL_TRY(GetIntegerv(pname, ints)) ? v8::Number::New(cx, static_cast<uint32_t>(ints[0])) : v8::Null(cx);

        case WGL::DEPTH_CLEAR_VALUE:
        case WGL::LINE_WIDTH:
        case WGL::POLYGON_OFFSET_FACTOR:
        case WGL::POLYGON_OFFSET_UNITS:
        case WGL::SAMPLE_COVERAGE_VALUE:
            return GL_TRY(GetFloatv(pname, floats)) ? v8::Number::New(cx, floats[0]) : v8::Null(cx);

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

            return GL_TRY(GetBooleanv(pname, &value)) ? v8::Boolean::New(cx, value != GL_FALSE) : v8::Null(cx);
        }

        /* What pixelStorei() has that OpenGL doesn't know */
        case WGL::UNPACK_FLIP_Y_WEBGL:
            return v8::Boolean::New(cx, m_UnpackFlipY);
        case WGL::UNPACK_PREMULTIPLY_ALPHA_WEBGL:
            return v8::Boolean::New(cx, m_UnpackPremultiplyAlpha);
        case WGL::UNPACK_COLORSPACE_CONVERSION_WEBGL:
            return v8::Number::New(cx, m_UnpackColorspace);

        /* Lists */
        case WGL::ALIASED_LINE_WIDTH_RANGE:
        case WGL::ALIASED_POINT_SIZE_RANGE:
        case WGL::DEPTH_RANGE:
            return GL_TRY(GetFloatv(pname, floats)) ? ObjectOrNull(NewFloat32Array(cx, floats, 2)) : v8::Null(cx);
        case WGL::BLEND_COLOR:
        case WGL::COLOR_CLEAR_VALUE:
            return GL_TRY(GetFloatv(pname, floats)) ? ObjectOrNull(NewFloat32Array(cx, floats, 4)) : v8::Null(cx);
        case WGL::MAX_VIEWPORT_DIMS:
            return GL_TRY(GetIntegerv(pname, ints)) ? ObjectOrNull(NewInt32Array(cx, ints, 2)) : v8::Null(cx);
        case WGL::SCISSOR_BOX:
        case WGL::VIEWPORT:
            return GL_TRY(GetIntegerv(pname, ints)) ? ObjectOrNull(NewInt32Array(cx, ints, 4)) : v8::Null(cx);
        case WGL::COLOR_WRITEMASK: {
            GLboolean values[4] = {0, 0, 0, 0};

            if (!GL_TRY(GetBooleanv(pname, values))) {
                return v8::Null(cx);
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
            return v8::Local<v8::Value>(JSUtils::NewString(cx, "nidium"));
        case WGL::RENDERER:
            return v8::Local<v8::Value>(JSUtils::NewString(cx, "nidium WebGL"));
        case WGL::VERSION:
        case WGL::SHADING_LANGUAGE_VERSION: {
            const GLubyte *text = nullptr;

            GL_RET(GetString(pname), text);

            const char *name = pname == WGL::VERSION ? (m_Version == 2 ? "WebGL 2.0 (" : "WebGL 1.0 (")
                                                     : (m_Version == 2 ? "WebGL GLSL ES 3.00 (" : "WebGL GLSL ES 1.0 (");
            std::string version = std::string(name) + (text ? reinterpret_cast<const char *>(text) : "") + ")";

            return v8::Local<v8::Value>(JSUtils::NewString(cx, version.c_str()));
        }

        default:
            break;
    }

    /* The parameters of the extensions that are enabled */
    return this->extensionParameter(cx, pname);
}

v8::Local<v8::Value> WebGLContext::extensionParameter(v8::Isolate *cx, GLenum pname)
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
                return GL_TRY(GetIntegerv(pname, &value)) ? v8::Integer::New(cx, value) : v8::Null(cx);
            }
            break;
        case WGL::MAX_TEXTURE_MAX_ANISOTROPY_EXT:
            if (enabled("EXT_texture_filter_anisotropic")) {
                return GL_TRY(GetFloatv(pname, &number)) ? v8::Number::New(cx, number) : v8::Null(cx);
            }
            break;
        case WGL::UNMASKED_VENDOR_WEBGL:
        case WGL::UNMASKED_RENDERER_WEBGL:
            if (enabled("WEBGL_debug_renderer_info")) {
                const GLubyte *text = nullptr;

                GL_RET(GetString(pname == WGL::UNMASKED_VENDOR_WEBGL ? WGL::VENDOR : WGL::RENDERER), text);

                return v8::Local<v8::Value>(JSUtils::NewString(cx, text ? reinterpret_cast<const char *>(text) : ""));
            }
            break;
        case WGL::MAX_COLOR_ATTACHMENTS_WEBGL:
        case WGL::MAX_DRAW_BUFFERS_WEBGL:
            if (enabled("WEBGL_draw_buffers")) {
                return GL_TRY(GetIntegerv(pname, &value)) ? v8::Integer::New(cx, value) : v8::Null(cx);
            }
            break;
        case WGL::CLIP_ORIGIN_EXT:
        case WGL::CLIP_DEPTH_MODE_EXT:
            if (enabled("EXT_clip_control")) {
                return GL_TRY(GetIntegerv(pname, &value)) ? v8::Number::New(cx, static_cast<uint32_t>(value))
                                                          : v8::Null(cx);
            }
            break;
        case WGL::POLYGON_MODE_WEBGL:
            if (enabled("WEBGL_polygon_mode")) {
                return GL_TRY(GetIntegerv(pname, &value)) ? v8::Number::New(cx, static_cast<uint32_t>(value))
                                                          : v8::Null(cx);
            }
            break;
        case WGL::MAX_DUAL_SOURCE_DRAW_BUFFERS_WEBGL:
            if (enabled("WEBGL_blend_func_extended")) {
                return GL_TRY(GetIntegerv(pname, &value)) ? v8::Integer::New(cx, value) : v8::Null(cx);
            }
            break;
        case WGL::POLYGON_OFFSET_CLAMP_EXT:
            if (enabled("EXT_polygon_offset_clamp")) {
                return GL_TRY(GetFloatv(pname, &number)) ? v8::Number::New(cx, number) : v8::Null(cx);
            }
            break;
        case WGL::DEPTH_CLAMP_EXT:
        case WGL::POLYGON_OFFSET_LINE_WEBGL:
            if (enabled(pname == WGL::DEPTH_CLAMP_EXT ? "EXT_depth_clamp" : "WEBGL_polygon_mode")) {
                GLboolean flag = GL_FALSE;

                return GL_TRY(GetBooleanv(pname, &flag)) ? v8::Boolean::New(cx, flag != GL_FALSE) : v8::Null(cx);
            }
            break;
        default:
            if (pname >= WGL::DRAW_BUFFER0_WEBGL && pname <= WGL::DRAW_BUFFER15_WEBGL && enabled("WEBGL_draw_buffers")) {
                return GL_TRY(GetIntegerv(pname, &value)) ? v8::Integer::New(cx, value) : v8::Null(cx);
            }
            break;
    }

    this->generateError(WGL::INVALID_ENUM, "getParameter: not a parameter");

    return v8::Null(cx);
}
// }}}

// {{{ What tells about the objects
v8::Local<v8::Value> WebGLContext::getBufferParameter(v8::Isolate *cx, GLenum target, GLenum pname)
{
    GLint value = 0;

    if (pname != WGL::BUFFER_SIZE && pname != WGL::BUFFER_USAGE) {
        this->generateError(WGL::INVALID_ENUM, "getBufferParameter: not a parameter");
        return v8::Null(cx);
    }

    return GL_TRY(GetBufferParameteriv(target, pname, &value)) ? v8::Integer::New(cx, value) : v8::Null(cx);
}

v8::Local<v8::Value> WebGLContext::getFramebufferAttachmentParameter(v8::Isolate *cx, GLenum target, GLenum attachment,
                                                          GLenum pname)
{
    GLint value = 0;

    if (m_Version == 2) {
        /*
            WebGL 2 says more than OpenGL ES 3 about what is asked of nothing :
            which attachment points a framebuffer has, and what one that has
            nothing tells. What is attached is what the binding knows : an
            object that was deleted is still there.
        */
        if (target != WGL::FRAMEBUFFER && target != WGL::READ_FRAMEBUFFER && target != WGL::DRAW_FRAMEBUFFER) {
            this->generateError(WGL::INVALID_ENUM, "getFramebufferAttachmentParameter: not a target");
            return v8::Null(cx);
        }

        JSWebGLFramebuffer *framebuffer = this->framebufferOf(target);
        GLint colors = 0;

        GL(GetIntegerv(WGL::MAX_COLOR_ATTACHMENTS, &colors));

        bool valid = framebuffer == nullptr
                         ? attachment == WGL::BACK || attachment == WGL::DEPTH || attachment == WGL::STENCIL
                         : attachment == WGL::DEPTH_ATTACHMENT || attachment == WGL::STENCIL_ATTACHMENT
                               || attachment == WGL::DEPTH_STENCIL_ATTACHMENT
                               || (attachment >= WGL::COLOR_ATTACHMENT0
                                   && attachment < WGL::COLOR_ATTACHMENT0 + static_cast<GLenum>(colors));

        if (!valid) {
            this->generateError(WGL::INVALID_ENUM, "getFramebufferAttachmentParameter: not an attachment point");
            return v8::Null(cx);
        }

        if (framebuffer != nullptr) {
            auto attached = [&](GLenum point) -> v8::Local<v8::Object> {
                auto found = framebuffer->m_Attachments.find(point);

                return found == framebuffer->m_Attachments.end() ? v8::Local<v8::Object>() : found->second.get();
            };
            v8::Local<v8::Object> object = attached(attachment == WGL::DEPTH_STENCIL_ATTACHMENT ? WGL::DEPTH_ATTACHMENT : attachment);

            if (attachment == WGL::DEPTH_STENCIL_ATTACHMENT && object != attached(WGL::STENCIL_ATTACHMENT)) {
                this->generateError(WGL::INVALID_OPERATION,
                                    "getFramebufferAttachmentParameter: the depth and the stencil aren't the same");
                return v8::Null(cx);
            }

            if (pname == WGL::FRAMEBUFFER_ATTACHMENT_OBJECT_NAME) {
                return ObjectOrNull(object);
            }

            if (object.IsEmpty()) {
                if (pname == WGL::FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE) {
                    return v8::Integer::New(cx, WGL::NONE);
                }

                this->generateError(WGL::INVALID_OPERATION, "getFramebufferAttachmentParameter: nothing is attached");
                return v8::Null(cx);
            }

            if (attachment == WGL::DEPTH_STENCIL_ATTACHMENT) {
                /* The two are the same object, maybe not the same layer of it : OpenGL would refuse */
                attachment = WGL::DEPTH_ATTACHMENT;

                if (pname == WGL::FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE) {
                    this->generateError(WGL::INVALID_OPERATION,
                                        "getFramebufferAttachmentParameter: two types, the depth and the stencil");
                    return v8::Null(cx);
                }
            }
        }
    }

    if (!GL_TRY(GetFramebufferAttachmentParameteriv(target, attachment, pname, &value))) {
        return v8::Null(cx);
    }

    if (pname == WGL::FRAMEBUFFER_ATTACHMENT_OBJECT_NAME) {
        JSWebGLFramebuffer *framebuffer = this->framebufferOf(target);

        if (framebuffer == nullptr) {
            return v8::Null(cx);
        }

        /* What is attached may be deleted : its name is then nobody's, or somebody else's */
        auto found = framebuffer->m_Attachments.find(attachment);

        return found == framebuffer->m_Attachments.end() ? v8::Null(cx) : ObjectOrNull(found->second);
    }

    return v8::Integer::New(cx, value);
}

v8::Local<v8::Value> WebGLContext::getProgramParameter(v8::Isolate *cx, JSWebGLProgram *program, GLenum pname)
{
    GLint value = 0;

    switch (pname) {
        case WGL::DELETE_STATUS:
        case WGL::LINK_STATUS:
        case WGL::VALIDATE_STATUS:
            return GL_TRY(GetProgramiv(program->id(), pname, &value)) ? v8::Boolean::New(cx, value != 0) : v8::Null(cx);
        case WGL::ATTACHED_SHADERS:
        case WGL::ACTIVE_ATTRIBUTES:
        case WGL::ACTIVE_UNIFORMS:
            return GL_TRY(GetProgramiv(program->id(), pname, &value)) ? v8::Integer::New(cx, value) : v8::Null(cx);
        case WGL::TRANSFORM_FEEDBACK_BUFFER_MODE:
        case WGL::TRANSFORM_FEEDBACK_VARYINGS:
        case WGL::ACTIVE_UNIFORM_BLOCKS:
            if (m_Version == 2) {
                return GL_TRY(GetProgramiv(program->id(), pname, &value)) ? v8::Integer::New(cx, value) : v8::Null(cx);
            }

            this->generateError(WGL::INVALID_ENUM, "getProgramParameter: not a parameter");
            return v8::Null(cx);
        case WGL::COMPLETION_STATUS_KHR:
            if (this->extensionEnabled("KHR_parallel_shader_compile")) {
                return GL_TRY(GetProgramiv(program->id(), pname, &value)) ? v8::Boolean::New(cx, value != 0)
                                                                         : v8::Null(cx);
            }
            [[fallthrough]];
        default:
            this->generateError(WGL::INVALID_ENUM, "getProgramParameter: not a parameter");
            return v8::Null(cx);
    }
}

v8::Local<v8::Value> WebGLContext::getShaderParameter(v8::Isolate *cx, JSWebGLShader *shader, GLenum pname)
{
    GLint value = 0;

    switch (pname) {
        case WGL::COMPLETION_STATUS_KHR:
            if (!this->extensionEnabled("KHR_parallel_shader_compile")) {
                this->generateError(WGL::INVALID_ENUM, "getShaderParameter: not a parameter");
                return v8::Null(cx);
            }
            [[fallthrough]];
        case WGL::DELETE_STATUS:
        case WGL::COMPILE_STATUS:
            return GL_TRY(GetShaderiv(shader->id(), pname, &value)) ? v8::Boolean::New(cx, value != 0) : v8::Null(cx);
        case WGL::SHADER_TYPE:
            return GL_TRY(GetShaderiv(shader->id(), pname, &value)) ? v8::Integer::New(cx, value) : v8::Null(cx);
        default:
            this->generateError(WGL::INVALID_ENUM, "getShaderParameter: not a parameter");
            return v8::Null(cx);
    }
}

v8::Local<v8::Value> WebGLContext::getRenderbufferParameter(v8::Isolate *cx, GLenum target, GLenum pname)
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
        case WGL::RENDERBUFFER_SAMPLES:
            if (m_Version == 2) {
                break;
            }
            [[fallthrough]];
        default:
            /* ANGLE has more of them than WebGL */
            this->generateError(WGL::INVALID_ENUM, "getRenderbufferParameter: not a parameter");
            return v8::Null(cx);
    }

    if (!GL_TRY(GetRenderbufferParameteriv(target, pname, &value))) {
        return v8::Null(cx);
    }

    if (pname == WGL::RENDERBUFFER_INTERNAL_FORMAT && value == static_cast<GLint>(WGL::DEPTH24_STENCIL8)) {
        GLint bound = 0;

        GL(GetIntegerv(WGL::RENDERBUFFER_BINDING, &bound));

        if (m_DepthStencilRenderbuffers.count(bound)) {
            value = WGL::DEPTH_STENCIL;
        }
    }

    return v8::Integer::New(cx, value);
}

/* WebGL 2 keeps the DEPTH_STENCIL of WebGL 1, which isn't a format of a renderbuffer in OpenGL ES 3 */
void WebGLContext::renderbufferStorage(v8::Isolate *cx, GLenum target, GLenum internalformat, GLsizei width,
                                       GLsizei height)
{
    this->renderbufferStorageMultisample(cx, target, -1, internalformat, width, height);
}

void WebGLContext::renderbufferStorageMultisample(v8::Isolate *cx, GLenum target, GLsizei samples,
                                                  GLenum internalformat, GLsizei width, GLsizei height)
{
    bool unsized = m_Version == 2 && internalformat == WGL::DEPTH_STENCIL;
    GLint bound  = 0;

    if (unsized && samples > 0) {
        this->generateError(WGL::INVALID_OPERATION, "renderbufferStorageMultisample: DEPTH_STENCIL has one sample");
        return;
    }

    if (unsized) {
        internalformat = WGL::DEPTH24_STENCIL8;
    }

    if (samples < 0) {
        if (!GL_TRY(RenderbufferStorage(target, internalformat, width, height))) {
            return;
        }
    } else if (!GL_TRY(RenderbufferStorageMultisample(target, samples, internalformat, width, height))) {
        return;
    }

    if (m_Version == 2) {
        GL(GetIntegerv(WGL::RENDERBUFFER_BINDING, &bound));

        if (unsized) {
            m_DepthStencilRenderbuffers.insert(bound);
        } else {
            m_DepthStencilRenderbuffers.erase(bound);
        }
    }
}

bool WebGLContext::capabilityIsValid(GLenum cap)
{
    if (m_Version == 2 && cap == kGL_PRIMITIVE_RESTART_FIXED_INDEX) {
        this->generateError(WGL::INVALID_ENUM, "PRIMITIVE_RESTART_FIXED_INDEX is always enabled in WebGL 2");
        return false;
    }

    return true;
}

bool WebGLContext::textureParameterIsValid(GLenum target, GLenum pname, const char *function)
{
    /* TEXTURE_SWIZZLE_R, G, B, A (and RGBA) : what WebGL 2 left out of OpenGL ES 3 */
    if (m_Version == 2 && pname >= 0x8E42 && pname <= 0x8E46) {
        this->generateError(WGL::INVALID_ENUM, "the components of a texture aren't swizzled in WebGL 2");
        return false;
    }

    return this->textureIsBound(target, function);
}

bool WebGLContext::programIsLinked(JSWebGLProgram *program, const char *function)
{
    GLint linked = 0;

    GL(GetProgramiv(program->id(), WGL::LINK_STATUS, &linked));

    if (!linked) {
        this->generateError(WGL::INVALID_OPERATION, "the program isn't linked");
    }

    return linked != 0;
}

/*
    WebGL 2 : what is taken of a row, after what is skipped, is in the row
    (UNPACK_ROW_LENGTH, or the width), and for a volume the rows of a picture
    are in the picture (UNPACK_IMAGE_HEIGHT). OpenGL reads what follows.
*/
bool WebGLContext::unpackIsValid(GLsizei width, GLsizei height, bool volume, const char *function)
{
    if (m_Version != 2) {
        return true;
    }

    int64_t rowLength   = m_UnpackRowLength > 0 ? m_UnpackRowLength : width;
    int64_t imageHeight = m_UnpackImageHeight > 0 ? m_UnpackImageHeight : height;

    if (static_cast<int64_t>(m_UnpackSkipPixels) + width > rowLength
        || (volume && static_cast<int64_t>(m_UnpackSkipRows) + height > imageHeight)) {
        this->generateError(WGL::INVALID_OPERATION, "more is skipped and taken than a row (or a picture) has");
        return false;
    }

    return true;
}

v8::Local<v8::Value> WebGLContext::getTexParameter(v8::Isolate *cx, GLenum target, GLenum pname)
{
    GLint value    = 0;
    GLfloat number = 0;

    switch (pname) {
        case WGL::TEXTURE_MAG_FILTER:
        case WGL::TEXTURE_MIN_FILTER:
        case WGL::TEXTURE_WRAP_S:
        case WGL::TEXTURE_WRAP_T:
            return GL_TRY(GetTexParameteriv(target, pname, &value)) ? v8::Integer::New(cx, value) : v8::Null(cx);
        case WGL::TEXTURE_MAX_ANISOTROPY_EXT:
            if (this->extensionEnabled("EXT_texture_filter_anisotropic")) {
                return GL_TRY(GetTexParameterfv(target, pname, &number)) ? v8::Number::New(cx, number) : v8::Null(cx);
            }
            break;
        case WGL::TEXTURE_BASE_LEVEL:
        case WGL::TEXTURE_COMPARE_FUNC:
        case WGL::TEXTURE_COMPARE_MODE:
        case WGL::TEXTURE_IMMUTABLE_LEVELS:
        case WGL::TEXTURE_MAX_LEVEL:
        case WGL::TEXTURE_WRAP_R:
            if (m_Version == 2) {
                return GL_TRY(GetTexParameteriv(target, pname, &value)) ? v8::Integer::New(cx, value) : v8::Null(cx);
            }
            break;
        case WGL::DEPTH_STENCIL_TEXTURE_MODE_WEBGL:
            if (this->extensionEnabled("WEBGL_stencil_texturing")) {
                return GL_TRY(GetTexParameteriv(target, pname, &value)) ? v8::Number::New(cx, static_cast<uint32_t>(value))
                                                                        : v8::Null(cx);
            }
            break;
        case WGL::TEXTURE_IMMUTABLE_FORMAT:
            if (m_Version == 2) {
                return GL_TRY(GetTexParameteriv(target, pname, &value)) ? v8::Boolean::New(cx, value != 0)
                                                                        : v8::Null(cx);
            }
            break;
        case WGL::TEXTURE_MAX_LOD:
        case WGL::TEXTURE_MIN_LOD:
            if (m_Version == 2) {
                return GL_TRY(GetTexParameterfv(target, pname, &number)) ? v8::Number::New(cx, number) : v8::Null(cx);
            }
            break;
        default:
            break;
    }

    /* ANGLE has more of them than WebGL */
    this->generateError(WGL::INVALID_ENUM, "getTexParameter: not a parameter");

    return v8::Null(cx);
}

v8::Local<v8::Value> WebGLContext::getVertexAttrib(v8::Isolate *cx, GLuint index, GLenum pname)
{
    GLint value       = 0;
    GLfloat floats[4] = {0, 0, 0, 0};

    switch (pname) {
        case WGL::VERTEX_ATTRIB_ARRAY_BUFFER_BINDING: {
            /* What is kept, not the name OpenGL has : the one of a buffer that was deleted is nobody's */
            WebGLVertexArrayState &state = this->vertexArray();

            return GL_TRY(GetVertexAttribiv(index, pname, &value)) && value != 0 && index < state.attributes.size()
                       ? ObjectOrNull(state.attributes[index])
                       : v8::Null(cx);
        }
        case WGL::VERTEX_ATTRIB_ARRAY_NORMALIZED: {
            WebGLVertexArrayState &state = this->vertexArray();

            return GL_TRY(GetVertexAttribiv(index, pname, &value))
                       ? v8::Boolean::New(cx, index < state.normalized.size() && state.normalized[index])
                       : v8::Null(cx);
        }
        case WGL::VERTEX_ATTRIB_ARRAY_INTEGER:
            if (m_Version != 2) {
                this->generateError(WGL::INVALID_ENUM, "getVertexAttrib: not a parameter");
                return v8::Null(cx);
            }
            [[fallthrough]];
        case WGL::VERTEX_ATTRIB_ARRAY_ENABLED:
            return GL_TRY(GetVertexAttribiv(index, pname, &value)) ? v8::Boolean::New(cx, value != 0) : v8::Null(cx);
        case WGL::CURRENT_VERTEX_ATTRIB: {
            /* An array of what it was given as : OpenGL converts to what is asked */
            GLenum type = index < m_AttribTypes.size() ? m_AttribTypes[index] : WGL::FLOAT;
            GLint ints[4] = {0, 0, 0, 0};

            if (type == WGL::INT) {
                return GL_TRY(GetVertexAttribIiv(index, pname, ints)) ? ObjectOrNull(NewInt32Array(cx, ints, 4))
                                                                      : v8::Null(cx);
            }

            if (type == WGL::UNSIGNED_INT) {
                return GL_TRY(GetVertexAttribIuiv(index, pname, reinterpret_cast<GLuint *>(ints)))
                           ? ObjectOrNull(NewUint32Array(cx, ints, 4))
                           : v8::Null(cx);
            }

            return GL_TRY(GetVertexAttribfv(index, pname, floats)) ? ObjectOrNull(NewFloat32Array(cx, floats, 4))
                                                                   : v8::Null(cx);
        }
        default:
            /* The size, the stride, the type, and what the extensions add (their divisor) */
            return GL_TRY(GetVertexAttribiv(index, pname, &value)) ? v8::Integer::New(cx, value) : v8::Null(cx);
    }
}

int64_t WebGLContext::getVertexAttribOffset(v8::Isolate *cx, GLuint index, GLenum pname)
{
    void *pointer = nullptr;

    GL(GetVertexAttribPointerv(index, pname, &pointer));

    return static_cast<int64_t>(reinterpret_cast<intptr_t>(pointer));
}

v8::Local<v8::Object> WebGLContext::getShaderPrecisionFormat(v8::Isolate *cx, GLenum shadertype, GLenum precisiontype)
{
    GLint range[2] = {0, 0}, precision = 0;

    if (!GL_TRY(GetShaderPrecisionFormat(shadertype, precisiontype, range, &precision))) {
        return {};
    }

    v8::Local<v8::Object> format = JSWebGLShaderPrecisionFormat::CreateObject(cx);

    if (format.IsEmpty() || !DefineNumber(cx, format, "rangeMin", range[0]) || !DefineNumber(cx, format, "rangeMax", range[1])
        || !DefineNumber(cx, format, "precision", precision)) {
        return {};
    }

    return format;
}

v8::Local<v8::Object> WebGLContext::getActiveAttrib(v8::Isolate *cx, JSWebGLProgram *program, GLuint index)
{
    GLint longest = 0, size = 0;
    GLsizei length = 0;
    GLenum type    = 0;

    GL(GetProgramiv(program->id(), kGL_ACTIVE_ATTRIBUTE_MAX_LENGTH, &longest));

    std::vector<char> name(std::max(longest, 1) + 1);

    if (!GL_TRY(GetActiveAttrib(program->id(), index, name.size(), &length, &size, &type, name.data()))) {
        return {};
    }

    return NewActiveInfo(cx, name.data(), size, type);
}

v8::Local<v8::Object> WebGLContext::getActiveUniform(v8::Isolate *cx, JSWebGLProgram *program, GLuint index)
{
    GLint longest = 0, size = 0;
    GLsizei length = 0;
    GLenum type    = 0;

    GL(GetProgramiv(program->id(), kGL_ACTIVE_UNIFORM_MAX_LENGTH, &longest));

    std::vector<char> name(std::max(longest, 1) + 1);

    if (!GL_TRY(GetActiveUniform(program->id(), index, name.size(), &length, &size, &type, name.data()))) {
        return {};
    }

    return NewActiveInfo(cx, name.data(), size, type);
}

v8::Local<v8::Object> WebGLContext::getAttachedShaders(v8::Isolate *cx, JSWebGLProgram *program)
{
    std::vector<v8::Local<v8::Value>> shaders;

    for (auto &shader : program->m_Shaders) {
        if (shader) {
            shaders.push_back(shader.get(cx));
        }
    }

    return JSUtils::NewArray(cx, shaders);
}

v8::Local<v8::String> WebGLContext::getProgramInfoLog(v8::Isolate *cx, JSWebGLProgram *program)
{
    GLint length = 0;
    GLsizei written = 0;

    GL(GetProgramiv(program->id(), kGL_INFO_LOG_LENGTH, &length));

    std::vector<char> log(std::max(length, 1) + 1);

    GL(GetProgramInfoLog(program->id(), log.size(), &written, log.data()));

    return JSUtils::NewString(cx, log.data(), written);
}

v8::Local<v8::String> WebGLContext::getShaderInfoLog(v8::Isolate *cx, JSWebGLShader *shader)
{
    GLint length = 0;
    GLsizei written = 0;

    GL(GetShaderiv(shader->id(), kGL_INFO_LOG_LENGTH, &length));

    std::vector<char> log(std::max(length, 1) + 1);

    GL(GetShaderInfoLog(shader->id(), log.size(), &written, log.data()));

    return JSUtils::NewString(cx, log.data(), written);
}

v8::Local<v8::String> WebGLContext::getShaderSource(v8::Isolate *cx, JSWebGLShader *shader)
{
    return shader->m_Source ? shader->m_Source.get() : v8::String::Empty(cx);
}

void WebGLContext::shaderSource(v8::Isolate *cx, JSWebGLShader *shader, v8::Local<v8::String> source)
{
    JSAutoByteString chars(cx, source);

    if (!chars) {
        return;
    }

    const char *text = chars.ptr();
    GLint length     = strlen(text);

    /* ANGLE refuses what WebGL does (the characters that aren't of GLSL, out of the comments) */
    if (GL_TRY(ShaderSource(shader->id(), 1, &text, &length))) {
        shader->m_Source = source;
    }
}

v8::Local<v8::String> WebGLContext::getTranslatedShaderSource(v8::Isolate *cx, JSWebGLShader *shader)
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
v8::Local<v8::Object> WebGLContext::getUniformLocation(v8::Isolate *cx, JSWebGLProgram *program, v8::Local<v8::String> name)
{
    JSAutoByteString chars(cx, name);
    GLint location        = -1;

    if (!chars) {
        return {};
    }

    if (!GL_TRY(GetUniformLocation(program->id(), chars.ptr())) || !this->useANGLE()) {
        return {};
    }

    location = GL_GetUniformLocation(program->id(), chars.ptr());

    if (location < 0) {
        return {};
    }

    JSWebGLUniformLocation *native = new JSWebGLUniformLocation(program, location, chars.ptr());
    v8::Local<v8::Object> object   = JSWebGLUniformLocation::CreateObject(cx, native);

    if (!object.IsEmpty()) {
        /* Once it's traced */
        native->m_Program = program->jsObject();
    }

    return object;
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

v8::Local<v8::Value> WebGLContext::getUniform(v8::Isolate *cx, JSWebGLProgram *program, JSWebGLUniformLocation *location)
{
    GLfloat floats[16];
    GLint ints[4] = {0, 0, 0, 0};
    int count     = 0;
    enum { kFloat, kInt, kBool, kUnsigned } kind = kFloat;

    if (location->program() != program || location->m_Links != program->m_Links) {
        this->generateError(WGL::INVALID_OPERATION, "getUniform: the location isn't one of this program");
        return v8::Null(cx);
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
        /* WebGL 2 */
        case WGL::FLOAT_MAT2x3:
        case WGL::FLOAT_MAT3x2: count = 6; break;
        case WGL::FLOAT_MAT2x4:
        case WGL::FLOAT_MAT4x2: count = 8; break;
        case WGL::FLOAT_MAT3x4:
        case WGL::FLOAT_MAT4x3: count = 12; break;
        case WGL::UNSIGNED_INT: kind = kUnsigned; count = 1; break;
        case WGL::UNSIGNED_INT_VEC2: kind = kUnsigned; count = 2; break;
        case WGL::UNSIGNED_INT_VEC3: kind = kUnsigned; count = 3; break;
        case WGL::UNSIGNED_INT_VEC4: kind = kUnsigned; count = 4; break;
        case WGL::SAMPLER_3D:
        case WGL::SAMPLER_2D_SHADOW:
        case WGL::SAMPLER_2D_ARRAY:
        case WGL::SAMPLER_2D_ARRAY_SHADOW:
        case WGL::SAMPLER_CUBE_SHADOW:
        case WGL::INT_SAMPLER_2D:
        case WGL::INT_SAMPLER_3D:
        case WGL::INT_SAMPLER_CUBE:
        case WGL::INT_SAMPLER_2D_ARRAY:
        case WGL::UNSIGNED_INT_SAMPLER_2D:
        case WGL::UNSIGNED_INT_SAMPLER_3D:
        case WGL::UNSIGNED_INT_SAMPLER_CUBE:
        case WGL::UNSIGNED_INT_SAMPLER_2D_ARRAY: kind = kInt; count = 1; break;
        default:
            this->generateError(WGL::INVALID_OPERATION, "getUniform: the uniform isn't found");
            return v8::Null(cx);
    }

    if (kind == kUnsigned) {
        if (!GL_TRY(GetUniformuiv(program->id(), location->location(), reinterpret_cast<GLuint *>(ints)))) {
            return v8::Null(cx);
        }

        return count == 1 ? v8::Number::New(cx, static_cast<uint32_t>(ints[0])) : ObjectOrNull(NewUint32Array(cx, ints, count));
    }

    if (kind == kFloat) {
        if (!GL_TRY(GetUniformfv(program->id(), location->location(), floats))) {
            return v8::Null(cx);
        }

        return count == 1 ? v8::Number::New(cx, floats[0]) : ObjectOrNull(NewFloat32Array(cx, floats, count));
    }

    if (!GL_TRY(GetUniformiv(program->id(), location->location(), ints))) {
        return v8::Null(cx);
    }

    if (kind == kInt) {
        return count == 1 ? v8::Integer::New(cx, ints[0]) : ObjectOrNull(NewInt32Array(cx, ints, count));
    }

    return count == 1 ? v8::Boolean::New(cx, ints[0] != 0) : ObjectOrNull(NewBooleanArray(cx, ints, count));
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
        this->attribValueIs(index, WGL::FLOAT);
    }
}

#define UNIFORM_LIST(SUFFIX, TYPE, COMPONENTS)                                                                    \
    void WebGLContext::uniform##SUFFIX(v8::Isolate *cx, JSWebGLUniformLocation *location, const WebGL::List<TYPE> &v) \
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

void WebGLContext::uniformMatrix2fv(v8::Isolate *cx, JSWebGLUniformLocation *location, bool transpose,
                                    const WebGL::List<float> &value)
{
    this->uniformMatrix(location, transpose, value, 2, "uniformMatrix2fv", GL_UniformMatrix2fv);
}

void WebGLContext::uniformMatrix3fv(v8::Isolate *cx, JSWebGLUniformLocation *location, bool transpose,
                                    const WebGL::List<float> &value)
{
    this->uniformMatrix(location, transpose, value, 3, "uniformMatrix3fv", GL_UniformMatrix3fv);
}

void WebGLContext::uniformMatrix4fv(v8::Isolate *cx, JSWebGLUniformLocation *location, bool transpose,
                                    const WebGL::List<float> &value)
{
    this->uniformMatrix(location, transpose, value, 4, "uniformMatrix4fv", GL_UniformMatrix4fv);
}

void WebGLContext::vertexAttrib1fv(v8::Isolate *cx, GLuint index, const WebGL::List<float> &values)
{
    this->vertexAttribValues(index, values, 1, "vertexAttrib1fv", GL_VertexAttrib1fv);
}

void WebGLContext::vertexAttrib2fv(v8::Isolate *cx, GLuint index, const WebGL::List<float> &values)
{
    this->vertexAttribValues(index, values, 2, "vertexAttrib2fv", GL_VertexAttrib2fv);
}

void WebGLContext::vertexAttrib3fv(v8::Isolate *cx, GLuint index, const WebGL::List<float> &values)
{
    this->vertexAttribValues(index, values, 3, "vertexAttrib3fv", GL_VertexAttrib3fv);
}

void WebGLContext::vertexAttrib4fv(v8::Isolate *cx, GLuint index, const WebGL::List<float> &values)
{
    this->vertexAttribValues(index, values, 4, "vertexAttrib4fv", GL_VertexAttrib4fv);
}
// }}}

// {{{ Buffers
void WebGLContext::bufferData(v8::Isolate *cx, GLenum target, int64_t size, GLenum usage)
{
    if (size < 0) {
        this->generateError(WGL::INVALID_VALUE, "bufferData: a negative size");
        return;
    }

    /* Filled with zeros (EGL_ROBUST_RESOURCE_INITIALIZATION_ANGLE) */
    GL(BufferData(target, static_cast<GLsizeiptr>(size), nullptr, usage));
}

void WebGLContext::bufferData(v8::Isolate *cx, GLenum target, WebGL::Bytes &data, GLenum usage)
{
    if (data.isNull()) {
        this->generateError(WGL::INVALID_VALUE, "bufferData: no data");
        return;
    }

    GL(BufferData(target, data.length(), data.data(), usage));
}

void WebGLContext::bufferSubData(v8::Isolate *cx, GLenum target, int64_t offset, WebGL::Bytes &data)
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
        case WGL::RED:
        case WGL::RED_INTEGER:
        case WGL::DEPTH_COMPONENT:
            return 1;
        case WGL::LUMINANCE_ALPHA:
        case WGL::RG:
        case WGL::RG_INTEGER:
            return 2;
        case WGL::RGB:
        case WGL::RGB_INTEGER:
        case WGL::SRGB_EXT:
            return 3;
        case WGL::RGBA:
        case WGL::RGBA_INTEGER:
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
        case WGL::BYTE:
            return components;
        case WGL::UNSIGNED_SHORT_5_6_5:
        case WGL::UNSIGNED_SHORT_4_4_4_4:
        case WGL::UNSIGNED_SHORT_5_5_5_1:
            return 2;
        case WGL::UNSIGNED_INT_2_10_10_10_REV:
        case WGL::UNSIGNED_INT_10F_11F_11F_REV:
        case WGL::UNSIGNED_INT_5_9_9_9_REV:
        case WGL::UNSIGNED_INT_24_8:
            return 4;
        case WGL::FLOAT:
        case WGL::INT:
        case WGL::UNSIGNED_INT:
            return components * 4;
        case kGL_HALF_FLOAT_OES:
        case WGL::HALF_FLOAT:
        case WGL::SHORT:
        case WGL::UNSIGNED_SHORT:
            return components * 2;
        default:
            return 0;
    }
}

/* The typed array a type of pixels is given (and read) with */
static bool ArrayMatchesType(WebGL::Scalar::Type array, GLenum type)
{
    switch (type) {
        case WGL::UNSIGNED_BYTE:
            return array == WebGL::Scalar::Uint8 || array == WebGL::Scalar::Uint8Clamped;
        case WGL::UNSIGNED_SHORT_5_6_5:
        case WGL::UNSIGNED_SHORT_4_4_4_4:
        case WGL::UNSIGNED_SHORT_5_5_5_1:
        case WGL::UNSIGNED_SHORT:
        case kGL_HALF_FLOAT_OES:
        case WGL::HALF_FLOAT:
            return array == WebGL::Scalar::Uint16;
        case WGL::UNSIGNED_INT:
        case WGL::UNSIGNED_INT_24_8_WEBGL:
        case WGL::UNSIGNED_INT_2_10_10_10_REV:
        case WGL::UNSIGNED_INT_10F_11F_11F_REV:
        case WGL::UNSIGNED_INT_5_9_9_9_REV:
            return array == WebGL::Scalar::Uint32;
        case WGL::FLOAT:
            return array == WebGL::Scalar::Float32;
        /* WebGL 2 */
        case WGL::BYTE:
            return array == WebGL::Scalar::Int8;
        case WGL::SHORT:
            return array == WebGL::Scalar::Int16;
        case WGL::INT:
            return array == WebGL::Scalar::Int32;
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
            case WGL::LUMINANCE:
            case WGL::RED:
            case WGL::RED_INTEGER: values[0] = r; break;
            case WGL::LUMINANCE_ALPHA: values[0] = r; values[1] = a; break;
            case WGL::RG:
            case WGL::RG_INTEGER: values[0] = r; values[1] = g; break;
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
            case WGL::HALF_FLOAT:
                for (int i = 0; i < components; i++) {
                    uint16_t value = FloatToHalf(values[i] / 255.f);

                    memcpy(out, &value, 2);
                    out += 2;
                }
                break;
            case WGL::UNSIGNED_INT_2_10_10_10_REV: {
                uint32_t packed = (r * 1023u + 127) / 255 | ((g * 1023u + 127) / 255) << 10
                                  | ((b * 1023u + 127) / 255) << 20 | static_cast<uint32_t>(a >> 6) << 30;

                memcpy(out, &packed, 4);
                out += 4;
                break;
            }
            case WGL::UNSIGNED_INT_10F_11F_11F_REV: {
                /* Floats without sign, of 11 and 10 bits : a half float has their 5 bits of exponent */
                uint32_t packed = static_cast<uint32_t>((FloatToHalf(r / 255.f) + 8) >> 4)
                                  | static_cast<uint32_t>((FloatToHalf(g / 255.f) + 8) >> 4) << 11
                                  | static_cast<uint32_t>((FloatToHalf(b / 255.f) + 16) >> 5) << 22;

                memcpy(out, &packed, 4);
                out += 4;
                break;
            }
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

    return Graphics::ReadGPUPixels(Graphics::SkiaContext::GetGrContext(), image, info, out->data(), rowBytes, 0, 0);
}

/*
    A picture : an Image of nidium, a canvas (2D, WebGL), or pixels as an
    ImageData has them ({ data, width, height }). The elements of the DOM give
    one of these (html.js). False with an exception for what isn't a picture,
    with an error of WebGL for one that has no pixels yet.
*/
bool WebGLContext::readSource(v8::Isolate *cx, v8::Local<v8::Value> source, Pixels *pixels, const char *function)
{
    if (!source->IsObject()) {
        return WebGL::NotA(cx, "source", "picture (an Image, a canvas, an ImageData)");
    }

    v8::Local<v8::Object> obj = source.As<v8::Object>();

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
            sk_sp<SkImage> image     = surface ? Graphics::ImageOfSurface(surface.get()) : nullptr;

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
    v8::Local<v8::Value> data, value;
    uint32_t width = 0, height = 0;

    if (!JSUtils::GetProperty(cx, obj, "data", &data)) {
        return false;
    }

    if (!data->IsObject() || !data.As<v8::Object>()->IsTypedArray()) {
        return WebGL::NotA(cx, "source", "picture (an Image, a canvas, an ImageData)");
    }

    if (!JSUtils::GetProperty(cx, obj, "width", &value) || !JSUtils::ToUint32(cx, value, &width)
        || !JSUtils::GetProperty(cx, obj, "height", &value) || !JSUtils::ToUint32(cx, value, &height)) {
        return false;
    }

    v8::Local<v8::Object> array = data.As<v8::Object>();
    size_t length = static_cast<size_t>(width) * height * 4;

    if (array.As<v8::ArrayBufferView>()->ByteLength() < length) {
        this->generateError(WGL::INVALID_OPERATION, "the data is shorter than its size says");
        return false;
    }

    pixels->width  = width;
    pixels->height = height;
    pixels->rgba.resize(length);

    {
        if (length > 0) {
            memcpy(pixels->rgba.data(), static_cast<uint8_t *>(JSUtils::ViewData(array)), length);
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
                                 const char *function, uint64_t srcOffset, bool *tight)
{
    *out    = data.data();
    *length = data.length();

    if (tight) {
        *tight = false;
    }

    if (data.isNull()) {
        return true;
    }

    if (data.type() != WebGL::Scalar::MaxTypedArrayViewType && !ArrayMatchesType(data.type(), type)) {
        this->generateError(WGL::INVALID_OPERATION, "the array isn't the one of the type of the pixels");
        return false;
    }

    if (type == WGL::FLOAT_32_UNSIGNED_INT_24_8_REV) {
        /* No array is two things : a texture of this type is made empty (readPixels() lets OpenGL refuse the type) */
        this->generateError(WGL::INVALID_OPERATION, "no array has pixels of FLOAT_32_UNSIGNED_INT_24_8_REV");
        return false;
    }

    if (srcOffset > 0) {
        /* WebGL 2 : counted in the elements of the array */
        uint64_t skipped = srcOffset * data.elementSize();

        if (skipped > *length) {
            this->generateError(WGL::INVALID_OPERATION, "the offset is after the end of the array");
            return false;
        }

        *out += skipped;
        *length -= skipped;
    }

    int bytes = BytesPerPixel(format, type);

    if ((!m_UnpackFlipY && !m_UnpackPremultiplyAlpha) || bytes == 0 || width <= 0 || height <= 0) {
        return true;
    }

    /* The rows as OpenGL would read them (WebGL 2 : rows longer than what is taken, with a part skipped) */
    size_t rowBytes = static_cast<size_t>(width) * bytes;
    size_t stride   = (rowBytes + m_UnpackAlignment - 1) / m_UnpackAlignment * m_UnpackAlignment;
    size_t given    = static_cast<size_t>(m_UnpackRowLength > 0 ? m_UnpackRowLength : width) * bytes;
    size_t from     = (given + m_UnpackAlignment - 1) / m_UnpackAlignment * m_UnpackAlignment;
    size_t skipped  = static_cast<size_t>(m_UnpackSkipRows) * from + static_cast<size_t>(m_UnpackSkipPixels) * bytes;

    if (*length < skipped + from * (height - 1) + rowBytes) {
        /* Too short : OpenGL says so */
        return true;
    }

    copy->resize(stride * height);

    for (GLsizei row = 0; row < height; row++) {
        GLsizei source = m_UnpackFlipY ? height - 1 - row : row;

        memcpy(copy->data() + row * stride, *out + skipped + source * from, rowBytes);
    }

    /* What is given now is these rows alone */
    if (tight) {
        *tight = true;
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

void WebGLContext::texImage2D(v8::Isolate *cx, GLenum target, GLint level, GLint internalformat, GLsizei width,
                              GLsizei height, GLint border, GLenum format, GLenum type, WebGL::Bytes &pixels)
{
    std::vector<uint8_t> copy;
    const uint8_t *data = nullptr;
    size_t length       = 0;

    if (m_Version == 2) {
        this->texImageData(target, level, internalformat, width, height, 1, border, format, type, pixels, 0, false, 0,
                           0, 0, "texImage2D");
        return;
    }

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
    /* WebGL 2 has the sized formats, and its float textures are drawn in with EXT_color_buffer_float */
    if (m_Version == 2) {
        return true;
    }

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

void WebGLContext::texImage2D(v8::Isolate *cx, GLenum target, GLint level, GLint internalformat, GLenum format,
                              GLenum type, v8::Local<v8::Value> source)
{
    Pixels pixels;

    if (m_Version == 2) {
        /* The whole picture */
        this->texImageSource(cx, target, level, internalformat, -1, -1, 1, 0, format, type, source, false, 0, 0, 0,
                             "texImage2D");
        return;
    }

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

void WebGLContext::texSubImage2D(v8::Isolate *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                 GLsizei width, GLsizei height, GLenum format, GLenum type, WebGL::Bytes &pixels)
{
    std::vector<uint8_t> copy;
    const uint8_t *data = nullptr;
    size_t length       = 0;

    if (m_Version == 2) {
        this->texImageData(target, level, 0, width, height, 1, 0, format, type, pixels, 0, true, xoffset, yoffset, 0,
                           "texSubImage2D");
        return;
    }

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

void WebGLContext::texSubImage2D(v8::Isolate *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                 GLenum format, GLenum type, v8::Local<v8::Value> source)
{
    Pixels pixels;

    if (m_Version == 2) {
        this->texImageSource(cx, target, level, 0, -1, -1, 1, 0, format, type, source, true, xoffset, yoffset, 0,
                             "texSubImage2D");
        return;
    }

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

void WebGLContext::compressedTexImage2D(v8::Isolate *cx, GLenum target, GLint level, GLenum internalformat,
                                        GLsizei width, GLsizei height, GLint border, WebGL::Bytes &data)
{
    /* OpenGL checks that the data has the size of an image of this format */
    GL(CompressedTexImage2D(target, level, internalformat, width, height, border, data.length(), data.data()));
}

void WebGLContext::compressedTexSubImage2D(v8::Isolate *cx, GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                           GLsizei width, GLsizei height, GLenum format, WebGL::Bytes &data)
{
    GL(CompressedTexSubImage2D(target, level, xoffset, yoffset, width, height, format, data.length(), data.data()));
}

void WebGLContext::readPixels(v8::Isolate *cx, GLint x, GLint y, GLsizei width, GLsizei height, GLenum format,
                              GLenum type, WebGL::Bytes &pixels)
{
    this->readPixels(cx, x, y, width, height, format, type, pixels, 0);
}

void WebGLContext::readPixels(v8::Isolate *cx, GLint x, GLint y, GLsizei width, GLsizei height, GLenum format,
                              GLenum type, WebGL::Bytes &pixels, uint64_t dstOffset)
{
    GLsizei length = 0, columns = 0, rows = 0;
    uint8_t *data = nullptr;
    size_t bytes  = 0;

    if (!this->pixelBufferIs(WGL::PIXEL_PACK_BUFFER, false, "readPixels")) {
        return;
    }

    if (pixels.isNull()) {
        this->generateError(WGL::INVALID_VALUE, "readPixels: no array to read in");
        return;
    }

    if (pixels.type() == WebGL::Scalar::MaxTypedArrayViewType || !ArrayMatchesType(pixels.type(), type)) {
        this->generateError(WGL::INVALID_OPERATION, "readPixels: the array isn't the one of the type of the pixels");
        return;
    }

    if (!this->viewRange(pixels, dstOffset, 0, &data, &bytes, "readPixels") || !this->packIsValid(width)) {
        return;
    }

    /* Checks that the array is long enough ; what is out of the framebuffer is left as it is */
    GL(ReadPixelsRobustANGLE(x, y, width, height, format, type, bytes, &length, &columns, &rows, data));
}

/* WebGL 2 : in the buffer that is bound to PIXEL_PACK_BUFFER */
void WebGLContext::readPixels(v8::Isolate *cx, GLint x, GLint y, GLsizei width, GLsizei height, GLenum format,
                              GLenum type, int64_t offset)
{
    if (!this->pixelBufferIs(WGL::PIXEL_PACK_BUFFER, true, "readPixels") || !this->packIsValid(width)) {
        return;
    }

    GL(ReadPixels(x, y, width, height, format, type, reinterpret_cast<void *>(static_cast<intptr_t>(offset))));
}
// }}}

// {{{ Pixels, WebGL 2
/*
    A method takes its pixels from an array, or from the buffer that is bound
    (PIXEL_UNPACK_BUFFER, PIXEL_PACK_BUFFER to read) : OpenGL has one function
    for both, and what it's given is a pointer or an offset. WebGL has a method
    for each, and using one for the other is an error.
*/
bool WebGLContext::pixelBufferIs(GLenum target, bool bound, const char *function)
{
    if (m_Version != 2 || (m_Buffers.find(target) != m_Buffers.end()) == bound) {
        return true;
    }

    this->generateError(WGL::INVALID_OPERATION,
                        bound ? "no buffer is bound for the pixels" : "a buffer is bound for the pixels");

    return false;
}

bool WebGLContext::viewRange(WebGL::Bytes &view, uint64_t offset, uint64_t length, uint8_t **data, size_t *bytes,
                             const char *function)
{
    size_t size      = view.elementSize();
    uint64_t total   = view.length() / size;
    uint64_t wanted  = length;

    if (offset > total || length > total - offset) {
        this->generateError(WGL::INVALID_VALUE, "the range isn't in the array");
        return false;
    }

    if (wanted == 0) {
        wanted = total - offset;
    }

    *data  = view.data() + offset * size;
    *bytes = wanted * size;

    return true;
}

bool WebGLContext::packIsValid(GLsizei width)
{
    if (m_Version == 2 && static_cast<int64_t>(m_PackSkipPixels) + width > (m_PackRowLength > 0 ? m_PackRowLength : width)) {
        this->generateError(WGL::INVALID_OPERATION, "readPixels: more is skipped and read than a row has");
        return false;
    }

    return true;
}

/* What was converted here is rows of pixels and nothing else */
void WebGLContext::resetUnpack()
{
    GL(PixelStorei(WGL::UNPACK_ALIGNMENT, 1));

    if (m_Version == 2) {
        GL(PixelStorei(WGL::UNPACK_ROW_LENGTH, 0));
        GL(PixelStorei(WGL::UNPACK_SKIP_ROWS, 0));
        GL(PixelStorei(WGL::UNPACK_SKIP_PIXELS, 0));
        GL(PixelStorei(WGL::UNPACK_IMAGE_HEIGHT, 0));
        GL(PixelStorei(WGL::UNPACK_SKIP_IMAGES, 0));
    }
}

void WebGLContext::restoreUnpack()
{
    GL(PixelStorei(WGL::UNPACK_ALIGNMENT, m_UnpackAlignment));

    if (m_Version == 2) {
        GL(PixelStorei(WGL::UNPACK_ROW_LENGTH, m_UnpackRowLength));
        GL(PixelStorei(WGL::UNPACK_SKIP_ROWS, m_UnpackSkipRows));
        GL(PixelStorei(WGL::UNPACK_SKIP_PIXELS, m_UnpackSkipPixels));
        GL(PixelStorei(WGL::UNPACK_IMAGE_HEIGHT, m_UnpackImageHeight));
        GL(PixelStorei(WGL::UNPACK_SKIP_IMAGES, m_UnpackSkipImages));
    }
}

/*
    The pixels of a picture for a method of WebGL 2. With a size, a part of
    it is taken : |width| by |height| from where UNPACK_SKIP_PIXELS and
    UNPACK_SKIP_ROWS say, and for a 3D texture |depth| of them, one under the
    other (every UNPACK_IMAGE_HEIGHT rows, or their height), after
    UNPACK_SKIP_IMAGES of them. Without (a negative width) it's the picture.
*/
bool WebGLContext::sourcePixels(v8::Isolate *cx, v8::Local<v8::Value> source, GLsizei width, GLsizei height, GLsizei depth,
                                GLenum format, GLenum type, Pixels *pixels, const char *function)
{
    if (!this->readSource(cx, source, pixels, function)) {
        return false;
    }

    int64_t left = 0, top = 0, step = 0, first = 0;

    if (width < 0) {
        width  = pixels->width;
        height = pixels->height;
        depth  = 1;
    } else {
        left  = m_UnpackSkipPixels;
        top   = m_UnpackSkipRows;
        step  = m_UnpackImageHeight > 0 ? m_UnpackImageHeight : height;
        first = m_UnpackSkipImages;
    }

    if (height < 0 || depth < 0) {
        this->generateError(WGL::INVALID_VALUE, "a negative size");
        return false;
    }

    if (left + width > pixels->width
        || (depth > 0 && top + (first + depth - 1) * step + height > pixels->height)) {
        this->generateError(WGL::INVALID_OPERATION, "the part to take isn't in the picture");
        return false;
    }

    int bytes       = BytesPerPixel(format, type);
    bool packed     = bytes != 0;
    size_t rowBytes = static_cast<size_t>(width) * (packed ? bytes : 4);

    /* What isn't something a picture is given as is given as it is : OpenGL says which error it is */
    pixels->converted.resize(rowBytes * height * depth);

    for (GLsizei image = 0; image < depth; image++) {
        for (GLsizei row = 0; row < height; row++) {
            int64_t from = top + (first + image) * step + row;

            /* The picture is turned over, then the part is taken */
            if (m_UnpackFlipY) {
                from = pixels->height - 1 - from;
            }

            const uint8_t *in = &pixels->rgba[(static_cast<size_t>(from) * pixels->width + left) * 4];
            uint8_t *out      = &pixels->converted[(static_cast<size_t>(image) * height + row) * rowBytes];

            if (!packed) {
                memcpy(out, in, rowBytes);
            } else if (!PackRow(in, out, width, format, type)) {
                packed   = false;
                rowBytes = static_cast<size_t>(width) * 4;
                pixels->converted.assign(rowBytes * height * depth, 0);
                image = -1;
                break;
            }
        }
    }

    pixels->width  = width;
    pixels->height = height;

    return true;
}

void WebGLContext::texImageSource(v8::Isolate *cx, GLenum target, GLint level, GLint internalformat, GLsizei width,
                                  GLsizei height, GLsizei depth, GLint border, GLenum format, GLenum type,
                                  v8::Local<v8::Value> source, bool sub, GLint xoffset, GLint yoffset, GLint zoffset,
                                  const char *function)
{
    Pixels pixels;
    bool volume  = strstr(function, "3D") != nullptr;
    bool integer = format == WGL::RED_INTEGER || format == WGL::RG_INTEGER || format == WGL::RGB_INTEGER
                   || format == WGL::RGBA_INTEGER;

    if (!this->pixelBufferIs(WGL::PIXEL_UNPACK_BUFFER, false, function)) {
        return;
    }

    if (integer && type != WGL::UNSIGNED_BYTE) {
        /* The bytes of a picture are the only integers it has */
        this->generateError(WGL::INVALID_ENUM, "a picture gives integers as UNSIGNED_BYTE only");
        return;
    }

    if (!this->sourcePixels(cx, source, width, height, volume ? depth : 1, format, type, &pixels, function)) {
        return;
    }

    const uint8_t *data = pixels.converted.data();
    size_t length       = pixels.converted.size();

    this->resetUnpack();

    if (volume && sub) {
        GL(TexSubImage3DRobustANGLE(target, level, xoffset, yoffset, zoffset, pixels.width, pixels.height, depth,
                                    format, type, length, data));
    } else if (volume) {
        GL(TexImage3DRobustANGLE(target, level, internalformat, pixels.width, pixels.height, depth, border, format,
                                 type, length, data));
    } else if (sub) {
        GL(TexSubImage2DRobustANGLE(target, level, xoffset, yoffset, pixels.width, pixels.height, format, type,
                                    length, data));
    } else {
        GL(TexImage2DRobustANGLE(target, level, internalformat, pixels.width, pixels.height, border, format, type,
                                 length, data));
    }

    this->restoreUnpack();
}

/* The pixels of an array, for a method of WebGL 2 : from |srcOffset|, counted in its elements */
void WebGLContext::texImageData(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height,
                                GLsizei depth, GLint border, GLenum format, GLenum type, WebGL::Bytes &data,
                                uint64_t srcOffset, bool sub, GLint xoffset, GLint yoffset, GLint zoffset,
                                const char *function)
{
    std::vector<uint8_t> copy;
    const uint8_t *pixels = nullptr;
    size_t length         = 0;
    bool tight            = false;
    bool volume           = strstr(function, "3D") != nullptr;

    if (!this->pixelBufferIs(WGL::PIXEL_UNPACK_BUFFER, false, function)) {
        return;
    }

    if (sub && data.isNull()) {
        this->generateError(WGL::INVALID_VALUE, "no pixels");
        return;
    }

    if (!data.isNull() && !this->unpackIsValid(width, height, volume, function)) {
        return;
    }

    if (volume && !data.isNull() && (m_UnpackFlipY || m_UnpackPremultiplyAlpha)) {
        /* What WebGL does to the rows of a picture, it doesn't do to the ones of a volume */
        this->generateError(WGL::INVALID_OPERATION, "UNPACK_FLIP_Y_WEBGL and UNPACK_PREMULTIPLY_ALPHA_WEBGL are for 2D");
        return;
    }

    if (!this->preparePixels(data, width, height, format, type, &copy, &pixels, &length, function, srcOffset,
                             &tight)) {
        return;
    }

    if (tight) {
        /* The rows that were copied are given without what the application asked to skip */
        GL(PixelStorei(WGL::UNPACK_ROW_LENGTH, 0));
        GL(PixelStorei(WGL::UNPACK_SKIP_ROWS, 0));
        GL(PixelStorei(WGL::UNPACK_SKIP_PIXELS, 0));
    }

    /* The Robust functions check that the data is long enough. Without data a texture is filled with zeros */
    if (volume && sub) {
        GL(TexSubImage3DRobustANGLE(target, level, xoffset, yoffset, zoffset, width, height, depth, format, type,
                                    length, pixels));
    } else if (volume) {
        GL(TexImage3DRobustANGLE(target, level, internalformat, width, height, depth, border, format, type, length,
                                 pixels));
    } else if (sub) {
        GL(TexSubImage2DRobustANGLE(target, level, xoffset, yoffset, width, height, format, type, length, pixels));
    } else {
        GL(TexImage2DRobustANGLE(target, level, internalformat, width, height, border, format, type, length, pixels));
    }

    if (tight) {
        GL(PixelStorei(WGL::UNPACK_ROW_LENGTH, m_UnpackRowLength));
        GL(PixelStorei(WGL::UNPACK_SKIP_ROWS, m_UnpackSkipRows));
        GL(PixelStorei(WGL::UNPACK_SKIP_PIXELS, m_UnpackSkipPixels));
    }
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

        for (const char *const *name = m_Version == 2 ? extensions[i].gl2 : extensions[i].gl;
             supported && *name; name++) {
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

        for (const char *const *name = m_Version == 2 ? extensions[index].gl2 : extensions[index].gl;
             *name; name++) {
            /* What is enabled already can't be asked for : an error */
            if (!HasWord(reinterpret_cast<const char *>(enabled), *name)) {
                GL(RequestExtensionANGLE(*name));
            }
        }

        for (const char *const *name = extensions[index].also; *name; name++) {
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

v8::Local<v8::Object> WebGLContext::getSupportedExtensions(v8::Isolate *cx)
{
    size_t count = 0;
    const WebGL::ExtensionInfo *extensions = Extensions(&count);
    std::vector<v8::Local<v8::Value>> names;

    for (size_t i = 0; i < count; i++) {
        if (!m_Extensions[i].supported) {
            continue;
        }

        v8::Local<v8::String> name = JSUtils::NewString(cx, extensions[i].name);

        if (name.IsEmpty()) {
            return {};
        }

        names.push_back(name);
    }

    return JSUtils::NewArray(cx, names);
}

v8::Local<v8::Object> WebGLContext::getExtension(v8::Isolate *cx, v8::Local<v8::String> name)
{
    size_t count = 0;
    const WebGL::ExtensionInfo *extensions = Extensions(&count);
    JSAutoByteString chars(cx, name);

    if (!chars) {
        return {};
    }

    for (size_t i = 0; i < count; i++) {
        /* Their names are compared without case */
        if (strcasecmp(extensions[i].name, chars.ptr()) != 0 || !this->enableExtension(i)) {
            continue;
        }

        /* The same object each time */
        if (m_Extensions[i].object) {
            return m_Extensions[i].object;
        }

        v8::Local<v8::Object> self = this->getJSInstance();
        JSWebGLExtension *native     = new JSWebGLExtension(this, i);
        v8::Local<v8::Object> object = JSWebGLExtension::CreateObject(cx, native);

        if (!object.IsEmpty()) {
            /* Once it's traced */
            native->m_ContextObject = self;
        }

        v8::Local<v8::String> tag = JSUtils::NewString(cx, extensions[i].name);

        if (object.IsEmpty() || tag.IsEmpty() || !DefineConstants(cx, object, extensions[i].constants)
            || !JSUtils::DefineFunctions(cx, object, extensions[i].methods)
            || !object
                    ->DefineOwnProperty(cx->GetCurrentContext(), v8::Symbol::GetToStringTag(cx), tag,
                                        static_cast<v8::PropertyAttribute>(v8::ReadOnly | v8::DontEnum))
                    .FromMaybe(false)) {
            return {};
        }

        m_Extensions[i].object = object;

        return object;
    }

    return {};
}

v8::Local<v8::Object> WebGLContext::getSupportedProfiles(v8::Isolate *cx)
{
    std::vector<v8::Local<v8::Value>> profiles;
    const GLubyte *enabled = nullptr;

    GL_RET(GetString(kGL_EXTENSIONS), enabled);

    for (const char *profile : {"ldr", "hdr"}) {
        std::string needed = std::string("GL_KHR_texture_compression_astc_") + profile;

        if (!HasWord(reinterpret_cast<const char *>(enabled), needed.c_str())) {
            continue;
        }

        v8::Local<v8::String> name = JSUtils::NewString(cx, profile);

        if (name.IsEmpty()) {
            return {};
        }

        profiles.push_back(name);
    }

    return JSUtils::NewArray(cx, profiles);
}

void WebGLContext::drawBuffersWEBGL(v8::Isolate *cx, const std::vector<uint32_t> &buffers)
{
    GL(DrawBuffersEXT(buffers.size(), buffers.data()));
}

/*
    WEBGL_multi_draw : several draws in one call, each list read from an
    offset. What the lists must have is checked here, ANGLE checks each draw.
*/
template <typename T>
const T *WebGLContext::drawList(const WebGL::List<T> &list, uint64_t offset, GLsizei drawcount, const char *function)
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
    static const T none = 0;

    return list.length() == 0 ? &none : list.data() + offset;
}

void WebGLContext::multiDrawArraysWEBGL(v8::Isolate *cx, GLenum mode, const WebGL::List<int32_t> &firstsList,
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

void WebGLContext::multiDrawArraysInstancedWEBGL(v8::Isolate *cx, GLenum mode, const WebGL::List<int32_t> &firstsList,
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

void WebGLContext::multiDrawElementsWEBGL(v8::Isolate *cx, GLenum mode, const WebGL::List<int32_t> &countsList,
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

void WebGLContext::multiDrawElementsInstancedWEBGL(v8::Isolate *cx, GLenum mode,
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

/* WEBGL_multi_draw_instanced_base_vertex_base_instance (WebGL 2) */
void WebGLContext::multiDrawArraysInstancedBaseInstanceWEBGL(v8::Isolate *cx, GLenum mode,
                                                             const WebGL::List<int32_t> &firstsList,
                                                             uint64_t firstsOffset,
                                                             const WebGL::List<int32_t> &countsList,
                                                             uint64_t countsOffset,
                                                             const WebGL::List<int32_t> &instanceCountsList,
                                                             uint64_t instanceCountsOffset,
                                                             const WebGL::List<uint32_t> &baseInstancesList,
                                                             uint64_t baseInstancesOffset, GLsizei drawcount)
{
    const char *function  = "multiDrawArraysInstancedBaseInstanceWEBGL";
    const int32_t *firsts = this->drawList(firstsList, firstsOffset, drawcount, function);
    const int32_t *counts = firsts ? this->drawList(countsList, countsOffset, drawcount, function) : nullptr;
    const int32_t *instances
        = counts ? this->drawList(instanceCountsList, instanceCountsOffset, drawcount, function) : nullptr;
    const uint32_t *bases
        = instances ? this->drawList(baseInstancesList, baseInstancesOffset, drawcount, function) : nullptr;

    if (bases) {
        GL(MultiDrawArraysInstancedBaseInstanceANGLE(mode, firsts, counts, instances, bases, drawcount));
    }
}

void WebGLContext::multiDrawElementsInstancedBaseVertexBaseInstanceWEBGL(
    v8::Isolate *cx, GLenum mode, const WebGL::List<int32_t> &countsList, uint64_t countsOffset, GLenum type,
    const WebGL::List<int32_t> &offsetsList, uint64_t offsetsOffset, const WebGL::List<int32_t> &instanceCountsList,
    uint64_t instanceCountsOffset, const WebGL::List<int32_t> &baseVerticesList, uint64_t baseVerticesOffset,
    const WebGL::List<uint32_t> &baseInstancesList, uint64_t baseInstancesOffset, GLsizei drawcount)
{
    const char *function   = "multiDrawElementsInstancedBaseVertexBaseInstanceWEBGL";
    const int32_t *counts  = this->drawList(countsList, countsOffset, drawcount, function);
    const int32_t *offsets = counts ? this->drawList(offsetsList, offsetsOffset, drawcount, function) : nullptr;
    const int32_t *instances
        = offsets ? this->drawList(instanceCountsList, instanceCountsOffset, drawcount, function) : nullptr;
    const int32_t *vertices
        = instances ? this->drawList(baseVerticesList, baseVerticesOffset, drawcount, function) : nullptr;
    const uint32_t *bases
        = vertices ? this->drawList(baseInstancesList, baseInstancesOffset, drawcount, function) : nullptr;

    if (bases) {
        std::vector<const void *> indices = ElementOffsets(offsets, drawcount);

        GL(MultiDrawElementsInstancedBaseVertexBaseInstanceANGLE(mode, counts, type, indices.data(), instances,
                                                                 vertices, bases, drawcount));
    }
}
// }}}

// {{{ Registration
JSFunctionSpec *JSWebGLRenderingContext::ListMethods()
{
    return const_cast<JSFunctionSpec *>(WebGLContext::WebGLMethods());
}

JSFunctionSpec *JSWebGL2RenderingContext::ListMethods()
{
    return const_cast<JSFunctionSpec *>(WebGLContext::WebGL2Methods());
}

/* A context as an interface of JS : the constants are on the interface and on its objects */
template <typename T>
static void RegisterContext(v8::Isolate *cx, const char *name, const WebGL::Constant *constants)
{
    v8::Local<v8::Object> constructor;
    v8::Local<v8::Object> prototype = T::template ExposeClass<0>(cx, name);

    v8::Local<v8::Value> ctor;

    if (prototype.IsEmpty() || !JSUtils::GetProperty(cx, prototype, "constructor", &ctor) || !ctor->IsObject()) {
        return;
    }

    constructor = ctor.As<v8::Object>();

    DefineConstants(cx, prototype, constants);
    DefineConstants(cx, constructor, constants);
}

void JSWebGLRenderingContext::RegisterObject(v8::Isolate *cx)
{
    RegisterContext<JSWebGLRenderingContext>(cx, "WebGLRenderingContext", WebGLContext::WebGLConstants());
}

void JSWebGL2RenderingContext::RegisterObject(v8::Isolate *cx)
{
    RegisterContext<JSWebGL2RenderingContext>(cx, "WebGL2RenderingContext", WebGLContext::WebGL2Constants());
}

void JSWebGLRenderingContext::RegisterAllObjects(v8::Isolate *cx)
{
    JSWebGLRenderingContext::RegisterObject(cx);
    JSWebGL2RenderingContext::RegisterObject(cx);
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
    JSWebGLQuery::RegisterObject(cx);
    JSWebGLSampler::RegisterObject(cx);
    JSWebGLSync::RegisterObject(cx);
    JSWebGLTransformFeedback::RegisterObject(cx);
    JSWebGLVertexArrayObject::RegisterObject(cx);
    JSWebGLExtension::RegisterObject(cx);
}
// }}}

} // namespace Binding
} // namespace Nidium

#endif
