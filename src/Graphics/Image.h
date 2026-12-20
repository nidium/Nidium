/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_image_h__
#define graphics_image_h__

#include "include/core/SkData.h"
#include "include/core/SkImage.h"
#include "include/core/SkPicture.h"
#include "include/core/SkRefCnt.h"
#include "include/core/SkSurface.h"

/**
  *  Image hold a reference to an image into the GPU.
  *  It's meant to be later drawn into a surface.
  *
*/
namespace Nidium {
namespace Graphics {

class Image
{
public:
    /*
        Create from encoded data source (png, jpeg, ...)
    */
    static Image *CreateFromEncoded(void *data, size_t len);
    /*
        Create from a document of SVG : drawn with drawImage(), it's drawn
        again at the size asked (m_Picture) ; anything else has it as an
        image of the size the document gives (m_Image)
    */
    static Image *CreateFromSVG(const void *data, size_t len);
    /*
        Create from a copy of pixels (not premultiplied)
    */
    static Image *CreateFromRGBA(const void *data, int width, int height);

    /*  
        Create from a surface
    */
    static Image *CreateFromSurface(sk_sp<SkSurface> surface);

    /*
        Create from an existing SkImage. Will hold a reference
    */
    static Image *CreateFromSkImage(sk_sp<SkImage> skimage);

    /*
        Try to encode the pixels as a PNG image
        This can fail and return nullptr.
    */
    sk_sp<SkData> getPNG();

    /*
        Read the RGBA pixels. |buf| must have a size of at least getSize()
    */
    bool readPixels(unsigned char *buf, bool flipY, bool premultiply);

    /*
        Size of the RGBA pixels, in bytes
    */
    size_t getSize() const;
    int      getWidth();
    int      getHeight();

    sk_sp<SkImage> m_Image;
    /* What a document of SVG draws, in a rectangle of the size of |m_Image| at the origin : null for a bitmap */
    sk_sp<SkPicture> m_Picture;

private:
    Image() = default;
};

} // namespace Graphics
} // namespace Nidium

#endif
