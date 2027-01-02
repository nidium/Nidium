/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_backgroundeffect_h__
#define graphics_backgroundeffect_h__

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "include/core/SkImage.h"
#include "include/core/SkRect.h"
#include "include/core/SkRefCnt.h"
#include "include/core/SkSurface.h"
#include "include/effects/SkColorMatrix.h"

#include "Graphics/BoxLength.h"

class SkCanvas;
class SkRuntimeEffect;

namespace Nidium {
namespace Graphics {

/*
    What is drawn behind a canvas, in its rectangle (or larger, and with round corners), before what the canvas
    itself draws :
      - what the window already has there, filtered (blurred, its colors changed) : the "backdrop" ;
      - and, or, what a shader gives : a program in SkSL, the language of Skia, which can read that backdrop.

    The frame draws it (Context::frame()) : the filtered backdrop is kept by the canvas (Backdrop) as long as
    nothing changes under it, since the filter is what costs. A shader alone, that doesn't read the backdrop,
    is one rectangle drawn in the window, without any surface.

    Shared by the canvases that look the same. Only the uniforms of the shader change once it's made.
*/
class BackgroundEffect
{
public:
    /* What a canvas keeps from a frame to the next */
    struct Backdrop
    {
        sk_sp<SkSurface> surface;
        sk_sp<SkImage> image;
        /* What was under the canvas when it was made : the same number is the same image. 0 : nothing is kept */
        uint64_t signature = 0;
        /* The device it's of, SkiaContext::DeviceGeneration() */
        uint32_t generation = 0;
    };

    BackgroundEffect();
    ~BackgroundEffect();

    BackgroundEffect(const BackgroundEffect &) = delete;
    BackgroundEffect &operator=(const BackgroundEffect &) = delete;

    /* {{{ Before it's given to a canvas */
    /*
        The functions of the "filter" of CSS : "blur(20px) saturate(140%)". Lengths are points. False, and
        nothing changes, for what isn't one (drop-shadow() and url() aren't read). The blur comes first whatever
        the order is : the others are about one color, and give the same but for the ones out of range. And the
        effects of nidium (EffectLibrary.h), "liquid-glass(depth 40px)" : a shader, whose uniforms are the
        parameters, that has what the filters give wherever it's written. The last one if there are many.
    */
    bool addFilter(const std::string &functions);
    void setBlur(double points);

    /* The corners. Without it, the ones of the box of the canvas (CanvasHandler::setBox()) */
    void setCorners(const BoxCorners &corners);
    /* How far around the canvas it's drawn, in points */
    void setSpread(double points);

    /*
        The program : "half4 main(float2 at)", |at| in points from the top left corner of the canvas, gives
        premultiplied colors. It has "uniform float2 resolution", the size of the canvas in points, and
        "uniform shader backdrop" that backdrop.eval(at) reads. Without backdrop in it, what it gives is drawn over
        the filtered one, if there is a filter. False when it doesn't compile, |error| says why.
    */
    bool setShader(const std::string &source, std::string *error);
    /* }}} */

    /* A uniform of the program, in the order of its components. False when there is none of this name and size */
    bool setUniform(const std::string &name, const float *values, size_t count);
    /* How many numbers it takes, 0 when there is none of this name */
    size_t uniformSize(const std::string &name) const;

    /* Reads what is under the canvas */
    bool readsBackdrop() const
    {
        return m_ShaderReads || m_HasColors || m_Blur > 0;
    }

    /* The same where a point of the canvas has |pixels| (Pixels()) : not for a blur that is too small to be seen */
    bool readsBackdrop(SkVector pixels) const
    {
        return m_ShaderReads || this->hasFilter(pixels);
    }

    /* How many pixels a point has in each direction, |matrix| going from one to the other (turned, it's the same for both) */
    static SkVector Pixels(const SkMatrix &matrix);

    /* Another one each time what it draws from the same backdrop changes */
    uint64_t version() const
    {
        return m_Version;
    }

    /* The same for the effects that filter the same way */
    uint64_t filterId() const;

    bool hasShader() const
    {
        return m_Shader != nullptr;
    }

    double spread() const
    {
        return m_Spread;
    }

    /* Where it's drawn for a box of this size at the origin, its spread included, in points. |fallback| : the corners of the box */
    SkRRect shapeOf(double width,
                    double height,
                    const BoxCorners &fallback) const;

    /* Filters the pixels |rect| of |window|, where a point of the canvas has |pixels|. Null when it can't */
    sk_sp<SkImage> filter(SkSurface *window,
                          const SkIRect &rect,
                          SkVector pixels,
                          Backdrop *kept) const;

    /*
        Draws it at the origin of |canvas|, in points, around a box of this size. |shape| is what shapeOf() gave.
        |backdrop| (null if it isn't read) is what filter() gave for the pixels from |from| on, and |pixels| goes from the
        same points to the pixels of what was filtered : it's turned back when the canvas is turned
    */
    void draw(SkCanvas *canvas,
              double width,
              double height,
              const SkRRect &shape,
              const sk_sp<SkImage> &backdrop,
              const SkIPoint &from,
              const SkMatrix &pixels,
              float opacity) const;

private:
    /* Under it, a blur gives the pixels there were */
    static constexpr float kLeastBlur = 0.3f;

    bool blurs(SkVector pixels) const
    {
        return m_Blur * std::max(pixels.x(), pixels.y()) >= kLeastBlur;
    }

    bool hasFilter(SkVector pixels) const
    {
        return m_HasColors || this->blurs(pixels);
    }

    static uint64_t NextId();

    void setProgram(sk_sp<SkRuntimeEffect> program, bool reads);
    /* What draw() gives : not for who has the effect */
    bool isOwnUniform(const std::string &name) const;

    uint64_t m_Version;

    double m_Blur = 0;
    bool m_HasColors = false;
    SkColorMatrix m_Colors;

    /* Null : the ones of the box */
    std::unique_ptr<BoxCorners> m_Corners;
    double m_Spread = 0;

    sk_sp<SkRuntimeEffect> m_Shader;
    bool m_ShaderReads = false;
    /* It's one of nidium */
    bool m_IsLibrary = false;
    std::vector<uint8_t> m_Uniforms;
};

} // namespace Graphics
} // namespace Nidium

#endif
