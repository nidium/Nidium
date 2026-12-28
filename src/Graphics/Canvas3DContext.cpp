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

#include <angle_entry_points.h>

using Nidium::Interface::UIInterface;
using Nidium::Interface::SystemInterface;

/* OES_draw_buffers_indexed, which <angle_entry_points.h> doesn't have */
extern "C" void GL_ColorMaskiOES(GLuint index, GLboolean r, GLboolean g, GLboolean b, GLboolean a);

namespace Nidium {
namespace Graphics {

/* GLES of ANGLE : nothing to do with the OpenGL context of nidium, when it has one */
#define GL_CALL(X)              \
    do {                        \
        if (this->useANGLE()) { \
            GL_##X;             \
        }                       \
    } while (false)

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
    const int kMaxSide = ANGLEContext::MaxSize();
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
    delete m_ANGLE;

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

    memset(&m_CachedPixels, 0, sizeof(m_CachedPixels));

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

/* See composeImage() */
uint32_t Canvas3DContext::getTextureID() const
{
    return 0;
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

/* Returns the size in device pixel */
void Canvas3DContext::getSize(int *width, int *height) const
{
    if (width) *width = m_Device.width;
    if (height) *height = m_Device.height;
}

} // namespace Graphics
} // namespace Nidium
