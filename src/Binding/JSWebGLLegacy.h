/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jswebgllegacy_h__
#define binding_jswebgllegacy_h__

#include "Binding/ClassMapper.h"

#include "Graphics/GLHeader.h"

#include "Graphics/CanvasContext.h"
#include "Graphics/Canvas3DContext.h"
#include "Graphics/CanvasHandler.h"
#include "Graphics/GLContext.h"
#include "WebGL_Types.h"

namespace Nidium {
namespace Binding {

// {{{ WebGL Classes declaration
class JSWebGLBuffer;
class JSWebGLFramebuffer;
class JSWebGLProgram;
class JSWebGLRenderbuffer;
class JSWebGLShader;
class JSWebGLTexture;

// {{{ JSWebGLRenderingContext
class JSWebGLRenderingContext : public ClassMapper<JSWebGLRenderingContext>,
                                public Graphics::Canvas3DContext
{
public:
    /* The context keeps its canvas alive */
    void jsTrace(class JSTracer *trc) override
    {
        this->traceHandler(trc);
    }

    JSWebGLRenderingContext(Graphics::CanvasHandler *handler,
                            struct JSContext *cx,
                            int width,
                            int height,
                            Interface::UIInterface *ui,
                            const Attributes &attributes) :
        Graphics::Canvas3DContext(handler, cx, width, height, ui, attributes) {}
    static void RegisterObject(JSContext *cx);
    static void RegisterAllObjects(JSContext *cx);
	static JSFunctionSpec *ListMethods();
	static NidiumConstDoubleSpec *ListConstDoubles();
    JSObject *getJSInstance() override {
        return this->getJSObject();
    }

protected:
	bool JS_isContextLost();
	NIDIUM_DECL_JSCALL(getExtension);
	void JS_activeTexture(GLuint texture);
	void JS_attachShader(JSWebGLProgram &program, JSWebGLShader &shader);
	void JS_bindAttribLocation(JSContext *cx, JSWebGLProgram &program, GLuint vertex, JS::HandleString name);
	void JS_bindBuffer(JSContext *cx, GLenum target, JSWebGLBuffer *buffer);
	void JS_bindRenderbuffer(JSContext *cx, GLenum target, JSWebGLRenderbuffer *buffer);
	void JS_bindFramebuffer(JSContext *cx, GLenum target, JSWebGLFramebuffer *buffer);
	void JS_bindTexture(JSContext *cx, GLenum target, JSWebGLTexture *texture);
	void JS_copyTexImage2D(GLenum target, GLint level, GLenum internalFormat, GLint x, GLint y, GLsizei width, GLsizei height, GLint border);
	void JS_copyTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint x, GLint y, GLsizei width, GLsizei height);
	void JS_blendEquation(GLuint mode);
	void JS_blendEquationSeparate(GLuint modeRGB, GLenum modeAlpha);
	void JS_blendFunc(GLenum sfactor, GLuint dfactor);
	void JS_blendFuncSeparate(GLuint srcRGB, GLuint dstRGB, GLenum srcAlpha, GLenum dstAlpha);
	NIDIUM_DECL_JSCALL(bufferData);
	NIDIUM_DECL_JSCALL(bufferSubData);
	void JS_clear(GLbitfield bits);
	void JS_clearColor(double r, double g, double b, double a);
	void JS_clearDepth(double clampd);
	void JS_clearStencil(GLint s);
	void JS_colorMask(std::optional<bool> red, std::optional<bool> green, std::optional<bool> blue, std::optional<bool> alpha);
	NIDIUM_DECL_JSCALL(compileShader);
	NIDIUM_DECL_JSCALL(createBuffer);
	NIDIUM_DECL_JSCALL(createFramebuffer);
	NIDIUM_DECL_JSCALL(createRenderbuffer);
	NIDIUM_DECL_JSCALL(createProgram);
	NIDIUM_DECL_JSCALL(createShader);
	NIDIUM_DECL_JSCALL(createTexture);
	void JS_cullFace(GLuint mode);
	NIDIUM_DECL_JSCALL(deleteBuffer);
	NIDIUM_DECL_JSCALL(deleteFramebuffer);
	NIDIUM_DECL_JSCALL(deleteProgram);
	NIDIUM_DECL_JSCALL(deleteRenderbuffer);
	NIDIUM_DECL_JSCALL(deleteShader);
	NIDIUM_DECL_JSCALL(deleteTexture);
	void JS_depthFunc(GLenum func);
	void JS_depthMask(bool flag);
	NIDIUM_DECL_JSCALL(depthRange);
	void JS_detachShader(JS::HandleObject program, JS::HandleObject shader);
	void JS_disable(GLenum cap);
	void JS_disableVertexAttribArray(GLuint attr);
	void JS_drawArrays(GLenum mode, GLint first, GLsizei count);
	NIDIUM_DECL_JSCALL(drawElements);
	void JS_enable(GLuint bits);
	void JS_enableVertexAttribArray(GLuint attr);
	void JS_finish();
	void JS_flush();
	JSObject * JS_getUniformLocation(JSContext *cx, JSWebGLProgram &program, JS::HandleString name);
	NIDIUM_DECL_JSCALL(getShaderPrecisionFormat);
	void JS_framebufferRenderbuffer(GLenum target, GLenum attachement, GLenum renderbuffertarget, JSWebGLRenderbuffer &renderbuffer);
	NIDIUM_DECL_JSCALL(framebufferTexture2D);
	void JS_frontFace(GLuint mode);
	void JS_generateMipmap(GLenum target);
	NIDIUM_DECL_JSCALL(getActiveAttrib);
	NIDIUM_DECL_JSCALL(getActiveUniform);
	int32_t JS_getAttribLocation(JSContext *cx, JSWebGLProgram &program, JS::HandleString attr);
	NIDIUM_DECL_JSCALL(getParameter);
	JS::Value JS_getProgramParameter(JSWebGLProgram &program, GLenum param);
	JSString * JS_getProgramInfoLog(JSContext *cx, JSWebGLProgram &program);
	int32_t JS_getShaderParameter(JSWebGLShader &shader, GLenum pname);
	JSString * JS_getShaderInfoLog(JSContext *cx, JSWebGLShader &shader);
	void JS_lineWidth(double width);
	void JS_linkProgram(JSWebGLProgram &program);
	NIDIUM_DECL_JSCALL(pixelStorei);
	void JS_renderbufferStorage(GLenum target, GLenum internalFormat, GLsizei width, GLsizei height);
	void JS_scissor(GLint x, GLint y, GLsizei width, GLsizei height);
	void JS_shaderSource(JSWebGLShader &shader, JS::HandleString source);
	NIDIUM_DECL_JSCALL(texImage2D);
	void JS_texParameteri(GLuint target, GLuint pname, GLuint param);
	NIDIUM_DECL_JSCALL(uniform1f);
	NIDIUM_DECL_JSCALL(uniform1fv);
	NIDIUM_DECL_JSCALL(uniform1i);
	NIDIUM_DECL_JSCALL(uniform1iv);
	NIDIUM_DECL_JSCALL(uniform2f);
	NIDIUM_DECL_JSCALL(uniform2fv);
	NIDIUM_DECL_JSCALL(uniform2i);
	NIDIUM_DECL_JSCALL(uniform2iv);
	NIDIUM_DECL_JSCALL(uniform3f);
	NIDIUM_DECL_JSCALL(uniform3fv);
	NIDIUM_DECL_JSCALL(uniform3i);
	NIDIUM_DECL_JSCALL(uniform3iv);
	NIDIUM_DECL_JSCALL(uniform4f);
	NIDIUM_DECL_JSCALL(uniform4fv);
	NIDIUM_DECL_JSCALL(uniform4i);
	NIDIUM_DECL_JSCALL(uniform4iv);
	NIDIUM_DECL_JSCALL(uniformMatrix2fv);
	NIDIUM_DECL_JSCALL(uniformMatrix3fv);
	NIDIUM_DECL_JSCALL(uniformMatrix4fv);
	NIDIUM_DECL_JSCALL(vertexAttrib1f);
	NIDIUM_DECL_JSCALL(vertexAttrib1fv);
	NIDIUM_DECL_JSCALL(vertexAttrib2f);
	NIDIUM_DECL_JSCALL(vertexAttrib2fv);
	NIDIUM_DECL_JSCALL(vertexAttrib3f);
	NIDIUM_DECL_JSCALL(vertexAttrib3fv);
	NIDIUM_DECL_JSCALL(vertexAttrib4f);
	NIDIUM_DECL_JSCALL(vertexAttrib4fv);
	NIDIUM_DECL_JSCALL(vertexAttribPointer);
	void JS_viewport(GLint x, GLint y, GLint w, GLint h);
	void JS_useProgram(JSContext *cx, JSWebGLProgram *program);
	uint32_t JS_getError();
	void JS_swapBuffer();
};
// }}}
// {{{ WebGLResource
class WebGLResource
{
public:
    enum ResourceType
    {
        kTexture,
        kProgram,
        kShader,
        kBuffer,
        kFramebuffer,
        kRenderbuffer,
        kVertexArray,
        kResources_end
    };

