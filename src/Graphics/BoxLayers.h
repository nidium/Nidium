/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_boxlayers_h__
#define graphics_boxlayers_h__

#include <memory>
#include <string>
#include <vector>

#include "include/core/SkImage.h"
#include "include/core/SkPicture.h"
#include "include/core/SkShader.h"

namespace Nidium {
namespace Graphics {

class SkiaContext;

/* A length of CSS : pixels and a percentage of what it's in */
struct BoxLength
{
    float px = 0, percent = 0;

    bool operator==(const BoxLength &other) const = default;

    float resolve(float base) const
    {
        return px + percent * base / 100;
    }

    /* "10px", "50%", "0" or "calc(50% + 10px)", as Stylo computes them : false for anything else */
    static bool Parse(const std::string &text, BoxLength *out);
};

/* background-position, object-position : the percentages are the ones of the room that is left */
struct BoxPosition
{
    BoxLength x{ 0, 50 }, y{ 0, 50 };

    bool operator==(const BoxPosition &other) const = default;

    /* "center", "10px 20%", "right 10px bottom". False for what isn't one : it's in the middle. */
    static bool Parse(const std::string &text, BoxPosition *out);
};

/* What an image is to who paints a box : its pixels, or the drawing of an SVG. Null when it isn't loaded. */
struct BoxImage
{
    sk_sp<SkImage> image;
    sk_sp<SkPicture> picture;
    /* The pixels of a unit of it : the ones of a canvas, 1 for an image */
    float ratio = 1;

    float width() const
    {
        return image ? image->width() / ratio : 0;
    }

    float height() const
    {
        return image ? image->height() / ratio : 0;
    }

    /* The part |src| of it in |dst| */
    void draw(SkiaContext *skia, const SkRect &src, const SkRect &dst) const;
};

/*
    A picture of a background (url()), as its style names it. Who has the tree loads it
    (DisplayTree::takePictures()) : nothing is painted until it's there.
*/
struct BoxPicture
{
    std::string url;
    std::shared_ptr<const BoxImage> image;
};

/* The bar of a box that scrolls, in a canvas along its side */
struct BoxThumb
{
    /* Where its thumb is : no size, nothing is drawn */
    float top = 0, size = 0;
    /* Under the mouse : wider, on a track */
    bool wide = false, pressed = false;

    void paint(SkiaContext *skia, float width, float height) const;
};

/*
    The buttons of a window whose title bar the system doesn't draw (Windows) : as the ones it draws, with its font and
    its colors. In the order they are shown.
*/
struct BoxWindowButtons
{
    enum Button : int8_t
    {
        kNone = -1,
        kMinimize,
        kMaximize,
        kClose,
        kCount
    };

    /* In points */
    static constexpr float kWidth = 46, kHeight = 32;

    Button hot = kNone, pressed = kNone;
    bool maximized = false, canMaximize = true, active = true;
    /* What is under them is dark */
    bool dark = false;

    bool operator==(const BoxWindowButtons &other) const = default;

    void paint(SkiaContext *skia, float width, float height) const;
};

/* What an element shows in its box (an <img>) : object-fit and object-position say where */
struct BoxContent
{
    enum Fit : uint8_t
    {
        kFill,
        kContain,
        kCover,
        kNone,
        kScaleDown
    };

    std::shared_ptr<const BoxImage> image;
    /* In place of an image */
    std::shared_ptr<const BoxThumb> thumb;
    std::shared_ptr<const BoxWindowButtons> buttons;
    Fit fit = kFill;
    BoxPosition position;
    /* The corners of its box, which are its own when it has no border nor padding */
    double radius      = 0;
    bool radiusPercent = false;

    /* The same but for the image */
    bool samePlace(const BoxContent &other) const
    {
        return fit == other.fit && position == other.position && radius == other.radius && radiusPercent == other.radiusPercent;
    }

    static Fit ParseFit(const std::string &text);

    /* |insets| : the borders and the paddings of the box, in the order top, right, bottom, left */
    void paint(SkiaContext *skia, float width, float height, const float insets[4]) const;
};

/* A layer of background-image : a gradient or a picture */
struct BoxLayer
{
    enum Kind : uint8_t
    {
        kLinear,
        kRadial,
        kPicture
    };

    enum Extent : uint8_t
    {
        kFarthestCorner,
        kFarthestSide,
        kClosestCorner,
        kClosestSide
    };

    enum Area : uint8_t
    {
        kBorderBox,
        kPaddingBox,
        kContentBox
    };

    struct Stop
    {
        uint32_t color = 0;
        BoxLength at;
        /* Without a place : shared between the ones around it */
        bool placed = false;
    };

    Kind kind = kLinear;
    std::vector<Stop> stops;
    /* repeating-linear-gradient(), repeating-radial-gradient() */
    bool repeating = false;
    /* {{{ linear : in radians, or the corner it goes to (cornerX is 0 without one) */
    float angle       = 0;
    int8_t cornerX = 0, cornerY = 0;
    /* }}} */
    /* {{{ radial */
    bool circle   = false;
    Extent extent = kFarthestCorner;
    std::vector<BoxLength> radii;
    BoxPosition center;
    /* }}} */

    /* The same object for all the layers of a tree with this URL, once the tree has seen its style */
    mutable std::shared_ptr<BoxPicture> picture;

    BoxLength width, height;
    bool autoWidth = true, autoHeight = true;
    /* A gradient is as big as where it's put : they are "auto" for it */
    bool cover = false, contain = false;
    BoxPosition position;
    bool repeatX = true, repeatY = true;
    Area origin = kPaddingBox, clip = kBorderBox;

    /*
        The layers of a style, the first one above the others, from its computed values (the ones of
        background-image, color, and the lists of the others)
    */
    static void Parse(const std::string &images, const std::string &current, const std::string &sizes,
                      const std::string &positionsX, const std::string &positionsY, const std::string &repeats,
                      const std::string &origins, const std::string &clips, std::vector<BoxLayer> *out);

    /*
        Paints it in a box at the origin whose corners have this radius. |borders| and |insets| (with the
        paddings) are in the order top, right, bottom, left.
    */
    void paint(SkiaContext *skia, float width, float height, float radius, const float borders[4],
               const float insets[4]) const;

    /* Nothing shows through it in such a box, without rounded corners : a gradient of opaque colors, in one piece */
    bool hides(float width,
               float height,
               const float borders[4],
               const float insets[4]) const;

private:
    /* Where it's painted : what it's clipped to, its first tile and how many there are */
    struct Tiling
    {
        SkRect inside, tile;
        /* Of the tile, before it was added to where it is */
        SkSize size;
        double columns = 1, rows = 1;

        bool isOne() const
        {
            return columns == 1 && rows == 1 && tile.contains(inside);
        }
    };

    /* False when there is nothing to paint */
    bool place(float width,
               float height,
               const float borders[4],
               const float insets[4],
               Tiling *out) const;
    bool parseLinear(const std::vector<std::string> &args, const std::string &current);
    bool parseRadial(const std::vector<std::string> &args, const std::string &current);
    bool parseStops(const std::vector<std::string> &args, size_t from, const std::string &current);
    sk_sp<SkShader> shader(float width, float height) const;
    /* What repeats the tile from (x, y) */
    sk_sp<SkShader> tiles(SkiaContext *skia, float width, float height, float x, float y) const;
    SkSize tileIn(const SkRect &area) const;

    /* The shader of the last tile it was painted in : the boxes that look the same often have the same size */
    mutable sk_sp<SkShader> m_Shader;
    mutable float m_Width = -1, m_Height = -1;
};

} // namespace Graphics
} // namespace Nidium

#endif
