# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

from dokumentor import *

ClassDoc( "BoxStyle", """What a box of CSS paints of itself : a background, round corners, borders, shadows, an outline.

`Canvas.setBox()` gives it to a canvas, which then paints it without a script. A style can't be changed once it's created : give the same one to every canvas that looks like this, and another one to a canvas that changes.""",
    SeesDocs( "Canvas.setBox|TextStyle|Paragraph" ),
    [ExampleDoc( """var card = new BoxStyle({
    background: "#ffffff", radius: 8, borderWidth: 1, borderColor: "#dddddd",
    shadows: [{y: 2, blur: 8, color: "rgba(0, 0, 0, 0.2)"}]
});
var canvas = new Canvas(200, 100);

canvas.setBox(card);
document.canvas.add(canvas);""")],
    NO_Extends,
    NO_Inherrits,
    products=["Frontend"]
)

ConstructorDoc( "BoxStyle", "Creates the style of a box.",
    SeesDocs( "Canvas.setBox" ),
    NO_Examples,
    [ ParamDoc( "options", "What the box paints, all optional. Colors are the ones of CSS the 2D context takes, or numbers (0xAARRGGBB)", ObjectDoc([
        ("background", "Color of the box", "string"),
        ("radius", "Radius of its four corners in pixels, or a percentage of its smallest side ('50%')", "float"),
        ("borderWidth", "Width of its borders in pixels, or an array with the ones of the top, right, bottom and left sides", "float"),
        ("borderColor", "Color of its borders, or an array with the ones of the top, right, bottom and left sides", "string"),
        ("shadows", "Shadows, the first one over the others : objects with `x`, `y`, `blur`, `spread` (0 by default), `color` (black) and `inset` (false), as in box-shadow", "[any]"),
        ("outline", "A line around the box : an object with its `width`, its `offset` (how far from the box) and its `color`", "any"),
        ("effect", "What is drawn behind the box, in its corners", "BackgroundEffect")
    ]), NO_Default, IS_Optional ) ],
    ReturnDoc( "The style", "BoxStyle" )
)

FunctionDoc( "Canvas.setBox", """The canvas is a box of CSS : it paints a style, and a text inside its paddings and its borders (the ones of its layout), each time it has to. It has no 2D context and no `paint` event.

The `coating` of the canvas becomes what the shadows and the outline of the style need. Call `requestPaint()` when the content of the paragraph changed (and `setMeasure()` if the canvas is sized by it). A canvas that has a context, or a surface with its own size, can't be a box : an error is thrown.""",
    SeesDocs( "BoxStyle|Paragraph|Canvas.setMeasure" ),
    [ExampleDoc( """var label = new Paragraph();
var button = new Canvas();

label.begin(new TextStyle({size: 14, color: "#ffffff"}));
label.text("Save");

button.setLayout({alignSelf: "flex-start", paddingLeft: 12, paddingRight: 12, paddingTop: 6, paddingBottom: 6});
button.setMeasure(label);
button.setBox(new BoxStyle({background: "#0a66e4", radius: 6}), label);
document.canvas.add(button);""")],
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "style", "The style, or null for a text alone. With neither, the canvas isn't a box anymore", "BoxStyle", NO_Default, IS_Obligated ),
      ParamDoc( "paragraph", "The text of the box", "Paragraph", "null", IS_Optional ) ],
    NO_Returns
)
