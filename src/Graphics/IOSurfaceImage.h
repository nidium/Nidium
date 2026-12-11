/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_iosurfaceimage_h__
#define graphics_iosurfaceimage_h__

#include <stdint.h>

#include "include/core/SkImage.h"
#include "include/core/SkRefCnt.h"

typedef struct __IOSurface *IOSurfaceRef;

namespace Nidium {
namespace Graphics {

/*
    What something else than Skia draws (ANGLE for WebGL, Dawn for WebGPU,
    each with its own queue of commands) is given to Skia as an IOSurface :
    memory of the GPU that several users can have as a texture. This is the
    image of one for the Skia context of nidium : a texture of Metal, or a
    rectangle texture of OpenGL. Nothing is copied, the image follows what is
    drawn in the surface.
*/
class IOSurfaceImage
{
public:
    enum Format {
        kBGRA8_Format,
        kRGBA8_Format,
        kRGBA16F_Format,
    };

    /* A new surface, to release with CFRelease(). Null when it can't be made */
    static IOSurfaceRef CreateSurface(int width, int height, Format format);

    IOSurfaceImage() = default;
    ~IOSurfaceImage()
    {
        this->reset();
    }

    IOSurfaceImage(const IOSurfaceImage &) = delete;
    IOSurfaceImage &operator=(const IOSurfaceImage &) = delete;

    /*
        The image of |surface|, made the first time and until reset().
        |bottomUp| : the first row of the surface is the bottom of the
        picture (what OpenGL draws). |opaque| : its alpha is read as one,
        whatever the surface has. |version| : what changes when something
        was drawn in the surface, for the few surfaces Skia can't have as a
        texture (the RGBA ones with OpenGL), whose image is a copy.
        |straight| : its colors aren't multiplied by their alpha, Skia does
        it when it draws the image.
    */
    sk_sp<SkImage> get(IOSurfaceRef surface, int width, int height, Format format,
                       bool bottomUp, bool opaque = false, uint64_t version = 0, bool straight = false);

    /* Before the surface is released */
    void reset();

private:
    sk_sp<SkImage> copy(IOSurfaceRef surface, int width, int height, Format format, bool opaque,
                        uint64_t version, bool straight);

    sk_sp<SkImage> m_Image;
    /* The image is a copy, of this version */
    bool m_Copied      = false;
    uint64_t m_Version = 0;
    /* The surface for the OpenGL context of Skia */
    uint32_t m_Texture = 0;
};

} // namespace Graphics
} // namespace Nidium

#endif
