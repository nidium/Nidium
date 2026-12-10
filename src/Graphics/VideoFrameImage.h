/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_videoframeimage_h__
#define graphics_videoframeimage_h__

#include "include/core/SkColorFilter.h"
#include "include/core/SkImage.h"
#include "include/core/SkRefCnt.h"

struct AVFrame;
class GrRecordingContext;

namespace Nidium {
namespace Graphics {

/*
    An image of a frame given by AV::Video (see Video::IsDrawableFormat()),
    to draw on a canvas of |context|. Must be called with the main GL context.

    - A frame of VideoToolbox isn't copied : the planes of its IOSurface are
      the textures, and its buffer is kept until the GPU has drawn the image.
    - The planes of a YUV frame in memory are uploaded as they are (1.5 bytes
      per pixel in 4:2:0), nothing refers to the frame once this returns.
    - A RGBA frame is copied.

    In the first two cases the GPU converts to RGB when the image is drawn,
    with the matrix and the range of the frame.
*/
sk_sp<SkImage> VideoFrameImage(GrRecordingContext *context, const AVFrame *frame);

/*
    What the image of a frame is drawn with, when its values aren't the ones
    of a display : the filter that makes a HDR frame (PQ) one that isn't.
    Null for the others.
*/
sk_sp<SkColorFilter> VideoFrameColorFilter(const AVFrame *frame);

} // namespace Graphics
} // namespace Nidium

#endif
