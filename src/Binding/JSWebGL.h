/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jswebgl_h__
#define binding_jswebgl_h__

#ifndef NIDIUM_WEBGL_ANGLE
/* On the OpenGL of the system : the binding of 2016, written by hand */
#include "Binding/JSWebGLLegacy.h"
#else

/*
    WebGL on ANGLE, versions 1 and 2. The natives are generated from the IDL
    of the specification (tools/webgl/generate.py) : they convert the
    arguments, check the objects, and call OpenGL, or a method of
    WebGLContext written by hand when the two differ (JSWebGL.cpp ;
    JSWebGL2.cpp for what only WebGL 2 has). JSWebGLMethods.inc declares both.
*/

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "Binding/ClassMapper.h"
#include "Binding/JSWebGLConstants.h"
#include "Binding/JSWebGLRuntime.h"

#include "Graphics/GLHeader.h"

#include "Graphics/Canvas3DContext.h"
#include "Graphics/CanvasContext.h"
#include "Graphics/CanvasHandler.h"

namespace Nidium {
namespace Binding {

class WebGLContext;
class JSWebGLBuffer;
class JSWebGLFramebuffer;
class JSWebGLProgram;
class JSWebGLRenderbuffer;
class JSWebGLShader;
class JSWebGLTexture;
class JSWebGLUniformLocation;
class JSWebGLVertexArrayObjectOES;
class JSWebGLQuery;
class JSWebGLSampler;
class JSWebGLSync;
class JSWebGLTransformFeedback;
class JSWebGLVertexArrayObject;

// {{{ WebGLObject
/*
    What createXxx() gives : a name of OpenGL. The JS object owns it, and the
    name is deleted with it. A context knows its objects (a list) and tells
    them when it goes away : they are then names of nothing.
*/
class WebGLObject
{
public:
    enum Type
    {
        kBuffer,
        kFramebuffer,
        kProgram,
        kRenderbuffer,
        kShader,
        kTexture,
        kVertexArray,
        /* WebGL 2 */
        kQuery,
        kSampler,
        /* A pointer for OpenGL, which ANGLE makes of a number */
        kSync,
        kTransformFeedback,
        kTypes
    };

    WebGLObject(WebGLContext *context, Type type, GLuint id);
    virtual ~WebGLObject();

    GLuint id() const
    {
        return m_Id;
    }

    Type type() const
    {
        return m_Type;
    }

    WebGLContext *context() const
    {
        return m_Context;
    }

    /* deleteXxx() was called : OpenGL may still have it (a shader of a program, the program in use) */
    bool isDeleted() const
    {
        return m_Deleted;
    }

    virtual v8::Local<v8::Object> jsObject() const = 0;

    /* What it keeps alive */
    virtual void trace(JSTracer *trc) {}

protected:
    friend class WebGLContext;

    WebGLContext *m_Context;
    Type m_Type;
    GLuint m_Id;
    bool m_Deleted = false;
    /* The objects of a context, in a list */
    WebGLObject *m_Previous = nullptr;
    WebGLObject *m_Next     = nullptr;
};

template <typename T, WebGLObject::Type kType>
class WebGLObjectClass : public ClassMapper<T>, public WebGLObject
{
public:
    WebGLObjectClass(WebGLContext *context, GLuint id) : WebGLObject(context, kType, id) {}

    v8::Local<v8::Object> jsObject() const override
    {
        return ClassMapper<T>::getJSObject();
    }

    void jsTrace(JSTracer *trc) override
    {
        this->trace(trc);
    }
};

#define NIDIUM_WEBGL_OBJECT(NAME, TYPE)                                         \
    class JS##NAME : public WebGLObjectClass<JS##NAME, TYPE>                    \
    {                                                                           \
    public:                                                                     \
        using WebGLObjectClass::WebGLObjectClass;                               \
        static void RegisterObject(v8::Isolate *cx)                               \
        {                                                                       \
            JS##NAME::ExposeClass<0>(cx, #NAME);                                \
        }                                                                       \
    };

NIDIUM_WEBGL_OBJECT(WebGLBuffer, WebGLObject::kBuffer)
NIDIUM_WEBGL_OBJECT(WebGLRenderbuffer, WebGLObject::kRenderbuffer)
NIDIUM_WEBGL_OBJECT(WebGLTexture, WebGLObject::kTexture)

class JSWebGLShader : public WebGLObjectClass<JSWebGLShader, WebGLObject::kShader>
{
public:
    JSWebGLShader(WebGLContext *context, GLuint id, GLenum type) : WebGLObjectClass(context, id), m_ShaderType(type) {}

