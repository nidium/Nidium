/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_boxcontext_h__
#define graphics_boxcontext_h__

#include <memory>
#include <vector>

#include "Graphics/BoxLayers.h"
#include "Graphics/CanvasContext.h"
#include "Graphics/SkiaContext.h"

namespace Nidium {
namespace Graphics {

class Paragraph;

/*
    What a box of CSS paints of itself. It isn't changed once it was given to
    a box : the same one is shared by all the boxes that look the same.
*/
struct BoxStyle
{
    struct Shadow
    {
        double x = 0, y = 0, blur = 0, spread = 0;
        uint32_t color = 0;
        bool inset     = false;
    };

    /* The colors are 0xAARRGGBB : what is transparent isn't drawn */
    uint32_t background = 0;
    /* Over it, the first one above the others */
    std::shared_ptr<const std::vector<BoxLayer>> layers;
    /* Some of them are pictures */
    bool pictures = false;
    BoxCorners corners;
    /* Of the top, right, bottom and left sides */
    double borderWidths[4]   = { 0, 0, 0, 0 };
    uint32_t borderColors[4] = { 0, 0, 0, 0 };
    BoxLine borderLines[4]
        = { kSolid_BoxLine, kSolid_BoxLine, kSolid_BoxLine, kSolid_BoxLine };
    /* As in box-shadow : the first one is over the others */
    std::vector<Shadow> shadows;
    /* Behind all that : see CanvasHandler::setBackgroundEffect() */
    std::shared_ptr<BackgroundEffect> effect;
    /* A line around the box, |outlineOffset| away from it */
    double outlineWidth   = 0;
    double outlineOffset  = 0;
    uint32_t outlineColor = 0;
    BoxLine outlineLine   = kSolid_BoxLine;

    bool hasBorders() const
    {
        return borderWidths[0] > 0 || borderWidths[1] > 0 || borderWidths[2] > 0 || borderWidths[3] > 0;
    }

    /* The four borders are one line */
    bool hasUniformBorders() const;

    /* How far around the box it draws : the coating of its canvas */
    int reach() const;

    /* What its background mostly is, transparent when that can't be told (a picture) */
    uint32_t mainColor() const;
};

/*
    The context of a canvas that is a box of CSS (CanvasHandler::setBox()) :
    it paints a background, borders, shadows, an outline, a text and an image
    from a style, and nothing of it is JS. It only keeps what it painted, a record
    the frame draws in the window like the one of a 2D context without
    surface : a box that was never shown has none.
*/
class BoxContext : public CanvasContext
{
public:
    explicit BoxContext(CanvasHandler *handler);

    /* Any can be null : a box without text, a text without box... */
    void set(std::shared_ptr<const BoxStyle> style, std::shared_ptr<Paragraph> text,
             std::shared_ptr<const BoxContent> content)
    {
        m_Style   = std::move(style);
        m_Text    = std::move(text);
        m_Content = std::move(content);
    }

    /*
        Where the text goes in a box of this size : out of it, like in CSS, unless the box |clips|. False without a
        text. Read by the canvas after each layout.
    */
    bool placeText(float width,
                   float height,
                   const float insets[4],
                   bool clips);

    /* How far around the box its text is drawn */
    float textReach() const
    {
        return m_Text ? m_TextReach : 0;
    }

    /* Where the text that goes out of the box ends, 0 when it's all in it */
    float textRight() const
    {
        return m_Text ? m_TextRight : 0;
    }

    float textBottom() const
    {
        return m_Text ? m_TextBottom : 0;
    }

    const BoxStyle *style() const
    {
        return m_Style.get();
    }

    /* It paints a color in its box, and nothing else */
    bool isOnlyColor() const;
    /* Nothing shows through its box */
    bool isOpaque() const;

    void paint() override;

    /* What it displays can go from its record to an image of it, or back, though nothing of it changed */
    bool canBeImage(bool translucent) const
    {
        return m_Record.picture && m_Record.isCostly(translucent);
    }

    sk_sp<SkPicture> composePicture(double opacity, bool *flat, bool larger) override;
    sk_sp<SkImage> composeImage(Composed *info) override;

    /* What is painted is made of the size, the coating and the scale of the canvas, read when it is */
    void translate(double x, double y) override {}
    void setSize(float width, float height) override {}
    void setScale(double x, double y, double px = 1, double py = 1) override;

    /* The box isn't drawn by a script : it isn't cleared by one either */
    void clear(uint32_t color = 0x00000000) override {}
    void flush() override {}

    uint32_t getTextureID() const override
    {
        return 0;
    }

    void getSize(int *width, int *height) const override;

    v8::Local<v8::Object> getJSInstance() override
    {
        return {};
    }

    /* What a style paints in a box at the origin. |insets| : its borders and its paddings (top, right, bottom, left) */
    static void PaintStyle(SkiaContext *skia, const BoxStyle &style, double width, double height, const float insets[4]);

private:
    std::shared_ptr<const BoxStyle> m_Style;
    std::shared_ptr<Paragraph> m_Text;
    std::shared_ptr<const BoxContent> m_Content;
    float m_TextReach = 0, m_TextRight = 0, m_TextBottom = 0;
    float m_ScaleX = 1, m_ScaleY = 1;
    CanvasRecord m_Record;
};

} // namespace Graphics
} // namespace Nidium

#endif
