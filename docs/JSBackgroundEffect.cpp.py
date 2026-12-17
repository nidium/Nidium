# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

from dokumentor import *

ClassDoc( "BackgroundEffect", """What is drawn behind a canvas : the window that is under it, blurred or with other colors, a shader, or a shader that reads what is under.

Given to `Canvas.backgroundEffect`, or to the `effect` of a `BoxStyle`. The same one can be given to several canvases. Only the uniforms of its shader can be changed.""",
    SeesDocs( "Canvas.backgroundEffect|BoxStyle" ),
    [ExampleDoc( """var glass = new Canvas(200, 100);

glass.backgroundEffect = new BackgroundEffect({ blur: 20, radius: 12 });
document.canvas.add(glass);""")],
    NO_Extends,
    NO_Inherrits,
    products=["Frontend"]
)

ConstructorDoc( "BackgroundEffect", "Creates an effect. Throws when the filter isn't one, when the shader doesn't compile, and for a uniform it doesn't have.",
    SeesDocs( "Canvas.backgroundEffect" ),
    NO_Examples,
    [ ParamDoc( "options", "What is drawn, all optional", ObjectDoc([
        ("blur", "How much what is under is blurred, in points (the standard deviation, as blur() in CSS)", "float"),
        ("filter", "Functions of the filter property of CSS : blur(), brightness(), contrast(), saturate(), grayscale(), sepia(), hue-rotate(), invert(), opacity()", "string"),
        ("radius", "Radius of its four corners in points, or a percentage of its smallest side ('50%'). The one of the box by default, for a canvas that is a box", "float"),
        ("spread", "How far around the canvas it's drawn too, in points", "float"),
        ("shader", "A program in SkSL, the language of Skia, whose `half4 main(float2 at)` gives the color of each point", "string"),
        ("uniforms", "The values of the uniforms of the shader, by their name", "any")
    ]), NO_Default, IS_Obligated ) ],
    ReturnDoc( "The effect", "BackgroundEffect" )
)

FunctionDoc( "BackgroundEffect.setUniform", "Changes a uniform of the shader, for each canvas that has this effect.",
    SeesDocs( "BackgroundEffect" ),
    [ExampleDoc( """var wave = new BackgroundEffect({
    shader: `uniform float time;
             half4 main(float2 at) { return half4(half3(0.5 + 0.5 * sin(at.x / 20 + time)), 1); }`
});

(function draw(time) {
    wave.setUniform("time", (time || 0) / 1000);
    requestAnimationFrame(draw);
})();""")],
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "name", "The name of the uniform", "string", NO_Default, IS_Obligated ),
      ParamDoc( "value", "A number, an array (or a typed array) with its components, or a color for what has three or four of them", "any", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FieldDoc( "Canvas.backgroundEffect", "What is drawn behind the canvas, whatever it draws itself (nothing included), or null.",
    SeesDocs( "BackgroundEffect" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_ReadWrite,
    "BackgroundEffect",
    "null"
)
