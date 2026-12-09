/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/Canvas3DContext.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "SystemInterface.h"

#include "Graphics/GLHeader.h"

#ifdef NIDIUM_WEBGL_ANGLE
#include <angle_entry_points.h>
#endif

using Nidium::Interface::UIInterface;
using Nidium::Interface::SystemInterface;

namespace Nidium {
namespace Graphics {

#ifdef NIDIUM_WEBGL_ANGLE
/* GLES of ANGLE : nothing to do with the OpenGL context of nidium */
#define GL_CALL(X)              \
    do {                        \
        if (this->useANGLE()) { \
            GL_##X;             \
        }                       \
    } while (false)
#else
#define GL_CALL(X) NIDIUM_GL_CALL(m_GLState->getNidiumGLContext(), X)
#define GL_CALL_RET(X, RET) \
    NIDIUM_GL_CALL_RET(m_GLState->getNidiumGLContext(), X, RET)
#endif

Canvas3DContext::~Canvas3DContext()
{
    this->cleanUp();

#ifdef NIDIUM_WEBGL_ANGLE
    delete m_ANGLE;
#else
    if (m_GLObjects.vao) {
        GL_CALL(DeleteVertexArrays(1, &m_GLObjects.vao));
    }
#endif

    free(m_CachedPixels.pixels);
}

Canvas3DContext::Canvas3DContext(CanvasHandler *handler,
                                 JSContext *cx,
                                 int width,
                                 int height,
                                 UIInterface *ui)
    : CanvasContext(handler), m_Flags(0)
{
    m_Mode = CONTEXT_WEBGL;

    memset(&m_CachedPixels, 0, sizeof(m_CachedPixels));
    memset(&m_GLObjects, 0, sizeof(m_GLObjects));

    float ratio = SystemInterface::GetInstance()->backingStorePixelRatio();

    m_Device.width  = width * ratio;
    m_Device.height = height * ratio;

    this->createFBO(m_Device.width, m_Device.height);
}


void Canvas3DContext::translate(double x, double y)
{
    if (m_CachedPixels.pixels) {
        free(m_CachedPixels.pixels);
        m_CachedPixels.pixels = NULL;
    }

    m_CachedPixels.width  = 0;
    m_CachedPixels.height = 0;
}

void Canvas3DContext::setSize(float width, float height, bool redraw)
{
    if (width == m_Device.width && height == m_Device.height) {
        return;
    }

    this->cleanUp();

    float ratio = SystemInterface::GetInstance()->backingStorePixelRatio();

    m_Device.width  = ceilf(width * ratio);
    m_Device.height = ceilf(height * ratio);

    this->createFBO(m_Device.width, m_Device.height);
}

void Canvas3DContext::setScale(double x, double y, double px, double py)
{
}

void Canvas3DContext::clear(uint32_t color)
{
    GL_CALL(ClearColor(0., 0., 0., 0.));
    GL_CALL(Clear(GL_COLOR_BUFFER_BIT));
}

#ifdef NIDIUM_WEBGL_ANGLE
// {{{ ANGLE (GLES on Metal)
void Canvas3DContext::flush()
{
    if (!m_ANGLE || !m_NeedsFlush) {
        return;
    }

    m_ANGLE->flush();
    m_NeedsFlush = false;
}

sk_sp<SkImage> Canvas3DContext::composeImage(Composed *info)
{
    if (!m_ANGLE) {
        return nullptr;
    }

    /* Any call may have changed what is displayed */
    if (m_NeedsFlush) {
        m_ContentVersion++;
    }

    info->content = m_ContentVersion;

    this->flush();

    return m_ANGLE->image();
}

/* It's not a texture of the OpenGL context of nidium, see composeImage() */
uint32_t Canvas3DContext::getTextureID() const
{
    return 0;
}

void Canvas3DContext::cleanUp()
{
    /* The context is kept, createFBO() replaces its surface */
}

uint8_t *Canvas3DContext::getPixels()
{
    if (m_CachedPixels.pixels
        && (m_CachedPixels.width != m_Device.width
            || m_CachedPixels.height != m_Device.height)) {

        free(m_CachedPixels.pixels);
        m_CachedPixels.pixels = NULL;
    }

    if (!m_CachedPixels.pixels) {
        m_CachedPixels.width  = m_Device.width;
        m_CachedPixels.height = m_Device.height;

        m_CachedPixels.pixels = (uint8_t *)calloc(
            m_CachedPixels.width * m_CachedPixels.height, 4);
    }

    /* The application can have its own framebuffer bound */
    GLint current = 0;

    GL_CALL(GetIntegerv(GL_FRAMEBUFFER_BINDING, &current));
    GL_CALL(BindFramebuffer(GL_FRAMEBUFFER, 0));
    GL_CALL(ReadPixels(0, 0, m_Device.width, m_Device.height, GL_RGBA,
                       GL_UNSIGNED_BYTE, m_CachedPixels.pixels));
    GL_CALL(BindFramebuffer(GL_FRAMEBUFFER, current));

    return m_CachedPixels.pixels;
}

/*
    The framebuffer of the context (0) is its surface : 4 samples per pixel
    resolved in an IOSurface, with a depth and a stencil buffer. A surface
    starts cleared (EGL_ROBUST_RESOURCE_INITIALIZATION_ANGLE).
*/
bool Canvas3DContext::createFBO(int width, int height)
{
    if (!m_ANGLE) {
        m_ANGLE = ANGLEContext::Create(width, height);

        if (!m_ANGLE) {
            ndm_log(NDM_LOG_ERROR, "Canvas3DContext", "Can't create a WebGL context");
            return false;
        }
    } else if (!m_ANGLE->setSize(width, height)) {
        ndm_log(NDM_LOG_ERROR, "Canvas3DContext", "Can't resize the WebGL context");
        return false;
    }

    GL_CALL(BindFramebuffer(GL_FRAMEBUFFER, 0));
    GL_CALL(ClearColor(0., 0., 0., 0.));
    GL_CALL(Viewport(0, 0, width, height));
    GL_CALL(FrontFace(GL_CCW));
    GL_CALL(Disable(GL_CULL_FACE));

    return true;
}
// }}}
#else
// {{{ OpenGL
void Canvas3DContext::flush()
{
    GLint current;

    GL_CALL(Flush());
    GL_CALL(GetIntegerv(GL_FRAMEBUFFER_BINDING, &current));

    GL_CALL(BindFramebuffer(GL_READ_FRAMEBUFFER, m_GLObjects.fbo_sampled));
    GL_CALL(BindFramebuffer(GL_DRAW_FRAMEBUFFER, m_GLObjects.fbo));

    GL_CALL(BlitFramebuffer(0, 0, m_Device.width, m_Device.height, 0, 0,
                            m_Device.width, m_Device.height,
                            GL_COLOR_BUFFER_BIT, GL_NEAREST));

    /* Could be one created by the application */
    GL_CALL(BindFramebuffer(GL_FRAMEBUFFER, current));
}

uint32_t Canvas3DContext::getTextureID() const
{
    return m_GLObjects.texture;
}

void Canvas3DContext::cleanUp()
{

    if (m_GLObjects.texture) {
        GL_CALL(DeleteTextures(1, &m_GLObjects.texture));
        m_GLObjects.texture = 0;
    }

    if (m_GLObjects.fbo) {
        GL_CALL(DeleteFramebuffers(1, &m_GLObjects.fbo));
        m_GLObjects.fbo = 0;
    }

    if (m_GLObjects.renderbuffer) {
        GL_CALL(DeleteRenderbuffers(1, &m_GLObjects.renderbuffer));
        m_GLObjects.renderbuffer = 0;
    }
    if (m_GLObjects.colorbuffer) {
        GL_CALL(DeleteRenderbuffers(1, &m_GLObjects.colorbuffer));
        m_GLObjects.colorbuffer = 0;
    }

    if (m_GLObjects.fbo_sampled) {
        GL_CALL(DeleteFramebuffers(1, &m_GLObjects.fbo_sampled));
        m_GLObjects.fbo_sampled = 0;
    }

    GL_CALL(BindTexture(GL_TEXTURE_2D, 0));
    GL_CALL(BindFramebuffer(GL_FRAMEBUFFER, 0));
}

uint8_t *Canvas3DContext::getPixels()
{
    this->flush();

    if (m_CachedPixels.pixels
        && (m_CachedPixels.width != m_Device.width
            || m_CachedPixels.height != m_Device.height)) {

        free(m_CachedPixels.pixels);
        m_CachedPixels.pixels = NULL;
    }

    if (!m_CachedPixels.pixels) {
        m_CachedPixels.width  = m_Device.width;
        m_CachedPixels.height = m_Device.height;

        m_CachedPixels.pixels = (uint8_t *)malloc(m_CachedPixels.width
                                                  * m_CachedPixels.height * 4);
    }

    /* ReadPixels() doesn't work with multisampled framebuffers */
    GLint current;

    GL_CALL(GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &current));
    GL_CALL(BindFramebuffer(GL_READ_FRAMEBUFFER, m_GLObjects.fbo));
    GL_CALL(ReadPixels(0, 0, m_Device.width, m_Device.height, GL_RGBA,
                       GL_UNSIGNED_BYTE, m_CachedPixels.pixels));
    GL_CALL(BindFramebuffer(GL_READ_FRAMEBUFFER, current));

