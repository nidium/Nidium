/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_canvas3dcontext_h__
#define graphics_canvas3dcontext_h__

#include <stdint.h>

#include "Graphics/CanvasContext.h"
#ifdef NIDIUM_WEBGL_ANGLE
#include "Graphics/ANGLEContext.h"
#endif

namespace Nidium {
namespace Interface {
class UIInterface;
}
namespace Graphics {

class CanvasHandler;

/*
    The context attributes of WebGL : what getContext("webgl", { ... }) asks
    for, with the defaults of the web. With ANGLE only : on the OpenGL of the
    system a context has everything, whatever is asked.
*/
struct WebGLAttributes
{
    bool alpha = true;
    bool depth = true;
    bool stencil = false;
    bool antialias = true;
    bool premultipliedAlpha = true;
    /*
        A canvas of nidium keeps what was drawn in it, unless it's asked not
        to. False is the default of the web, which the <canvas> of the DOM
        gives : the buffer is cleared once it was shown (two surfaces, see
        composeImage()).
    */
    bool preserveDrawingBuffer = true;
    /* 1 or 2 : getContext("webgl"), getContext("webgl2"). Not something an application gives */
    int version = 1;
};

class Canvas3DContext : public CanvasContext
{
public:
    enum FLags
    {
        kUNPACK_FLIP_Y_WEBGL_Flag            = 1 << 0,
        kUNPACK_PREMULTIPLY_ALPHA_WEBGL_Flag = 1 << 1
    };

    using Attributes = WebGLAttributes;

    /*
        width and height is in logical pixel
    */
    Canvas3DContext(CanvasHandler *handler,
                    v8::Isolate *cx,
                    int width,
                    int height,
                    Interface::UIInterface *ui,
                    const Attributes &attributes);
    virtual ~Canvas3DContext();

    virtual void translate(double x, double y) override;
    virtual void setSize(float width, float height, bool redraw = true) override;
    virtual void
    setScale(double x, double y, double px = 1, double py = 1) override;
    virtual void clear(uint32_t color = 0x00000000) override;
    virtual void flush() override;
    virtual uint32_t getTextureID() const override;

#ifdef NIDIUM_WEBGL_ANGLE
    /* What was drawn, in the IOSurface of the context (see ANGLEContext) */
    sk_sp<SkImage> composeImage(Composed *info) override;

    /*
        To call before the GL_Xxx() functions of ANGLE : makes the context
        current. False if there is none, nothing can be called then.
    */
    bool useANGLE()
    {
        m_NeedsFlush = true;

        return m_ANGLE && m_ANGLE->makeCurrent();
    }

    /* Something was drawn in the drawing buffer : it's what the next frame shows */
    void drawingBufferChanged()
    {
        m_Drawn = true;
    }
#endif

    /*
        gl.viewport(). In the drawing buffer the units are the ones of the
        canvas (points, when it follows its layout). In a framebuffer of the
        application they are its pixels : a texture has no points.
    */
    void setViewport(int x, int y, int width, int height);
    /*
        Where the application draws from now on : in the drawing buffer, or in
        a framebuffer it made. The viewport it gave may not be the same pixels.
    */
    void setDrawsInFramebuffer(bool framebuffer);

    /* Returns the size in device pixel */
    virtual void getSize(int *width, int *height) const override;

    /* What the context has : what was asked for with ANGLE, everything otherwise */
    const Attributes &getAttributes() const
    {
        return m_Attributes;
    }

    /*
        Read pixels from the underlying buffer
        Memory can be modified but not free'd
    */
    virtual uint8_t *getPixels() override;

    /*
        The framebuffer to draw on. With OpenGL |m_GLObjects.fbo| is only a
        copy of it (see flush()), with ANGLE it's the one of the surface (0).
    */
    uint32_t getFrameBufferID() const
    {
        return m_GLObjects.fbo_sampled;
    }

    void setFlag(uint32_t flag)
    {
        m_Flags = flag;
    }

    uint32_t getFlag() const
    {
        return m_Flags;
    }

    void removeFlag(uint32_t flag)
    {
        m_Flags &= ~flag;
    }

    void addFlag(uint32_t flag)
    {
        m_Flags |= flag;
    }

    bool hasFlag(uint32_t flag)
    {
        return m_Flags & flag;
    }
    /*
        A context that was lost (WEBGL_lose_context), called by its canvas
        from the loop : its webglcontextlost event was fired (and canceled
        or not, which tells if it can be restored), then the time to restore
        it came (false : it wasn't)
    */
    virtual void contextLostEventFired(bool prevented)
    {
    }

    virtual bool restoreLostContext()
    {
        return false;
    }

protected:
#ifdef NIDIUM_WEBGL_ANGLE
    /* Another context of OpenGL, as a new one : nothing is left of the state nor of the objects */
    bool recreateContext();
#endif

private:
    /*
        width and height are in device pixel
    */
    bool createFBO(int width, int height);
    void cleanUp();
    void applyViewport();
    /* The whole drawing buffer, in device pixel */
    void resetViewport(int width, int height);

    struct
    {
        uint32_t fbo;
        uint32_t texture;
        uint32_t vao;
        uint32_t renderbuffer;
        uint32_t colorbuffer;

        uint32_t fbo_sampled;
    } m_GLObjects;

    struct
    {
        /*
            int device pixel
        */
        int width;
        int height;
    } m_Device;

    uint32_t m_Flags;
    Attributes m_Attributes;

    /* What the application gave to gl.viewport(), as it gave it. Not given : the one of nidium */
    struct
    {
        int x;
        int y;
        int width;
        int height;
        bool given;
    } m_Viewport = { 0, 0, 0, 0, false };
    bool m_DrawsInFramebuffer = false;

    struct
    {
        int width;
        int height;

        uint8_t *pixels;
    } m_CachedPixels;

#ifdef NIDIUM_WEBGL_ANGLE
    ANGLEContext *m_ANGLE = nullptr;
    /* A function of ANGLE was called since flush() */
    bool m_NeedsFlush = true;
    /* Changes each time something was called since the last frame, see composeImage() */
    uint64_t m_ContentVersion = 0;
    /* A drawing buffer that isn't preserved : something was drawn in it since it was shown */
    bool m_Drawn = false;

    /* What a drawing buffer of WebGL starts with, the state of the application is left as it is */
    void resetDrawingBuffer();

protected:
    /* OES_draw_buffers_indexed is enabled : colorMask() isn't the mask of one buffer anymore */
    virtual bool hasIndexedColorMasks() const
    {
        return false;
    }
#endif
};

} // namespace Graphics
} // namespace Nidium

#endif