    static void RegisterObject(v8::Isolate *cx)
    {
        JSWebGLShader::ExposeClass<0>(cx, "WebGLShader");
    }

    void trace(JSTracer *trc) override;

    GLenum m_ShaderType;
    /* The source it was given, as it was */
    JSHeap<v8::String> m_Source;
};

class JSWebGLProgram : public WebGLObjectClass<JSWebGLProgram, WebGLObject::kProgram>
{
public:
    using WebGLObjectClass::WebGLObjectClass;

    static void RegisterObject(v8::Isolate *cx)
    {
        JSWebGLProgram::ExposeClass<0>(cx, "WebGLProgram");
    }

    void trace(JSTracer *trc) override;

    /* Its shaders : a vertex one, a fragment one */
    JSHeap<v8::Object> m_Shaders[2];
    /* Counts the links : the locations of the ones before aren't its anymore */
    uint32_t m_Links = 0;
};

class JSWebGLFramebuffer : public WebGLObjectClass<JSWebGLFramebuffer, WebGLObject::kFramebuffer>
{
public:
    using WebGLObjectClass::WebGLObjectClass;

    static void RegisterObject(v8::Isolate *cx)
    {
        JSWebGLFramebuffer::ExposeClass<0>(cx, "WebGLFramebuffer");
    }

    void trace(JSTracer *trc) override;

    /* What is attached, by attachment point */
    std::unordered_map<GLenum, JSHeap<v8::Object>> m_Attachments;
};

/* The buffers a vertex array refers to : the one of the context, and each WebGLVertexArrayObjectOES */
struct WebGLVertexArrayState {
    JSHeap<v8::Object> elements;
    /*
        The buffer of each attribute. One that was deleted stays here, and stays
        the buffer of the attribute for OpenGL, while its vertex array isn't the
        one that is bound : its name is nobody's by then, so it's not asked.
    */
    std::vector<JSHeap<v8::Object>> attributes;
    /* What vertexAttribPointer() was told : ANGLE answers false for the types that can't be */
    std::vector<bool> normalized;

    void resize(size_t count)
    {
        attributes.resize(count);
        normalized.resize(count);
    }

    void trace(JSTracer *trc);
};

class JSWebGLVertexArrayObjectOES : public WebGLObjectClass<JSWebGLVertexArrayObjectOES, WebGLObject::kVertexArray>
{
public:
    using WebGLObjectClass::WebGLObjectClass;

    static void RegisterObject(v8::Isolate *cx)
    {
        JSWebGLVertexArrayObjectOES::ExposeClass<0>(cx, "WebGLVertexArrayObjectOES");
    }

    void trace(JSTracer *trc) override
    {
        m_State.trace(trc);
    }

    WebGLVertexArrayState m_State;
};

/* WebGL 2 : the same vertex arrays, without the extension */
class JSWebGLVertexArrayObject : public WebGLObjectClass<JSWebGLVertexArrayObject, WebGLObject::kVertexArray>
{
public:
    using WebGLObjectClass::WebGLObjectClass;

    static void RegisterObject(v8::Isolate *cx)
    {
        JSWebGLVertexArrayObject::ExposeClass<0>(cx, "WebGLVertexArrayObject");
    }

    void trace(JSTracer *trc) override
    {
        m_State.trace(trc);
    }

    WebGLVertexArrayState m_State;
};

NIDIUM_WEBGL_OBJECT(WebGLSampler, WebGLObject::kSampler)

class JSWebGLQuery : public WebGLObjectClass<JSWebGLQuery, WebGLObject::kQuery>
{
public:
    using WebGLObjectClass::WebGLObjectClass;

    static void RegisterObject(v8::Isolate *cx)
    {
        JSWebGLQuery::ExposeClass<0>(cx, "WebGLQuery");
    }

    /* The target it's running on, 0 when it isn't */
    GLenum m_Target = 0;
    /* The turn of the loop it ended in (WebGL::Turn()) : its result isn't there before another one */
    uint64_t m_Turn = 0;
};

class JSWebGLSync : public WebGLObjectClass<JSWebGLSync, WebGLObject::kSync>
{
public:
    using WebGLObjectClass::WebGLObjectClass;

