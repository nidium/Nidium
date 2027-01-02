/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/BoxLayers.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkRRect.h"
#include "include/effects/SkGradient.h"

#include "Graphics/SkiaContext.h"

namespace Nidium {
namespace Graphics {

// {{{ Values
static bool IsColor(const std::string &text)
{
    return text.rfind("rgb", 0) == 0 || text == "currentcolor" || text == "transparent";
}

static uint32_t ToColor(const std::string &text, const std::string &current)
{
    return text == "transparent" ? 0 : SkiaContext::ParseColor((text == "currentcolor" ? current : text).c_str());
}

bool BoxPosition::Parse(const std::string &text, BoxPosition *out)
{
    std::vector<std::string> tokens = Parts(text, ' ');
    const BoxLength middle{ 0, 50 };

    *out = BoxPosition();

    auto edge = [&](const std::string &token, const char *start, const char *end, BoxLength *length) {
        if (token == start) {
            *length = { 0, 0 };
        } else if (token == end) {
            *length = { 0, 100 };
        } else if (token == "center") {
            *length = middle;
        } else {
            return BoxLength::Parse(token, length);
        }

        return true;
    };

    if (tokens.size() <= 2) {
        std::string first = !tokens.empty() ? tokens[0] : "center", second = tokens.size() > 1 ? tokens[1] : "center";

        if (first == "top" || first == "bottom" || second == "left" || second == "right") {
            std::swap(first, second);
        }

        const bool x = edge(first, "left", "right", &out->x), y = edge(second, "top", "bottom", &out->y);

        return x && y;
    }

    /* Sides, each one followed or not by how far from it */
    for (size_t i = 0; i < tokens.size(); i++) {
        const std::string &token = tokens[i];
        const bool horizontal = token == "left" || token == "right", far = token == "right" || token == "bottom";
        BoxLength offset;

        if (token == "center") {
            continue;
        }

        if (!horizontal && token != "top" && token != "bottom") {
            *out = BoxPosition();

            return false;
        }

        if (i + 1 < tokens.size() && BoxLength::Parse(tokens[i + 1], &offset)) {
            i++;
        }

        (horizontal ? out->x : out->y) = far ? BoxLength{ -offset.px, 100 - offset.percent } : offset;
    }

    return true;
}
// }}}

// {{{ BoxImage, BoxContent
void BoxImage::draw(SkiaContext *skia, const SkRect &src, const SkRect &dst) const
{
    if (!image || src.isEmpty() || dst.isEmpty()) {
        return;
    }

    SkCanvas *canvas  = skia->getCanvas();
    const SkRect part = SkRect::MakeLTRB(src.fLeft * ratio, src.fTop * ratio, src.fRight * ratio, src.fBottom * ratio);

    if (picture) {
        /* Paths, drawn again at this size */
        skia->willDraw(CanvasRecord::kPathCost);

        SkAutoCanvasRestore restore(canvas, true);

        canvas->clipRect(dst);
        canvas->concat(SkMatrix::RectToRect(src, dst));
        canvas->drawPicture(picture);

        return;
    }

    skia->willDraw();

    SkPaint paint;

    paint.setAntiAlias(true);
    /* (kStrict doesn't use the mipmaps : a part that is shrunk would be grainy. What can show at its edges is the picture that goes on) */
    canvas->drawImageRect(image, part, dst, skia->getSampling(), &paint,
                          SkCanvas::kFast_SrcRectConstraint);
}

BoxContent::Fit BoxContent::ParseFit(const std::string &text)
{
    return text == "contain" ? kContain : text == "cover" ? kCover : text == "none" ? kNone
           : text == "scale-down" ? kScaleDown : kFill;
}

void BoxThumb::paint(SkiaContext *skia, float width, float height) const
{
    if (size <= 0) {
        return;
    }

    const float across = wide ? 11 : 7;

    if (wide) {
        skia->setFillColor(0x0D000000);
        skia->drawRect(0, 0, width, height, 0);
        skia->setFillColor(0x1A000000);
        skia->drawRect(0, 0, 1, height, 0);
    }

    skia->setFillColor(pressed ? 0x99000000 : 0x73000000);
    skia->drawRect(width - across - 2, top, across, size, across / 2, across / 2, 0);
}

void BoxWindowButtons::paint(SkiaContext *skia, float width, float height) const
{
    /* Minimize, maximize, close, restore : the font of the icons of Windows 11, or the one before it */
    static const SkUnichar glyphs[] = { 0xE921, 0xE922, 0xE8BB, 0xE923 };
    static const sk_sp<SkTypeface> icons = [] {
        sk_sp<SkTypeface> found = SkiaContext::GetFontMgr()->matchFamilyStyle("Segoe Fluent Icons", SkFontStyle());

        return found ? found : SkiaContext::GetFontMgr()->matchFamilyStyle("Segoe MDL2 Assets", SkFontStyle());
    }();

    SkCanvas *canvas = skia->getCanvas();
    SkFont font(icons, 10);
    SkPaint paint;

    font.setEdging(SkFont::Edging::kAntiAlias);
    paint.setAntiAlias(true);

    for (int8_t i = 0; i < kCount; i++) {
        const float left = width - kWidth * (kCount - i);
        const bool over = hot == i, down = over && pressed == i, close = i == kClose;
        /* The colors of the controls of Windows 11 (SubtleFillColor, TextFillColor) */
        SkColor color = dark ? 0xFFFFFFFF : 0xE4000000;

        if (over) {
            paint.setColor(close ? (down ? 0xE6C42B1C : 0xFFC42B1C)
                                 : dark ? (down ? 0x0AFFFFFF : 0x0FFFFFFF) : (down ? 0x06000000 : 0x09000000));
            canvas->drawRect(SkRect::MakeXYWH(left, 0, kWidth, height), paint);
            color = close ? (down ? 0xB3FFFFFF : 0xFFFFFFFF) : !down ? color : dark ? 0xC5FFFFFF : 0x9E000000;
        } else if (!active || (i == kMaximize && !canMaximize)) {
            color = dark ? 0x5DFFFFFF : 0x5C000000;
        }

        /* A glyph fills the square of the font, from its line up */
        const SkUnichar glyph = glyphs[i == kMaximize && maximized ? 3 : i];

        paint.setColor(color);
        canvas->drawSimpleText(&glyph, sizeof(glyph), SkTextEncoding::kUTF32, left + (kWidth - 10) / 2,
                               (height + 10) / 2, font, paint);
    }

    skia->willDraw(kCount * 2);
}

void BoxContent::paint(SkiaContext *skia, float width, float height, const float insets[4]) const
{
    if (buttons) {
        buttons->paint(skia, width, height);

        return;
    }

    if (thumb) {
        thumb->paint(skia, width, height);

        return;
    }

    if (!image || !image->image) {
        return;
    }

    const float inWidth = width - insets[1] - insets[3], inHeight = height - insets[0] - insets[2];
    const float ownWidth = image->width(), ownHeight = image->height();
    float drawnWidth = inWidth, drawnHeight = inHeight;

    if (inWidth <= 0 || inHeight <= 0 || ownWidth <= 0 || ownHeight <= 0) {
        return;
    }

    if (fit != kFill) {
        const float across = inWidth / ownWidth, along = inHeight / ownHeight;
        const float scale = fit == kContain ? std::min(across, along)
                            : fit == kCover ? std::max(across, along)
                            : fit == kScaleDown ? std::min({ across, along, 1.f }) : 1;

        drawnWidth  = ownWidth * scale;
        drawnHeight = ownHeight * scale;
    }

    const float x = position.x.resolve(inWidth - drawnWidth), y = position.y.resolve(inHeight - drawnHeight);
    /* What is out of the box isn't drawn */
    SkRect dst = SkRect::MakeXYWH(x, y, drawnWidth, drawnHeight);

    if (!dst.intersect(SkRect::MakeWH(inWidth, inHeight))) {
        return;
    }

    const float scaleX = ownWidth / drawnWidth, scaleY = ownHeight / drawnHeight;
    const SkRect src = SkRect::MakeLTRB((dst.fLeft - x) * scaleX, (dst.fTop - y) * scaleY, (dst.fRight - x) * scaleX,
                                        (dst.fBottom - y) * scaleY);
    const SkRRect inside
        = BoxCorners::Inside(corners.of(SkRect::MakeWH(width, height)), insets);

    dst.offset(insets[3], insets[0]);

    SkAutoCanvasRestore restore(skia->getCanvas(), !inside.isRect());

    if (!inside.isRect()) {
        skia->getCanvas()->clipRRect(inside, true);
    }

    image->draw(skia, src, dst);
}
// }}}

// {{{ BoxLayer : the values
/* "90deg", in any unit of CSS, as degrees */
static bool ToDegrees(const std::string &text, float *out)
{
    static const struct
    {
        const char *unit;
        double degrees;
    } units[] = {
        { "deg", 1 }, { "grad", 0.9 }, { "turn", 360 }, { "rad", 180 / M_PI }
    };
    char *end          = nullptr;
    const float number = strtof(text.c_str(), &end);

    for (const auto &one : units) {
        if (end != text.c_str() && strcmp(end, one.unit) == 0) {
            *out = number * one.degrees;
            return true;
        }
    }

    return false;
}

bool BoxLayer::parseStops(const std::vector<std::string> &args, size_t from, const std::string &current)
{
    for (size_t i = from; i < args.size(); i++) {
        const std::vector<std::string> tokens = Parts(args[i], ' ');

        if (tokens.empty() || !IsColor(tokens[0])) {
            /* A hint (where the middle of two colors is), or something unknown : the colors go on */
            continue;
        }

        Stop stop;
        auto place = [this, &stop](const std::string &text) {
            /* An angle is a length on a turn of 360 */
            float degrees;

            if (kind == kConic && ToDegrees(text, &degrees)) {
                stop.at = { degrees, 0 };
                return true;
            }

            return BoxLength::Parse(text, &stop.at);
        };

        stop.color  = ToColor(tokens[0], current);
        stop.placed = tokens.size() > 1 && place(tokens[1]);
        stops.push_back(stop);

        if (tokens.size() > 2 && place(tokens[2])) {
            stop.placed = true;
            stops.push_back(stop);
        }
    }

    return !stops.empty();
}

bool BoxLayer::parseLinear(const std::vector<std::string> &args, const std::string &current)
{
    if (args.empty()) {
        return false;
    }

    size_t from = 1;

    kind  = kLinear;
    angle = M_PI;

    if (args[0].rfind("to ", 0) == 0) {
        const std::vector<std::string> sides = Parts(args[0].substr(3), ' ');

        for (const std::string &side : sides) {
            if (side == "left" || side == "right") {
                cornerX = side == "left" ? -1 : 1;
            } else if (side == "top" || side == "bottom") {
                cornerY = side == "top" ? -1 : 1;
            } else {
                return false;
            }
        }

        if (cornerX == 0 || cornerY == 0) {
            /* One side */
            angle   = cornerX ? (cornerX > 0 ? M_PI / 2 : M_PI * 3 / 2) : (cornerY < 0 ? 0 : M_PI);
            cornerX = cornerY = 0;
        }
    } else {
        float degrees;

        if (ToDegrees(args[0], &degrees)) {
            angle = degrees * M_PI / 180;
        } else {
            from = 0;
        }
    }

    return this->parseStops(args, from, current);
}

bool BoxLayer::parseRadial(const std::vector<std::string> &args, const std::string &current)
{
    if (args.empty()) {
        return false;
    }

    size_t from = 0;

    kind = kRadial;

    const std::vector<std::string> tokens = Parts(args[0], ' ');

    if (!tokens.empty() && !IsColor(tokens[0])) {
        bool shaped = false;

        from = 1;

        for (size_t i = 0; i < tokens.size(); i++) {
            const std::string &token = tokens[i];
            BoxLength length;

            if (token == "circle" || token == "ellipse") {
                circle = token == "circle";
                shaped = true;
            } else if (token == "farthest-corner") {
                extent = kFarthestCorner;
            } else if (token == "farthest-side") {
                extent = kFarthestSide;
            } else if (token == "closest-corner") {
                extent = kClosestCorner;
            } else if (token == "closest-side") {
                extent = kClosestSide;
            } else if (token == "at") {
                std::string at;

                for (i++; i < tokens.size(); i++) {
                    at += tokens[i] + " ";
                }

                if (!BoxPosition::Parse(at, &center)) {
                    return false;
                }
            } else if (BoxLength::Parse(token, &length)) {
                radii.push_back(length);
            } else {
                return false;
            }
        }

        if (!shaped) {
            circle = radii.size() == 1;
        }
    }

    return this->parseStops(args, from, current);
}

/* "from 45deg at 30% 50%", then the colors */
bool BoxLayer::parseConic(const std::vector<std::string> &args,
                          const std::string &current)
{
    if (args.empty()) {
        return false;
    }

    const std::vector<std::string> tokens = Parts(args[0], ' ');
    size_t i                              = 0;

    kind = kConic;

    if (tokens.size() > 1 && tokens[0] == "from") {
        float degrees;

        if (!ToDegrees(tokens[1], &degrees)) {
            return false;
        }

        angle = degrees * M_PI / 180;
        i     = 2;
    }

    if (i < tokens.size() && tokens[i] == "at") {
        std::string at;

        for (i++; i < tokens.size(); i++) {
            at += tokens[i] + " ";
        }

        if (!BoxPosition::Parse(at, &center)) {
            return false;
        }
    }

    return this->parseStops(args, i > 0 ? 1 : 0, current);
}

/* What is in url(...) : as it is, or a string */
static std::string Unquoted(const std::string &text)
{
    if (text.size() < 2 || (text.front() != '"' && text.front() != '\'') || text.back() != text.front()) {
        return text;
    }

    std::string value;

    for (size_t i = 1; i < text.size() - 1; i++) {
        if (text[i] == '\\' && i + 2 < text.size()) {
            i++;
        }

        value.push_back(text[i]);
    }

    return value;
}

void BoxLayer::Parse(const std::string &images, const std::string &current, const std::string &sizes,
                     const std::string &positionsX, const std::string &positionsY, const std::string &repeats,
                     const std::string &origins, const std::string &clips, std::vector<BoxLayer> *out)
{
    const std::vector<std::string> list = Parts(images, ','), size = Parts(sizes, ','), x = Parts(positionsX, ','),
                                   y = Parts(positionsY, ','), repeat = Parts(repeats, ','),
                                   origin = Parts(origins, ','), clip = Parts(clips, ',');
    /* The lists that are shorter start again */
    auto at = [](const std::vector<std::string> &values, size_t i) {
        return values.empty() ? std::string() : values[i % values.size()];
    };
    auto area = [](const std::string &name, Area otherwise) {
        return name == "border-box" ? kBorderBox : name == "padding-box" ? kPaddingBox
               : name == "content-box" ? kContentBox : otherwise;
    };

    for (size_t i = 0; i < list.size(); i++) {
        const std::string &text = list[i];
        const size_t open       = text.find('(');
        BoxLayer layer;
        bool known = false;

        if (open != std::string::npos && text.back() == ')') {
            const std::string name = text.substr(0, open), inside = text.substr(open + 1, text.size() - open - 2);

            layer.repeating = name.rfind("repeating-", 0) == 0;

            if (name == "linear-gradient" || name == "repeating-linear-gradient") {
                known = layer.parseLinear(Parts(inside, ','), current);
            } else if (name == "radial-gradient" || name == "repeating-radial-gradient") {
                known = layer.parseRadial(Parts(inside, ','), current);
            } else if (name == "conic-gradient"
                       || name == "repeating-conic-gradient") {
                known = layer.parseConic(Parts(inside, ','), current);
            } else if (name == "url") {
                layer.kind    = kPicture;
                layer.picture = std::make_shared<BoxPicture>();
                layer.picture->url = Unquoted(inside);
                known = !layer.picture->url.empty();
            }
        }

        if (!known) {
            continue;
        }

        const std::vector<std::string> sides = Parts(at(size, i), ' '), twice = Parts(at(repeat, i), ' ');

        layer.autoWidth
            = sides.empty() || !BoxLength::Parse(sides[0], &layer.width);
        layer.autoHeight
            = sides.size() < 2 || !BoxLength::Parse(sides[1], &layer.height);
        layer.cover      = !sides.empty() && sides[0] == "cover";
        layer.contain    = !sides.empty() && sides[0] == "contain";

        BoxPosition::Parse(at(x, i) + " " + at(y, i), &layer.position);

        if (!twice.empty()) {
            layer.repeatX = twice[0] != "no-repeat" && twice[0] != "repeat-y";
            layer.repeatY = twice.size() > 1 ? twice[1] != "no-repeat" : twice[0] != "no-repeat" && twice[0] != "repeat-x";
        }

        layer.origin = area(at(origin, i), kPaddingBox);
        layer.clip   = area(at(clip, i), kBorderBox);
        out->push_back(std::move(layer));
    }
}
// }}}

// {{{ BoxLayer : painting
/* The colors of a gradient and where they are on a line of |length| points, in a tile at the origin */
sk_sp<SkShader> BoxLayer::shader(float width, float height) const
{
    if (m_Shader && m_Width == width && m_Height == height) {
        return m_Shader;
    }

    SkPoint points[2];
    float length, radiusX = 0, radiusY = 0;

    if (kind == kLinear) {
        /* To a corner : its middle goes through the two other corners */
        const float turned = cornerX ? std::atan2(cornerX * height, -cornerY * width) : angle;
        const float sine = std::sin(turned), cosine = std::cos(turned), x = width / 2, y = height / 2;

        length    = std::fabs(width * sine) + std::fabs(height * cosine);
        points[0] = { x - sine * length / 2, y + cosine * length / 2 };
        points[1] = { x + sine * length / 2, y - cosine * length / 2 };
    } else if (kind == kConic) {
        length    = 360;
        points[0] = points[1]
            = { center.x.resolve(width), center.y.resolve(height) };
    } else {
        const float x = center.x.resolve(width), y = center.y.resolve(height);

        points[0] = points[1] = { x, y };

        if (!radii.empty()) {
            radiusX = std::max(radii[0].resolve(width), 0.f);
            radiusY = radii.size() > 1 && !circle ? std::max(radii[1].resolve(height), 0.f) : radiusX;
        } else {
            const bool closest = extent == kClosestCorner || extent == kClosestSide;
            auto pick = [closest](float a, float b) { return closest ? std::min(a, b) : std::max(a, b); };
            /* To the side, then to the corner on this side */
            const float across = pick(std::fabs(x), std::fabs(width - x)), along = pick(std::fabs(y), std::fabs(height - y));

            if (extent == kClosestSide || extent == kFarthestSide) {
                radiusX = circle ? pick(across, along) : across;
                radiusY = circle ? radiusX : along;
            } else if (circle) {
                radiusX = radiusY = std::hypot(across, along);
            } else {
                /* The ellipse that has the proportions of the one of the sides, through the corner */
                const float ratio = across > 0 ? along / across : 1;

                radiusX = ratio > 0 ? std::hypot(across, along / ratio) : across;
                radiusY = radiusX * ratio;
            }
        }

        length = radiusX;
    }

    const size_t count = stops.size();
    std::vector<SkColor4f> colors;
    std::vector<float> at(count);

    for (size_t i = 0; i < count; i++) {
        colors.push_back(SkColor4f::FromColor(stops[i].color));
        at[i] = !stops[i].placed ? NAN : length > 0 ? stops[i].at.resolve(length) / length : 0;
    }

    if (std::isnan(at[0])) {
        at[0] = 0;
    }

    if (std::isnan(at[count - 1])) {
        at[count - 1] = 1;
    }

    /* The ones without a place are shared between the ones that have one, and none is before the one before */
    for (size_t i = 1; i < count; i++) {
        if (std::isnan(at[i])) {
            size_t next = i + 1;

            while (std::isnan(at[next])) {
                next++;
            }

            const float from = at[i - 1], step = (at[next] - from) / (next - i + 1);

            for (size_t j = i; j < next; j++) {
                at[j] = from + step * (j - i + 1);
            }
        }

        at[i] = std::max(at[i], at[i - 1]);
    }

    const float first = at[0], period = at[count - 1] - first;
    /* How much of its line the colors take : more than all of it when the last one is further */
    float reach = 1;

    if (repeating) {
        /* What repeats goes from the first color to the last one, wherever they are on the line */
        for (float &place : at) {
            place = period > 0 ? std::clamp((place - first) / period, 0.f, 1.f)
                               : 0;
        }
    } else {
        size_t inside = 0;

        while (inside < count && at[inside] < 0) {
            inside++;
        }

        if (inside > 0) {
            /* The line starts between two colors, or after all of them */
            if (inside < count) {
                const float part
                    = -at[inside - 1] / (at[inside] - at[inside - 1]);
                const SkColor4f before = colors[inside - 1],
                                after  = colors[inside];
                const float alpha = before.fA + (after.fA - before.fA) * part;
                /* Premultiplied, as the rest of the line */
                auto mix = [&](float one, float other) {
                    return alpha > 0 ? (one * before.fA * (1 - part)
                                        + other * after.fA * part)
                                           / alpha
                                     : 0;
                };

                colors[inside - 1]
                    = { mix(before.fR, after.fR), mix(before.fG, after.fG),
                        mix(before.fB, after.fB), alpha };
            }

            for (size_t i = 0; i < inside; i++) {
                at[i]     = 0;
                colors[i] = colors[inside - 1];
            }
        }

        reach = std::max(at[count - 1], 1.f);

        for (float &place : at) {
            place /= reach;
        }
    }

    sk_sp<SkShader> made;

    if (count < 2 || length <= 0 || (kind == kRadial && radiusY <= 0) || (repeating && period <= 0)) {
        /* Nothing of it is left but its last color */
        made = SkShaders::Color(stops[count - 1].color);
    } else {
        const SkGradient gradient(
            SkGradient::Colors(colors, at,
                               repeating ? SkTileMode::kRepeat
                                         : SkTileMode::kClamp),
            /* Premultiplied, as CSS says : from red to transparent, it isn't gray in the middle */
            { SkGradient::Interpolation::InPremul::kYes });

        if (kind == kLinear) {
            if (repeating) {
                const SkVector line = points[1] - points[0];

                points[0] += line * first;
                points[1] = points[0] + line * period;
            } else if (reach > 1) {
                points[1] = points[0] + (points[1] - points[0]) * reach;
            }

            made = SkShaders::LinearGradient(points, gradient);
        } else if (kind == kConic) {
            /* CSS starts at the top, Skia on the right */
            const SkMatrix matrix
                = SkMatrix::RotateDeg(angle * 180 / M_PI - 90, points[0]);

            made = SkShaders::SweepGradient(
                points[0], repeating ? first * 360 : 0,
                repeating ? (first + period) * 360 : reach * 360, gradient,
                &matrix);
        } else {
            SkMatrix matrix;

            matrix.setScale(1, radiusY / radiusX, points[0].x(), points[0].y());

            if (repeating) {
                /* From the first circle that isn't under the center : what is inside it repeats too */
                const float step = period * radiusX, start = (first / period - std::floor(first / period)) * step;

                made = SkShaders::TwoPointConicalGradient(points[0], start, points[0], start + step, gradient, &matrix);
            } else {
                made = SkShaders::RadialGradient(points[0], radiusX * reach,
                                                 gradient, &matrix);
            }
        }
    }

    m_Shader = made;
    m_Width  = width;
    m_Height = height;

    return made;
}

/* The part of a box a keyword names */
static SkRect AreaOf(BoxLayer::Area area, float width, float height, const float borders[4], const float insets[4])
{
    const float none[4]  = { 0, 0, 0, 0 };
    const float *outside = area == BoxLayer::kBorderBox ? none : area == BoxLayer::kPaddingBox ? borders : insets;

    return SkRect::MakeXYWH(outside[3], outside[0], std::max(width - outside[1] - outside[3], 0.f),
                            std::max(height - outside[0] - outside[2], 0.f));
}

/* How big it is drawn in an area. A picture keeps its proportions for the side that isn't given. */
SkSize BoxLayer::tileIn(const SkRect &area) const
{
    const float ownWidth  = kind == kPicture ? picture->image->width() : area.width();
    const float ownHeight = kind == kPicture ? picture->image->height() : area.height();

    if (kind != kPicture || ownWidth <= 0 || ownHeight <= 0) {
        return SkSize::Make(autoWidth ? area.width() : width.resolve(area.width()),
                            autoHeight ? area.height() : height.resolve(area.height()));
    }

    if (cover || contain) {
        const float across = area.width() / ownWidth, along = area.height() / ownHeight;
        const float scale  = cover ? std::max(across, along) : std::min(across, along);

        return SkSize::Make(ownWidth * scale, ownHeight * scale);
    }

    const float asked = width.resolve(area.width()), high = height.resolve(area.height());

    return SkSize::Make(!autoWidth ? asked : autoHeight ? ownWidth : high * ownWidth / ownHeight,
                        !autoHeight ? high : autoWidth ? ownHeight : asked * ownHeight / ownWidth);
}

/*
    A few tiles are drawn one by one, each with its own pixels. More are one shape with what repeats them, whose tile is
    a whole number of pixels, stretched to its size when it isn't.
*/
static constexpr double kMostTiles = 16;

sk_sp<SkShader> BoxLayer::tiles(SkiaContext *skia, float width, float height, float x, float y) const
{
    const SkTileMode across = repeatX ? SkTileMode::kRepeat : SkTileMode::kDecal,
                     along  = repeatY ? SkTileMode::kRepeat : SkTileMode::kDecal;
    const SkRect tile = SkRect::MakeWH(width, height);
    SkMatrix place    = SkMatrix::Translate(x, y);
    SkPictureRecorder recorder;

    if (kind == kPicture && !picture->image->picture) {
        const sk_sp<SkImage> &image = picture->image->image;

        place.preScale(width / image->width(), height / image->height());

        return image->makeShader(across, along, skia->getSampling(), &place);
    }

    SkCanvas *canvas = recorder.beginRecording(tile);

    if (kind == kPicture) {
        canvas->concat(SkMatrix::RectToRect(SkRect::MakeWH(picture->image->width(), picture->image->height()), tile));
        canvas->drawPicture(picture->image->picture);
    } else {
        SkPaint paint;

        paint.setDither(true);
        paint.setShader(this->shader(width, height));
        canvas->drawRect(tile, paint);
    }

    return recorder.finishRecordingAsPicture()->makeShader(across, along, SkFilterMode::kLinear, &place, &tile);
}

bool BoxLayer::place(float boxWidth,
                     float boxHeight,
                     const float borders[4],
                     const float insets[4],
                     Tiling *out) const
{
    if (kind == kPicture && !picture->image) {
        return false;
    }

    const SkRect area   = AreaOf(origin, boxWidth, boxHeight, borders, insets);
    const SkRect inside = AreaOf(clip, boxWidth, boxHeight, borders, insets);
    const SkSize tile     = this->tileIn(area);
    const float tileWidth = tile.width(), tileHeight = tile.height();

    if (!(tileWidth > 0 && tileHeight > 0) || inside.isEmpty()) {
        return false;
    }

    float x = area.fLeft + position.x.resolve(area.width() - tileWidth);
    float y = area.fTop + position.y.resolve(area.height() - tileHeight);
    double columns = 1, rows = 1;

    if (repeatX) {
        x -= std::ceil((x - inside.fLeft) / tileWidth) * tileWidth;
        columns = std::ceil((inside.fRight - x) / tileWidth);
    }

    if (repeatY) {
        y -= std::ceil((y - inside.fTop) / tileHeight) * tileHeight;
        rows = std::ceil((inside.fBottom - y) / tileHeight);
    }

    *out = { inside, SkRect::MakeXYWH(x, y, tileWidth, tileHeight), tile,
             columns, rows };

    return true;
}

bool BoxLayer::hides(float width,
                     float height,
                     const float borders[4],
                     const float insets[4]) const
{
    if (kind == kPicture || stops.empty()) {
        return false;
    }

    for (const Stop &stop : stops) {
        if (SkColorGetA(stop.color) != 0xff) {
            return false;
        }
    }

    Tiling tiling;

    return this->place(width, height, borders, insets, &tiling)
           && tiling.isOne() && tiling.inside == SkRect::MakeWH(width, height);
}

void BoxLayer::paint(SkiaContext *skia,
                     float boxWidth,
                     float boxHeight,
                     const SkRRect &box,
                     const float borders[4],
                     const float insets[4]) const
{
    Tiling tiling;

    if (!this->place(boxWidth, boxHeight, borders, insets, &tiling)) {
        return;
    }

    const float x = tiling.tile.fLeft, y = tiling.tile.fTop;
    const float tileWidth  = tiling.size.width(),
                tileHeight = tiling.size.height();
    const double columns = tiling.columns, rows = tiling.rows;

    SkCanvas *canvas = skia->getCanvas();
    const SkRRect rounded
        = clip == kBorderBox
              ? box
              : BoxCorners::Inside(box, clip == kPaddingBox ? borders : insets);
    SkPaint paint;

    paint.setAntiAlias(true);

    if (kind != kPicture) {
        paint.setDither(true);
        paint.setShader(this->shader(tileWidth, tileHeight));
    }

    if (kind != kPicture && tiling.isOne()) {
        /* What most of them are : one shape, nothing to clip */
        if (x != 0 || y != 0) {
            paint.setShader(paint.getShader()->makeWithLocalMatrix(SkMatrix::Translate(x, y)));
        }

        skia->willDraw();
        canvas->drawRRect(rounded, paint);

        return;
    }

    if (columns * rows > kMostTiles) {
        paint.setShader(this->tiles(skia, tileWidth, tileHeight, x, y));
        /* Skia draws the tile apart, for each time this is drawn */
        skia->willDraw(CanvasRecord::kPathCost);
        canvas->drawRRect(rounded, paint);

        return;
    }

    SkAutoCanvasRestore restore(canvas, true);

    canvas->clipRRect(rounded, true);

    for (int row = 0; row < rows; row++) {
        for (int column = 0; column < columns; column++) {
            if (kind == kPicture) {
                const BoxImage &image = *picture->image;

                image.draw(skia, SkRect::MakeWH(image.width(), image.height()),
                           SkRect::MakeXYWH(x + column * tileWidth, y + row * tileHeight, tileWidth, tileHeight));
                continue;
            }

            SkAutoCanvasRestore tile(canvas, true);

            skia->willDraw();
            canvas->translate(x + column * tileWidth, y + row * tileHeight);
            canvas->drawRect(SkRect::MakeWH(tileWidth, tileHeight), paint);
        }
    }
}
// }}}

} // namespace Graphics
} // namespace Nidium