    struct ShaderData
    {
        unsigned int type;
        const char *source;
    };

    WebGLResource(GLuint id,
                  ResourceType type,
                  JSWebGLRenderingContext *webglCtx)
        : m_GlIdentifier(id), m_JSCx(webglCtx->getJSContext()),
          m_WebGLCtx(webglCtx), m_Type(type) {};

    ~WebGLResource();

    virtual JSObject *getJSObject() = 0;

    GLuint id() const
    {
        return m_GlIdentifier;
    }

    void bind();
    void bindTo(GLenum target);
    void unbind();
    void static Unbind(JS::HandleObject JSGLCtx, ResourceType type);
    void static UnbindFrom(JSContext *cx,
                           JS::HandleObject JSGLCtx,
                           ResourceType type,
                           GLenum target);

    GLuint m_GlIdentifier;
    JSContext *m_JSCx;
    JSWebGLRenderingContext *m_WebGLCtx;
    ResourceType m_Type;

    GLenum m_Target = NGL_NONE;
    bool m_IsBound  = false;
};
// }}}
#define NIDIUM_WEBGL_DECL_CLASS(NAME)                   \
    class JS##NAME : public ClassMapper<JS##NAME>   \
    {                                               \
    public:                                         \
        static void RegisterObject(JSContext *cx) { \
            JS##NAME::ExposeClass<0>(cx, #NAME);    \
        }                                           \
    };

#define NIDIUM_WEBGL_DECL_RESOURCE_CLASS(NAME, TYPE)                   \
    class JS##NAME : public ClassMapper<JS##NAME>, public WebGLResource   \
    {                                               \
    public:                                         \
        JS##NAME(GLuint id, JSWebGLRenderingContext *webglCtx) : \
            WebGLResource(id, TYPE, webglCtx) {} \
        static void RegisterObject(JSContext *cx) { \
            JS##NAME::ExposeClass<0>(cx, #NAME);    \
        }                                           \
        virtual JSObject *getJSObject() override { \
            return ClassMapper<JS##NAME>::getJSObject(); \
        } \
    };

NIDIUM_WEBGL_DECL_RESOURCE_CLASS(WebGLBuffer, WebGLResource::kBuffer)
NIDIUM_WEBGL_DECL_RESOURCE_CLASS(WebGLFramebuffer, WebGLResource::kFramebuffer)
NIDIUM_WEBGL_DECL_RESOURCE_CLASS(WebGLProgram, WebGLResource::kProgram)
NIDIUM_WEBGL_DECL_RESOURCE_CLASS(WebGLRenderbuffer, WebGLResource::kRenderbuffer)
NIDIUM_WEBGL_DECL_RESOURCE_CLASS(WebGLTexture, WebGLResource::kTexture)
// {{{ JSWebGLShader
class JSWebGLShader : public ClassMapper<JSWebGLShader>,
                      public WebGLResource
{
public:
    JSWebGLShader(GLenum type, GLuint id, JSWebGLRenderingContext *webglCtx) :
        WebGLResource(id, WebGLResource::kShader, webglCtx),
        m_ShaderData({type, NULL }) {}

    virtual ~JSWebGLShader();

    static void RegisterObject(JSContext *cx)
    {
        JSWebGLShader::ExposeClass<0>(cx, "WebGLShader");
    }

    void setShaderSource(JS::HandleString str);
    void freeShaderSource();

    const char *getShaderSource()
    {
        return m_ShaderData.source;
    }

    Graphics::CanvasContext::shaderType getShaderType()
    {
        return static_cast<Graphics::CanvasContext::shaderType>(m_ShaderData.type);
    }

    virtual JSObject *getJSObject() override {
        return ClassMapper<JSWebGLShader>::getJSObject();
    }
private:
    ShaderData m_ShaderData;
};
// }}}

//NIDIUM_WEBGL_DECL_CLASS(WebGLObject)
// {{{ JSWebGLActiveInfo
class JSWebGLActiveInfo : public ClassMapper<JSWebGLActiveInfo>
{
public:
    JSObject *createObject(JSContext *cx, GLint csize, GLenum ctype, const char *cname);
    static void RegisterObject(JSContext *cx) {
        JSWebGLActiveInfo::ExposeClass<0>(cx, "WebGLActiveInfo");
    }
};
// }}}
// {{{ JSWebGLUniformLocation
class JSWebGLUniformLocation : public ClassMapper<JSWebGLUniformLocation>
{
public:
    JSWebGLUniformLocation(GLint location) :
        m_Location(location) {};

    GLint get() {
        return m_Location;
    }

    static void RegisterObject(JSContext *cx) {
        JSWebGLUniformLocation::ExposeClass<0>(cx, "WebGLUniformLocation");
    }
private:
    GLint m_Location;
};
// }}}
NIDIUM_WEBGL_DECL_CLASS(WebGLShaderPrecisionFormat)

#undef NIDIUM_GL_NEW_CLASS
// }}}

} // namespace Binding
} // namespace Nidium

#endif