    static void RegisterObject(v8::Isolate *cx)
    {
        JSWebGLSync::ExposeClass<0>(cx, "WebGLSync");
    }

    /* The turn of the loop it was made in : it isn't signaled before another one, but for who waits for it */
    uint64_t m_Turn = 0;
    bool m_Signaled = false;
};

/* The buffers a transform feedback writes in, by index : the ones of an object, or of the context without one */
class JSWebGLTransformFeedback : public WebGLObjectClass<JSWebGLTransformFeedback, WebGLObject::kTransformFeedback>
{
public:
    using WebGLObjectClass::WebGLObjectClass;

    static void RegisterObject(v8::Isolate *cx)
    {
        JSWebGLTransformFeedback::ExposeClass<0>(cx, "WebGLTransformFeedback");
    }

    void trace(JSTracer *trc) override;

    std::vector<JSHeap<v8::Object>> m_Buffers;
    /* The program it runs with, from beginTransformFeedback() to endTransformFeedback() */
    JSHeap<v8::Object> m_Program;
};

/* Where a uniform of a program is, for the link of the program it was asked after */
class JSWebGLUniformLocation : public ClassMapper<JSWebGLUniformLocation>
{
public:
    JSWebGLUniformLocation(JSWebGLProgram *program, GLint location, const std::string &name);

    static void RegisterObject(v8::Isolate *cx)
    {
        JSWebGLUniformLocation::ExposeClass<0>(cx, "WebGLUniformLocation");
    }

    void jsTrace(JSTracer *trc) override;

    GLint location() const
    {
        return m_Location;
    }

    /* Null when its program was collected : nothing can use it then */
    JSWebGLProgram *program() const;

    JSHeap<v8::Object> m_Program;
    uint32_t m_Links;
    GLint m_Location;
    /* The name it was asked with : getUniform() finds what the uniform is from it */
    std::string m_Name;
};

#define NIDIUM_WEBGL_PLAIN_CLASS(NAME)                    \
    class JS##NAME : public ClassMapper<JS##NAME>         \
    {                                                     \
    public:                                               \
        static void RegisterObject(v8::Isolate *cx)         \
        {                                                 \
            JS##NAME::ExposeClass<0>(cx, #NAME);          \
        }                                                 \
    };

NIDIUM_WEBGL_PLAIN_CLASS(WebGLActiveInfo)
NIDIUM_WEBGL_PLAIN_CLASS(WebGLShaderPrecisionFormat)

/* The object getExtension() gives : it's the methods and the constants of its extension, for one context */
class JSWebGLExtension : public ClassMapper<JSWebGLExtension>
{
public:
    JSWebGLExtension(WebGLContext *context, int index)
        : m_Context(context), m_Index(index)
    {
    }

    static void RegisterObject(v8::Isolate *cx);

    void jsTrace(JSTracer *trc) override;

    WebGLContext *m_Context;
    /* An extension keeps its context */
    JSHeap<v8::Object> m_ContextObject;
    int m_Index;
    /* Its context was lost : getExtension() gives another object once it's restored, this one stays lost */
    bool m_Lost = false;
};
// }}}

// {{{ WebGLContext
class WebGLContext : public Graphics::Canvas3DContext
{
public:
    WebGLContext(Graphics::CanvasHandler *handler, v8::Isolate *cx, int width, int height,
                 Interface::UIInterface *ui, const Attributes &attributes, int version);
    virtual ~WebGLContext();

    /* The natives, and the methods they call (generated from the IDL) */
#include "Binding/JSWebGLMethods.inc"

    int version() const
    {
        return m_Version;
    }

    bool isContextLost() const
    {
        return m_Lost;
    }

    /* WEBGL_lose_context : see Canvas3DContext */
    void contextLostEventFired(bool prevented) override;
    void deviceLost() override;
    bool restoreLostContext() override;

    /* An error of the binding : getError() gives it before the ones of OpenGL */
    void generateError(GLenum error, const char *message);

    bool extensionEnabled(int index) const
    {
        return !m_Lost && !m_FromLostExtension && m_Extensions[index].enabled;
    }

    /*
        The object a method is called on, told by each native : the context
        (null), or the object of an extension, and one of before the context
        was lost does nothing
    */
    void calledFrom(const JSWebGLExtension *extension)
    {
        m_FromLostExtension = extension && extension->m_Lost;
    }
    /* By its name in WebGL ("OES_texture_float") */
    bool extensionEnabled(const char *name) const;

