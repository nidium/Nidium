/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_skiacontext_h__
#define graphics_skiacontext_h__

#include <stdint.h>
#include <stdlib.h>

#include "Graphics/CanvasHandler.h"
#include "Graphics/CanvasSurface.h"

#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkSurface.h"

class SkCanvas;
class SkData;
class SkFontMgr;
class GrDirectContext;

namespace Nidium {
namespace Binding {
class JSDocument;
class JSCanvasPattern;
class Canvas2DContext;
}
namespace Graphics {

class Image;
class Gradient;
class GLContext;


typedef struct _Shadow
{
    double m_X;
    double m_Y;
    double m_Blur;
    SkColor m_Color;
} Shadow_t;

struct _Line
{
    const char *m_Line;
    size_t m_Len;
};

enum _Baseline
{
    BASELINE_ALPHABETIC,
    BASELINE_TOP,
    BASELINE_HANGING,
    BASELINE_MIDDLE,
    BASELINE_IDEOGRAPHIC,
    BASELINE_BOTTOM
};

enum _TextAlign
{
    TEXT_ALIGN_LEFT,
    TEXT_ALIGN_CENTER,
    TEXT_ALIGN_RIGHT
};

/* What is saved & restored by save() and restore(), in addition to SkCanvas state */
struct _State
{
    SkPaint m_Paint;
    SkPaint m_PaintStroke;
    SkFont m_Font;
    enum _Baseline m_Baseline   = BASELINE_ALPHABETIC;
    enum _TextAlign m_TextAlign = TEXT_ALIGN_LEFT;
    Shadow_t m_Shadow           = { 0, 0, 0, 0 };
    uint8_t m_GlobalAlpha       = 255;
    /* See setSmooth() */
    int m_Smooth = 0;

    struct _State *next = nullptr;
};

class SkiaContext
{

public:
    friend class CanvasSurface;
    friend class Binding::Canvas2DContext;

    /*
        Create a new SkiaContext backed by an OpenGL texture.

        A new texture is also created
    */
    static SkiaContext *CreateWithTextureBackend(Frontend::Context *fctx,
                                                        int width, int height);

    /*
        Create a new SkiaContext backed by a Frame Buffer Object.

        The framebuffer must be provided.
        0 being the window framebuffer.
    */
    static SkiaContext *CreateWithFBOBackend(Frontend::Context *fctx,
                                               int width, int height,
                                               uint32_t fbo = 0);

    /*
        Returns the underlying OpenGL texture id
    */
    uint32_t getOpenGLTextureId();

    /*
        Change the underlying canvas size.
        This internally recreate a new SkSurface.

        Reference to old SkSurface should be updated

        Size are logical pixels units
    */
    bool setSize(float width, float height, bool redraw = true);

    /*
        Ask Skia to reset its internal GL state in case we have altered it
    */
    void resetGrBackendContext(uint32_t flag = 0);


    /*
        Give access to the fonts of the system
    */
    static SkFontMgr *GetFontMgr();

    /*
        Create a font from the content of a TTF, OTF, ... file
    */
    static sk_sp<SkTypeface> CreateTypeface(const void *data, size_t len);

    /*
        Get Skia GPU context.
        It's lazy created if it's not yet created and |fctx| is set
    */
    static GrDirectContext *GetGrContext(Frontend::Context *fctx = nullptr);

    static uint32_t ParseColor(const char *str);
    static void GetStringColor(uint32_t color, char *out);


    SkCanvas *getCanvas() const
    {
        if (!m_CSurface) {
            return nullptr;
        }

        return m_CSurface.get()->getSkiaSurface()->getCanvas();
    }

    sk_sp<SkSurface> getSurface()
    {
        if (!m_CSurface) {
            return nullptr;
        }

        return m_CSurface.get()->getSkiaSurface();
    }

    /* Called at each frame */
    void mark(uint64_t frame);

    double breakText(const char *str, size_t len, struct _Line lines[],
                     double maxWidth,
                     int *length = NULL);

    static sk_sp<SkSurface> CreateGLSurface(int width, int height,
        Frontend::Context *fctx, int fbo = 0);
    void flush();

    int readPixels(int top, int left, int width, int height, uint8_t *pixels);
    void drawPixels(uint8_t *pixels, int width, int height, int x, int y);
    void drawText(const char *text, double x, double y, bool stroke = false);
    void drawTextf(int x, int y, const char *text, ...);
    void drawImage(Image *image, double x, double y);
    void drawImage(Image *image, double x, double y, double width, double height);
    void drawImage(Image *image, int sx, int sy, int swidth, int sheight,
                double dx, double dy, double dwidth, double dheight);
    void drawRect(double x, double y, double width, double height, int stroke);
    void drawRect(double x, double y, double width, double height,
        double rx, double ry, int stroke);
    void drawLine(double x1, double y1, double x2, double y2);

