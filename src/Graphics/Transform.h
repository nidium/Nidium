/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_transform_h__
#define graphics_transform_h__

#include <stdint.h>

#include "include/core/SkMatrix.h"

#include "Graphics/Geometry.h"

namespace Nidium {
namespace Graphics {

/*
    The transform of a style : a list of functions of CSS, made one matrix. What a percentage of the size of the box
    moves is apart (|xw| : of its width, along x), so that nothing is worked out again when the size changes.
*/
struct StyleTransform
{
    /* There is one, that may do nothing : the box is what its absolute children are placed from */
    bool set = false;
    /* The fourteen numbers below are in the order the host of Stylo gives them (DisplayTree::Styler::read()).
       x' = a x + c y + x, y' = b x + d y + y */
    float a = 1, b = 0, c = 0, d = 1;
    float x = 0, y = 0;
    float xw = 0, yw = 0, xh = 0, yh = 0;
    /* Its origin : points, then parts of the size */
    float originX = 0, originY = 0, originW = 0.5, originH = 0.5;

    bool operator==(const StyleTransform &) const = default;

    /* |values| : whether there is one, then the fourteen numbers */
    static StyleTransform From(const float *values)
    {
        return { values[0] != 0, values[1], values[2], values[3], values[4], values[5], values[6], values[7],
                 values[8], values[9], values[10], values[11], values[12], values[13], values[14] };
    }

    bool isIdentity() const
    {
        return a == 1 && b == 0 && c == 0 && d == 1 && x == 0 && y == 0 && xw == 0 && yw == 0 && xh == 0 && yh == 0;
    }

    /* Nothing is left of what it's applied to */
    bool isFlat() const
    {
        return a * d - b * c == 0;
    }

    SkMatrix matrix(float left, float top, float width, float height) const
    {
        const float fromX = left + originX + originW * width, fromY = top + originY + originH * height;
        SkMatrix matrix   = SkMatrix::MakeAll(a, c, fromX + x + xw * width + xh * height,
                                              b, d, fromY + y + yw * width + yh * height, 0, 0, 1);

        return matrix.preTranslate(-fromX, -fromY);
    }
};

/*
    How a canvas is moved, scaled and turned once it's laid out, with all it has : nothing of the layout changes. The
    angle is in degrees, clockwise; the origin, that stays where it is, in parts of the size of the canvas.
*/
struct CanvasTransform
{
    double translateX = 0, translateY = 0;
    double scaleX = 1, scaleY = 1;
    double rotation = 0;
    double originX = 0.5, originY = 0.5;
    /* The one of the style of its box, applied first */
    StyleTransform style;

    bool operator==(const CanvasTransform &) const = default;

    /* Wherever its origin is */
    bool isIdentity() const
    {
        return translateX == 0 && translateY == 0 && scaleX == 1 && scaleY == 1 && rotation == 0
               && style.isIdentity();
    }
};

/*
    What a canvas with a transform and all it has are drawn in, made by the walk of a frame. The places of the canvases,
    and their clips, are the ones of the layout : |own| goes from there to the scope around it, |toWindow| to the window.
*/
struct TransformScope
{
    SkMatrix own, toWindow;
    /*
        |onPixels| : no transform of a canvas, but what puts the box of one that is kept on the pixels of the display
        (KeptTextures::OnPixels()). |asked| is |toWindow| without any of these : what the mouse and the scale of a texture follow.
    */
    bool onPixels = false;
    SkMatrix asked;
    /* The scope around it, null for the window */
    const TransformScope *outer;
    /* What clips it, in the scope around it */
    bool clips;
    Rect clip;
    /* Another one when something of it, or of the ones around it, changes */
    uint64_t id;
    /*
        In what moves as a whole (Context::movesAsOne()) : what clips it there, and the same as |id| for what is in there
        only. Not |whole| for the transform of what moves, nor out of it.
    */
    bool whole         = false;
    bool clippedInside = false;
    Rect inside        = {};
    uint64_t innerId   = 0;

    /*
        Once for all that is drawn in it, by the frame that goes through the list (Context::measureScopes()) : |toWindow| in pixels, the
        scales of |toWindow| and of |asked|. |straight| : nothing is turned up to the window, and |seen| is what the clips
        around it leave, in its own pixels.
    */
    SkMatrix pixels;
    float scale = 1, askedScale = 1;
    bool straight = false;
    SkRect seen;

    /* A point of the window in the layout. False when what is there is clipped */
    bool fromWindow(double *x, double *y) const;
};

} // namespace Graphics
} // namespace Nidium

#endif
