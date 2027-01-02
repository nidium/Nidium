/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_skiacontext_h__
#define graphics_skiacontext_h__

#include <stdint.h>
#include <stdlib.h>
#include <memory>
#include <vector>

#include "Graphics/CanvasHandler.h"
#include "Graphics/CanvasSurface.h"

#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkM44.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkPicture.h"
#include "include/core/SkPictureRecorder.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkSurface.h"

#include "Graphics/SkiaGPU.h"

class SkCanvas;
class SkData;
class SkFontMgr;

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
    BASELINE_MIDDLE,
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
    /* The dashes of the strokes : lengths of dashes and gaps (none : a line), and where they start */
    std::vector<SkScalar> m_LineDash;
    SkScalar m_LineDashOffset = 0;
    /* A text kept with the state, see Canvas2DContext::JSSetter_fontText() */
    std::string m_FontText;

    /*
        What is needed to give the same state to another SkCanvas, see
        SkiaContext::restoreCanvasState() : the clips (in the coordinates of
        the surface), the ones before |m_InheritedClips| being the ones of
        the previous state, and the matrix this state had when the next
        one was saved.
    */
    std::vector<SkPath> m_Clips;
    size_t m_InheritedClips = 0;
    SkM44 m_SavedMatrix;

    struct _State *next = nullptr;
};

/*
    What was drawn on a context without surface, and what the compositor
    needs to know of it to draw it in the window
*/
struct CanvasRecord
{
    /* What drawing a path again costs, see SkiaContext::willDraw() */
    static constexpr int kPathCost = 8;

    sk_sp<SkPicture> picture;
    /* What was drawn, see SkiaContext::willDraw() */
    int cost     = 0;
    int draws    = 0;
    bool layered = false;
    /*
        The frames |picture| was composed without changing. Kept when its
        texture is given back : the canvas that shows again is known to be
        still, its texture is drawn again at once (see cache()).
    */
    int frames = 0;

    /*
        It draws things over each other : translucent, it has to be drawn as
        a whole (in a layer). One shape doesn't : its opacity is the one of
        its paint.
    */
    bool needsLayer() const
    {
        return draws > 1 || layered;
    }

    /*
        For the compositor, once per frame : the record as an image, when
        drawing it again at each frame costs more than keeping it drawn
        (paths, shadows, a lot of shapes, or several shapes of a translucent
        canvas) and it didn't change for a few frames.
    */
    sk_sp<SkImage> cache(bool translucent);
    /* cache() can give an image, now or after a few frames */
    bool isCostly(bool translucent) const;

    /* |picture| drawn in a texture by cache(), or null */
    sk_sp<SkImage> image() const;

    /* |picture| is another one : the texture of the one before is given back */
    void changed(const SkPicture *before);

    /*
        Once per frame, before the composition : the textures of the records
        that weren't composed for a few frames are given back (a canvas
        scrolled out, hidden, destroyed, or a record that changed), to be
        drawn again from the picture, without JS, if it shows again.
        |width|, |height| : the window, in pixels. No texture is much larger.
    */
    static void Sweep(int width, int height);
    /*
        After the composition : a texture waits to be given back, or a record to be still for long enough to have one. Only the
        frames that go through the canvases do it (Context::isAtRest()), so another one is needed.
    */
    static bool Waits();
    /* The textures are the ones of a GPU that is gone */
    static void ForgetImages();
    /* The memory they have */
    static size_t ImageBytes();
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
                                                        int width, int height,
                                                        float ratio = 0);

    /*
        Create a new SkiaContext backed by a Frame Buffer Object.

        The framebuffer must be provided.
        0 being the window framebuffer.
    */
    static SkiaContext *CreateWithFBOBackend(Frontend::Context *fctx,
                                               int width, int height,
                                               uint32_t fbo = 0);

    /*
        Create a new SkiaContext without surface : what is drawn is recorded,
        and picture() gives it to draw it somewhere else (the window, at
        each frame). It costs no texture and drawing on it is cheap, but it
        has no pixels : what needs them (reading, erasing a part, blending
        with what was drawn, a shader...) gives it a surface, for good, see
        useSurface(). So does being drawn again and again without being
        cleared, the record would grow for ever.
    */
    static SkiaContext *CreateRecording(int width, int height, float ratio = 0);

    /*
        The pixels of a unit : the ratio of the display, unless the canvas
        has a surface with its own size (1, CanvasHandler::setSurfaceSize())
    */
    float getPixelRatio() const
    {
        return m_Ratio;
    }

    bool isRecording() const
    {
        return m_Recorder != nullptr;
    }

    /* What was drawn, in the pixels of the surface the context doesn't have */
    sk_sp<SkPicture> picture();

    /* The same with what the compositor has to know, after picture() : see CanvasRecord */
    CanvasRecord &record()
    {
        return m_Record;
    }

    /*
        What was drawn, for who keeps it without the context : this one
        draws nothing more (see BoxContext)
    */
    CanvasRecord takeRecord();

    /*
        Stop recording : the context gets a surface with what was drawn, and
        the same state.
    */
    bool useSurface();

    void clear(uint32_t color);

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
    bool setSize(float width, float height);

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
    static SkiaGPU *GetGrContext(Frontend::Context *fctx = nullptr);
