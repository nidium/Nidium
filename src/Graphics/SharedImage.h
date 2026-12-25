/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_sharedimage_h__
#define graphics_sharedimage_h__

#include <stdint.h>

#include "include/core/SkImage.h"
#include "include/core/SkRefCnt.h"

#ifdef _WIN32
struct ID3D11Texture2D;
#else
typedef struct __IOSurface *IOSurfaceRef;
#endif

namespace Nidium {
namespace Graphics {

/*
    A picture that something else than Skia draws (ANGLE for WebGL, Dawn for WebGPU, each with its own queue of
    commands) and that Skia shows : memory of the GPU that several users can have as a texture. Nothing is
    copied, the image follows what is drawn in it.

    On macOS and iOS it's an IOSurface, that Skia has as a texture of Metal or a rectangle texture of OpenGL.
    On Windows it's a texture of the Direct3D 11 device that Skia and ANGLE share (SharedImageD3D11.cpp), that
    another device can open (kOtherDevice_Flag : the one of WebGPU, see D3D11Interop).
*/
class SharedImage
{
public:
    enum Format {
        kBGRA8_Format,
        kRGBA8_Format,
        kRGBA16F_Format,
    };

    enum Flags {
        /* Who draws has another device than Skia's (on macOS and iOS any of them can) */
        kOtherDevice_Flag = 1 << 0,
        /* A compute shader writes in it (only asked for on Windows) */
        kStorage_Flag = 1 << 1,
    };

    /* What the system has for it, to give to who draws */
#ifdef _WIN32
    typedef ID3D11Texture2D *Handle;
#else
    typedef IOSurfaceRef Handle;
#endif

    /* A new handle, to release with CFRelease() (Release() on Windows). Null when it can't be made */
    static Handle CreateHandle(int width, int height, Format format, int flags = 0);

    SharedImage() = default;
    ~SharedImage()
    {
        this->reset();
    }

    SharedImage(const SharedImage &) = delete;
    SharedImage &operator=(const SharedImage &) = delete;

    /* Replaces the one there was. False when there is no memory for it */
    bool create(int width, int height, Format format, int flags = 0);

    /* Null before create() */
    Handle handle() const
    {
        return m_Handle;
    }

    /*
        The image, made the first time and until reset(). |bottomUp| : the
        first row is the bottom of the picture (what OpenGL draws).
        |opaque| : its alpha is read as one, whatever was drawn. |version| :
        what changes when something was drawn, for the few ones Skia can't have
        as a texture (the RGBA ones with OpenGL), whose image is a copy.
        |straight| : its colors aren't multiplied by their alpha, Skia does it
        when it draws the image.
    */
    sk_sp<SkImage> image(bool bottomUp, bool opaque = false, uint64_t version = 0, bool straight = false);

    /* Transparent black, by the processor except on Windows : nothing may be drawing in it */
    void clear();

    /* Who draws in it has to be done with it */
    void reset();

private:
    sk_sp<SkImage> copy(bool opaque, uint64_t version, bool straight);
    void releaseImage();

    Handle m_Handle = nullptr;
    int m_Width     = 0;
    int m_Height    = 0;
    Format m_Format = kBGRA8_Format;

    sk_sp<SkImage> m_Image;
#ifdef _WIN32
    /* The device it's of, SkiaContext::DeviceGeneration() */
    uint32_t m_Generation = 0;
#endif
    /* The image is a copy, of this version */
    bool m_Copied      = false;
    uint64_t m_Version = 0;
    /* The surface for the OpenGL context of Skia */
    uint32_t m_Texture = 0;
};

} // namespace Graphics
} // namespace Nidium

#endif