    /*
        What a method is given : an object of this context that wasn't
        deleted (null is fine, when the method takes it). An error of WebGL
        otherwise, and false.
    */
    bool validate(WebGLObject *object, const char *function);
    bool validate(JSWebGLUniformLocation *location, const char *function);

    bool hasIndexedColorMasks() const override
    {
        /* A context that is being restored has no extension yet */
        return m_Version == 2 && !m_Lost && this->extensionEnabled("OES_draw_buffers_indexed");
    }

    /* rules.DRAWS : what may have drawn in the drawing buffer, which is then what the next frame shows */
    void drew()
    {
        if (m_Framebuffer == nullptr) {
            this->drawingBufferChanged();
        }
    }

    /* rules.AFTER : what vertexAttrib4f() and vertexAttribI4i() gave is floats, or integers */
    void attribValueIs(GLuint index, GLenum type)
    {
        if (index < m_AttribTypes.size()) {
            m_AttribTypes[index] = type;
        }
    }

    /* What rules.PRECONDITIONS names : false, with an error of WebGL, for what OpenGL would take */
    bool textureIsBound(GLenum target, const char *function);
    bool arrayBufferIsBound(int64_t offset, const char *function);
    bool uniformNameIsValid(v8::Local<v8::String> name, const char *function);
    /* The formats of WEBGL_depth_texture, which ANGLE always has, and with more than WebGL allows */
    bool sizedFormat(GLint *internalformat, GLenum type);
    template <typename T>
    const T *drawList(const WebGL::List<T> &list, uint64_t offset, GLsizei drawcount, const char *function);
    bool depthFormatIsValid(GLenum format, GLint level, bool data, bool sub, const char *function);
    /* The attachment points WEBGL_draw_buffers adds */
    bool attachmentIsValid(GLenum attachment, const char *function);
    /* WebGL 2 : what OpenGL ES 3 takes and WebGL doesn't (an error then) */
    bool capabilityIsValid(GLenum cap);
    bool textureParameterIsValid(GLenum target, GLenum pname, const char *function);
    /* WebGL 2 : what is skipped and taken of each row is in the row (an error otherwise) */
    bool unpackIsValid(GLsizei width, GLsizei height, bool volume, const char *function);
    bool packIsValid(GLsizei width);
    bool programIsLinked(JSWebGLProgram *program, const char *function);

    /* The attributes of the IDL */
    bool getCanvas(v8::Isolate *cx, JSRval vp);
    int drawingBufferWidth();
    int drawingBufferHeight();

    void trace(JSTracer *trc);

    /* The objects of the context tell when they go */
    void forget(WebGLObject *object);

    /* NIDIUM_WEBGL_DEBUG : the method that runs, and what tells its errors */
    void debugEnter(const char *function);
    void debugLeave();
    void debugMessage(const char *message);

private:
    friend class WebGLObject;

    struct Extension {
        bool supported = false;
        bool enabled   = false;
        JSHeap<v8::Object> object;
    };

    /* Makes an object of the class T for a name OpenGL gave */
    template <typename T, typename... Args>
    v8::Local<v8::Object> wrap(v8::Isolate *cx, GLuint id, Args... args);
    /* The object of a name OpenGL gives back (what is bound, attached), null for 0 and for names of nobody */
    v8::Local<v8::Object> objectOf(WebGLObject::Type type, GLuint id);
    v8::Local<v8::Object> boundObject(WebGLObject::Type type, GLenum binding);

    /* deleteXxx() : marks the object, and forgets its name once OpenGL has */
    template <typename T>
    void deleteObject(T *object, const char *function);
    template <typename T>
    bool isObject(T *object);
    /* The objects OpenGL keeps after they were deleted are looked at again */
    void sweepDeleted();
    void deleteName(WebGLObject::Type type, GLuint id);
    /* What the current vertex array refers to */
    WebGLVertexArrayState &vertexArray();
    /* The framebuffer that is bound to a target (FRAMEBUFFER is the one that is drawn in) */
    JSWebGLFramebuffer *framebufferOf(GLenum target);
    void syncFramebufferAttachment(GLenum target, GLenum attachment);
    void syncDeleted(WebGLObject *object);
    /* The buffer OpenGL says is bound to a target is kept : true if the target is one */
    bool syncBuffer(GLenum target);
    /* The same for one of the indexed ones (UNIFORM_BUFFER, TRANSFORM_FEEDBACK_BUFFER) */
    void syncIndexedBuffer(GLenum target, GLuint index);
    /* The buffers of the transform feedback that is bound */
    std::vector<JSHeap<v8::Object>> &feedbackBuffers();
    /* The slot of m_Textures for a target of the active unit, -1 for what isn't a target */
    int textureSlot(GLenum target);

