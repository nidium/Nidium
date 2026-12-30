/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_kepttextures_h__
#define graphics_kepttextures_h__

#include <cstdint>
#include <memory>
#include <vector>

#include "include/core/SkImage.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkMatrix.h"
#include "include/core/SkRect.h"
#include "include/core/SkSurface.h"

namespace Nidium {
namespace Graphics {

class CanvasHandler;
struct LayerizeContext;

/* All of a canvas, drawn once */
struct KeptTexture
{
    sk_sp<SkImage> image;
    /* Its pixels for a point of the canvas, and what it has of it : in points, from the corner of the canvas */
    float scale   = 0;
    SkRect bounds = SkRect::MakeEmpty();
    size_t bytes  = 0;
};

/* A canvas that is kept (CanvasHandler::setKept()) */
struct Kept
{
    explicit Kept(CanvasHandler *canvas) : canvas(canvas)
    {
    }

    CanvasHandler *canvas;

    /* {{{ What is in it */
    /* Something of it changed since it was looked at (look()) : nothing below is true anymore */
    bool touched = true;
    /* The frame that touched it last, when that was, and how many did one after the other */
    uint64_t touchedFrame = 0, touchedAt = 0;
    int changes = 0;
    /* It can't be in a texture, or isn't worth one */
    bool refused = false;
    /* That's the only reason */
    bool tooSmall = false;
    /* How many canvases are drawn, an effect counts for many */
    int cost = 0;
    /* It has canvases that somebody else draws on, without a word : |signature| is what they show */
    bool foreign       = false;
    uint64_t signature = 0;
    /* Where the layout put all of it */
    uint64_t layout = 0;
    /* What is in it says where the window is dragged from */
    bool saysDrag = false;
    /* }}} */

    /* {{{ Its textures, null when there are none, or not anymore */
    /* The one of the scale it was shown at, and a small one, that is enough for a zoom out */
    KeptTexture sharp, small;
    /* }}} */

    /* {{{ Where the walk found it last */
    uint64_t seen = 0;
    SkMatrix matrix;
    float left = 0, top = 0;
    /* The pixels of the display a point of it takes */
    float wanted     = 0;
    uint64_t movedAt = 0;
    /* It moves, or did just now : its texture is what is drawn */
    bool moves = false;
    /* }}} */
};

/*
    The canvases that are drawn from a texture while they move, or what they are in does (will-change: transform) : a board of
    hundreds of pages that is panned and zoomed. Unlike what moves as a whole (Frontend::Context::movesAsOne()), the textures
    are made before it moves, stay when it stops, and the walk of a frame doesn't go into these canvases.

    What doesn't move is drawn as usual : the pixels are the ones it would have without all this, but for its sides, that are
    always on whole pixels (OnPixels()), and the expensive records (shadows) when it's shown smaller. Elsewhere they are kept in a texture of their size, that is shrunk, here they are
    drawn again (ComposeContext::inKept).
*/
class KeptTextures
{
public:
    KeptTextures() = default;
    ~KeptTextures();
    KeptTextures(const KeptTextures &)            = delete;
    KeptTextures &operator=(const KeptTextures &) = delete;

    void add(CanvasHandler *canvas);
    void remove(CanvasHandler *canvas);

    /* Something of what |canvas| draws is another. Nothing when no canvas is kept */
    static void Touched(CanvasHandler *canvas)
    {
        if (s_Count > 0) {
            Touch(canvas);
        }
    }

    /*
        Puts the sides of |box| on whole pixels, by changing |pixels| (from where |box| is to pixels) : what covers all of a canvas
        hides all of it only when their edge isn't in the middle of a pixel. A side moves by half a pixel at most, and there is at
        least a pixel in each direction. False when nothing had to change, or when it's turned.
        The window, the textures and toImage() all go through it, so the one that replaces another shows the same.
    */
    static bool OnPixels(SkMatrix *pixels, const SkRect &box);

    /* False when its layout isn't the one of its textures anymore. To call before the flag of Yoga is cleared */
    static bool CheckLayout(Kept *kept);