    return m_CachedPixels.pixels;
}

bool Canvas3DContext::createFBO(int width, int height)
{
    /*
        Create a WebGL context with passthrough program
    */
    if (!m_GLState) {
        m_GLState = new GLState(Interface::__NidiumUI, true, true);
        m_GLState->setShared(false);
    }

    GL_CALL(Enable(GL_MULTISAMPLE));

    /*
        Following call are made on the newly created OpenGL Context
    */
    GL_CALL(GenTextures(1, &m_GLObjects.texture));
    GL_CALL(BindTexture(GL_TEXTURE_2D, m_GLObjects.texture));

    GL_CALL(TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                          GL_LINEAR));
    GL_CALL(TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                          GL_LINEAR));

    /* Allocate memory for the new texture */
    GL_CALL(TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0,
                       GL_RGBA, GL_UNSIGNED_BYTE, NULL));

    GL_CALL(BindTexture(GL_TEXTURE_2D, 0));

    /* Generate the FBO */
    GL_CALL(GenFramebuffers(1, &m_GLObjects.fbo));
    GL_CALL(BindFramebuffer(GL_FRAMEBUFFER, m_GLObjects.fbo));

    /* Set the FBO backing store using the new texture */
    GL_CALL(FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                 GL_TEXTURE_2D, m_GLObjects.texture, 0));

    if (!validateCurrentFBO()) {
        ndm_log(NDM_LOG_ERROR, "Canvas3DContext", "Failed on FBO step 1");
        exit(1);
        return false;
    }

    GL_CALL(GenFramebuffers(1, &m_GLObjects.fbo_sampled));
    GL_CALL(BindFramebuffer(GL_FRAMEBUFFER, m_GLObjects.fbo_sampled));

    /* Generate color render buffer */
    GL_CALL(GenRenderbuffers(1, &m_GLObjects.colorbuffer));
    GL_CALL(BindRenderbuffer(GL_RENDERBUFFER, m_GLObjects.colorbuffer));
    GL_CALL(RenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA8,
                                           width, height));
    GL_CALL(FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                    GL_RENDERBUFFER,
                                    m_GLObjects.colorbuffer));

    /* Generate depth render buffer */
    GL_CALL(GenRenderbuffers(1, &m_GLObjects.renderbuffer));
    GL_CALL(BindRenderbuffer(GL_RENDERBUFFER, m_GLObjects.renderbuffer));
    GL_CALL(RenderbufferStorageMultisample(GL_RENDERBUFFER, 4,
                                           GL_DEPTH24_STENCIL8, width, height));
    GL_CALL(FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                    GL_RENDERBUFFER,
                                    m_GLObjects.renderbuffer));
    GL_CALL(FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT,
                                    GL_RENDERBUFFER,
                                    m_GLObjects.renderbuffer));

    if (!validateCurrentFBO()) {
        ndm_log(NDM_LOG_ERROR, "Canvas3DContext", "Failed on FBO step 2");
        exit(1);
        return false;
    }

    GL_CALL(BindRenderbuffer(GL_RENDERBUFFER, 0));
    GL_CALL(ClearColor(0., 0., 0., 0.));

    GL_CALL(Viewport(0, 0, width, height));

    GL_CALL(Enable(GL_PROGRAM_POINT_SIZE));

    /*
        Vertex Array Buffer are required in GL3.0+. It has the vertex
        attributes of the application : it's kept when the size changes.
    */
    if (!m_GLObjects.vao) {
        GL_CALL(GenVertexArrays(1, &m_GLObjects.vao));
        GL_CALL(BindVertexArray(m_GLObjects.vao));
    }

    GL_CALL(FrontFace(GL_CCW));

    // Cull face is disable by default on WebGL
    GL_CALL(Disable(GL_CULL_FACE));

    return true;
}

// }}}
#endif

/* Returns the size in device pixel */
void Canvas3DContext::getSize(int *width, int *height) const
{
    if (width) *width = m_Device.width;
    if (height) *height = m_Device.height;
}

} // namespace Graphics
} // namespace Nidium
