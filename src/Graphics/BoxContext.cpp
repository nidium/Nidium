/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/BoxContext.h"

#include <algorithm>
#include <cmath>

#include "Graphics/CanvasHandler.h"
#include "Graphics/Paragraph.h"

namespace Nidium {
namespace Graphics {

// {{{ BoxStyle
bool BoxStyle::hasUniformBorders() const
{
    for (int side = 1; side < 4; side++) {
        if (borderWidths[side] != borderWidths[0] || borderColors[side] != borderColors[0]) {
            return false;
        }
    }

    return true;
}

uint32_t BoxStyle::mainColor() const
{
    if (layers) {
        for (const BoxLayer &layer : *layers) {
            if (!layer.stops.empty() && SkColorGetA(layer.stops[0].color) >= 128) {
                return layer.stops[0].color;
            }
        }
    }

    return background;
}

int BoxStyle::reach() const
{
    double reach = 0;

    if (outlineWidth > 0 && SkColorGetA(outlineColor) != 0) {
        reach = outlineWidth + std::max(outlineOffset, 0.);
    }

    for (const Shadow &shadow : shadows) {
        if (!shadow.inset) {
            reach = std::max(reach, shadow.blur + shadow.spread + std::max(std::fabs(shadow.x), std::fabs(shadow.y)));
        }
    }

    return static_cast<int>(std::ceil(reach));
}
// }}}

// {{{ BoxContext
BoxContext::BoxContext(CanvasHandler *handler) : CanvasContext(handler)
{
    m_Mode = CONTEXT_BOX;
}

void BoxContext::setScale(double x, double y, double px, double py)
{
    m_ScaleX *= x / px;
    m_ScaleY *= y / py;

    if (m_Handler) {
        m_Handler->invalidate();
    }
}

void BoxContext::getSize(int *width, int *height) const
{
    *width = *height = 0;

    if (m_Record.picture) {
        SkISize size = m_Record.picture->cullRect().roundOut().size();

        *width  = size.width();
        *height = size.height();
    }
}

/*
    In the order of CSS : the shadows around the box, its background and its
    layers, the shadows inside it, its borders, then its outline
*/
void BoxContext::PaintStyle(SkiaContext *skia, const BoxStyle &style, double width, double height,
                            const float insets[4])
{
    double radius = style.radiusPercent ? std::min(width, height) * style.radius / 100 : style.radius;

    radius = std::max(std::min({ radius, width / 2, height / 2 }), 0.);

    auto drawShadows = [&](bool inset, double x, double y, double w, double h, double r) {
        /* The first one is over the others */
        for (auto shadow = style.shadows.rbegin(); shadow != style.shadows.rend(); ++shadow) {
            if (shadow->inset == inset) {
                skia->drawBoxShadow(x, y, w, h, r, shadow->x, shadow->y, shadow->blur, shadow->spread,
                                    shadow->color, inset);
            }
        }
    };

    drawShadows(false, 0, 0, width, height, radius);

    if (SkColorGetA(style.background) != 0) {
        skia->setFillColor(style.background);
        skia->drawRect(0, 0, width, height, radius, radius, 0);
    }

    const double *borders = style.borderWidths;

    if (style.layers) {
        const float lines[4] = { static_cast<float>(borders[0]), static_cast<float>(borders[1]),
                                 static_cast<float>(borders[2]), static_cast<float>(borders[3]) };

        for (auto layer = style.layers->rbegin(); layer != style.layers->rend(); ++layer) {
            layer->paint(skia, width, height, radius, lines, insets);
        }
    }

    drawShadows(true, borders[3], borders[0], width - borders[3] - borders[1],
                height - borders[0] - borders[2], std::max(radius - borders[3], 0.));

    if (style.hasBorders()) {
        if (!style.hasUniformBorders()) {
            /* Sides that differ : they follow the corners, and meet on their diagonals */
            skia->drawBoxBorders(0, 0, width, height, radius, borders, style.borderColors);
        } else if (SkColorGetA(style.borderColors[0]) != 0) {
            const double line  = borders[0];
            const double inner = std::max(radius - line / 2, 0.);

            skia->setLineWidth(line);
            skia->setStrokeColor(style.borderColors[0]);
            skia->drawRect(line / 2, line / 2, width - line, height - line, inner, inner, 1);
        }
    }

    if (style.outlineWidth > 0 && SkColorGetA(style.outlineColor) != 0) {
        const double out   = style.outlineOffset + style.outlineWidth / 2;
        const double outer = std::max(radius + out, 0.);

        skia->setLineWidth(style.outlineWidth);
        skia->setStrokeColor(style.outlineColor);
        skia->drawRect(-out, -out, width + out * 2, height + out * 2, outer, outer, 1);
    }
}

bool BoxContext::isOnlyColor() const
{
    return m_Style && !m_Style->layers && m_Style->shadows.empty()
           && !m_Style->effect && !m_Style->hasBorders()
           && m_Style->outlineWidth <= 0 && !m_Content
           && !(m_Text && m_Text->hasText());
}

bool BoxContext::isOpaque() const
{
    if (!m_Style || m_Style->radius > 0 || m_ScaleX != 1 || m_ScaleY != 1) {
        return false;
    }

    if (SkColorGetA(m_Style->background) == 0xff) {
        return true;
    }

    float width, height;

    if (!m_Style->layers || !m_Handler->getDimensions(&width, &height)) {
        return false;
    }

    const CanvasHandler::Insets insets = m_Handler->getInsets();
    const float inside[4]
        = { insets.top, insets.right, insets.bottom, insets.left };
    float borders[4];

    std::copy(m_Style->borderWidths, m_Style->borderWidths + 4, borders);

    for (const BoxLayer &layer : *m_Style->layers) {
        if (layer.hides(width, height, borders, inside)) {
            return true;
        }
    }

    return false;
}

bool BoxContext::placeText(float width,
                           float height,
                           const float insets[4],
                           bool clips)
{
    m_TextReach = m_TextRight = m_TextBottom = 0;

    if (!m_Text || !m_Text->hasText()) {
        return false;
    }

    const float across = std::max(width - insets[1] - insets[3], 0.f),
                along  = std::max(height - insets[0] - insets[2], 0.f);
    const Paragraph::Spill spill = m_Text->spill(across, along);

    if (spill.right > 0) {
        m_TextRight = std::ceil(insets[3] + across + spill.right);
    }

    if (spill.bottom > 0) {
        m_TextBottom = std::ceil(insets[0] + along + spill.bottom);
    }

    if (!clips) {
        const float out = std::max({ spill.around - insets[0],
                                     spill.right + spill.around - insets[1],
                                     spill.bottom + spill.around - insets[2],
                                     spill.left + spill.around - insets[3] });

        m_TextReach = std::ceil(std::max(out, 0.f));
    }

    return true;
}

void BoxContext::paint()
{
    float width, height, left, top;

    if (!m_Handler || !m_Handler->getDimensions(&width, &height, &left, &top)) {
        return;
    }

    const float coating = m_Handler->p_Coating;

    /* Only to draw with : what it recorded is kept, not the context (its recorder and its state weigh 6 kB) */
    std::unique_ptr<SkiaContext> skia(
        SkiaContext::CreateRecording(ceilf(width + coating * 2), ceilf(height + coating * 2), m_PixelRatio));

    skia->translate(coating, coating);

    if (m_ScaleX != 1 || m_ScaleY != 1) {
        skia->scale(m_ScaleX, m_ScaleY);
    }

    const CanvasHandler::Insets insets = m_Handler->getInsets();
    const float inside[4]              = { insets.top, insets.right, insets.bottom, insets.left };

    if (m_Style) {
        PaintStyle(skia.get(), *m_Style, width, height, inside);
    }

    if (m_Content) {
        m_Content->paint(skia.get(), width, height, inside);
    }

    if (m_Text && m_Text->hasText()) {

        m_Text->layout(std::max(m_Handler->getComputedWidth() - insets.left - insets.right, 0.f));
        /* Backgrounds and lines under the letters */
        skia->willDraw(1, false);

        SkCanvas *canvas = skia->getCanvas();
        const bool clips = !m_Handler->canOverflow();
        SkAutoCanvasRestore restore(canvas, clips);

        if (clips) {
            /* Up to its borders */
            YGNodeConstRef node = m_Handler->getYogaNode();

            canvas->clipRect(SkRect::MakeLTRB(
                YGNodeLayoutGetBorder(node, YGEdgeLeft),
                YGNodeLayoutGetBorder(node, YGEdgeTop),
                width - YGNodeLayoutGetBorder(node, YGEdgeRight),
                height - YGNodeLayoutGetBorder(node, YGEdgeBottom)));
        }

        m_Text->paint(canvas, insets.left, insets.top);
    }

    const sk_sp<SkPicture> before = m_Record.picture;

    /* A box that shows nothing has no record */
    m_Record = skia->record().draws > 0 ? skia->takeRecord() : CanvasRecord();
    m_Record.changed(before.get());
}

sk_sp<SkPicture> BoxContext::composePicture(double opacity, bool *flat, bool larger)
{
    *flat = !m_Record.needsLayer();

    /* Costly to draw again, it's kept as an image : composeImage() has it */
    return !larger && m_Record.cache(opacity < 1.0) ? nullptr : m_Record.picture;
}

sk_sp<SkImage> BoxContext::composeImage(Composed *info)
{
    sk_sp<SkImage> image = m_Record.image();

    info->content = image ? image->uniqueID() : 0;
    info->empty   = !image;

    return image;
}
// }}}

} // namespace Graphics
} // namespace Nidium
