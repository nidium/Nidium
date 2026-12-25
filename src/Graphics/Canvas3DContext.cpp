/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/Canvas3DContext.h"

#include "Graphics/CanvasHandler.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "SystemInterface.h"
#include "Core/Utils.h"

#include "Graphics/GLHeader.h"

#ifdef NIDIUM_WEBGL_ANGLE
#include <angle_entry_points.h>
#endif

using Nidium::Interface::UIInterface;
using Nidium::Interface::SystemInterface;

#ifdef NIDIUM_WEBGL_ANGLE
/* OES_draw_buffers_indexed, which <angle_entry_points.h> doesn't have */
extern "C" void GL_ColorMaskiOES(GLuint index, GLboolean r, GLboolean g, GLboolean b, GLboolean a);
#endif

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

/*
    A canvas can be given any size, a drawing buffer can't : past what the GPU
    takes (a texture of Metal bigger than its limit ends the process ; a small
    GPU stops at 4096, ANGLEContext::MaxSize()) or a
    reasonable amount of memory, the buffer is smaller than its canvas and
    stretched to it, as WebGL says (drawingBufferWidth tells). Scaled down by
    steps, as Chrome does.
*/
static void ClampDrawingBuffer(int *width, int *height)
{
#ifdef NIDIUM_WEBGL_ANGLE
    const int kMaxSide = ANGLEContext::MaxSize();
#else
    static const int kMaxSide = 16384;
#endif
    static const int64_t kMaxPixels = 64 * 1024 * 1024;

    int w = nidium_max(*width, 0), h = nidium_max(*height, 0);

    while (w > kMaxSide || h > kMaxSide || static_cast<int64_t>(w) * h > kMaxPixels) {
        w = nidium_max(static_cast<int>(w * 0.75), 1);
        h = nidium_max(static_cast<int>(h * 0.75), 1);
    }

    *width  = w;
    *height = h;
}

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
                                 v8::Isolate *cx,
                                 int width,
                                 int height,
                                 UIInterface *ui,
                                 const Attributes &attributes)
    : CanvasContext(handler), m_Flags(0), m_Attributes(attributes)
{
    m_Mode = CONTEXT_WEBGL;

#ifndef NIDIUM_WEBGL_ANGLE
    /* The framebuffer of createFBO() */
    m_Attributes         = Attributes();
    m_Attributes.stencil = true;
#endif

    memset(&m_CachedPixels, 0, sizeof(m_CachedPixels));
    memset(&m_GLObjects, 0, sizeof(m_GLObjects));

    float ratio = this->getPixelRatio();

    m_Device.width  = width * ratio;
    m_Device.height = height * ratio;
    ClampDrawingBuffer(&m_Device.width, &m_Device.height);

    this->createFBO(m_Device.width, m_Device.height);
    /* Its drawing buffer : its colors, and its depth and stencil (eight bytes a pixel) */
    this->setPixelBytes(static_cast<size_t>(m_Device.width)
                        * static_cast<size_t>(m_Device.height) * 8);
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

void Canvas3DContext::setSize(float width, float height)
{
    const float ratio = this->getPixelRatio();
    int deviceWidth   = ceilf(width * ratio - 0.001f);
    int deviceHeight  = ceilf(height * ratio - 0.001f);

    ClampDrawingBuffer(&deviceWidth, &deviceHeight);

    if (deviceWidth == m_Device.width && deviceHeight == m_Device.height) {
        return;
    }

    this->cleanUp();

    m_Device.width  = deviceWidth;
    m_Device.height = deviceHeight;

    this->createFBO(m_Device.width, m_Device.height);
    /* Its drawing buffer : its colors, and its depth and stencil (eight bytes a pixel) */
    this->setPixelBytes(static_cast<size_t>(m_Device.width)
                        * static_cast<size_t>(m_Device.height) * 8);
}

void Canvas3DContext::applyViewport()
{
    float ratio = m_DrawsInFramebuffer ? 1 : this->getPixelRatio();

    GL_CALL(Viewport(m_Viewport.x * ratio, m_Viewport.y * ratio,
                     m_Viewport.width * ratio, m_Viewport.height * ratio));
}

void Canvas3DContext::setViewport(int x, int y, int width, int height)
{
    /* Negative is an error of OpenGL, that changes nothing */
    if (width >= 0 && height >= 0) {
        m_Viewport = { x, y, width, height, true };
        this->applyViewport();
    } else {
        GL_CALL(Viewport(x, y, width, height));
    }
}

void Canvas3DContext::setDrawsInFramebuffer(bool framebuffer)
{
    if (framebuffer == m_DrawsInFramebuffer) {
        return;
    }

    m_DrawsInFramebuffer = framebuffer;

    /* gl.viewport() can be called before gl.bindFramebuffer() */
    if (m_Viewport.given && this->getPixelRatio() != 1) {
        this->applyViewport();
    }
}

void Canvas3DContext::resetViewport(int width, int height)
{
    /* Of nidium, in pixels : what the application gave was for another size */
    m_Viewport.given = false;

    GL_CALL(Viewport(0, 0, width, height));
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

    if (m_ANGLE->isLost()) {
        /* Nothing is left of it, until it's restored */
        info->empty = true;

        return nullptr;
    }

    if (!m_Attributes.preserveDrawingBuffer) {
        /*
            As on the web : what was drawn since the last frame is what is
            shown, and the application goes on in a buffer that is cleared.
            Two surfaces that are exchanged : the one that is shown stays as
            it is while nothing is drawn (the window can be drawn again from
            it), whatever the application reads meanwhile.
        */
        if (m_Drawn) {
            m_Drawn = false;
            m_ContentVersion++;

            if (m_ANGLE->present() && this->useANGLE()) {
                this->resetDrawingBuffer();
            }
        } else {
            /*
                Nothing to show, but what was asked goes to the GPU as it
                does when the web gets back to its loop : a sync object or
                a query nothing flushed would never be done
            */
            this->flush();
        }

        info->content = m_ContentVersion;

        return m_ANGLE->image();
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

    /*
        The application can have its own framebuffer bound, and with WebGL 2
        (OpenGL ES 3) one to read and one to draw, a buffer to read in, and
        rows that aren't the ones of the picture.
    */
    bool es3      = m_Attributes.version == 2 && this->useANGLE();
    GLenum target = es3 ? GL_READ_FRAMEBUFFER : GL_FRAMEBUFFER;
    GLint current = 0, buffer = 0, rowLength = 0, skipRows = 0, skipPixels = 0, alignment = 4;

    GL_CALL(GetIntegerv(es3 ? GL_READ_FRAMEBUFFER_BINDING : GL_FRAMEBUFFER_BINDING, &current));
    GL_CALL(BindFramebuffer(target, 0));

    if (es3) {
        GL_CALL(GetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &buffer));
        GL_CALL(GetIntegerv(GL_PACK_ROW_LENGTH, &rowLength));
        GL_CALL(GetIntegerv(GL_PACK_SKIP_ROWS, &skipRows));
        GL_CALL(GetIntegerv(GL_PACK_SKIP_PIXELS, &skipPixels));
        GL_CALL(BindBuffer(GL_PIXEL_PACK_BUFFER, 0));
        GL_CALL(PixelStorei(GL_PACK_ROW_LENGTH, 0));
        GL_CALL(PixelStorei(GL_PACK_SKIP_ROWS, 0));
        GL_CALL(PixelStorei(GL_PACK_SKIP_PIXELS, 0));
    }

    GL_CALL(GetIntegerv(GL_PACK_ALIGNMENT, &alignment));
    GL_CALL(PixelStorei(GL_PACK_ALIGNMENT, 4));
    GL_CALL(ReadPixels(0, 0, m_Device.width, m_Device.height, GL_RGBA,
                       GL_UNSIGNED_BYTE, m_CachedPixels.pixels));
    GL_CALL(PixelStorei(GL_PACK_ALIGNMENT, alignment));

    if (es3) {
        GL_CALL(PixelStorei(GL_PACK_ROW_LENGTH, rowLength));
        GL_CALL(PixelStorei(GL_PACK_SKIP_ROWS, skipRows));
        GL_CALL(PixelStorei(GL_PACK_SKIP_PIXELS, skipPixels));
        GL_CALL(BindBuffer(GL_PIXEL_PACK_BUFFER, buffer));
    }

    GL_CALL(BindFramebuffer(target, current));

    return m_CachedPixels.pixels;
}

/*
    The framebuffer of the context (0) is its surface : 4 samples per pixel
    resolved in an IOSurface, with a depth and a stencil buffer. A surface
    starts cleared (EGL_ROBUST_RESOURCE_INITIALIZATION_ANGLE).
*/
bool Canvas3DContext::recreateContext()
{
    delete m_ANGLE;
    m_ANGLE = nullptr;
    /* Another image, with nothing in it */
    m_ContentVersion++;

    return this->createFBO(m_Device.width, m_Device.height);
}

/*
    What a drawing buffer of WebGL starts with : nothing (opaque black when it
    has no alpha), a depth of one, a stencil of zero. ANGLE fills what it
    makes with zeros and nothing else : a depth of zero, so nothing passes the
    depth test until the application clears, which it doesn't have to, and a
    surface without alpha is opaque but for the samples it's resolved from
    (antialias) : a first clear that doesn't write the alpha (colorMask())
    left them at zero, which is what readPixels() read. It's also what a
    buffer that isn't preserved is again once it was shown.

    The state of the application is left as it is. With WebGL 2 (OpenGL ES
    3) : the framebuffer that is drawn in, nothing is cleared while
    discarding, and each color buffer can have its mask.
*/
void Canvas3DContext::resetDrawingBuffer()
{
    bool es3            = m_Attributes.version == 2;
    bool indexed        = this->hasIndexedColorMasks();
    GLenum target       = es3 ? GL_DRAW_FRAMEBUFFER : GL_FRAMEBUFFER;
    GLint framebuffer   = 0, stencil = 0, stencilMask = 0, stencilBackMask = 0;
    GLboolean mask[4]   = { GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE };
    GLfloat color[4]    = { 0, 0, 0, 0 };
    GLfloat depth       = 1;
    GLboolean depthMask = GL_TRUE;
    GLboolean scissor   = GL_IsEnabled(GL_SCISSOR_TEST);
    GLboolean discard   = es3 ? GL_IsEnabled(GL_RASTERIZER_DISCARD) : GL_FALSE;
    auto colorMask      = [indexed](GLboolean r, GLboolean g, GLboolean b, GLboolean a) {
        if (indexed) {
            /* The first one is the only one of the drawing buffer */
            GL_ColorMaskiOES(0, r, g, b, a);
        } else {
            GL_ColorMask(r, g, b, a);
        }
    };

    GL_GetIntegerv(es3 ? GL_DRAW_FRAMEBUFFER_BINDING : GL_FRAMEBUFFER_BINDING, &framebuffer);
    GL_GetBooleanv(GL_COLOR_WRITEMASK, mask);
    GL_GetFloatv(GL_COLOR_CLEAR_VALUE, color);
    GL_GetFloatv(GL_DEPTH_CLEAR_VALUE, &depth);
    GL_GetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    GL_GetIntegerv(GL_STENCIL_CLEAR_VALUE, &stencil);
    GL_GetIntegerv(GL_STENCIL_WRITEMASK, &stencilMask);
    GL_GetIntegerv(GL_STENCIL_BACK_WRITEMASK, &stencilBackMask);

    GL_BindFramebuffer(target, 0);
    GL_Disable(GL_SCISSOR_TEST);
    if (discard) {
        GL_Disable(GL_RASTERIZER_DISCARD);
    }

    colorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    GL_ClearColor(0, 0, 0, m_Attributes.alpha ? 0 : 1);
    GL_DepthMask(GL_TRUE);
    GL_ClearDepthf(1);
    GL_StencilMaskSeparate(GL_FRONT, 0xFFFFFFFF);
    GL_StencilMaskSeparate(GL_BACK, 0xFFFFFFFF);
    GL_ClearStencil(0);
    GL_Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    GL_ClearStencil(stencil);
    GL_StencilMaskSeparate(GL_FRONT, static_cast<GLuint>(stencilMask));
    GL_StencilMaskSeparate(GL_BACK, static_cast<GLuint>(stencilBackMask));
    GL_ClearDepthf(depth);
    GL_DepthMask(depthMask);
    GL_ClearColor(color[0], color[1], color[2], color[3]);
    colorMask(mask[0], mask[1], mask[2], mask[3]);

    if (scissor) {
        GL_Enable(GL_SCISSOR_TEST);
    }
    if (discard) {
        GL_Enable(GL_RASTERIZER_DISCARD);
    }
    GL_BindFramebuffer(target, framebuffer);
}

bool Canvas3DContext::createFBO(int width, int height)
{
    bool created = !m_ANGLE;

    if (!m_ANGLE) {
        ANGLEContext::Attributes attributes;

        attributes.alpha              = m_Attributes.alpha;
        attributes.depth              = m_Attributes.depth;
        attributes.stencil            = m_Attributes.stencil;
        attributes.antialias          = m_Attributes.antialias;
        attributes.premultipliedAlpha = m_Attributes.premultipliedAlpha;
        attributes.version            = m_Attributes.version == 2 ? 3 : 2;
        attributes.preserve           = m_Attributes.preserveDrawingBuffer;

        m_ANGLE = ANGLEContext::Create(width, height, attributes);

        if (!m_ANGLE) {
            ndm_log(NDM_LOG_ERROR, "Canvas3DContext", "Can't create a WebGL context");
            return false;
        }
    } else if (!m_ANGLE->setSize(width, height)) {
        ndm_log(NDM_LOG_ERROR, "Canvas3DContext", "Can't resize the WebGL context");
        return false;
    }

    if (created) {
        m_DrawsInFramebuffer = false;
        this->resetViewport(width, height);
    } else if (!m_Handler || !m_Handler->hasSurfaceSize()) {
        /*
            A new size changes nothing of the state of a context, as WebGL
            says, but for a canvas of nidium that follows its layout : it's
            resized by the layout, not by the application, which leaves its
            viewport alone (the first one is given a size of 1 by 1).
        */
        this->resetViewport(width, height);
    }

    if (this->useANGLE()) {
        this->resetDrawingBuffer();

        if (m_ANGLE->present() && this->useANGLE()) {
            /* Two surfaces : the one that is shown first, then the one that is drawn in */
            this->resetDrawingBuffer();
        }

        m_Drawn = false;
    }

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

    /* The scissor of the application clips a blit too : only its part was copied */
    GLboolean scissor = GL_FALSE;

    GL_CALL_RET(IsEnabled(GL_SCISSOR_TEST), scissor);

    if (scissor) {
        GL_CALL(Disable(GL_SCISSOR_TEST));
    }

    GL_CALL(BlitFramebuffer(0, 0, m_Device.width, m_Device.height, 0, 0,
                            m_Device.width, m_Device.height,
                            GL_COLOR_BUFFER_BIT, GL_NEAREST));

    if (scissor) {
        GL_CALL(Enable(GL_SCISSOR_TEST));
    }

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
        Core::Utils::Exit(1);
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
        Core::Utils::Exit(1);
        return false;
    }

    GL_CALL(BindRenderbuffer(GL_RENDERBUFFER, 0));
    GL_CALL(ClearColor(0., 0., 0., 0.));
    /* New buffers have anything in them */
    GL_CALL(Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT));

    /* As with ANGLE : the viewport of a canvas with its own surface size is the one of the application */
    if (!m_GLObjects.vao || !m_Handler || !m_Handler->hasSurfaceSize()) {
        this->resetViewport(width, height);
    }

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