    template <typename T>
    void uniformValues(JSWebGLUniformLocation *location, const WebGL::List<T> &values, int components,
                       const char *function, void (*set)(GLint, GLsizei, const T *));
    void uniformMatrix(JSWebGLUniformLocation *location, bool transpose, const WebGL::List<float> &values, int size,
                       const char *function, void (*set)(GLint, GLsizei, GLboolean, const GLfloat *));
    void vertexAttribValues(GLuint index, const WebGL::List<float> &values, int components, const char *function,
                            void (*set)(GLuint, const GLfloat *));
    /* WebGL 2 : a part of a list (from srcOffset, srcLength items or what is left), false and an error if there is none */
    template <typename T>
    bool listRange(const WebGL::List<T> &list, uint64_t srcOffset, GLuint srcLength, const T **data, size_t *length);
    template <typename T>
    void uniformRange(JSWebGLUniformLocation *location, const WebGL::List<T> &values, uint64_t srcOffset,
                      GLuint srcLength, int components, void (*set)(GLint, GLsizei, const T *));
    void uniformMatrixRange(JSWebGLUniformLocation *location, bool transpose, const WebGL::List<float> &values,
                            uint64_t srcOffset, GLuint srcLength, int components,
                            void (*set)(GLint, GLsizei, GLboolean, const GLfloat *));
    /* The bytes of a view from an offset counted in its elements, |length| of them or what is left */
    bool viewRange(WebGL::Bytes &view, uint64_t offset, uint64_t length, uint8_t **data, size_t *bytes,
                   const char *function);
    /* WebGL 2 : what a method that gives or takes pixels asks of the buffers that are bound */
    bool pixelBufferIs(GLenum target, bool bound, const char *function);
    v8::Local<v8::Value> getParameter2(v8::Isolate *cx, GLenum pname, bool *known);

    /* The parameters getParameter() has when an extension is enabled */
    v8::Local<v8::Value> extensionParameter(v8::Isolate *cx, GLenum pname);

    /*
        Runs a call that can fail. True when OpenGL took it ; otherwise its
        error is one of the context (getError() gives it), like the ones
        OpenGL had before, which are taken first.
    */
    template <typename F>
    bool attempt(F &&call);
    int drainErrors();

    void updateExtensions();
    bool enableExtension(int index);
    /* What a context of OpenGL that was just made is asked and told */
    void setup();

    /* The pixels of a call of texImage2D() and the like, as OpenGL takes them */
    struct Pixels;
    bool readSource(v8::Isolate *cx, v8::Local<v8::Value> source, Pixels *pixels, const char *function);
    bool convertPixels(Pixels *pixels, GLenum format, GLenum type, const char *function);
    bool preparePixels(WebGL::Bytes &data, GLsizei width, GLsizei height, GLenum format, GLenum type,
                       std::vector<uint8_t> *copy, const uint8_t **out, size_t *length, const char *function,
                       uint64_t srcOffset = 0, bool *tight = nullptr);
    /* WebGL 2 : a picture given with a size, which is the part of it that is taken */
    bool sourcePixels(v8::Isolate *cx, v8::Local<v8::Value> source, GLsizei width, GLsizei height, GLsizei depth,
                      GLenum format, GLenum type, Pixels *pixels, const char *function);
    void texImageSource(v8::Isolate *cx, GLenum target, GLint level, GLint internalformat, GLsizei width,
                        GLsizei height, GLsizei depth, GLint border, GLenum format, GLenum type,
                        v8::Local<v8::Value> source, bool sub, GLint xoffset, GLint yoffset, GLint zoffset,
                        const char *function);
    void texImageData(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLsizei depth,
                      GLint border, GLenum format, GLenum type, WebGL::Bytes &data, uint64_t srcOffset, bool sub,
                      GLint xoffset, GLint yoffset, GLint zoffset, const char *function);
    /* What the pixel store parameters of WebGL 2 are set to while a picture that was read is given */
    void resetUnpack();
    void restoreUnpack();

