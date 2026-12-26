/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_capture_h__
#define graphics_capture_h__

#include <stdint.h>

#include "include/core/SkData.h"
#include "include/core/SkRefCnt.h"

namespace Nidium {
namespace Graphics {

class CanvasHandler;

/*
    A canvas and all it has as an encoded image, at any scale : drawn again from what the canvases recorded, not read
    from the window. Whether it shows in the window, what clips it there and its transform don't matter.
*/
struct Capture
{
    enum Type
    {
        kPNG,
        kJPEG
    };

    /* The largest side Metal, Direct3D 11 and OpenGL all have, and what the pixels can weigh (256 MB) */
    static constexpr int kMaxSide    = 16384;
    static constexpr int kMaxPixels  = 64 * 1024 * 1024;

    /* Pixels in a point */
    float scale = 1;
    Type type   = kPNG;
    /* Of a JPEG, from 0 to 1 */
    float quality = 0.9f;
    /* 0xAARRGGBB, what is under the canvas */
    uint32_t background = 0;

    /* In pixels, once it's made */
    int width = 0, height = 0;

    /* The canvas has to be laid out. Null when it can't be made, |error| says why */
    sk_sp<SkData> make(CanvasHandler *canvas, const char **error);
};

} // namespace Graphics
} // namespace Nidium

#endif
