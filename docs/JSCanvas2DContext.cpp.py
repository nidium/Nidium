# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

from dokumentor import *

NamespaceDoc("ImageData", "ImageData Class.",
    SeesDocs("Canvas|Canvas.getImageData|Canvas.putImageData" ),
    NO_Examples,
    section="Canvas"
)

items = {"width": "integer", "height": "integer", "data": "ArrayBuffer"}
FieldDoc( "ImageData.width", "The width of the image (pixel)",
    sees=SeesDocs( "ImageData.height|ImageData.data" ),
    typed="integer",
)

FieldDoc( "ImageData.height", "The height of the image (pixel)",
    sees=SeesDocs( "ImageData.width|ImageData.data" ),
    typed="integer",
)

FieldDoc( "ImageData.data", "An `ArrayBuffer` with the actual data (pixels) of the canvas",
    sees=SeesDocs( "ImageData.width|ImageData.height" ),
    typed="ArrayBuffer",
)

NamespaceDoc("CanvasRenderingContext2D", "Class to render a 2D canvas.",
    SeesDocs("Canvas|CanvasGLProgram|CanvasPattern|CanvasRenderingContext2D" ),
    NO_Examples,
    section="Canvas"
)

NamespaceDoc("CanvasGradient", "Canvas gradient Class.",
    SeesDocs("Canvas|CanvasGLProgram|CanvasPattern|CanvasRenderingContext2D" ),
    NO_Examples,
    section="Canvas"
)

NamespaceDoc("CanvasGLProgram", "The program of a shader put on a canvas, given by `CanvasRenderingContext2D.attachFragmentShader()`.",
    SeesDocs("Canvas|CanvasGLProgram|CanvasPattern|CanvasRenderingContext2D" ),
    NO_Examples,
    section="Canvas"
)

NamespaceDoc("CanvasPattern", "Canvas pattern Class.",
    SeesDocs("Canvas|CanvasGLProgram|CanvasPattern|CanvasRenderingContext2D" ),
    NO_Examples,
    section="Canvas"
)

FunctionDoc("CanvasRenderingContext2D.breakText",
    "Wrap text over multiple lines based on a maximum width.",
    sees=SeesDocs("CanvasRenderingContext2D.fontSize|CanvasRenderingContext2D.fillText|CanvasRenderingContext2D.strokeText|CanvasRenderingContext2D.measureText" ),
    examples=[
        ExampleDoc("""var canvas = new Canvas(200, 200);
var ctx = canvas.getContext("2d");
document.canvas.add(canvas)

// Draw a background color
ctx.fillStyle = "blue";
ctx.fillRect(0, 0, 200, 200);

// Set the font size (this will impact breakText() computation)
ctx.fontSize = 15;

// Call breaktTxt to calculate how the text should spawn on multiple lines given a maximum width
var text = ctx.breakText("Lorem ipsum dolor sit amet, consectetur adipiscing elit.", 200);

var lineOffset = (text.height / text.lines.length) + 5
ctx.fillStyle = "black";

for (var i = 0; i < text.lines.length; i++) {
    ctx.fillText(text.lines[i], 20, lineOffset * i + 20);
}
""")
    ],
    params=[
        ParamDoc( "text", "Text string", "string", NO_Default, IS_Obligated ),
        ParamDoc( "maxWidth", "The maximal width where the text should fit in", "float", NO_Default, IS_Obligated )
    ],
    returns=ReturnDoc( "Dimensions", ObjectDoc([
        ("height", "The height of the surrounding box", "float"),
        ("lines", "The wrapped text lines", "string")
    ]))
)

FunctionDoc( "CanvasRenderingContext2D.fillRect", "Fill a rectangle.",
    SeesDocs( "CanvasRenderingContext2D.fillRect|CanvasRenderingContext2D.fillText"),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "x1", "X1 position", "float", NO_Default, IS_Obligated ),
    ParamDoc( "y1", "Y1 position", "float", NO_Default, IS_Obligated ),
    ParamDoc( "width", "width", "float", NO_Default, IS_Obligated ),
    ParamDoc( "height", "height", "float", NO_Default, IS_Obligated ),
    ParamDoc( "rx", "Radius X", "float", NO_Default, IS_Optional ),
    ParamDoc( "ry", "radius Y", "float", NO_Default, IS_Optional )],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.fillText", "Put text in a textbox.",
    SeesDocs( "CanvasRenderingContext2D.breakText|CanvasRenderingContext2D.fontSize|CanvasRenderingContext2D.strokeText|CanvasRenderingContext2D.measureText" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "text", "Text string", "string", NO_Default, IS_Obligated ),
    ParamDoc( "x", "X position", "integer", NO_Default, IS_Obligated ),
    ParamDoc( "y", "Y position", "integer", NO_Default, IS_Obligated ),
    ParamDoc( "maxWidth", "Maximum width where the text must fit in.", "integer", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.strokeText", "Stroke text.",
    SeesDocs( "CanvasRenderingContext2D.breakText|CanvasRenderingContext2D.fontSize|CanvasRenderingContext2D.fillText|CanvasRenderingContext2D.measureText" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "text", "Text string", "string", NO_Default, IS_Obligated ),
    ParamDoc( "x", "X position", "integer", NO_Default, IS_Obligated ),
    ParamDoc( "y", "Y position", "integer", NO_Default, IS_Obligated ),
    ParamDoc( "maxWidth", "Maximum width where the text must fit in.", "integer", NO_Default, IS_Obligated ) ],
    NO_Returns
)