#ifdef NIDIUM_GRAPHITE
    /*
        The device was lost and the window has another one (WindowRenderer::recover()) : another context of Skia.
        The surfaces and the images of the previous one are to make again, DeviceGeneration() tells which ones.
    */
    static SkiaGPU *ReplaceGrContext(Frontend::Context *fctx);
#endif
    /* Changes with each device */
    static uint32_t DeviceGeneration();
    /* The surface is another one, with nothing in it : the state of the context is put back */
    void surfaceReplaced(const SkM44 &matrix);

    /* Another number of pixels in a point : what was drawn, the clips and the matrices are scaled */
    void setPixelRatio(float ratio);

    /*
        How much memory is kept to draw faster (the caches of Skia : textures,
        pictures decoded), in bytes : over it, what was used the longest ago
        is dropped. window.cacheBudget ; what it is without it depends on the
        platform.
    */
    static void SetCacheBudget(size_t bytes);
    static size_t GetCacheBudget();
    /* What these caches have now */
    static size_t GetCacheUsage();

    static uint32_t ParseColor(const char *str);
    static void GetStringColor(uint32_t color, char *out);


    /* How images are drawn (imageSmoothingEnabled, imageSmoothingQuality) */
    SkSamplingOptions getSampling() const;

    SkCanvas *getCanvas() const
    {
        if (m_RecordCanvas) {
            return m_RecordCanvas;
        }

        if (!m_CSurface) {
            return nullptr;
        }

        return m_CSurface.get()->getSkiaSurface()->getCanvas();
    }

    /* A context that records gets a surface */
    sk_sp<SkSurface> getSurface()
    {
        if (m_Recorder) {
            this->useSurface();
        }

        if (!m_CSurface) {
            return nullptr;
        }

        return m_CSurface.get()->getSkiaSurface();
    }

    /*
        Something is drawn. |cost| : what drawing it again costs, 1 for a
        rectangle. |flat| : nothing of it is drawn over something else of
        it (one shape, an image; not a text with its background).
    */
    void willDraw(int cost = 1, bool flat = true)
    {
        m_RecordDirty = true;
        m_Record.cost += cost;
        m_Record.draws++;

        if (!flat) {
            m_Record.layered = true;
        }
    }
    /* Called at each frame */
    void mark(uint64_t frame);

    double breakText(const char *str, size_t len, struct _Line lines[],
                     double maxWidth,
                     int *length = NULL);

    static sk_sp<SkSurface> CreateGLSurface(int width, int height,
        Frontend::Context *fctx, int fbo = 0);
#ifdef NIDIUM_WINDOW_RENDERER
    /*
        The context of the window draws in its next image.
        Called at the beginning of each frame. |dirty| : the part of this
        image that has to be drawn, the rest already shows the window (see
        WindowRenderer::nextSurface()).
    */
    bool useNextWindowSurface(SkRegion *dirty = nullptr);