    int m_Version;
    bool m_Lost               = false;
    bool m_LostErrorGiven     = false;
    /* A lost context that can be restored : restoreContext() */
    bool m_Restorable         = false;
    /* restoreContext() was called, the canvas will restore it */
    bool m_Restoring          = false;
    /* With the GPU, not by loseContext() : it's restored without being asked */
    bool m_DeviceLost         = false;
    bool m_FromLostExtension  = false;
    std::vector<GLenum> m_Errors;
    /* NIDIUM_WEBGL_DEBUG : the method that runs, and the last thing ANGLE said */
    std::string m_DebugFunction;
    std::string m_DebugMessage;

    WebGLObject *m_Objects = nullptr;
    /* The objects by their name, for what OpenGL gives back */
    std::unordered_map<GLuint, WebGLObject *> m_Names[WebGLObject::kTypes];
    /* Deleted, and still used by OpenGL */
    std::vector<WebGLObject *> m_Zombies;

    /* What is bound, kept alive as OpenGL does */
    JSHeap<v8::Object> m_ArrayBuffer;
    JSHeap<v8::Object> m_Framebuffer;
    JSHeap<v8::Object> m_Renderbuffer;
    JSHeap<v8::Object> m_Program;
    JSHeap<v8::Object> m_VertexArray;
    /* By texture unit : the 2D one, the cube map, then the ones of WebGL 2 (3D, 2D array) */
    std::vector<JSHeap<v8::Object>> m_Textures;
    WebGLVertexArrayState m_DefaultVertexArray;

    /* WebGL 2 */
    JSHeap<v8::Object> m_ReadFramebuffer;
    JSHeap<v8::Object> m_TransformFeedback;
    /* The buffers of the targets it adds, by target */
    std::unordered_map<GLenum, JSHeap<v8::Object>> m_Buffers;
    /* The indexed ones : uniform buffers, and the ones of the transform feedback of the context */
    std::vector<JSHeap<v8::Object>> m_UniformBuffers;
    std::vector<JSHeap<v8::Object>> m_FeedbackBuffers;
    /* By texture unit */
    std::vector<JSHeap<v8::Object>> m_Samplers;
    /* The queries that run, by target */
    std::unordered_map<GLenum, JSHeap<v8::Object>> m_Queries;
    /* What the value of each attribute was given as : FLOAT, INT, UNSIGNED_INT */
    std::vector<GLenum> m_AttribTypes;

    std::vector<Extension> m_Extensions;

    /* pixelStorei() : what WebGL adds, done here */
    bool m_UnpackFlipY            = false;
    bool m_UnpackPremultiplyAlpha = false;
    /* A float texture is given its sized format, see sizedFormat() */
    bool m_SizedFloatRGBA = false;
    bool m_SizedFloatRGB  = false;
    /* WebGL 2 : the renderbuffers whose format was given as DEPTH_STENCIL, which is DEPTH24_STENCIL8 for OpenGL */
    std::unordered_set<GLuint> m_DepthStencilRenderbuffers;
    GLenum m_UnpackColorspace     = WGL::BROWSER_DEFAULT_WEBGL;
    GLint m_UnpackAlignment       = 4;
    GLint m_PackAlignment         = 4;
    /* The ones of WebGL 2, which OpenGL has : kept to put them back */
    GLint m_UnpackRowLength   = 0;
    GLint m_UnpackSkipRows    = 0;
    GLint m_UnpackSkipPixels  = 0;
    GLint m_UnpackImageHeight = 0;
    GLint m_UnpackSkipImages  = 0;
    GLint m_PackRowLength     = 0;
    GLint m_PackSkipRows      = 0;
    GLint m_PackSkipPixels    = 0;

