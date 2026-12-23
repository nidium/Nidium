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
    How a canvas is moved, scaled and turned once it's laid out, with all it has : nothing of the layout changes. The
    angle is in degrees, clockwise; the origin, that stays where it is, in parts of the size of the canvas.
*/
struct CanvasTransform
{
    double translateX = 0, translateY = 0;
    double scaleX = 1, scaleY = 1;
    double rotation = 0;
    double originX = 0.5, originY = 0.5;

    bool operator==(const CanvasTransform &) const = default;

    /* Wherever its origin is */
    bool isIdentity() const
    {
        return translateX == 0 && translateY == 0 && scaleX == 1 && scaleY == 1 && rotation == 0;
    }
};

/*
    What a canvas with a transform and all it has are drawn in, made by the walk of a frame. The places of the canvases,
    and their clips, are the ones of the layout : |own| goes from there to the scope around it, |toWindow| to the window.
*/
struct TransformScope
{
    SkMatrix own, toWindow;
    /* The scope around it, null for the window */
    const TransformScope *outer;
    /* What clips it, in the scope around it */
    bool clips;
    Rect clip;
    /* Another one when something of it, or of the ones around it, changes */
    uint64_t id;

    /* A point of the window in the layout. False when what is there is clipped */
    bool fromWindow(double *x, double *y) const;
};

} // namespace Graphics
} // namespace Nidium

#endif