    /* {{{ The walk (CanvasHandler::layerize()) */
    /* |walk| : how many frames went through the canvases. |frame| : how many were run, what a surface is marked with */
    void startFrame(uint64_t walk, uint64_t frame, float ratio);
    /* The window has another size : all of it is drawn again, as when they move */
    void windowResized()
    {
        m_Resized = true;
    }
    /* A frame that doesn't go through the canvases (Context::isAtRest()) : time goes on for what changes from time to time */
    static void Rested()
    {
        s_Frame++;
    }
    /*
        The texture |kept| is drawn from at this frame, null : it's drawn as usual. |toWindow| : from where the layout puts it
        to the window, both in points.
    */
    const KeptTexture *textureFor(Kept *kept,
                                  const SkMatrix &toWindow,
                                  float left,
                                  float top);
    /* Of the canvases that were found, and of the ones that are drawn from a texture : see CanvasHandler::Whole */
    void count(const Kept *kept, bool drawn)
    {
        /* (a small one too : in a texture of what it's in, its sides wouldn't be on the pixels) */
        m_Cost += kept->refused && !kept->tooSmall ? 0 : kept->cost;
        m_Skipped += drawn ? kept->cost : 0;
    }
    /* It has a texture, or will */
    bool isStill(const Kept *kept) const
    {
        return !kept->refused && !this->changesOften(kept);
    }
    size_t cost() const
    {
        return m_Cost;
    }
    size_t skipped() const
    {
        return m_Skipped;
    }
    /* }}} */

    /*
        Once the frame is drawn : makes some of the textures that are missing, the ones of the window first. True when there
        is more to do, or when something has to see that nothing moves anymore : another frame is needed. |info| : of the window.
    */
    bool finishFrame(const SkImageInfo &info);

    /* The GPU was lost, or the pixels of the display are others */
    void forget();

    /* The textures that were made */
    uint64_t made() const
    {
        return m_Made;
    }
    /* Pixels in a point, at this frame */
    float ratio() const
    {
        return m_Ratio;
    }
    size_t bytes() const
    {
        return m_Bytes;
    }

private:
    struct Look;

    static void Touch(CanvasHandler *canvas);
    static void TouchKept(Kept *kept);
    static uint64_t LayoutOf(const CanvasHandler *canvas,
                             uint64_t hash = 1,
                             bool itself   = true);
    static void LookIn(CanvasHandler *canvas, Look *look, bool itself);

    bool fresh(Kept *kept);
    void look(Kept *kept);
    bool changesOften(const Kept *kept) const;
    bool prepare(Kept *kept);
    bool make(Kept *kept, KeptTexture *into, float scale);
    bool makeRoom(size_t bytes, bool shown);
    void drop(KeptTexture *texture);

    std::vector<std::unique_ptr<Kept>> m_Kept;
    /* The ones that show in the frame */
    std::vector<Kept *> m_Shown;
    uint64_t m_Frame = 0, m_Now = 0;
    /* The one of the application, for CanvasContext::markFrame() */
    uint64_t m_Current = 0;
    /* The last frame where one moved */
    uint64_t m_MovedFrame = 0;
    /* When the scale of one changed */
    uint64_t m_ScaledAt = 0;
    /* When one moved */
    uint64_t m_MovedAt  = 0;
    float m_Ratio       = 1;
    /* Since the frame before */
    bool m_Resized = false;
    /* What can still be drawn without a texture in the frame : of what stopped, and of what has no texture that is good enough */
    int m_Settles = 0, m_Direct = 0;
    size_t m_Cost = 0, m_Skipped = 0;
    size_t m_Bytes = 0, m_Budget = 0;
    /* A window, in pixels of the display */
    float m_Window  = 0;
    uint64_t m_Made = 0;
    SkImageInfo m_Info;
    /* The last one that was drawn, until all are sent to the GPU */
    sk_sp<SkSurface> m_Last;

    static int s_Count;
    static uint64_t s_Frame;
};

} // namespace Graphics
} // namespace Nidium

#endif