    GLint m_MaxVertexAttribs = 0;
    GLint m_MaxTextureUnits  = 0;
};

namespace WebGL {
/*
    Counts the turns of the event loop in which WebGL 2 was asked for : what
    a query or a sync object tells doesn't change during one (the
    specification : an application that waits in a loop would never see it)
*/
uint64_t Turn();
} // namespace WebGL
// }}}

// {{{ The classes of the contexts
/*
    What the classes of the two versions have. A macro, not a base class :
    ClassMapper takes the getters as members of the class JS sees.
*/
#define NIDIUM_WEBGL_CONTEXT_CLASS(NAME, VERSION)                                                       \
    class NAME : public ClassMapper<NAME>, public WebGLContext                                          \
    {                                                                                                   \
    public:                                                                                             \
        NAME(Graphics::CanvasHandler *handler, v8::Isolate *cx, int width, int height,             \
             Interface::UIInterface *ui, const Attributes &attributes)                                  \
            : WebGLContext(handler, cx, width, height, ui, attributes, VERSION)                         \
        {                                                                                               \
        }                                                                                               \
                                                                                                        \
        /* The context keeps its canvas alive, and what is bound */                                     \
        void jsTrace(JSTracer *trc) override                                                      \
        {                                                                                               \
            this->traceHandler(trc);                                                                    \
            this->trace(trc);                                                                           \
        }                                                                                               \
                                                                                                        \
        static void RegisterObject(v8::Isolate *cx);                                                      \
        /* Every class of WebGL, of the two versions (the one of JSWebGLRenderingContext) */            \
        static void RegisterAllObjects(v8::Isolate *cx);                                                  \
        static JSFunctionSpec *ListMethods();                                                           \
                                                                                                        \
        static JSPropertySpec *ListProperties()                                                         \
        {                                                                                               \
            static JSPropertySpec properties[] = {                                                      \
                CLASSMAPPER_PROP_G(NAME, canvas),                                                       \
                CLASSMAPPER_PROP_G(NAME, drawingBufferWidth),                                           \
                CLASSMAPPER_PROP_G(NAME, drawingBufferHeight),                                          \
                CLASSMAPPER_PROP_G(NAME, drawingBufferFormat),                                          \
                CLASSMAPPER_PROP_GS(NAME, drawingBufferColorSpace),                                     \
                CLASSMAPPER_PROP_GS(NAME, unpackColorSpace),                                            \
                JS_PS_END                                                                               \
            };                                                                                          \
                                                                                                        \
            return properties;                                                                          \
        }                                                                                               \
                                                                                                        \
        v8::Local<v8::Object> getJSInstance() override                                                              \
        {                                                                                               \
            return this->getJSObject();                                                                 \
        }                                                                                               \
                                                                                                        \
        bool JSGetter_canvas(v8::Isolate *cx, JSRval vp)                                  \
        {                                                                                               \
            return this->getCanvas(cx, vp);                                                             \
        }                                                                                               \
                                                                                                        \
        bool JSGetter_drawingBufferWidth(v8::Isolate *cx, JSRval vp)                      \
        {                                                                                               \
            vp.setInt32(this->drawingBufferWidth());                                                    \
            return true;                                                                                \
        }                                                                                               \
                                                                                                        \
        bool JSGetter_drawingBufferHeight(v8::Isolate *cx, JSRval vp)                     \
        {                                                                                               \
            vp.setInt32(this->drawingBufferHeight());                                                   \
            return true;                                                                                \
        }                                                                                               \
                                                                                                        \
        bool JSGetter_drawingBufferFormat(v8::Isolate *cx, JSRval vp)                     \
        {                                                                                               \
            vp.setNumber(WGL::RGBA8);                                                                   \
            return true;                                                                                \
        }                                                                                               \
                                                                                                        \
        /* The colors of nidium are sRGB : the only color space there is */                             \
        bool JSGetter_drawingBufferColorSpace(v8::Isolate *cx, JSRval vp)                 \
        {                                                                                               \
            vp.setString(JSUtils::NewString(cx, "srgb"));                                                \
            return true;                                                                                \
        }                                                                                               \
                                                                                                        \
        bool JSSetter_drawingBufferColorSpace(v8::Isolate *cx, v8::Local<v8::Value> vp)                 \
        {                                                                                               \
            return true;                                                                                \
        }                                                                                               \
                                                                                                        \
        bool JSGetter_unpackColorSpace(v8::Isolate *cx, JSRval vp)                        \
        {                                                                                               \
            vp.setString(JSUtils::NewString(cx, "srgb"));                                                \
            return true;                                                                                \
        }                                                                                               \
                                                                                                        \
        bool JSSetter_unpackColorSpace(v8::Isolate *cx, v8::Local<v8::Value> vp)                        \
        {                                                                                               \
            return true;                                                                                \
        }                                                                                               \
    };

NIDIUM_WEBGL_CONTEXT_CLASS(JSWebGLRenderingContext, 1)
NIDIUM_WEBGL_CONTEXT_CLASS(JSWebGL2RenderingContext, 2)
// }}}

} // namespace Binding
} // namespace Nidium

#endif

#endif