#endif
    void flush();

    int readPixels(int top, int left, int width, int height, uint8_t *pixels);
    void drawPixels(uint8_t *pixels, int width, int height, int x, int y);
    void drawText(const char *text, double x, double y, bool stroke = false);
    void drawTextf(int x, int y, const char *text, ...);
    void drawImage(Image *image, double x, double y);
    void drawImage(Image *image, double x, double y, double width, double height);
    void drawImage(Image *image, double sx, double sy, double swidth, double sheight,
                double dx, double dy, double dwidth, double dheight);
    void drawRRect(const SkRRect &shape, int stroke);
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
    /* The dashes of what is stroked from now on, as setLineDash() of HTML : lengths in units of the context */
    void setLineDash(const std::vector<SkScalar> &dash);
    const std::vector<SkScalar> &getLineDash() const;
    void setLineDashOffset(double offset);
    double getLineDashOffset() const;
    void setGlobalAlpha(double value);
    void setGlobalComposite(const char *str);
    const char *getGlobalComposite() const;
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
    void roundRect(double x, double y, double width, double height, double radius);
    /*
        The shadow of a box with round corners, as box-shadow of CSS has it :
        around the box only (nothing under it), or inside it only with |inset|
    */
    void drawBoxShadow(const SkRRect &box,
                       double offsetX,
                       double offsetY,
                       double blur,
                       double spread,
                       uint32_t color,
                       bool inset);
    /*
        The borders of a box with round corners : |widths| and |colors| are
        the ones of its top, right, bottom and left sides, which meet on the
        line from the corner of the box to the one of what is inside
    */
    void drawBoxBorders(const SkRRect &box,
                        const double widths[4],
                        const uint32_t colors[4],
                        const BoxLine kinds[4] = kSolidLines);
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
    const char *getTextAlign() const;
    const char *getTextBaseline() const;

    void setFontText(const char *text)
    {
        m_State->m_FontText = text;
    }

    const std::string &getFontText() const
    {
        return m_State->m_FontText;
    }

    /* It draws in the framebuffer of the window (OpenGL) */
    bool m_InFramebuffer;

    ~SkiaContext();

    friend class CanvasHandler;


private:
    SkiaContext(std::shared_ptr<CanvasSurface> surface, float ratio);
    /* Recording, the size is in device pixels */
    SkiaContext(SkISize size, float ratio);

    void init();

    /* Start a record, with |content| already drawn */
    /* With what was drawn before, |scale| times bigger */
    void beginRecording(sk_sp<SkPicture> content, float scale = 1);
    /* The same, for a context that already drew : |matrix| is the one it had */
    void recordAgain(sk_sp<SkPicture> content, const SkM44 &matrix, float scale = 1);
    /* No clip at all : what is cleared is the whole canvas */
    bool hasClip() const
    {
        return !m_State->m_Clips.empty();
    }
    /*
        Give |canvas| (a new one) the states saved by save(), their clips
        and |matrix|.
    */
    void restoreCanvasState(SkCanvas *canvas, const SkM44 &matrix);

    void set2dContext(Binding::Canvas2DContext *ctx) {
        m_Attached2DContext = ctx;

    }

    /*
        Its surface can go to another canvas while its own isn't displayed :
        only when the canvas can paint again (CanvasHandler::canGiveSurface()),
        what was drawn once would be lost
    */
    bool canGiveSurface() const;

    static sk_sp<SkiaGPU> CreateGrContext(Frontend::Context *fctx);

    void initPaints();

    /*
        Current transformation, from the coordinates used by the application to the
        ones of the surface. |m_CurrentPath| is in surface coordinates.
    */
    SkMatrix getMatrix() const;

    /*
        Call |draw(canvas, paint)| for the shadow, if any, and for the shape itself
    */
    template <typename F>
    void drawWithShadow(const SkPaint &paint, F draw);
    void drawCurrentPath(const SkPaint &paint, bool shadow, bool stroked = false);
    void setShape(const SkRRect &rrect);
    SkPath getPath(bool stroked = false) const;
    template<typename F>
    void drawImageWithShadow(Image *image, const SkRect &dst, F draw);

    void surfaceIsGone();

    /* Use multisampling if it's worth it, see CanvasSurface::setMultisampling() */
    void updateMultisampling();

    struct _State *m_State;
    std::unique_ptr<SkPathBuilder> m_CurrentPath;
    /*
        What the current path is when it's one round rectangle or one circle, in surface coordinates, and the
        verbs it had then : it's something else once it has more. Skia draws, clips and blurs them with a
        shader of their own, but doesn't find them in a path that arc() or a transformation made.
    */
    struct
    {
        SkRRect rrect;
        int verbs = 0;
    } m_Shape;
    /* Number of paths drawn by the CPU since the last frame */
    int m_BigPaths = 0;
    std::shared_ptr<CanvasSurface> m_CSurface;

    /* A context that records has no surface */
    std::unique_ptr<SkPictureRecorder> m_Recorder;
    SkCanvas *m_RecordCanvas = nullptr;
    /* The size of the surface it would have */
    SkISize m_RecordSize = SkISize::MakeEmpty();
    float m_Ratio        = 1;
    /*
        Its picture is what was recorded when picture() was last called, the
        rest counts what was drawn since the canvas was cleared
    */
    CanvasRecord m_Record;
    /* Something was drawn since */
    bool m_RecordDirty = false;
    /* Times the picture was completed since the canvas was cleared */
    int m_RecordAppends = 0;

    double m_FontSkew;

    Binding::Canvas2DContext *m_Attached2DContext = nullptr;

};
// }}}

} // namespace Graphics
} // namespace Nidium

#endif