    uint32_t getFillColor() const;
    uint32_t getStrokeColor() const;
    double getLineWidth() const;
    double getMiterLimit() const;
    double getGlobalAlpha() const;

    double getShadowOffsetX() const
    {
        return m_State->m_Shadow.m_X;
    }

    double getShadowOffsetY() const
    {
        return m_State->m_Shadow.m_Y;
    }

    double getShadowBlur() const
    {
        return m_State->m_Shadow.m_Blur;
    }

    uint32_t getShadowColor() const
    {
        return m_State->m_Shadow.m_Color;
    }

    const char *getLineCap() const;
    const char *getLineJoin() const;

    int getWidth();
    int getHeight();

    int getSmooth() const;

    void setShadowOffsetX(double x);
    void setShadowOffsetY(double y);
    void setShadowBlur(double blur);
    void setShadowColor(const char *str);
    void setSmooth(bool val, const int quality = 2);
    void setFontSize(double size);
    void setFontStyle(const char *style);
    void setFontSkew(double val) {
        m_FontSkew = val;
    }
    void setFillColor(const char *str);
    void setFillColor(Gradient *gradient);
    void setFillColor(Binding::JSCanvasPattern *pattern);
    void setFillColor(uint32_t color);
    void setStrokeColor(const char *str);
    void setStrokeColor(Gradient *gradient);
    void setStrokeColor(uint32_t color);
    void setLineWidth(double size);
    void setMiterLimit(double size);
    void setGlobalAlpha(double value);
    void setGlobalComposite(const char *str);
    void setLineCap(const char *capStyle);
    void setLineJoin(const char *joinStyle);
    void setFontType(const char *str, Binding::JSDocument *doc = NULL);
    bool setFontFile(const char *str);

    void clearRect(double, double, double, double);

    /* Shapes */
    void beginPath();
    void moveTo(double x, double y);
    void lineTo(double x, double y);
    void fill();
    void stroke();
    void closePath();
    void clip();
    void rect(double x, double y, double width, double height);
    void arc(double x, double y, double r, double startAngle, double endAngle, int CCW);
    void arcTo(double x1, double y1, double x2, double y2, double r);
    void quadraticCurveTo(double cpx, double cpy, double x, double y);
    void bezierCurveTo(
        double cpx, double cpy, double cpx2, double cpy2, double x, double y);
    void rotate(double angle);
    void scale(double x, double y);
    void translate(double x, double y);
    void skew(double x, double y);
    void transform(double scalex,
                   double skewx,
                   double skewy,
                   double scaley,
                   double translatex,
                   double translatey,
                   int set);
    void save();
    void restore();
    void itransform(double scalex,
                    double skewy,
                    double skewx,
                    double scaley,
                    double translatex,
                    double translatey);
    double measureText(const char *str, size_t length);
    bool SkPathContainsPoint(double x, double y);
    void
    getPathBounds(double *left, double *right, double *top, double *bottom);
    void textAlign(const char *mode);
    void textBaseline(const char *mode);

    enum BindMode
    {
        BIND_NO,
        BIND_GL,
        BIND_OFFSCREEN,
        BIND_ONSCREEN
    } m_CanvasBindMode;

    ~SkiaContext();

    friend class CanvasHandler;
    friend class JSCanvas;


private:
    SkiaContext(std::shared_ptr<CanvasSurface> surface);

    void set2dContext(Binding::Canvas2DContext *ctx) {
        m_Attached2DContext = ctx;

    }

    static sk_sp<GrDirectContext> CreateGrContext(GLContext *glcontext);

    void initPaints();

    /*
        Current transformation, from the coordinates used by the application to the
        ones of the surface. |m_CurrentPath| is in surface coordinates.
    */
    SkMatrix getMatrix() const;
    SkSamplingOptions getSampling() const;

    /*
        Call |draw(canvas, paint)| for the shadow, if any, and for the shape itself
    */
    template <typename F>
    void drawWithShadow(const SkPaint &paint, F draw);
    void drawCurrentPath(const SkPaint &paint, bool shadow);
    template <typename F>
    void drawImageWithShadow(Image *image, F draw);

    void surfaceIsGone();

    /* Use multisampling if it's worth it, see CanvasSurface::setMultisampling() */
    void updateMultisampling();

    struct _State *m_State;
    std::unique_ptr<SkPathBuilder> m_CurrentPath;
    /* Number of paths drawn by the CPU since the last frame */
    int m_BigPaths = 0;
    std::shared_ptr<CanvasSurface> m_CSurface;

    double m_FontSkew;

    Binding::Canvas2DContext *m_Attached2DContext = nullptr;

};
// }}}

} // namespace Graphics
} // namespace Nidium

#endif