# NOOP, commented in nidium source code
"""
FunctionDoc( "CanvasRenderingContext2D.shadow", "Put a shadow around a canvas.",
    SeesDocs( "CanvasRenderingContext2D.shadow" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    NO_Returns
)
"""

FunctionDoc( "CanvasRenderingContext2D.clearRect", "Clear a rectangle.",
    SeesDocs( "CanvasRenderingContext2D|Canvas|CanvasRenderingContext2D.rect|CanvasRenderingContext2D.clearRect|CanvasRenderingContext2D.strokeRect" ),
    [ExampleDoc("""var canvas = new Canvas(100, 100);
    document.canvas.add(canvas);
    var ctx = canvas.getContext('2d');
    ctx.rect(10, 10, 80, 80);
    ctx.clearRect( 40, 40, 20, 20 );""")],
    IS_Dynamic, IS_Public, IS_Fast,
    [ParamDoc( "x", "X position", "float", NO_Default, IS_Obligated ),
    ParamDoc( "y", "Y position", "float", NO_Default, IS_Obligated ),
    ParamDoc( "width", "Width", "float", NO_Default, IS_Obligated ),
    ParamDoc( "height", "Height", "float", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.strokeRect", "draw a rectangle.",
    SeesDocs( "CanvasRenderingContext2D|Canvas|CanvasRenderingContext2D.rect|CanvasRenderingContext2D.clearRect|CanvasRenderingContext2D.strokeRect" ),
    [ExampleDoc("""var canvas = new Canvas(100, 100);
    document.canvas.add(canvas);
    var ctx = canvas.getContext('2d');
    ctx.strokeRect(10, 10, 80, 80, 5, 5);
    ctx.clearRect( 40, 40, 20, 20 );""")],
    IS_Dynamic, IS_Public, IS_Fast,
    [ParamDoc( "x", "X position", "float", NO_Default, IS_Obligated ),
    ParamDoc( "y", "Y position", "float", NO_Default, IS_Obligated ),
    ParamDoc( "width", "Width", "float", NO_Default, IS_Obligated ),
    ParamDoc( "height", "Height", "float", NO_Default, IS_Obligated ),
    ParamDoc( "rx", "Radius x", "float", NO_Default, IS_Obligated ),
    ParamDoc( "ry", "Radius y", "float", NO_Default, IS_Obligated ), ],
    NO_Returns
)


FunctionDoc( "CanvasRenderingContext2D.beginPath", "Begin a path.",
    SeesDocs( "CanvasRenderingContext2D.beginPath|CanvasRenderingContext2D.moveTo|CanvasRenderingContext2D.lineTo|CanvasRenderingContext2D.closePath|CanvasRenderingContext2D.quadraticCurveTo|CanvasRenderingContext2D.bezierCurveTo" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.moveTo", "Set the next coordinate on a path.",
    SeesDocs( "CanvasRenderingContext2D.beginPath|CanvasRenderingContext2D.moveTo|CanvasRenderingContext2D.lineTo|CanvasRenderingContext2D.closePath|CanvasRenderingContext2D.quadraticCurveTo|CanvasRenderingContext2D.bezierCurveTo" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "x", "X position", "float", NO_Default, IS_Obligated ),
     ParamDoc( "y", "Y position", "float", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.lineTo", "Adds a new point to a line.\n\n The line created is from the last specified point to that point.",
    SeesDocs( "CanvasRenderingContext2D.beginPath|CanvasRenderingContext2D.moveTo|CanvasRenderingContext2D.lineTo|CanvasRenderingContext2D.closePath|CanvasRenderingContext2D.quadraticCurveTo|CanvasRenderingContext2D.bezierCurveTo" ),
    examples=[
        ExampleDoc("""var c = new Canvas(200, 200);
var ctx = c.getContext("2d");

// Create the line
ctx.beginPath();
ctx.moveTo(0,0);
ctx.lineTo(200,200);

// Draw the line
ctx.stroke();
""")
    ],
    params=[
        ParamDoc("x", "X position", "float", NO_Default, IS_Obligated),
        ParamDoc("y", "Y position", "float", NO_Default, IS_Obligated)
    ],
    returns=NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.fill", "Fill a path.",
    SeesDocs( "CanvasRenderingContext2D.fill|CanvasRenderingContext2D.stroke|CanvasRenderingContext2D.clip" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.stroke", "Actually draw a path",
    SeesDocs( "CanvasRenderingContext2D.fill|CanvasRenderingContext2D.stroke|CanvasRenderingContext2D.clip" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.closePath", "Close the path.",
    SeesDocs( "CanvasRenderingContext2D.beginPath|CanvasRenderingContext2D.moveTo|CanvasRenderingContext2D.lineTo|CanvasRenderingContext2D.closePath|CanvasRenderingContext2D.quadraticCurveTo|CanvasRenderingContext2D.bezierCurveTo" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.clip", "Clip a region of any shape or size.",
    SeesDocs( "CanvasRenderingContext2D.fill|CanvasRenderingContext2D.stroke|CanvasRenderingContext2D.clip" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.roundRect", "Adds a rectangle with round corners to the path.",
    SeesDocs( "CanvasRenderingContext2D.rect|CanvasRenderingContext2D.clip|CanvasRenderingContext2D.fill" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [
        ParamDoc("x", "X position", "float", NO_Default, IS_Obligated),
        ParamDoc("y", "Y position", "float", NO_Default, IS_Obligated),
        ParamDoc("width", "Width", "float", NO_Default, IS_Obligated),
        ParamDoc("height", "Height", "float", NO_Default, IS_Obligated),
        ParamDoc("radius", "Radius of the corners", "float", 0, IS_Optional)
    ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.boxShadow", """Draws the shadow of a box, as `box-shadow` of CSS : only around the box (nothing is drawn under it, so a box that is transparent stays so), or only inside it with `inset`.

The canvas has to be bigger than the box to show a shadow around it : see the `coating` of the canvas.""",
    SeesDocs( "CanvasRenderingContext2D.shadowBlur|CanvasRenderingContext2D.fillRect|Canvas.coating" ),
    [ExampleDoc( """// A card with a soft shadow under it, and a darker edge inside
ctx.boxShadow(20, 20, 200, 100, 8, 0, 4, 12, 0, "rgba(0, 0, 0, 0.3)");
ctx.fillStyle = "#ffffff";
ctx.fillRect(20, 20, 200, 100, 8, 8);
ctx.boxShadow(20, 20, 200, 100, 8, 0, 0, 0, 1, "rgba(0, 0, 0, 0.2)", true);""")],
    IS_Dynamic, IS_Public, IS_Fast,
    [
        ParamDoc("x", "X position of the box", "float", NO_Default, IS_Obligated),
        ParamDoc("y", "Y position of the box", "float", NO_Default, IS_Obligated),
        ParamDoc("width", "Width of the box", "float", NO_Default, IS_Obligated),
        ParamDoc("height", "Height of the box", "float", NO_Default, IS_Obligated),
        ParamDoc("radius", "Radius of its corners", "float", NO_Default, IS_Obligated),
        ParamDoc("offsetX", "How far to the right the shadow is", "float", NO_Default, IS_Obligated),
        ParamDoc("offsetY", "How far down the shadow is", "float", NO_Default, IS_Obligated),
        ParamDoc("blur", "Radius of the blur", "float", NO_Default, IS_Obligated),
        ParamDoc("spread", "How much bigger than the box the shadow is (smaller, when negative)", "float", NO_Default, IS_Obligated),
        ParamDoc("color", "Color of the shadow", "string", NO_Default, IS_Obligated),
        ParamDoc("inset", "The shadow is inside the box", "boolean", "false", IS_Optional)
    ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.boxBorders", """Draws the borders of a box, as CSS does : each side has its width and its color, they follow the round corners of the box, and two sides meet on the line that goes from the corner of the box to the corner of what is inside the borders.

A side without color (`null`) or without width isn't drawn : borders of a box without size, three of them without color, draw a triangle.""",
    SeesDocs( "CanvasRenderingContext2D.strokeRect|CanvasRenderingContext2D.boxShadow" ),
    [ExampleDoc( """// A card with a thick blue side
ctx.boxBorders(20, 20, 200, 100, 8, [1, 1, 1, 6], ["#cccccc", "#cccccc", "#cccccc", "#0080ff"]);""")],
    IS_Dynamic, IS_Public, IS_Fast,
    [
        ParamDoc("x", "X position of the box", "float", NO_Default, IS_Obligated),
        ParamDoc("y", "Y position of the box", "float", NO_Default, IS_Obligated),
        ParamDoc("width", "Width of the box", "float", NO_Default, IS_Obligated),
        ParamDoc("height", "Height of the box", "float", NO_Default, IS_Obligated),
        ParamDoc("radius", "Radius of its corners", "float", NO_Default, IS_Obligated),
        ParamDoc("widths", "Widths of the top, right, bottom and left borders", "[float]", NO_Default, IS_Obligated),
        ParamDoc("colors", "Their colors", "[string]", NO_Default, IS_Obligated)
    ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.rect", "Create a rectangle.",
    SeesDocs( "CanvasRenderingContext2D.rect|CanvasRenderingContext2D.arc|CanvasRenderingContext.arcTo" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [
        ParamDoc("x", "X position", "float", NO_Default, IS_Obligated),
        ParamDoc("y", "Y position", "float", NO_Default, IS_Obligated),
        ParamDoc("width", "Width", "float", NO_Default, IS_Obligated),
        ParamDoc("height", "Height", "float", NO_Default, IS_Obligated)
    ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.arcTo", "Adds an arc to the path with the given control points and radius, connected to the previous point by a straight line.",
    SeesDocs( "CanvasRenderingContext2D.rect|CanvasRenderingContext2D.arc|CanvasRenderingContext.arcTo" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [
        ParamDoc("x1", "X1 position", "integer", NO_Default, IS_Obligated),
        ParamDoc("y1", "Y1 position", "integer", NO_Default, IS_Obligated),
        ParamDoc("x2", "X2 position", "integer", NO_Default, IS_Obligated),
        ParamDoc("y2", "Y2 position", "integer", NO_Default, IS_Obligated),
        ParamDoc("radius", "Radius", "float", NO_Default, IS_Obligated)
    ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.arc", "Create an arc.",
    SeesDocs( "CanvasRenderingContext2D.rect|CanvasRenderingContext2D.arc|CanvasRenderingContext.arcTo" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [
        ParamDoc("x", "X position", "float", NO_Default, IS_Obligated),
        ParamDoc("y", "Y position", "float", NO_Default, IS_Obligated),
        ParamDoc("radius", "Radius", "float", NO_Default, IS_Obligated),
        ParamDoc("start", "Start Angle", "float", NO_Default, IS_Obligated),
        ParamDoc("end", "End Angle", "float", NO_Default, IS_Obligated),
        ParamDoc("ccw", "cww", "boolean", "false", IS_Optional)
    ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.quadraticCurveTo", "Set the next coordinate for a quadratic curve on a path.",
    SeesDocs( "CanvasRenderingContext2D.beginPath|CanvasRenderingContext2D.moveTo|CanvasRenderingContext2D.lineTo|CanvasRenderingContext2D.closePath|CanvasRenderingContext2D.bezierCurveTo" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "cx", "cX position", "float", NO_Default, IS_Obligated ),
     ParamDoc( "cy", "cY position", "float", NO_Default, IS_Obligated ),
     ParamDoc( "x", "X position", "float", NO_Default, IS_Obligated ),
     ParamDoc( "y", "Y position", "float", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.bezierCurveTo", "Set the next coordinate for a bezier curve on a path.",
    SeesDocs( "CanvasRenderingContext2D.beginPath|CanvasRenderingContext2D.moveTo|CanvasRenderingContext2D.lineTo|CanvasRenderingContext2D.closePath|CanvasRenderingContext2D.quadraticCurveTo" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "cx1", "cX1position", "float", NO_Default, IS_Obligated ),
     ParamDoc( "cy1", "cY1position", "float", NO_Default, IS_Obligated ),
     ParamDoc( "cx2", "cX2position", "float", NO_Default, IS_Obligated ),
     ParamDoc( "cy2", "cY2 position", "float", NO_Default, IS_Obligated ),
     ParamDoc( "x", "X position", "float", NO_Default, IS_Obligated ),
     ParamDoc( "y", "Y position", "float", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.rotate", "Rotate the current drawing.",
    SeesDocs( "CanvasRenderingContext2D.scale|CanvasRenderingContext2D.translate|CanvasRenderingContext2D.transform" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "angle", "Angle", "float", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.scale", "Scale the current drawing.",
    SeesDocs( "CanvasRenderingContext2D.rotate|CanvasRenderingContext2D.translate|CanvasRenderingContext2D.transform" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "x", "X Position", "float", NO_Default, IS_Obligated ),
     ParamDoc( "y", "Y Position", "float", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.translate", "Translate the current drawing.",
    SeesDocs( "CanvasRenderingContext2D.rotate|CanvasRenderingContext2D.scale|CanvasRenderingContext2D.transform" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "x", "X Position", "float", NO_Default, IS_Obligated ),
     ParamDoc( "y", "Y Position", "float", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.transform", "Transform the current drawing.",
    SeesDocs( "CanvasRenderingContext2D.rotate|CanvasRenderingContext2D.scale|CanvasRenderingContext2D.translate|CanvasRenderingContext2D.iTransform|CanvasRenderingContext2D.setTransform" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "scaleX", "Scale X", "float", NO_Default, IS_Obligated ),
     ParamDoc( "skewX", "Skew X", "float", NO_Default, IS_Obligated ),
     ParamDoc( "skewY", "Skew Y", "float", NO_Default, IS_Obligated ),
     ParamDoc( "scaleY", "Scale Y", "float", NO_Default, IS_Obligated ),
     ParamDoc( "translateX", "Translate X", "float", NO_Default, IS_Obligated ),
     ParamDoc( "translateY", "Translate Y", "float", NO_Default, IS_Obligated ),
     ParamDoc( "rotate", "Rotate angle", "float", NO_Default, IS_Optional ) ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.iTransform", "Transform a drawing.",
    SeesDocs( "CanvasRenderingContext2D.transform|CanvasRenderingContext2D.setTransform" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "scaleX", "Scale X", "float", NO_Default, IS_Obligated ),
     ParamDoc( "skewX", "Skew X", "float", NO_Default, IS_Obligated ),
     ParamDoc( "skewY", "Skew Y", "float", NO_Default, IS_Obligated ),
     ParamDoc( "scaleY", "Scale Y", "float", NO_Default, IS_Obligated ),
     ParamDoc( "translateX", "Translate X", "float", NO_Default, IS_Obligated ),
     ParamDoc( "translateY", "Translate Y", "float", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.setTransform", "Set the transform of a drawing.",
    SeesDocs( "CanvasRenderingContext2D.transform|CanvasRenderingContext2D.iTransform|CanvasRenderingContext2D.setTransform" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "scaleX", "Scale X", "float", NO_Default, IS_Obligated ),
     ParamDoc( "skewX", "Skew X", "float", NO_Default, IS_Obligated ),
     ParamDoc( "skewY", "Skew Y", "float", NO_Default, IS_Obligated ),
     ParamDoc( "scaleY", "Scale Y", "float", NO_Default, IS_Obligated ),
     ParamDoc( "translateX", "Translate X", "float", NO_Default, IS_Obligated ),
     ParamDoc( "translateY", "Translate Y", "float", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.save", "Save a drawing.",
    SeesDocs( "CanvasRenderingContext2D.restore" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.restore", "Restore a drawing.",
    SeesDocs( "CanvasRenderingContext2D.save" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.createLinearGradient", "Create a linear gradient.",
    SeesDocs( "CanvasRenderingContext2D.createRadialGradient|CanvasRenderingContext2D.createImageData|CanvasRenderingContext2D.createPattern" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "x1", "X1 value", "float", NO_Default, IS_Obligated ),
      ParamDoc( "y1", "Y1 value", "float", NO_Default, IS_Obligated ),
      ParamDoc( "x2", "X2 value", "float", NO_Default, IS_Obligated ),
      ParamDoc( "y2", "Y2 value", "float", NO_Default, IS_Obligated ) ],
    ReturnDoc( "Gradient instance", "CanvasGradient" )
)

FunctionDoc( "CanvasRenderingContext2D.getImageData", "Returns an `ImageData` object that copies the pixel data for the specified rectangle on a canvas.",
    SeesDocs( "Image|CanvasRenderingContext2D.putImageData|CanvasRenderingContext2D.createImageData|CanvasRenderingContext2D.drawImage" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "left", "Left", "integer", NO_Default, IS_Obligated ),
      ParamDoc( "top", "Top", "integer", NO_Default, IS_Obligated ),
      ParamDoc( "width", "Width", "integer", NO_Default, IS_Obligated ),
      ParamDoc( "height", "Height", "integer", NO_Default, IS_Obligated ) ],
    ReturnDoc( "ImageData instance", "ImageData" )
)

FunctionDoc( "CanvasRenderingContext2D.putImageData", "Puts the image data (from a specified `ImageData` object) back onto the canvas.",
    SeesDocs( "CanvasRenderingContext2D.getImageData|CanvasRenderingContext2D.createImageData|CanvasRenderingContext2D.drawImage" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [
        ParamDoc( "image", "Image", "ImageData", NO_Default, IS_Obligated ),
        ParamDoc( "width", "Width", "integer", NO_Default, IS_Obligated ),
        ParamDoc( "height", "Height", "integer", NO_Default, IS_Obligated )
    ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.createImageData", "Create a new blank `ImageData`.",
    SeesDocs( "Image|ImageData.getImageData|ImageData.putImageData|ImageData.createImageData|CanvasRenderingContext2D.drawImage" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "x", "X Position", "integer", NO_Default, IS_Obligated ),
      ParamDoc( "y", "Y Position", "integer", NO_Default, IS_Obligated ) ],
    ReturnDoc( "ImageData instance", "ImageData" )
)

FunctionDoc( "CanvasRenderingContext2D.createPattern", """Create a pattern.

The pattern-mode can be any of : `repeat`,`no-repeat`,`repeat-x`,`repeat-y`,`repeat-mirror`.""",
    SeesDocs( "CanvasRenderingContext2D.createLinearGradient|CanvasRenderingContext2D.createRadialGradient|CanvasRenderingContext2D.createImageData"),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "image", "Image object", "Image", NO_Default, IS_Obligated ),
      ParamDoc( "mode", "Pattern mode", "string", "repeat", IS_Obligated ) ],
    ReturnDoc( "CanvasPattern instance", "CanvasPattern" )
)

FunctionDoc( "CanvasRenderingContext2D.createRadialGradient", "Create a radial gradient.",
    SeesDocs( "CanvasRenderingContext2D.createLinearGradient|CanvasRenderingContext2D.createRadialGradient|CanvasRenderingContext2D.createImageData|CanvasRenderingContext2D.createPattern" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [
        ParamDoc( "x1", "X1 value", "float", NO_Default, IS_Obligated ),
        ParamDoc( "y1", "Y1 value", "float", NO_Default, IS_Obligated ),
        ParamDoc( "r1", "R1 value", "float", NO_Default, IS_Obligated ),
        ParamDoc( "x2", "X2 value", "float", NO_Default, IS_Obligated ),
        ParamDoc( "y2", "Y2 value", "float", NO_Default, IS_Obligated ),
        ParamDoc( "r2", "R2 value", "float", NO_Default, IS_Obligated )
    ],
    ReturnDoc( "Gradient instance", "CanvasGradient" )
)

FunctionDoc( "CanvasGradient.addColorStop", "Perform a color stop on a gradient.",
    [ SeeDoc( "CanvasGradient" ) ],
    NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [
        ParamDoc( "position", "Position", "float", NO_Default, IS_Obligated ),
        ParamDoc( "color", "Color", "string", NO_Default, IS_Obligated )
    ],
    NO_Returns
)

#TODO: describe the alternative parameters
FunctionDoc( "CanvasRenderingContext2D.drawImage", "Draw an Image.",
    SeesDocs( "CanvasRenderingContext2D.getImageData|CanvasRenderingContext2D.putImageData|CanvasRenderingContext2D.createImageData" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [
        ParamDoc( "image", "Image object", "Image", NO_Default, IS_Obligated ),
        ParamDoc( "x", "X Position", "integer", NO_Default, IS_Obligated ),
        ParamDoc( "y", "Y Position", "integer", NO_Default, IS_Obligated ),
        ParamDoc( "width", "Width", "integer", NO_Default, IS_Optional),
        ParamDoc( "height", "Height", "integer", NO_Default, IS_Optional)
    ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.measureText", "Determine the size of text.",
    SeesDocs( "CanvasRenderingContext2D.breakText|CanvasRenderingContext2D.fontSize|CanvasRenderingContext2D.fillText|CanvasRenderingContext2D.strokeText" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "text", "Text string", "string", NO_Default, IS_Obligated ) ],
    ReturnDoc( "dimensions", ObjectDoc([("width", "the width of the bounding box", "float")]) )
)

FunctionDoc( "CanvasRenderingContext2D.isPointInPath", "Whether a point is in the current path, in pixels of the surface.",
    SeesDocs( "CanvasRenderingContext2D.isPointInPath|CanvasRenderingContext2D.getPathBounds" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "x", "X position", "float", NO_Default, IS_Obligated ),
     ParamDoc( "y", "Y position", "float", NO_Default, IS_Obligated ) ],
    ReturnDoc( "true when it is", "boolean" )
)

FunctionDoc( "CanvasRenderingContext2D.getPathBounds", "Get the outer bounds of a path.",
    SeesDocs( "CanvasRenderingContext2D.isPointInPath|CanvasRenderingContext2D.getPathBounds" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    ReturnDoc( "dimensions", ObjectDoc([("left",  "left size", "float"),
                                        ("right", "right size", "float"),
                                        ("top", "top size", "float"),
                                        ("bottom", "bottom size", "float")]) )
)

FunctionDoc( "CanvasRenderingContext2D.detachFragmentShader", "Detach a fragment shader.",
    SeesDocs( "CanvasRenderingContext2D.attachFragmentShader|CanvasRenderingContext2D.detachFragmentShader" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.setVertexOffset", "Set a vertexOffset.",
    SeesDocs( "CanvasRenderingContext2D.setVertexOffset" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "vertex", "Vertex", "integer", NO_Default, IS_Obligated ) ,
     ParamDoc( "x", "X y2yPosition", "float", NO_Default, IS_Obligated ),
     ParamDoc( "y", "Y Position", "float", NO_Default, IS_Obligated )],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.attachFragmentShader", "Attach a shader.",
    SeesDocs( "CanvasRenderingContext2D.attachFragmentShader|CanvasRenderingContext2D.detachFragmentShader" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "glsl", "GL shader", "string", NO_Default, IS_Obligated ) ],
    ReturnDoc( "Program instance", "CanvasGLProgram" )
)

FunctionDoc( "CanvasGLProgram.getUniformLocation", "Where a uniform is in the program.",
    SeesDocs( "Canvas|CanvasGLProgram|CanvasGLProgram.getUniformLocation|CanvasGLProgram.getActiveUniforms" ),
    NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ ParamDoc( "name", "Name of the uniform", "string", NO_Default, IS_Obligated ) ],
    ReturnDoc( "The location, -1 when the program has no such uniform", "integer" )
)

FunctionDoc( "CanvasGLProgram.uniform1i", "Sets a uniform of one integer (an `int`, a `bool`, a `sampler2D`).",
    SeesDocs( "CanvasGLProgram.getUniformLocation|CanvasGLProgram.getActiveUniforms|CanvasGLProgram.uniform1i|CanvasGLProgram.uniform1f|CanvasGLProgram.uniform4fv" ),
    NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ParamDoc( "location", "Location", "integer", NO_Default, IS_Obligated ),
    ParamDoc( "value", "Value", "integer", NO_Default, IS_Obligated ),
    ],
    NO_Returns
)

FunctionDoc( "CanvasGLProgram.uniform1f", "Sets a uniform of one float.",
    SeesDocs( "CanvasGLProgram.getUniformLocation|CanvasGLProgram.getActiveUniforms|CanvasGLProgram.uniform1i|CanvasGLProgram.uniform1f|CanvasGLProgram.uniform4fv" ),
    NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ParamDoc( "location", "Location", "integer", NO_Default, IS_Obligated ),
    ParamDoc( "value", "Value", "float", NO_Default, IS_Obligated ),
    ],
    NO_Returns
)

for i, typed in { "i": "integer", "f": "float" }.items():
    for j in range( 1, 5 ):
        FunctionDoc( "CanvasGLProgram.uniform" + str( j ) + i + "v", "Sets a uniform of " + str( j ) + " " + typed + ( "s" if j > 1 else "" ) + ", or an array of them.",
            SeesDocs( "CanvasGLProgram.getUniformLocation|CanvasGLProgram.getActiveUniforms|CanvasGLProgram.uniform1i|CanvasGLProgram.uniform1f|CanvasGLProgram.uniform4fv" ),
            NO_Examples,
            IS_Static, IS_Public, IS_Fast,
            [ParamDoc( "location", "What `getUniformLocation()` returned", "integer", NO_Default, IS_Obligated ),
             ParamDoc( "values", "An array or a typed array", "[" + typed + "]", NO_Default, IS_Obligated ) ],
            NO_Returns
        )

FunctionDoc( "CanvasGLProgram.getActiveUniforms", "The uniforms the program uses.",
    SeesDocs( "Canvas|CanvasGLProgram|CanvasGLProgram.getUniformLocation|CanvasGLProgram.getActiveUniforms" ),
    NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    NO_Params,
    ReturnDoc( "Array of objects", ObjectDoc([  ("name", "variable", "string"),
                                                ("location", "where it is, for `uniform1f()`...", "integer"),
                                                ("type", "its type, as WebGL numbers them", "integer")],IS_Array) )
)

FieldDoc( "CanvasRenderingContext2D.imageSmoothingEnabled", "Get or set the imageSmooting flag.",
    SeesDocs( "Canvas|CanvasRenderingContext2D|CanvasRenderingContext2D.imageSmoothingEnabled" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "boolean",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.shadowOffsetX", "Get or set the shadowOffsetX.",
    SeesDocs( "CanvasRenderingContext2D.shadowOffsetY|CanvasRenderingContext2D.shadowBlur|CanvasRenderingContext2D.shadowColor" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "float",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.shadowOffsetY", "Get or set the shadowOffsetY.",
    SeesDocs( "CanvasRenderingContext2D.shadowOffsetX|CanvasRenderingContext2D.shadowBlur|CanvasRenderingContext2D.shadowColor" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "float",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.shadowBlur", "Get or set the shadowBlur.",
    SeesDocs( "CanvasRenderingContext2D.shadowOffsetX|CanvasRenderingContext2D.shadowOffsetY|CanvasRenderingContext2D.shadowColor" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "float",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.shadowColor", "Get or set the shadowColor.",
    SeesDocs( "CanvasRenderingContext2D.shadowOffsetX|CanvasRenderingContext2D.shadowOffsetY|CanvasRenderingContext2D.shadowBlur"),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "string",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.fontSize", "Get or set the fontSize.",
    SeesDocs( "CanvasRenderingContext2D.fontStyle|CanvasRenderingContext2D.fontSize|CanvasRenderingContext2D.fontFamily|CanvasRenderingContext2D.fontSkew|CanvasRenderingContext2D.fontFile" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "float",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.fontStyle", "Get or set the fontStyle.",
    SeesDocs( "CanvasRenderingContext2D.fillStyle|CanvasRenderingContext2D.strokeStyle|CanvasRenderingContext2D.fontStyle|CanvasRenderingContext2D.fontSize|CanvasRenderingContext2D.fontFamily|CanvasRenderingContext2D.fontSkew|CanvasRenderingContext2D.fontFile" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "string",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.fontSkew", "Get or set the fontSkew.",
    SeesDocs( "CanvasRenderingContext2D.fontStyle|CanvasRenderingContext2D.fontSize|CanvasRenderingContext2D.fontFamily|CanvasRenderingContext2D.fontSkew|CanvasRenderingContext2D.fontFile" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "float",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.textBaseline", "Get or set the textBaseline.",
    SeesDocs( "CanvasRenderingContext2D.textAlign|CanvasRenderingContext2D.textBaseline" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "string",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.textAlign", "Get or set the textAlign.",
    SeesDocs( "CanvasRenderingContext2D.textAlign|CanvasRenderingContext2D.textBaseline" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "string",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.fontFamily", "Get or set the fontFamily.",
    SeesDocs( "CanvasRenderingContext2D.fontStyle|CanvasRenderingContext2D.fontSize|CanvasRenderingContext2D.fontFamily|CanvasRenderingContext2D.fontSkew|CanvasRenderingContext2D.fontFile" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "string",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.fontFile", "Get or set the fontFile.",
    SeesDocs( "CanvasRenderingContext2D.fontStyle|CanvasRenderingContext2D.fontSize|CanvasRenderingContext2D.fontFamily|CanvasRenderingContext2D.fontSkew|CanvasRenderingContext2D.fontFile" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "string",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.fillStyle", "Get or set the fillStyle.",
    SeesDocs( "CanvasRenderingContext2D.fillStyle|CanvasRenderingContext2D.strokeStyle|CanvasRenderingContext2D.fontStyle|CanvasRenderingContext2D.lineWidth|CanvasRenderingContext2D.lineCap|CanvasRenderingContext2D.lineJoin" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "string|CanvasPattern",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.fillStyle", "Get or set the fillStyle.",
    SeesDocs( "CanvasRenderingContext2D.fillStyle|CanvasRenderingContext2D.strokeStyle|CanvasRenderingContext2D.fontStyle|CanvasRenderingContext2D.lineWidth|CanvasRenderingContext2D.lineCap|CanvasRenderingContext2D.lineJoin" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "string|CanvasGradient",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.miterLimit", "Get or set the miter limit.",
    SeesDocs( "CanvasRenderingContext2D.lineWidth|CanvasRenderingContext2D.lineCap|CanvasRenderingContext2D.lineJoin" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "float",
    NO_Default,
)


FieldDoc( "CanvasRenderingContext2D.lineWidth", "Get or set the lineWidth.",
    SeesDocs( "CanvasRenderingContext2D.lineWidth|CanvasRenderingContext2D.lineCap|CanvasRenderingContext2D.lineJoin" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "float",
    NO_Default,
)

FunctionDoc( "CanvasRenderingContext2D.setLineDash", """Set the dashes of what is stroked from now on.

The list has the lengths of the dashes and of the gaps, in turn, in the units of the context. An empty list gives plain lines again, a list with an odd number of lengths is used twice, and one with a negative length changes nothing.""",
    SeesDocs( "CanvasRenderingContext2D.lineWidth|CanvasRenderingContext2D.setLineDash|CanvasRenderingContext2D.getLineDash|CanvasRenderingContext2D.lineDashOffset" ),
    [ExampleDoc("""var ctx = new Canvas(200, 100).getContext("2d");
ctx.setLineDash([8, 4]);
ctx.beginPath();
ctx.moveTo(10, 50);
ctx.lineTo(190, 50);
ctx.stroke();
""")],
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc("segments", "Lengths of the dashes and of the gaps", "[float]", NO_Default, IS_Obligated) ],
    NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.getLineDash", "Get the dashes of what is stroked : the list given to `setLineDash` (twice, if it had an odd number of lengths).",
    SeesDocs( "CanvasRenderingContext2D.lineWidth|CanvasRenderingContext2D.setLineDash|CanvasRenderingContext2D.getLineDash|CanvasRenderingContext2D.lineDashOffset" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    ReturnDoc( "Lengths of the dashes and of the gaps", "[float]" )
)

FieldDoc( "CanvasRenderingContext2D.lineDashOffset", "Get or set where the dashes start, in the units of the context.",
    SeesDocs( "CanvasRenderingContext2D.lineWidth|CanvasRenderingContext2D.setLineDash|CanvasRenderingContext2D.getLineDash|CanvasRenderingContext2D.lineDashOffset" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "float",
    "0",
)

FieldDoc( "CanvasRenderingContext2D.fontText", """Get or set a text that is saved and restored with the state of the context.

The context doesn't read it : its font is what `fontSize`, `fontFamily` and `fontStyle` say. A standard application (an NML file without `dom="none"`) has the `font` property of HTML instead, which sets them from a font of CSS and keeps its text here.""",
    SeesDocs( "CanvasRenderingContext2D.fontSize|CanvasRenderingContext2D.fontFamily|CanvasRenderingContext2D.fontStyle" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "string",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.globalAlpha", "Get or set the globalAlpha.",
    SeesDocs( "CanvasRenderingContext2D.globalAlpha|CanvasRenderingContext2D.globalCompositeOperation" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "float",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.globalCompositeOperation", """How what is drawn is mixed with what is there. Reading it isn't implemented.

This may be any of `"source-over"`, `"source-in"`, `"source-out"`, `"source-atop"`, `"destination-over"`, `"destination-in"`, `"destination-out"`, `"destination-atop"`, `"lighter"`, `"darker"`, `"copy"`, `"xor"`, `"lighten"`.""",
    SeesDocs( "CanvasRenderingContext2D.globalAlpha|CanvasRenderingContext2D.globalCompositeOperation" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "string",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.lineCap", "Get or set the lineCap.",
    SeesDocs( "CanvasRenderingContext2D.lineWidth|CanvasRenderingContext2D.lineCap|CanvasRenderingContext2D.lineJoin" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "string",
    NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.lineJoin", "Get or set the lineJoin.",
    SeesDocs( "CanvasRenderingContext2D.lineWidth|CanvasRenderingContext2D.lineCap|CanvasRenderingContext2D.lineJoin" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "string",
    NO_Default,
)

items = [ "height", "width" ]
for i in items:
    FieldDoc( "CanvasRenderingContext2D." + i,  "Get or set the " + i + ".",
        SeesDocs( "Canvas|Image|CanvasRenderingContext2D.width|CanvasRenderingContext2D.height" ),
        NO_Examples,
        IS_Static, IS_Public, IS_ReadWrite,
        "integer",
        NO_Default,
)

FieldDoc( "CanvasRenderingContext2D.strokeStyle", "The color or the gradient of what is stroked. Patterns aren't supported.",
    SeesDocs( "CanvasRenderingContext2D.fillStyle|CanvasRenderingContext2D.lineWidth|CanvasRenderingContext2D.stroke" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "string|CanvasGradient",
    NO_Default,
)

FunctionDoc( "CanvasRenderingContext2D.setShader", """Puts a fragment shader over what the context drew, and gives its uniforms as the properties of an object.

The shader is written in the GLSL of WebGL 1. nidium declares `uniform sampler2D n_texture` (what was drawn), `varying vec2 n_TexCoord` (the place of the pixel in it) and `uniform vec2 n_Resolution` (the size in pixels). Colors are premultiplied by their alpha.

> Not available in a build that draws with Vulkan.""",
    SeesDocs( "CanvasRenderingContext2D.setShaderFile|CanvasRenderingContext2D.attachFragmentShader|BackgroundEffect" ),
    [ExampleDoc("""var canvas = new Canvas(200, 100);
document.canvas.add(canvas);

var ctx = canvas.getContext("2d");
ctx.fillStyle = "tomato";
ctx.fillRect(0, 0, 200, 100);

var uniforms = ctx.setShader(`
    uniform float amount;
    void main() {
        vec4 c = texture2D(n_texture, n_TexCoord);
        float gray = dot(c.rgb, vec3(0.3, 0.59, 0.11));
        gl_FragColor = vec4(mix(c.rgb, vec3(gray), amount), c.a);
    }`);
uniforms.amount = 0.5;""")],
    IS_Dynamic, IS_Public, IS_Slow,
    [ ParamDoc( "glsl", "The source of the shader. An error is thrown when it doesn't compile", "string", NO_Default, IS_Obligated ) ],
    ReturnDoc( "An object with a property for each uniform of type `float`, `vec2` to `vec4`, `int` and `ivec2` to `ivec4`: setting it sets the uniform", "Object" )
)

FunctionDoc( "CanvasRenderingContext2D.setShaderFile", "The same as `setShader()`, with a shader read from a file.",
    SeesDocs( "CanvasRenderingContext2D.setShader" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Slow,
    [ ParamDoc( "path", "The file", "string", NO_Default, IS_Obligated ) ],
    ReturnDoc( "The uniforms, as `setShader()` gives them", "Object" )
)

# {{{ Added by the DOM (src/Embed/dom/html.js)

FieldDoc( "CanvasRenderingContext2D.font", "The font, as CSS writes it (`bold 14px Menlo`). Only in an application that has the DOM: elsewhere, use `fontSize`, `fontFamily` and `fontStyle`.",
    SeesDocs( "CanvasRenderingContext2D.fontSize|CanvasRenderingContext2D.fontFamily|CanvasRenderingContext2D.fontStyle" ),
    NO_Examples,
    IS_Static, IS_Public, IS_ReadWrite,
    "string",
    NO_Default,
)

FunctionDoc( "CanvasRenderingContext2D.resetTransform", "Goes back to no transform. Only in an application that has the DOM: elsewhere, use `setTransform(1, 0, 0, 1, 0, 0)`.",
    SeesDocs( "CanvasRenderingContext2D.setTransform" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast, NO_Params, NO_Returns
)

FunctionDoc( "CanvasRenderingContext2D.ellipse", "Adds an ellipse to the path. Only in an application that has the DOM.",
    SeesDocs( "CanvasRenderingContext2D.arc" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "x", "X of the center", "float", NO_Default, IS_Obligated ),
      ParamDoc( "y", "Y of the center", "float", NO_Default, IS_Obligated ),
      ParamDoc( "radiusX", "Horizontal radius", "float", NO_Default, IS_Obligated ),
      ParamDoc( "radiusY", "Vertical radius", "float", NO_Default, IS_Obligated ),
      ParamDoc( "rotation", "Rotation in radians", "float", NO_Default, IS_Obligated ),
      ParamDoc( "startAngle", "Where it starts, in radians", "float", NO_Default, IS_Obligated ),
      ParamDoc( "endAngle", "Where it ends, in radians", "float", NO_Default, IS_Obligated ),
      ParamDoc( "counterclockwise", "The way it turns", "boolean", "false", IS_Optional ) ],
    NO_Returns
)

# }}}
